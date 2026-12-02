// Unit tests for the Quicksilver engine (no JUCE, no framework: CHECK + main).
#include "dsp/Engine.h"
#include <cstdio>
#include <functional>
#include <string>

static int gChecks = 0, gFails = 0;
static const char* gTest = "";
#define CHECK(cond) do { ++gChecks; if (! (cond)) { ++gFails; std::printf ("  FAIL %s:%d [%s] %s\n", __FILE__, __LINE__, gTest, #cond); } } while (0)
#define CHECK_NEAR(a, b, tol) do { ++gChecks; const double _a = (a), _b = (b); if (! (std::abs (_a - _b) <= (tol))) { ++gFails; std::printf ("  FAIL %s:%d [%s] %s = %g, expected %g\n", __FILE__, __LINE__, gTest, #a, _a, _b); } } while (0)

using namespace qs;

static void testScale()
{
    CHECK_NEAR (quantizeToScale (0.4f, 1), 0.0, 1e-6);
    CHECK_NEAR (quantizeToScale (1.2f, 1), 2.0, 1e-6);
    CHECK_NEAR (quantizeToScale (3.4f, 1), 4.0, 1e-6);      // major: no minor third
    CHECK_NEAR (quantizeToScale (3.4f, 2), 3.0, 1e-6);      // minor
    CHECK_NEAR (quantizeToScale (11.8f, 1), 12.0, 1e-6);    // wraps to the octave
    CHECK_NEAR (quantizeToScale (-0.8f, 1), -1.0, 1e-6);    // major 7th below
    CHECK_NEAR (quantizeToScale (-13.2f, 1), -13.0, 1e-6);
    CHECK_NEAR (quantizeToScale (5.3f, 12), 0.0, 1e-6);     // octaves only
    CHECK_NEAR (quantizeToScale (6.3f, 12), 12.0, 1e-6);
    for (int sc = 0; sc < kNumScales; ++sc)
        for (float x = -30.0f; x < 30.0f; x += 0.37f)
        {
            const float q = quantizeToScale (x, sc);
            const int pc = (((int) std::lround (q)) % 12 + 12) % 12;
            bool found = false;
            for (int i = 0; i < kScales[sc].n; ++i) found |= kScales[sc].deg[i] == pc;
            CHECK (found);
            CHECK (std::abs (q - x) <= 6.01f);
        }
    CHECK (scaleDegreeToSemis (1, 7) == 12);
    CHECK (scaleDegreeToSemis (1, -1) == -1);
    CHECK (scaleDegreeToSemis (8, 5) == 12);                // pentatonic wraps after 5 notes

    ChordTones c;
    c.build (1, 0);                                         // C major triad
    CHECK (c.n == 3 && c.semis[0] == 0 && c.semis[1] == 4 && c.semis[2] == 7);
    c.build (2, 1);                                         // minor seventh
    CHECK (c.n == 4 && c.semis[1] == 3 && c.semis[3] == 10);
    CHECK (c.tone (4) == 12 && c.tone (-1) == -2);
    CHECK_NEAR (c.nearest (8.6f), 10.0, 1e-6);
    float out[40];
    c.build (1, 0);
    const int n = c.inRange (-12.0f, 12.0f, out, 40);
    CHECK (n == 7);                                         // -12 -8 -5 0 4 7 12
    for (int i = 1; i < n; ++i) CHECK (out[i] > out[i - 1]);
    c.build (12, 0);                                        // degenerate scale still gives a tone
    CHECK (c.n == 1);
}

static void testGrid()
{
    // every step fires exactly once, at the right sample, however the timeline is sliced
    const double pps = 120.0 / (60.0 * 48000.0);
    for (const double swing : { 0.0, 0.4, 1.0 })
        for (const int slice : { 1, 7, 32, 480, 4096 })
        {
            GridStepper g;
            g.begin (0.0, 0.25, swing, 0);
            double ppq = 0.0;
            int64_t pos = 0, expectStep = 0;
            int fired = 0;
            bool ok = true;
            while (pos < 96000)
            {
                int off; int64_t step;
                while (g.pop (ppq, pps, slice, off, step))
                {
                    const double t = GridStepper::stepTime (step, 0.25, swing);
                    const double exact = t / pps;
                    ok &= step == expectStep++;
                    ok &= (double) (pos + off) >= exact - 1e-3 && (double) (pos + off) < exact + 1.0;
                    ++fired;
                }
                pos += slice;
                ppq = (double) pos * pps;
            }
            CHECK (ok);
            CHECK (fired >= 15 && fired <= 17);
        }
    // re-sync after a jump lands on the first step at or after the new position
    GridStepper g;
    g.begin (0.0, 0.5, 0.0, 0);
    int off; int64_t step;
    CHECK (g.pop (0.0, pps, 64, off, step) && step == 0 && off == 0);
    g.begin (10.26, 0.5, 0.0, 1);
    CHECK (g.nextStep == 21);
    g.begin (-3.0, 0.5, 0.0, 2);                            // negative positions (pre-roll)
    CHECK (g.nextStep == -6);
    g.begin (-3.0, 0.25, 0.0, 2);                           // division change re-syncs
    CHECK (g.nextStep == -12);
    // swing delays odd steps by swing * D / 2
    CHECK_NEAR (GridStepper::stepTime (3, 0.5, 0.5), 1.625, 1e-12);
    CHECK_NEAR (GridStepper::stepTime (4, 0.5, 0.5), 2.0, 1e-12);

    Clock c;
    c.prepare (48000.0);
    TransportInfo t; t.playing = true; t.hasPpq = true; t.ppq = 0.0; t.bpm = 120.0;
    c.beginBlock (t);
    const uint32_t j0 = c.jumpCounter;
    c.advance (480);
    t.ppq = 480 * pps;
    c.beginBlock (t);
    CHECK (c.jumpCounter == j0);                            // contiguous: no jump
    c.advance (480);
    t.ppq = 0.0;
    c.beginBlock (t);
    CHECK (c.jumpCounter == j0 + 1);                        // loop: jump
    t.playing = false;
    c.advance (480);
    c.beginBlock (t);
    CHECK_NEAR (c.ppq, 480 * pps, 1e-12);                   // free-runs when stopped
}

static void testCapture()
{
    for (const double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        CaptureBuffer b;
        b.prepare (sr);
        CHECK (b.seconds() >= 10.0f);
        CHECK (b.getNumLevels() >= 2);
        CHECK (b.levelForRatio (1.0f) == 0);
        CHECK (b.levelForRatio (8.0f) == b.getNumLevels() - 1);
        const int64_t h0 = b.head();
        for (int i = 0; i < 1000; ++i) b.write ((float) i, -(float) i);
        CHECK (b.head() == h0 + 1000);
        CHECK (b.channel (0, 0)[(h0 + 500) & b.getMask()] == 500.0f);
        CHECK (b.channel (0, 1)[(h0 + 999) & b.getMask()] == -999.0f);
        // freezing fades the write gain to zero, then stops the head
        b.setFreeze (true);
        int guard = 0;
        while (! b.isHolding() && guard++ < 100000) b.write (1.0f, 1.0f);
        CHECK (b.isHolding());
        CHECK (guard > (int) (0.004 * sr) && guard < (int) (0.006 * sr));
        const int64_t hf = b.head();
        CHECK (std::abs (b.channel (0, 0)[(hf - 1) & b.getMask()]) < 1.0e-3f);   // seam ends in silence
        b.write (1.0f, 1.0f);
        CHECK (b.head() == hf);
        b.setFreeze (false);
        b.write (1.0f, 1.0f);
        CHECK (b.head() == hf + 1);
        CHECK (std::abs (b.channel (0, 0)[hf & b.getMask()]) < 1.0e-3f);         // and resumes from silence
    }
    // band-limited copies: a tone above the level's cutoff is strongly attenuated, a low tone passes
    CaptureBuffer b;
    b.prepare (48000.0);
    const int64_t h0 = b.head();
    for (int i = 0; i < 48000; ++i)
    {
        const float lo = std::sin (kTwoPi * 300.0f * (float) i / 48000.0f), hi = std::sin (kTwoPi * 9000.0f * (float) i / 48000.0f);
        b.write (lo, hi);
    }
    double eLo = 0, eHi = 0;
    for (int i = 24000; i < 48000; ++i)
    {
        const float a = b.channel (2, 0)[(h0 + i) & b.getMask()], c = b.channel (2, 1)[(h0 + i) & b.getMask()];
        eLo += a * a; eHi += c * c;
    }
    CHECK (eLo / 24000.0 > 0.45);
    CHECK (eHi / 24000.0 < 1.0e-6);
}

static void testGrainPool()
{
    // a grain at ratio 1 from integer positions reproduces the source under its window
    std::vector<float> src (4096);
    for (size_t i = 0; i < src.size(); ++i) src[i] = std::sin (0.05f * (float) i);
    for (const float shape : { 0.5f, 0.02f })
    {
        GrainPool pool;
        pool.reset();
        GrainSpec s;
        s.start = 1000.0; s.length = 480; s.attackFrac = s.releaseFrac = shape; s.gain = 1.0f;
        CHECK (pool.start (s, src.data(), src.data(), 4095));
        float bl[kNumStreams][512] {}, br[kNumStreams][512] {};
        float* L[kNumStreams]; float* R[kNumStreams];
        for (int i = 0; i < kNumStreams; ++i) { L[i] = bl[i]; R[i] = br[i]; }
        // render in uneven chunks to exercise state carry-over
        int done = 0;
        for (const int n : { 5, 32, 1, 200, 274 })
        {
            float* l2[kNumStreams]; float* r2[kNumStreams];
            for (int i = 0; i < kNumStreams; ++i) { l2[i] = L[i] + done; r2[i] = R[i] + done; }
            pool.render (l2, r2, n, 1.0f, 1.0f);
            done += n;
        }
        CHECK (pool.activeCount() == 0);
        float peakWin = 0.0f, maxErr = 0.0f;
        for (int i = 0; i < 480; ++i)
        {
            const float w = std::abs (src[(size_t) (1000 + i)]) > 0.2f ? bl[0][i] / src[(size_t) (1000 + i)] : -1.0f;
            if (w >= 0.0f) { peakWin = std::max (peakWin, w); maxErr = std::max (maxErr, std::max (0.0f, w - 1.0001f)); }
        }
        CHECK (maxErr == 0.0f);                              // window never exceeds unity
        CHECK (peakWin > 0.99f);
        CHECK (std::abs (bl[0][0]) < 0.02f && std::abs (bl[0][479]) < 0.02f);   // starts and ends at ~zero
        CHECK (bl[0][480] == 0.0f);
        CHECK_NEAR (bl[0][240], br[0][240], 1e-6);           // centred pan: both channels equal
    }
    // the pool refuses rather than steals, and counts correctly
    GrainPool pool;
    pool.reset();
    GrainSpec s; s.length = 100000; s.start = 100.0;
    int started = 0;
    for (int i = 0; i < 400; ++i) { s.stream = i % kNumStreams; started += pool.start (s, src.data(), src.data(), 4095) ? 1 : 0; }
    CHECK (started == GrainPool::kMaxGrains);
    CHECK (pool.dropped == 400 - GrainPool::kMaxGrains);
    s.stream = 0;
    pool.reset();
    for (int i = 0; i < 100; ++i) pool.start (s, src.data(), src.data(), 4095);
    CHECK (pool.streamCount (0) == GrainPool::kMaxPerStream);
    // make-up keeps window shapes at comparable loudness
    CHECK_NEAR (windowMakeup (0.5f, 0.5f, 0.0f), 1.0, 1e-3);
    CHECK (windowMakeup (0.04f, 0.04f, 0.0f) < 0.7f);
    CHECK (windowMakeup (0.0f, 0.25f, 1.0f) > 1.3f);
    CHECK_NEAR (splitEnvelope (0.0f), 0.0, 1e-6);
    CHECK_NEAR (splitEnvelope (0.3f), 1.0, 1e-6);
    CHECK_NEAR (splitEnvelope (0.95f), 0.0, 1e-6);
    for (float p = 0.0f; p < 1.0f; p += 0.001f) CHECK (splitEnvelope (p) >= 0.0f && splitEnvelope (p) <= 1.0f);
    CHECK_NEAR (glideCurveValue (1.0f, 0.7f), 1.0, 1e-6);
    CHECK_NEAR (glideCurveValue (0.0f, -0.7f), 0.0, 1e-6);
}

static void testMercury()
{
    Wobble w;
    w.prepare (1500.0f);
    w.kick (1.0f);
    float peak = 0.0f;
    int crossings = 0;
    float prev = 0.0f;
    for (int i = 0; i < 1500; ++i)
    {
        w.tick (6.0f, 0.3f);
        peak = std::max (peak, std::abs (w.pitchValue()));
        if (i > 0 && (w.pitchValue() > 0) != (prev > 0)) ++crossings;
        prev = w.pitchValue();
    }
    CHECK (peak > 0.5f && peak <= 1.5f);
    CHECK (crossings >= 10 && crossings <= 13);              // ~6 Hz for one second
    for (int i = 0; i < 15000; ++i) w.tick (6.0f, 0.3f);
    CHECK (w.energy() < 1.0e-3f);                            // rings out
    for (int i = 0; i < 100; ++i) w.kick (5.0f);
    CHECK (w.energy() <= 1.5001f);                           // bounded however hard it is hit

    Tilt t;
    t.prepare (1500.0f);
    float overshoot = 0.0f;
    for (int i = 0; i < 1500 * 20; ++i)
    {
        t.tick (0.6f, -0.4f, 0.5f, 0.8f, 0.2f, 0.0f);
        overshoot = std::max (overshoot, t.x);
        CHECK (std::abs (t.x) <= 1.1501f && std::abs (t.y) <= 1.1501f);
    }
    CHECK_NEAR (t.x, 0.6, 1e-2);
    CHECK_NEAR (t.y, -0.4, 1e-2);
    CHECK (overshoot > 0.65f);                               // sloshes past the target
    Tilt d;
    d.prepare (1500.0f);
    float m = 0.0f;
    for (int i = 0; i < 1500 * 4; ++i) { d.tick (0.6f, 0.0f, 0.5f, 0.0f, 0.2f, 0.0f); m = std::max (m, d.x); }
    CHECK (m < 0.61f);                                       // slosh 0: no overshoot

    TransientDetector det;
    det.prepare (48000.0f);
    for (int i = 0; i < 48000; ++i) det.process (0.3f, 0.5f);
    det.takeKick();
    for (int i = 0; i < 48000; ++i) det.process (0.3f, 0.5f);
    CHECK (det.takeKick() == 0.0f);                          // steady level: no kicks
    for (int i = 0; i < 480; ++i) det.process (0.9f, 0.5f);
    CHECK (det.takeKick() > 0.1f);                           // step up: kick
}

static void testEffects()
{
    const float sr = 48000.0f;
    Rng rng;
    auto noise = [&rng] (std::vector<float>& l, std::vector<float>& r, float amp)
    {
        for (size_t i = 0; i < l.size(); ++i) { l[i] = amp * rng.bi(); r[i] = amp * rng.bi(); }
    };
    auto peakOf = [] (const std::vector<float>& l, const std::vector<float>& r)
    {
        float p = 0.0f;
        for (size_t i = 0; i < l.size(); ++i)
        {
            if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) return 1.0e9f;
            p = std::max (p, std::max (std::abs (l[i]), std::abs (r[i])));
        }
        return p;
    };
    std::vector<float> l (32), r (32);
    ChordTones chord;
    chord.build (1, 0);

    // each effect at its most extreme settings, driven hard for 20 s, then left to ring for 60 s
    {
        Resonator fx; fx.prepare (sr); fx.setTuning (0, chord, -2);
        float pk = 0.0f, tail = 0.0f;
        for (int b = 0; b < 48000 * 80 / 32; ++b)
        {
            if (b < 48000 * 20 / 32) { noise (l, r, 1.0f); if (b % 50 == 0) fx.ping ((float) (b % 24), 1.0f); }
            else { std::fill (l.begin(), l.end(), 0.0f); std::fill (r.begin(), r.end(), 0.0f); }
            fx.process (l.data(), r.data(), 32, 1.0f, { 1.0f, 20.0f, 1.0f, 0.5f });
            pk = std::max (pk, peakOf (l, r));
            if (b > 48000 * 78 / 32) tail = std::max (tail, peakOf (l, r));
        }
        CHECK (pk < 40.0f);
        CHECK (tail < 0.05f);
    }
    {
        PingPongDelay fx; fx.prepare (sr);
        float pk = 0.0f, tail = 0.0f;
        for (int b = 0; b < 48000 * 80 / 32; ++b)
        {
            if (b < 48000 * 20 / 32) noise (l, r, 1.0f); else { std::fill (l.begin(), l.end(), 0.0f); std::fill (r.begin(), r.end(), 0.0f); }
            fx.process (l.data(), r.data(), 32, 1.0f, 3000.0f + (float) (b % 977), 0.99f, (float) (b % 3) * 0.5f, (float) (b % 2));
            pk = std::max (pk, peakOf (l, r));
            if (b > 48000 * 78 / 32) tail = std::max (tail, peakOf (l, r));
        }
        CHECK (pk < 4.0f);
        CHECK (tail < 0.05f);
    }
    for (int mode = 0; mode < 2; ++mode)
    {
        Reverb fx; fx.prepare (sr);
        float pk = 0.0f, tail = 0.0f;
        for (int b = 0; b < 48000 * 140 / 32; ++b)
        {
            if (b < 48000 * 20 / 32) noise (l, r, 1.0f); else { std::fill (l.begin(), l.end(), 0.0f); std::fill (r.begin(), r.end(), 0.0f); }
            fx.process (l.data(), r.data(), 32, 1.0f, { mode, 30.0f, 1.0f, 1.0f, 1.0f });
            pk = std::max (pk, peakOf (l, r));
            if (b > 48000 * 138 / 32) tail = std::max (tail, peakOf (l, r));
        }
        CHECK (pk < 40.0f);
        CHECK (tail < 0.02f);                                // RT60 30 s + full shimmer still dies away
    }
    {
        Chorus fx; fx.prepare (sr);
        float pk = 0.0f;
        for (int b = 0; b < 48000 * 5 / 32; ++b)
        {
            noise (l, r, 1.0f);
            fx.process (l.data(), r.data(), 32, 1.0f, 5.0f, 1.0f);
            pk = std::max (pk, peakOf (l, r));
        }
        CHECK (pk < 4.0f);
    }
    // effects go idle (and clear) when bypassed: exact pass-through
    {
        Reverb rev; rev.prepare (sr); Chorus cho; cho.prepare (sr); PingPongDelay dly; dly.prepare (sr); Resonator res; res.prepare (sr);
        noise (l, r, 0.5f);
        auto l0 = l, r0 = r;
        rev.process (l.data(), r.data(), 32, 0.0f, {});
        cho.process (l.data(), r.data(), 32, 0.0f, 1.0f, 1.0f);
        dly.process (l.data(), r.data(), 32, 0.0f, 1000.0f, 0.5f, 0.5f, 1.0f);
        res.process (l.data(), r.data(), 32, 0.0f, {});
        CHECK (l == l0 && r == r0);
    }
    // limiter: nothing above the ceiling, quiet material untouched
    {
        Limiter lim; lim.prepare (sr);
        float pk = 0.0f;
        for (int b = 0; b < 3000; ++b)
        {
            noise (l, r, 30.0f);
            if (b == 100) { l[3] = std::nanf (""); r[5] = INFINITY; }
            lim.process (l.data(), r.data(), 32, true);
            pk = std::max (pk, peakOf (l, r));
        }
        CHECK (pk <= 0.9951f);
        Limiter lim2; lim2.prepare (sr);
        noise (l, r, 0.9f);
        auto l0 = l;
        lim2.process (l.data(), r.data(), 32, true);
        CHECK (l == l0);
    }
    // pulse curve: bounded, fully down just before the beat, back up before the next
    for (float shape = 0.0f; shape <= 1.0f; shape += 0.25f)
    {
        float mn = 2.0f, mx = -1.0f;
        for (float ph = 0.0f; ph < 1.0f; ph += 0.0005f)
        {
            const float g = pulseCurve (ph, 0.7f, shape, 0.01f, 0.004f);
            mn = std::min (mn, g); mx = std::max (mx, g);
        }
        CHECK_NEAR (mn, 0.3, 1e-3);
        CHECK (mx <= 1.0001f && mx > 0.9f);
        CHECK_NEAR (pulseCurve (0.0f, 0.7f, shape, 0.01f, 0.004f), 0.3, 0.05);
        CHECK (pulseCurve (0.98f, 0.7f, shape, 0.01f, 0.004f) > 0.85f);
    }
    // event queue: keeps order, drops when full, never blocks
    GrainEventQueue q;
    GrainEvent e;
    CHECK (! q.pop (e));
    for (int i = 0; i < 2000; ++i) { e.pitch = (float) i; q.push (e); }
    int count = 0;
    float last = -1.0f;
    bool ordered = true;
    while (q.pop (e)) { ordered &= e.pitch > last; last = e.pitch; ++count; }
    CHECK (ordered && count == (int) GrainEventQueue::kSize - 1);
}

static EngineParams busyParams()
{
    EngineParams p;
    p.mix = 1.0f;
    for (int s = 0; s < kNumStreams; ++s)
    {
        auto& st = p.stream[s];
        st.on = true; st.sizeMs = 60.0f + 70.0f * (float) s; st.density = 30.0f; st.jitter = 1.0f;
        st.pitch = (float) (s * 7 - 12); st.scatter = 12.0f; st.pitchMode = 1 + s; st.reverse = 0.25f;
        st.splitAmount = 0.6f; st.glideMs = 50.0f; st.bounceProb = 0.3f; st.sync = (s & 1) != 0; st.division = 8 + s;
        st.swing = 0.3f; st.bubble = 0.3f * (float) (s - 1); st.shape = 0.3f * (float) s;
    }
    p.resOn = p.choOn = p.dlyOn = p.revOn = p.pulseOn = true;
    p.revShimmer = 0.5f; p.wobPitch = 0.5f; p.wobAmp = 0.5f; p.feedback = 0.5f; p.resPing = 0.6f;
    p.driftDepth = 0.6f; p.tiltToPitch = 7.0f; p.tiltToPan = 0.6f; p.tiltToPos = 0.3f;
    return p;
}

static std::vector<float> runEngine (double sr, int seconds, const std::function<int (int)>& blockSize, const EngineParams& p,
                                     bool playing = true, const std::function<void (int, EngineParams&)>& automate = {})
{
    Engine e;
    e.prepare (sr, 4096);
    const int total = (int) sr * seconds;
    std::vector<float> in ((size_t) total * 2), out ((size_t) total * 2);
    Rng rng;
    for (int i = 0; i < total; ++i)
    {
        const float env = (i % (int) (sr / 2)) < (int) (sr / 10) ? 1.0f : 0.15f;
        in[(size_t) i * 2] = env * 0.4f * std::sin (kTwoPi * 220.0f * (float) i / (float) sr) + 0.03f * rng.bi();
        in[(size_t) i * 2 + 1] = env * 0.4f * std::sin (kTwoPi * 330.0f * (float) i / (float) sr) + 0.03f * rng.bi();
    }
    std::vector<float> l (4096), r (4096), ol (4096), orr (4096);
    EngineParams params = p;
    int pos = 0, k = 0;
    TransportInfo t; t.playing = playing; t.hasPpq = true; t.bpm = 126.0;
    while (pos < total)
    {
        const int n = std::min (blockSize (k++), total - pos);
        for (int i = 0; i < n; ++i) { l[(size_t) i] = in[(size_t) (pos + i) * 2]; r[(size_t) i] = in[(size_t) (pos + i) * 2 + 1]; }
        t.ppq = (double) pos * 126.0 / (60.0 * sr);
        if (automate) automate (pos, params);
        e.process (l.data(), r.data(), ol.data(), orr.data(), n, t, params);
        for (int i = 0; i < n; ++i) { out[(size_t) (pos + i) * 2] = ol[(size_t) i]; out[(size_t) (pos + i) * 2 + 1] = orr[(size_t) i]; }
        pos += n;
    }
    return out;
}

static void testEngine()
{
    const auto p = busyParams();
    // identical output whatever the host block size
    const auto ref = runEngine (48000.0, 4, [] (int) { return 256; }, p);
    for (const int bs : { 1, 32, 100, 4096 })
    {
        const auto o = runEngine (48000.0, 4, [bs] (int) { return bs; }, p);
        float d = 0.0f;
        for (size_t i = 0; i < ref.size(); ++i) d = std::max (d, std::abs (ref[i] - o[i]));
        CHECK (d < 2.0e-4f);
    }
    Rng rb;
    const auto o = runEngine (48000.0, 4, [&rb] (int) { return 1 + (int) (rb.uni() * 700.0f); }, p);
    float d = 0.0f, pk = 0.0f;
    bool finite = true;
    for (size_t i = 0; i < ref.size(); ++i) { d = std::max (d, std::abs (ref[i] - o[i])); pk = std::max (pk, std::abs (o[i])); finite &= std::isfinite (o[i]); }
    CHECK (d < 2.0e-4f);
    CHECK (finite && pk <= 0.9951f && pk > 0.05f);

    // every supported rate: finite, limited, audible
    for (const double sr : { 44100.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        const auto x = runEngine (sr, 2, [] (int) { return 512; }, p);
        float peak = 0.0f; bool ok = true; double e = 0.0;
        for (float v : x) { ok &= std::isfinite (v); peak = std::max (peak, std::abs (v)); e += v * v; }
        CHECK (ok && peak <= 0.9951f);
        CHECK (std::sqrt (e / (double) x.size()) > 0.01);
    }

    // parameter fuzz: random settings every few blocks, including hostile ones
    {
        Rng fz; fz.seed (1234);
        const auto x = runEngine (48000.0, 30, [&fz] (int) { return 1 + (int) (fz.uni() * 600.0f); }, p, true,
            [&fz] (int, EngineParams& q)
            {
                if (fz.uni() > 0.08f) return;
                auto u = [&fz] { return fz.uni(); };
                q.freeze = u() < 0.2f; q.feedback = u() * 0.95f; q.mix = u(); q.inGain = u() * 8.0f; q.outGain = u() * 4.0f;
                q.scale = (int) (u() * (float) kNumScales); q.chord = (int) (u() * (float) kNumChords); q.key = (int) (u() * 12.0f);
                for (auto& s : q.stream)
                {
                    s.on = u() < 0.8f; s.sizeMs = 1.0f + u() * u() * 999.0f; s.density = 0.25f + u() * u() * 300.0f; s.position = u() * 9.5f;
                    s.spray = u(); s.pitch = u() * 48.0f - 24.0f; s.scatter = u() * 24.0f; s.reverse = u(); s.shape = u(); s.bubble = u() * 2.0f - 1.0f;
                    s.sync = u() < 0.5f; s.division = (int) (u() * (float) kNumDivisions); s.swing = u(); s.prob = u(); s.pitchMode = (int) (u() * 7.0f);
                    s.splitAmount = u(); s.splitRate = (int) (u() * (float) kNumPeriods); s.splitVoices = 2 + (int) (u() * 5.0f); s.glideMs = u() * 2000.0f;
                    s.glideCurve = u() * 2.0f - 1.0f; s.bounceProb = u(); s.bounceCount = 1 + (int) (u() * 16.0f); s.bounceAccel = u() * 2.0f - 1.0f;
                    s.level = u() * 2.0f; s.pan = u() * 2.0f - 1.0f; s.jitter = u(); s.spread = u();
                }
                q.wobPitch = u() * 2.5f; q.wobAmp = u(); q.wobRate = 0.5f + u() * 19.0f; q.wobDamp = u(); q.wobSens = u();
                q.tiltX = u() * 2 - 1; q.tiltY = u() * 2 - 1; q.tiltInertia = u(); q.tiltSlosh = u(); q.tiltToPos = u() * 2 - 1; q.tiltToPitch = u() * 72 - 36;
                q.tiltToPan = u(); q.driftRate = u() * 16.0f; q.driftDepth = u();
                q.resOn = u() < 0.7f; q.resMix = u(); q.resDecay = 0.03f + u() * 20.0f; q.resBright = u(); q.resStructure = u(); q.resPing = u(); q.resOctave = (int) (u() * 5.0f) - 2;
                q.choOn = u() < 0.7f; q.choMix = u(); q.choRate = 0.05f + u() * 5.0f; q.choDepth = u();
                q.dlyOn = u() < 0.7f; q.dlyMix = u(); q.dlyFeedback = u() * 0.93f; q.dlyTone = u(); q.dlyWidth = u(); q.dlyDivision = (int) (u() * (float) kNumDivisions);
                q.revOn = u() < 0.7f; q.revMode = u() < 0.5f; q.revMix = u(); q.revDecay = 0.1f + u() * 30.0f; q.revSize = u(); q.revBright = u(); q.revShimmer = u();
                q.pulseOn = u() < 0.7f; q.pulseDepth = u(); q.pulseShape = u(); q.pulseDivision = (int) (u() * (float) kNumDivisions);
                q.eqTilt = u() * 3 - 1.5f; q.width = u() * 2.0f; q.limOn = true;
            });
        float peak = 0.0f; bool ok = true;
        for (float v : x) { ok &= std::isfinite (v); peak = std::max (peak, std::abs (v)); }
        CHECK (ok);
        CHECK (peak <= 0.9951f);
    }

    // hostile input: NaN / Inf / huge values are contained
    {
        Engine e; e.prepare (48000.0, 512);
        std::vector<float> l (512), r (512), ol (512), orr (512);
        TransportInfo t;
        bool ok = true; float peak = 0.0f;
        for (int b = 0; b < 400; ++b)
        {
            for (int i = 0; i < 512; ++i) { l[(size_t) i] = (b < 5 && i % 7 == 0) ? std::nanf ("") : ((b < 5 && i % 11 == 0) ? 1.0e30f : 0.1f); r[(size_t) i] = (b == 2) ? -INFINITY : 0.1f; }
            e.process (l.data(), r.data(), ol.data(), orr.data(), 512, t, p);
            if (b > 300) for (int i = 0; i < 512; ++i) { ok &= std::isfinite (ol[(size_t) i]) && std::isfinite (orr[(size_t) i]); peak = std::max (peak, std::abs (ol[(size_t) i])); }
        }
        CHECK (ok && peak <= 0.9951f);
    }

    // silence in -> exact silence out, and reset() makes runs repeatable
    {
        Engine e; e.prepare (48000.0, 256);
        std::vector<float> z (256, 0.0f), ol (256), orr (256);
        TransportInfo t; t.playing = true; t.hasPpq = true;
        float peak = 0.0f;
        for (int b = 0; b < 2000; ++b)
        {
            t.ppq = b * 256 * 2.0 / 48000.0;
            e.process (z.data(), z.data(), ol.data(), orr.data(), 256, t, p);
            for (int i = 0; i < 256; ++i) peak = std::max (peak, std::max (std::abs (ol[(size_t) i]), std::abs (orr[(size_t) i])));
        }
        CHECK (peak == 0.0f);
        CHECK (e.activeGrains() > 0);                        // grains are running, just reading silence
    }
    {
        Engine e; e.prepare (48000.0, 256);
        std::vector<float> in (256), a (256 * 300), b2 (256 * 300), o2 (256);
        TransportInfo t;
        for (int pass = 0; pass < 2; ++pass)
        {
            e.reset();
            for (int b = 0; b < 300; ++b)
            {
                for (int i = 0; i < 256; ++i) in[(size_t) i] = 0.3f * std::sin (0.03f * (float) (b * 256 + i));
                e.process (in.data(), in.data(), (pass == 0 ? a.data() : b2.data()) + b * 256, o2.data(), 256, t, p);
            }
        }
        CHECK (a == b2);
    }

    // sync grid from the engine's own log: every primary grain sits on a (swung) 1/8T step
    {
        Engine e; e.prepare (44100.0, 512);
        e.enableGrainLog (10000);
        EngineParams q; q.mix = 1.0f;
        q.stream[0].on = true; q.stream[0].sync = true; q.stream[0].division = 8; q.stream[0].swing = 0.5f;
        std::vector<float> in (512, 0.1f), o1 (512), o2 (512);
        TransportInfo t; t.playing = true; t.hasPpq = true; t.bpm = 93.7;
        const double pps = 93.7 / (60.0 * 44100.0);
        Rng rb2;
        int64_t pos = 0;
        while (pos < 44100 * 6)
        {
            const int n = 1 + (int) (rb2.uni() * 511.0f);
            t.ppq = (double) pos * pps;
            e.process (in.data(), in.data(), o1.data(), o2.data(), n, t, q);
            pos += n;
        }
        const auto& log = e.getGrainLog();
        CHECK (log.size() > 20);
        bool onGrid = true;
        for (auto& g : log)
        {
            const double ppq = (double) g.sample * pps, D = 1.0 / 3.0;
            const int64_t k = (int64_t) std::floor (ppq / D + 0.5);
            double best = 1e9;
            for (int64_t c = k - 1; c <= k + 1; ++c) best = std::min (best, std::abs (ppq - GridStepper::stepTime (c, D, 0.5)) / pps);
            onGrid &= best < 1.001;
        }
        CHECK (onGrid);
    }
}

int main()
{
    struct T { const char* name; void (*fn)(); };
    const T tests[] = { { "scale", testScale }, { "grid", testGrid }, { "capture", testCapture }, { "grain", testGrainPool },
                        { "mercury", testMercury }, { "effects", testEffects }, { "engine", testEngine } };
    for (auto& t : tests)
    {
        gTest = t.name;
        const int before = gFails;
        t.fn();
        std::printf ("%-8s %s\n", t.name, gFails == before ? "ok" : "FAILED");
    }
    std::printf ("%d checks, %d failures\n", gChecks, gFails);
    return gFails == 0 ? 0 : 1;
}
