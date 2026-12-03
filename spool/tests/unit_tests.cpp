// Unit tests for the Spool engine (no JUCE, no framework: CHECK + main).
#include "dsp/Engine.h"
#include <cstdio>
#include <memory>
#include <vector>

static int gChecks = 0, gFails = 0;
static const char* gTest = "";
#define CHECK(cond) do { ++gChecks; if (! (cond)) { ++gFails; std::printf ("  FAIL %s:%d [%s] %s\n", __FILE__, __LINE__, gTest, #cond); } } while (0)
#define CHECK_NEAR(a, b, tol) do { ++gChecks; const double _a = (a), _b = (b); if (! (std::abs (_a - _b) <= (tol))) { ++gFails; std::printf ("  FAIL %s:%d [%s] %s = %g, expected %g\n", __FILE__, __LINE__, gTest, #a, _a, _b); } } while (0)

using namespace sp;
using qs::TransportInfo;

struct Rig
{
    Engine s;
    SpParams p;
    TransportInfo t;
    double sr = 48000.0;
    int64_t pos = 0;
    std::vector<float> l, r;
    std::vector<MidiEvent> pending;

    explicit Rig (double sampleRate = 48000.0) : sr (sampleRate)
    {
        s.prepare (sr, 4096);
        s.enableNoteLog (4096);
        t.playing = true; t.hasPpq = true; t.bpm = 120.0;
    }
    /// A tape that does nothing by itself: one head, no wow, wear or fade, no limiter.
    void clean()
    {
        p.wow = p.flutter = p.wear = p.fade = p.headDetune = p.dropouts = p.hiss = 0.0f;
        p.heads = 1; p.limOn = false; p.velSens = 0.0f; p.recLevel = 0.0f; p.tone = 20000.0f;
        p.printA = 0.002f; p.printS = 1.0f; p.envAmount = 0.0f; p.cutoff = 20000.0f; p.keyTrack = 0.0f; p.shapeA = 0.0f;
    }
    void on (int note, int vel = 100, int offset = 0) { pending.push_back ({ offset, 0x90, (uint8_t) note, (uint8_t) vel }); }
    void off (int note, int offset = 0) { pending.push_back ({ offset, 0x80, (uint8_t) note, 0 }); }
    void cc (int num, int val) { pending.push_back ({ 0, 0xB0, (uint8_t) num, (uint8_t) val }); }
    void run (int n, int block = 256)
    {
        std::vector<float> bl ((size_t) block), br ((size_t) block);
        while (n > 0)
        {
            const int m = std::min (n, block);
            t.ppq = (double) pos / sr * t.bpm / 60.0;
            std::vector<MidiEvent> now, later;
            for (auto& e : pending) { if (e.offset < m) now.push_back (e); else { auto c = e; c.offset -= m; later.push_back (c); } }
            pending = later;
            s.process (bl.data(), br.data(), m, now.data(), (int) now.size(), t, p);
            l.insert (l.end(), bl.begin(), bl.begin() + m);
            r.insert (r.end(), br.begin(), br.begin() + m);
            pos += m; n -= m;
        }
    }
    double rms (size_t from, size_t to) const
    {
        double acc = 0;
        for (size_t i = from; i < to && i < l.size(); ++i) acc += (double) l[i] * l[i] + (double) r[i] * r[i];
        return std::sqrt (acc / (double) std::max<size_t> (1, to - from));
    }
    double peak() const
    {
        double pk = 0;
        for (size_t i = 0; i < l.size(); ++i) pk = std::max ({ pk, (double) std::abs (l[i]), (double) std::abs (r[i]) });
        return pk;
    }
    bool finite() const
    {
        for (size_t i = 0; i < l.size(); ++i) if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) return false;
        return true;
    }
};

//==============================================================================
static void testScaleHelpers()
{
    gTest = "scale helpers";
    for (int scale = 0; scale < kNumScales; ++scale)
        for (int key = 0; key < 12; ++key)
            for (int deg = -20; deg <= 20; ++deg)
            {
                const int n = noteOfDegree (deg, key, scale);
                CHECK (degreeOfNote (n, key, scale) == deg);              // scale notes round-trip
                CHECK (noteOfDegree (deg + 1, key, scale) > n);            // and rise monotonically
            }
    // any note maps to a scale note at most a tritone away
    for (int scale = 0; scale < kNumScales; ++scale)
        for (int note = 0; note < 128; ++note)
            CHECK (std::abs (noteOfDegree (degreeOfNote (note, 0, scale), 0, scale) - note) <= 6);
}

static void testSilence()
{
    gTest = "silence";
    Rig g;
    g.p.echoOn = g.p.revOn = g.p.pulseOn = g.p.spliceOn = true; g.p.hiss = 1.0f; g.p.dropouts = 1.0f;
    g.run (48000);
    CHECK (g.peak() == 0.0);
    CHECK (g.s.activeVoices() == 0);
}

static void testLoopRepeats()
{
    gTest = "loop repeats";
    // With nothing moving, every pass after the print is the same audio, one loop length apart.
    for (double bpm : { 120.0, 97.0, 171.5 })
    {
        Rig g; g.clean(); g.t.bpm = bpm; g.p.loopDivision = 4;      // 1/4
        g.p.shapeA = 2.0f; g.p.cutoff = 4000.0f; g.p.printD = 0.05f; g.p.printS = 0.2f;
        const int L = (int) std::lround (60.0 / bpm * 48000.0);
        g.on (57); g.run (L * 6 + 100, 512);
        double worst = 0;
        for (int i = 2 * L + 400; i < 5 * L; ++i) worst = std::max (worst, (double) std::abs (g.l[(size_t) i] - g.l[(size_t) (i + L)]));
        CHECK (worst < 1.0e-5);
        CHECK (g.rms ((size_t) (4 * L), (size_t) (5 * L)) > 0.01);
        CHECK (g.s.viz.voice[0].passes.load() >= 4);
    }
    // Free-running length in milliseconds.
    {
        Rig g; g.clean(); g.p.loopSync = false; g.p.loopMs = 100.0f; g.p.shapeA = 2.0f; g.p.printD = 0.02f; g.p.printS = 0.1f;
        g.on (60); g.run (48000);
        double worst = 0;
        for (int i = 14400; i < 40000; ++i) worst = std::max (worst, (double) std::abs (g.l[(size_t) i] - g.l[(size_t) (i + 4800)]));
        CHECK (worst < 1.0e-5);
    }
    // Loops longer than the tape are halved until they fit.
    {
        Rig g; g.clean(); g.t.bpm = 40.0; g.p.loopDivision = 0;      // a bar at 40 bpm is 6 s -> 1.5 s
        g.p.shapeA = 2.0f; g.p.printD = 0.05f; g.p.printS = 0.2f;
        g.on (60); g.run (48000 * 7, 1024);
        const int L = 72000;
        double worst = 0;
        for (int i = 2 * L + 400; i < 3 * L; ++i) worst = std::max (worst, (double) std::abs (g.l[(size_t) i] - g.l[(size_t) (i + L)]));
        CHECK (worst < 1.0e-5);
    }
}

static void testFadeAndWear()
{
    gTest = "fade and wear";
    Rig a; a.clean(); a.p.fade = 0.5f; a.p.loopDivision = 7;        // 1/8 = 12000 samples
    a.on (69); a.run (48000 * 3);
    const double perPass = 1.0 - 0.6 * 0.25;
    for (int k = 2; k < 9; ++k)
        CHECK_NEAR (a.rms ((size_t) ((k + 1) * 12000 + 2000), (size_t) ((k + 1) * 12000 + 10000)) / a.rms ((size_t) (k * 12000 + 2000), (size_t) (k * 12000 + 10000)), perPass, 0.004);

    // wear removes highs and never adds level
    Rig b; b.clean(); b.p.wear = 1.0f; b.p.shapeA = 2.0f; b.p.loopDivision = 7;
    b.on (45); b.run (48000 * 4);
    auto hf = [&] (size_t from)
    {
        double acc = 0;
        for (size_t i = from + 1; i < from + 10000; ++i) { const double d = b.l[i] - b.l[i - 1]; acc += d * d; }
        return std::sqrt (acc / 10000.0);
    };
    double prev = hf (1000);
    for (int k = 2; k < 14; k += 2)
    {
        const double cur = hf ((size_t) (k * 12000 + 1000));
        CHECK (cur < prev);
        prev = cur;
    }
    CHECK (hf (13 * 12000 + 1000) < 0.35 * hf (1000));      // what is left is mostly the fundamental
    CHECK (b.rms (180000, 190000) <= b.rms (2000, 12000) * 1.001);
}

static void testVoices()
{
    gTest = "voices";
    {   // polyphony is capped and stolen voices do not blow up
        Rig g;
        for (int i = 0; i < 40; ++i) g.on (36 + i, 100, i * 200);
        g.run (48000);
        CHECK (g.s.activeVoices() == kMaxVoices);
        CHECK (g.finite()); CHECK (g.peak() <= 1.0);
        CHECK (g.s.getNoteLog().size() == 40);
        for (int i = 0; i < 40; ++i) g.off (36 + i);
        g.p.release = 0.05f;
        g.run (48000);
        CHECK (g.s.activeVoices() == 0);
        CHECK (g.rms (g.l.size() - 4800, g.l.size()) < 1.0e-6);
    }
    {   // note starts are sample-accurate whatever the block size
        for (int block : { 1, 7, 64, 500, 4096 })
        {
            Rig g; g.clean();
            g.on (60, 100, 1234); g.on (64, 100, 5001); g.on (67, 100, 20000);
            g.run (24000, block);
            const auto& log = g.s.getNoteLog();
            CHECK (log.size() == 3);
            if (log.size() == 3) { CHECK (log[0].sample == 1234); CHECK (log[1].sample == 5001); CHECK (log[2].sample == 20000); }
            for (int i = 0; i < 1234; ++i) if (g.l[(size_t) i] != 0.0f) { CHECK (false); break; }
            CHECK (g.rms (1234, 1300) > 0.0);
        }
    }
    {   // mono: overlapping notes retune the tape, detached notes print a new one
        Rig g; g.clean(); g.p.voiceMode = 1; g.p.glide = 0.05f;
        g.on (57); g.run (12000);
        g.on (64); g.run (12000);
        CHECK (g.s.activeVoices() == 1);
        g.off (57); g.off (64); g.p.release = 0.01f; g.run (6000);
        g.on (60); g.run (6000);
        const auto& log = g.s.getNoteLog();
        CHECK (log.size() == 3);
        if (log.size() == 3) { CHECK (! log[0].legato); CHECK (log[1].legato); CHECK (! log[2].legato); }
        CHECK_NEAR (g.s.viz.voice[0].speed.load(), 0.0, 1e-3);
    }
    {   // the tape speed reaches the interval of the legato note
        Rig g; g.clean(); g.p.voiceMode = 1; g.p.glide = 0.05f;
        g.on (57); g.run (30000); g.on (64); g.run (24000);
        CHECK_NEAR (g.s.viz.voice[0].speed.load(), 7.0, 1e-3);
    }
    {   // sustain pedal holds, releasing it lets go; all-notes-off and all-sound-off
        Rig g; g.p.release = 0.02f;
        g.cc (64, 127); g.on (60); g.run (4800); g.off (60); g.run (24000);
        CHECK (g.s.activeVoices() == 1);
        g.cc (64, 0); g.run (9600);
        CHECK (g.s.activeVoices() == 0);
        g.on (60); g.on (64); g.run (4800); g.cc (123, 0); g.run (9600);
        CHECK (g.s.activeVoices() == 0);
        g.on (60); g.on (64); g.run (4800); g.cc (120, 0); g.run (64);
        CHECK (g.s.activeVoices() == 0);
    }
    {   // heads: the visualiser reports them and split moves only after the print
        Rig g; g.clean(); g.p.heads = 4; g.p.splitAmount = 1.0f; g.p.splitTime = 0.1f; g.p.loopDivision = 7;
        g.on (60); g.run (6000);
        CHECK (g.s.viz.voice[0].heads.load() == 4);
        CHECK (g.s.viz.voice[0].printing.load());
        CHECK_NEAR (g.s.viz.voice[0].split.load(), 0.0, 1e-6);
        g.run (48000);
        CHECK (! g.s.viz.voice[0].printing.load());
        CHECK_NEAR (g.s.viz.voice[0].split.load(), 1.0, 1e-3);
    }
}

static void testBlockSizeIndependence()
{
    gTest = "block size";
    auto render = [] (int block)
    {
        auto g = std::make_unique<Rig>();
        g->p.heads = 3; g->p.splitAmount = 0.6f; g->p.wear = 0.5f; g->p.fade = 0.3f; g->p.dropouts = 0.7f; g->p.hiss = 0.5f;
        g->p.wow = 0.8f; g->p.flutter = 0.8f; g->p.wobPitch = 0.5f; g->p.lfoToSpeed = 0.3f; g->p.driftDepth = 0.5f;
        g->p.spliceOn = g->p.echoOn = g->p.revOn = g->p.pulseOn = true; g->p.spliceProb = 1.0f;
        for (int i = 0; i < kSteps; ++i) g->p.spliceType[i] = i % 7;
        g->on (57, 100, 4800); g->on (60, 90, 4800); g->on (64, 110, 9000); g->off (60, 30000);
        g->run (72000, block);
        return g;
    };
    const auto ref = render (256);
    for (int block : { 1, 13, 64, 1000, 4096 })
    {
        const auto g = render (block);
        double worst = 0;
        for (size_t i = 0; i < ref->l.size(); ++i)
            worst = std::max ({ worst, (double) std::abs (g->l[i] - ref->l[i]), (double) std::abs (g->r[i] - ref->r[i]) });
        CHECK (worst < 1.0e-5);
    }
    // and a second identical run gives identical output
    const auto again = render (256);
    CHECK (again->l == ref->l);
    CHECK (again->r == ref->r);
}

static void testFuzz()
{
    gTest = "fuzz";
    // Random parameters and MIDI at three sample rates: finite, bounded by the limiter, and silent at the end.
    for (double sr : { 44100.0, 96000.0, 192000.0 })
    {
        auto g = std::make_unique<Rig> (sr);
        Rng rng; rng.seed ((uint32_t) sr);
        SpParams& p = g->p;
        for (int round = 0; round < 60; ++round)
        {
            p.voiceMode = rng.uni() < 0.3f ? 1 : 0;
            p.key = (int) (rng.uni() * 12); p.scale = (int) (rng.uni() * (float) kNumScales);
            p.shapeA = rng.uni() * 4; p.shapeB = rng.uni() * 4; p.octaveA = (int) (rng.uni() * 5) - 2;
            p.semiB = rng.uni() * 60 - 24; p.levelB = rng.uni(); p.levelSub = rng.uni(); p.levelNoise = rng.uni(); p.metal = rng.uni();
            p.cutoff = 20.0f * std::pow (1000.0f, rng.uni()); p.reso = rng.uni(); p.envAmount = rng.bi(); p.keyTrack = rng.uni();
            p.printA = 0.001f + rng.uni() * 0.5f; p.printD = 0.005f + rng.uni(); p.printS = rng.uni();
            p.loopSync = rng.uni() < 0.7f; p.loopDivision = (int) (rng.uni() * 15); p.loopMs = 30.0f + rng.uni() * 1970.0f;
            p.recLevel = rng.uni(); p.tone = 500.0f + rng.uni() * 19500.0f; p.wear = rng.uni(); p.fade = rng.uni();
            p.dropouts = rng.uni(); p.hiss = rng.uni(); p.wow = rng.uni(); p.wowRate = 0.1f + rng.uni() * 3.9f; p.flutter = rng.uni(); p.drift = rng.uni();
            p.heads = 1 + (int) (rng.uni() * 4); p.headOffset = rng.uni() * 0.5f; p.headDetune = rng.uni() * 30; p.splitAmount = rng.uni();
            p.splitTime = 0.02f + rng.uni() * 2; p.spread = rng.uni();
            p.attack = 0.001f + rng.uni() * 0.3f; p.release = 0.005f + rng.uni() * 0.5f; p.glide = rng.uni();
            p.wobPitch = rng.uni() * 2; p.wobRate = 1 + rng.uni() * 15; p.wobDamp = rng.uni();
            p.tiltX = rng.bi(); p.tiltY = rng.bi(); p.driftDepth = rng.uni(); p.tiltToSpeed = rng.bi() * 12; p.tiltToTone = rng.bi(); p.tiltToPan = rng.uni();
            p.lfoRate = 0.02f + rng.uni() * 30; p.lfoShape = (int) (rng.uni() * 5); p.lfoToCutoff = rng.bi(); p.lfoToSpeed = rng.bi() * 2; p.lfoToLevel = rng.bi();
            p.spliceOn = rng.uni() < 0.5f; p.spliceProb = rng.uni(); p.spliceDivision = (int) (rng.uni() * 15);
            for (int i = 0; i < kSteps; ++i) p.spliceType[i] = (int) (rng.uni() * 7);
            p.echoOn = rng.uni() < 0.5f; p.echoFeedback = rng.uni() * 0.93f; p.echoMix = rng.uni(); p.echoDivision = (int) (rng.uni() * 15);
            p.revOn = rng.uni() < 0.5f; p.revDecay = 0.2f + rng.uni() * 19.8f; p.revMix = rng.uni(); p.revShimmer = rng.uni(); p.revMode = (int) (rng.uni() * 2);
            p.pulseOn = rng.uni() < 0.5f; p.pulseDepth = rng.uni(); p.eqTilt = rng.bi(); p.width = rng.uni() * 2; p.outGain = 0.25f + rng.uni() * 3.0f;
            p.bendRange = rng.uni() * 24;
            g->t.bpm = 40.0 + rng.uni() * 200.0; g->t.playing = rng.uni() < 0.8f;
            for (int i = 0; i < 6; ++i)
            {
                const int note = (int) (rng.uni() * 128), at = (int) (rng.uni() * 2000);
                if (rng.uni() < 0.6f) g->on (note, 1 + (int) (rng.uni() * 127), at); else g->off (note, at);
            }
            if (rng.uni() < 0.2f) g->cc (64, rng.uni() < 0.5f ? 127 : 0);
            g->pending.push_back ({ 0, 0xE0, (uint8_t) (rng.uni() * 128), (uint8_t) (rng.uni() * 128) });
            g->run (2048 + (int) (rng.uni() * 2048), 1 + (int) (rng.uni() * 700));
        }
        CHECK (g->finite());
        CHECK (g->peak() <= 1.0001);
        // let go of everything: it must fall silent
        g->pending.clear();
        g->cc (64, 0); g->cc (123, 0);
        g->p.echoFeedback = 0.3f; g->p.revDecay = 0.5f; g->p.release = 0.05f; g->p.spliceOn = false;
        g->run ((int) (sr * 12.0), 512);
        CHECK (g->s.activeVoices() == 0);
        CHECK (g->rms (g->l.size() - (size_t) (sr * 0.5), g->l.size()) < 1.0e-5);
        CHECK (g->finite());
    }
}

int main()
{
    testScaleHelpers();
    testSilence();
    testLoopRepeats();
    testFadeAndWear();
    testVoices();
    testBlockSizeIndependence();
    testFuzz();
    std::printf ("%d checks, %d failed\n", gChecks, gFails);
    return gFails == 0 ? 0 : 1;
}
