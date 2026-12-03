// Unit tests for the Amalgam engine (no JUCE, no framework: CHECK + main).
#include "dsp/Synth.h"
#include <cstdio>
#include <functional>
#include <memory>
#include <vector>

static int gChecks = 0, gFails = 0;
static const char* gTest = "";
#define CHECK(cond) do { ++gChecks; if (! (cond)) { ++gFails; std::printf ("  FAIL %s:%d [%s] %s\n", __FILE__, __LINE__, gTest, #cond); } } while (0)
#define CHECK_NEAR(a, b, tol) do { ++gChecks; const double _a = (a), _b = (b); if (! (std::abs (_a - _b) <= (tol))) { ++gFails; std::printf ("  FAIL %s:%d [%s] %s = %g, expected %g\n", __FILE__, __LINE__, gTest, #a, _a, _b); } } while (0)

using namespace am;
using qs::TransportInfo;

//==============================================================================
static void testOscillators()
{
    // fast sine against the library sine
    double worst = 0;
    for (int i = 0; i < 4000; ++i)
    {
        const float ph = (float) i / 4000.0f;
        worst = std::max (worst, (double) std::abs (fastSin01 (ph) - std::sin (6.283185307f * ph)));
    }
    CHECK (worst < 2.0e-3);
    CHECK_NEAR (fastFloor (-0.25f), -1.0, 0);
    CHECK_NEAR (fastFloor (3.75f), 3.0, 0);
    CHECK_NEAR (wrap01 (-0.25f), 0.75, 1e-6);

    // every basic shape: bounded, zero mean over whole cycles
    for (float shape : { 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 0.5f, 1.5f, 2.5f, 3.5f })
    {
        const float dt = 1.0f / 200.0f;
        double sum = 0, peak = 0;
        float ph = 0;
        for (int i = 0; i < 200 * 50; ++i)
        {
            const float y = morphOsc (ph, dt, shape);
            sum += y; peak = std::max (peak, (double) std::abs (y));
            ph += dt; if (ph >= 1.0f) ph -= 1.0f;
        }
        CHECK (std::abs (sum / (200 * 50)) < 0.01);
        CHECK (peak > 0.7 && peak < 3.5);      // the narrow pulse is scaled up to keep its loudness
    }
    // the fast path on whole shapes matches the blended path just beside it
    for (int seg = 0; seg <= 3; ++seg)
        for (float ph = 0.05f; ph < 1.0f; ph += 0.11f)
            CHECK_NEAR (morphOsc (ph, 0.004f, (float) seg), morphOsc (ph, 0.004f, (float) seg + 2.0e-4f), 2e-3);

    // wavefolder: transparent at zero, bounded, odd
    CHECK_NEAR (sheenFold (0.37f, 0.0f), 0.37, 1e-6);
    for (float a = 0.0f; a <= 1.0f; a += 0.1f)
        for (float x = -2.0f; x <= 2.0f; x += 0.05f)
        {
            CHECK (std::abs (sheenFold (x, a)) <= 2.01f);
            CHECK_NEAR (sheenFold (-x, a), -sheenFold (x, a), 1e-5);
        }
}

static void testEnvelope()
{
    Adsr e;
    const float rate = 1500.0f;
    e.set (0.01f, 0.1f, 0.5f, 0.2f, rate);
    CHECK (! e.active());
    e.gate (true);
    float peak = 0, y = 0;
    for (int i = 0; i < (int) (rate * 1.0f); ++i) { y = e.tick(); peak = std::max (peak, y); CHECK (y >= 0.0f && y <= 1.0001f); }
    CHECK (peak > 0.98f);
    CHECK_NEAR (y, 0.5, 0.01);          // sits at sustain
    e.gate (false);
    for (int i = 0; i < (int) (rate * 3.0f); ++i) y = e.tick();
    CHECK (y < 1.0e-4f);
    CHECK (! e.active());               // voices free themselves
    e.gate (true); e.tick(); e.kill();
    CHECK (! e.active() && e.y == 0.0f);
}

static void testFilter()
{
    // stable and bounded at the extremes of cutoff and resonance
    for (float fc : { 20.0f, 300.0f, 5000.0f, 20000.0f, 40000.0f })
        for (float res : { 0.0f, 0.5f, 1.0f })
        {
            Svf f; f.reset();
            const float sr = 96000.0f;
            const float g = std::tan (3.14159265f * std::min (fc, 0.45f * sr) / sr);
            const float k = 2.0f - 1.9f * res;
            const float a1 = 1.0f / (1.0f + g * (g + k));
            float peak = 0;
            uint32_t s = 1;
            for (int i = 0; i < 20000; ++i)
            {
                s = s * 1664525u + 1013904223u;
                const float x = (float) (int32_t) s / 2147483648.0f;
                float lp, bp, hp;
                f.process (x, g, k, a1, lp, bp, hp);
                peak = std::max ({ peak, std::abs (lp), std::abs (bp), std::abs (hp) });
                CHECK (std::isfinite (lp) && std::isfinite (bp) && std::isfinite (hp));
            }
            CHECK (peak < 60.0f);
        }
    float wl, wb, wh;
    morphWeights (0.0f, wl, wb, wh); CHECK (wl == 1.0f && wb == 0.0f && wh == 0.0f);
    morphWeights (0.5f, wl, wb, wh); CHECK (wl == 0.0f && wb == 1.0f && wh == 0.0f);
    morphWeights (1.0f, wl, wb, wh); CHECK (wl == 0.0f && wb == 0.0f && wh == 1.0f);
    morphWeights (7.0f, wl, wb, wh); CHECK (wh == 1.0f);
}

static void testDecimator()
{
    auto gainAt = [] (double f)   // f relative to the oversampled rate
    {
        Decimator2 d; d.reset();
        std::vector<float> in (16384), out (8192);
        for (size_t i = 0; i < in.size(); ++i) in[i] = (float) std::sin (6.283185307179586 * f * (double) i);
        d.process (in.data(), out.data(), (int) out.size());
        double acc = 0;
        for (size_t i = 4096; i < out.size(); ++i) acc += (double) out[i] * out[i];
        return std::sqrt (2.0 * acc / 4096.0);
    };
    CHECK_NEAR (gainAt (0.01), 1.0, 0.01);       // pass-band flat
    CHECK_NEAR (gainAt (0.2), 1.0, 0.01);        // 19.2 kHz at 48 kHz output
    CHECK (gainAt (0.29) < 2.0e-3);              // images folding below 20 kHz are gone
    CHECK (gainAt (0.4) < 1.0e-3);
}

static void testScaleHelpers()
{
    for (int scale = 0; scale < qs::kNumScales; ++scale)
        for (int key = 0; key < 12; ++key)
            for (int deg = -15; deg <= 15; ++deg)
            {
                const int n = noteOfDegree (deg, key + 48, scale);
                CHECK (degreeOfNote (n, key + 48, scale) == deg);      // round trip
                CHECK (noteOfDegree (deg + 1, key + 48, scale) > n);   // strictly rising
            }
    CHECK (noteOfDegree (2, 60, 1) == 64);       // C major: third
    CHECK (noteOfDegree (-3, 60, 1) == 55);      // G below
    CHECK (degreeOfNote (61, 60, 1) == 0 || degreeOfNote (61, 60, 1) == 1);   // out-of-key notes snap to a neighbour
    CHECK_NEAR (glideShape (0.0f, 0.5f), 0.0, 1e-6);
    CHECK_NEAR (glideShape (1.0f, 0.5f), 1.0, 1e-6);
    CHECK_NEAR (glideShape (1.0f, -0.5f), 1.0, 1e-6);
    CHECK_NEAR (glideShape (0.5f, 0.0f), 0.5, 1e-6);
    for (float c = -1.0f; c <= 1.0f; c += 0.25f)
        for (float u = 0.0f; u < 0.99f; u += 0.05f)
            CHECK (glideShape (u + 0.05f, c) >= glideShape (u, c));
}

//==============================================================================
struct Rig
{
    Synth s;
    AmParams p;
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
    void on (int note, int vel = 100, int offset = 0) { pending.push_back ({ offset, 0x90, (uint8_t) note, (uint8_t) vel }); }
    void off (int note, int offset = 0) { pending.push_back ({ offset, 0x80, (uint8_t) note, 0 }); }
    void cc (int num, int val) { pending.push_back ({ 0, 0xB0, (uint8_t) num, (uint8_t) val }); }
    /// Renders n samples in blocks of the given size, appending to l / r.
    void run (int n, int block = 256)
    {
        std::vector<float> bl ((size_t) block), br ((size_t) block);
        while (n > 0)
        {
            const int m = std::min (n, block);
            t.ppq = (double) pos / sr * t.bpm / 60.0;
            std::vector<MidiEvent> now;
            for (auto& e : pending) if (e.offset < m) now.push_back (e);
            std::vector<MidiEvent> later;
            for (auto& e : pending) if (e.offset >= m) { auto c = e; c.offset -= m; later.push_back (c); }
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

static void testSilenceAndNotes()
{
    Rig g;
    g.p.choOn = g.p.dlyOn = g.p.revOn = g.p.pulseOn = g.p.glitchOn = true;
    g.run (24000);
    CHECK (g.peak() == 0.0);                           // nothing in, nothing out
    CHECK (g.s.activeVoices() == 0);

    Rig h;
    h.p.env1.r = 0.05f;
    h.on (60, 100, 100);
    h.run (12000);
    CHECK (h.s.activeVoices() == 1);
    CHECK (h.rms (2000, 12000) > 0.01);
    CHECK (h.rms (0, 100) == 0.0);                     // nothing before the note's own sample
    CHECK (std::abs (h.l[101]) + std::abs (h.l[103]) + std::abs (h.l[105]) > 0.0);
    CHECK (h.s.getNoteLog().size() == 1 && h.s.getNoteLog()[0].sample == 100 && h.s.getNoteLog()[0].note == 60);
    h.off (60);
    h.run (48000);
    CHECK (h.s.activeVoices() == 0);                   // the voice frees itself after release
    CHECK (h.rms (48000, 60000) < 1.0e-6);
    CHECK (h.finite());
}

static void testPolyphony()
{
    Rig g;
    g.p.env1.r = 2.0f;
    for (int i = 0; i < 40; ++i) g.on (30 + i, 100, i * 20);
    g.run (4800);
    CHECK (g.s.activeVoices() == kMaxVoices);          // capped; stealing instead of dropping
    CHECK (g.s.getNoteLog().size() == 40);
    CHECK (g.finite() && g.peak() <= 1.0);
    g.cc (120, 0);                                      // all sound off
    g.run (4800);
    CHECK (g.s.activeVoices() == 0);

    // mono: one voice no matter how many keys; releasing the top key returns to the held one
    Rig m;
    m.p.voiceMode = (int) VoiceMode::mono;
    m.on (60); m.on (64, 100, 2000); m.on (67, 100, 4000);
    m.run (9600);
    CHECK (m.s.activeVoices() == 1);
    m.off (67); m.run (4800);
    CHECK (m.s.activeVoices() == 1);
    CHECK (m.s.getNoteLog().back().note == 64);
    m.off (64); m.off (60); m.run (48000);
    CHECK (m.s.activeVoices() == 0);

    // sustain pedal holds released notes
    Rig s;
    s.p.env1.r = 0.02f;
    s.cc (64, 127); s.on (60); s.run (2400); s.off (60); s.run (24000);
    CHECK (s.s.activeVoices() == 1);
    s.cc (64, 0); s.run (24000);
    CHECK (s.s.activeVoices() == 0);
}

static void testPattern()
{
    Rig g;                                              // 120 bpm, 1/16 = 6000 samples
    g.p.patMode = (int) PatMode::up; g.p.patDivision = 10; g.p.env1.r = 0.01f;
    g.on (48); g.on (55); g.on (60);
    g.run (48000, 333);
    const auto& log = g.s.getNoteLog();
    CHECK (log.size() == 8);
    for (size_t i = 0; i < log.size(); ++i)
    {
        CHECK (std::abs ((double) log[i].sample - 6000.0 * (double) i) <= 1.0);
        CHECK (log[i].note == (i % 3 == 0 ? 48 : (i % 3 == 1 ? 55 : 60)));
    }
    // rests are silent steps; accents are louder than plain notes
    Rig r;
    r.p.patMode = (int) PatMode::up; r.p.patDivision = 10; r.p.patLength = 4;
    r.p.stepType[0] = (int) StepType::accent; r.p.stepType[1] = (int) StepType::rest; r.p.stepType[2] = (int) StepType::note; r.p.stepType[3] = (int) StepType::rest;
    r.on (60);
    r.run (48000);
    CHECK (r.s.getNoteLog().size() == 4);
    CHECK (r.s.getNoteLog()[0].velocity > r.s.getNoteLog()[1].velocity);
    // sequence mode transposes in the key: C major, +2 degrees from C is E
    Rig q;
    q.p.patMode = (int) PatMode::sequence; q.p.patDivision = 10; q.p.key = 0; q.p.scale = 1; q.p.patLength = 2;
    q.p.stepType[0] = q.p.stepType[1] = (int) StepType::note; q.p.stepPitch[0] = 0; q.p.stepPitch[1] = 2;
    q.on (60);
    q.run (12000);
    CHECK (q.s.getNoteLog().size() == 2 && q.s.getNoteLog()[0].note == 60 && q.s.getNoteLog()[1].note == 64);
    // releasing the keys stops the pattern
    q.off (60); q.run (48000);
    CHECK (q.s.getNoteLog().size() == 2);
    CHECK (q.s.activeVoices() == 0);
}

static void testBlockInvariance()
{
    auto render = [] (int block)
    {
        auto up = std::make_unique<Rig>();
        Rig& g = *up;
        g.p.droplets = 4; g.p.splitAmount = 0.7f; g.p.splitCycle = 2; g.p.patMode = (int) PatMode::upDown; g.p.bounceOn = true;
        g.p.glitchOn = true; g.p.glitchProb = 1.0f; g.p.wobPitch = 0.4f; g.p.glide = 0.1f; g.p.metal = 0.3f; g.p.sheen = 0.3f; g.p.tube = 0.3f;
        g.p.dlyOn = true;
        g.on (50, 100, 2400); g.on (57, 90, 2400); g.on (62, 110, 2400);
        g.run (36000, block);
        return up;
    };
    const auto pa = render (256), pb = render (1), pc = render (37), pd = render (4096);
    const Rig& a = *pa; const Rig& b = *pb; const Rig& c = *pc; const Rig& d = *pd;
    double worst = 0;
    for (size_t i = 0; i < a.l.size(); ++i)
        worst = std::max ({ worst, (double) std::abs (a.l[i] - b.l[i]), (double) std::abs (a.l[i] - c.l[i]), (double) std::abs (a.r[i] - d.r[i]) });
    CHECK (worst < 1.0e-5);
    CHECK (a.rms (4800, 36000) > 0.005);
}

static void testResetIsRepeatable()
{
    Rig g;
    g.p.droplets = 3; g.p.revOn = true; g.p.dlyOn = true; g.p.patMode = (int) PatMode::random; g.p.glitchOn = true;
    g.on (60); g.on (67);
    g.run (24000);
    const std::vector<float> first = g.l;
    g.s.reset();
    g.l.clear(); g.r.clear(); g.pos = 0;
    g.on (60); g.on (67);
    g.run (24000);
    double worst = 0;
    for (size_t i = 0; i < first.size(); ++i) worst = std::max (worst, (double) std::abs (first[i] - g.l[i]));
    CHECK (worst < 1.0e-6);                             // same input after reset() gives the same output
}

static void testFuzz()
{
    // random parameters, notes and controllers at several sample rates: always finite, never above the ceiling
    uint32_t seed = 12345;
    auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return (float) (seed >> 8) / 16777216.0f; };
    for (double sr : { 44100.0, 96000.0, 192000.0 })
    {
        Rig g (sr);
        for (int round = 0; round < 60; ++round)
        {
            AmParams& p = g.p;
            p.shapeA = 4 * rnd(); p.shapeB = 4 * rnd(); p.levelB = rnd(); p.levelSub = rnd(); p.levelNoise = rnd(); p.semiB = 60 * rnd() - 24;
            p.metal = rnd(); p.sheen = rnd(); p.cutoff = 20.0f * std::pow (1000.0f, rnd()); p.reso = rnd(); p.morph = rnd(); p.envAmount = 2 * rnd() - 1;
            p.tube = rnd(); p.droplets = 1 + (int) (5.99f * rnd()); p.detune = 100 * rnd(); p.splitAmount = rnd(); p.splitCycle = (int) (7.99f * rnd());
            p.glide = 2 * rnd(); p.bounceOn = rnd() > 0.5f; p.bounceCount = 1 + (int) (15.9f * rnd()); p.bounceDivision = (int) (14.9f * rnd());
            p.wobPitch = 2 * rnd(); p.wobFilter = rnd(); p.wobAmp = rnd(); p.tiltX = 2 * rnd() - 1; p.tiltY = 2 * rnd() - 1; p.driftDepth = rnd();
            p.voiceMode = (int) (2.99f * rnd()); p.patMode = (int) (6.99f * rnd()); p.patDivision = (int) (14.9f * rnd()); p.patSwing = rnd();
            p.glitchOn = rnd() > 0.3f; p.glitchProb = rnd(); p.glitchDivision = (int) (14.9f * rnd());
            for (int i = 0; i < kSteps; ++i) { p.glitchType[i] = (int) (6.99f * rnd()); p.stepType[i] = (int) (3.99f * rnd()); p.stepPitch[i] = (int) (24 * rnd()) - 12; }
            p.drive = rnd(); p.choOn = rnd() > 0.5f; p.dlyOn = rnd() > 0.5f; p.revOn = rnd() > 0.5f; p.pulseOn = rnd() > 0.5f;
            p.dlyFeedback = 0.93f * rnd(); p.dlyMix = rnd(); p.revMix = rnd(); p.revDecay = 0.2f + 19.8f * rnd(); p.revShimmer = rnd(); p.revMode = rnd() > 0.5f;
            p.pulseDepth = rnd(); p.pulseFilter = 2 * rnd() - 1; p.eqTilt = 2 * rnd() - 1; p.width = 2 * rnd(); p.outGain = 4.0f * rnd();
            p.env1.a = 0.001f + rnd() * 0.2f; p.env1.r = 0.005f + rnd();
            for (int m = 0; m < kModSlots; ++m) { p.mod[m].src = (int) (13.99f * rnd()); p.mod[m].dst = (int) (13.99f * rnd()); p.mod[m].amount = 2 * rnd() - 1; }
            g.t.bpm = 40.0 + 200.0 * rnd();
            g.t.playing = rnd() > 0.2f;
            for (int k = 0; k < 6; ++k)
            {
                const int note = (int) (127.99f * rnd());
                if (rnd() > 0.4f) g.on (note, 1 + (int) (126 * rnd()), (int) (2000 * rnd())); else g.off (note, (int) (2000 * rnd()));
            }
            if (rnd() > 0.7f) g.cc (1, (int) (127 * rnd()));
            if (rnd() > 0.8f) g.cc (64, rnd() > 0.5f ? 127 : 0);
            if (rnd() > 0.9f) g.pending.push_back ({ 0, 0xE0, (uint8_t) (127 * rnd()), (uint8_t) (127 * rnd()) });
            g.l.clear(); g.r.clear();
            g.run (1 + (int) (4000 * rnd()), 1 + (int) (700 * rnd()));
            CHECK (g.finite());
            CHECK (g.peak() <= 1.0001);
            CHECK (g.s.activeVoices() <= kMaxVoices);
        }
        // and it all dies away once the keys are up and the effects are off
        g.p = AmParams();
        g.pending.clear();
        g.cc (64, 0); g.cc (123, 0);
        g.l.clear(); g.r.clear();
        g.run ((int) (sr * 14.0), 512);
        CHECK (g.rms (g.l.size() - 4800, g.l.size()) < 1.0e-5);
    }
}

static void testLimiterCeiling()
{
    Rig g;
    g.p.outGain = 8.0f; g.p.droplets = 6; g.p.shapeA = 3.0f; g.p.cutoff = 20000.0f;
    for (int i = 0; i < 12; ++i) g.on (36 + 3 * i, 127);
    g.run (48000);
    CHECK (g.peak() <= 1.0);
    CHECK (g.peak() > 0.7);
}

int main()
{
    struct T { const char* name; std::function<void()> fn; };
    const T tests[] = {
        { "oscillators", testOscillators }, { "envelope", testEnvelope }, { "filter", testFilter }, { "decimator", testDecimator },
        { "scale helpers", testScaleHelpers }, { "silence and notes", testSilenceAndNotes }, { "polyphony", testPolyphony },
        { "pattern", testPattern }, { "block invariance", testBlockInvariance }, { "reset", testResetIsRepeatable },
        { "fuzz", testFuzz }, { "limiter", testLimiterCeiling },
    };
    for (const auto& t : tests)
    {
        gTest = t.name;
        const int before = gFails;
        t.fn();
        std::printf ("%s  %s\n", gFails == before ? "ok  " : "FAIL", t.name);
    }
    std::printf ("\n%d checks, %d failed\n", gChecks, gFails);
    return gFails == 0 ? 0 : 1;
}
