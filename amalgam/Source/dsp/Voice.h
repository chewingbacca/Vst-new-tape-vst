// One note: up to six "droplets" (unison oscillator pairs) into a morphing filter and a tuned
// comb, with the liquid behaviours (split & merge, roll, bounce, wobble) built in.
#pragma once
#include "AmParams.h"
#include "Osc.h"
#include "dsp/Clock.h"
#include "dsp/Mercury.h"
#include "dsp/Scale.h"

namespace am
{
/// Values shared by all voices, refreshed at each control tick.
struct VoiceContext
{
    const AmParams* p = nullptr;
    float sr2 = 96000.0f;            // oversampled rate
    float controlRate = 1500.0f;
    int tickLen = 64;                // oversampled samples per control tick
    float lfo[2] { 0.0f, 0.0f };
    float tiltX = 0.0f, tiltY = 0.0f;
    float pulseDuck = 0.0f;          // 0 = open, 1 = fully ducked
    float modWheel = 0.0f, aftertouch = 0.0f, bend = 0.0f;   // bend in semitones
    float splitCycle = 0.0f;         // tempo-cycled split envelope 0..1
    double samplesPerBeat = 24000.0; // at the base rate
};

/// Scale helpers (key-relative degrees <-> MIDI notes).
inline int degreeOfNote (int note, int key, int scale) noexcept
{
    const auto& s = kScales[clampv (scale, 0, kNumScales - 1)];
    const int rel = note - key;
    int oct = rel / 12, pc = rel % 12;
    if (pc < 0) { pc += 12; --oct; }
    int best = 0, bestD = 99;
    for (int i = 0; i < s.n; ++i)
    {
        const int d = std::abs (s.deg[i] - pc);
        if (d < bestD) { bestD = d; best = i; }
    }
    return oct * s.n + best;
}
inline int noteOfDegree (int degree, int key, int scale) noexcept { return key + scaleDegreeToSemis (scale, degree); }

inline float glideShape (float u, float curve) noexcept
{
    u = clampv (u, 0.0f, 1.0f);
    if (curve >= 0.0f) return 1.0f - std::pow (1.0f - u, 1.0f + 3.0f * curve);
    return std::pow (u, 1.0f - 3.0f * curve);
}

class Voice
{
public:
    static constexpr int kMaxRender = 2 * kControlInterval;
    void prepare (float sampleRate2, float controlRate)
    {
        sr2 = sampleRate2;
        for (auto& t : tube) t.prepare ((int) (sr2 / 16.0f) + 8);
        wobble.prepare (controlRate);
        fadeStep = 1.0f / (0.002f * sr2);
        reset();
    }

    void reset() noexcept
    {
        env1.kill(); env2.kill(); env3.kill();
        active = gate = sustained = false;
        note = -1; pending.valid = false; fading = false; fade = 1.0f;
        for (auto& f : svf) f.reset();
        for (auto& t : tube) t.clear();
        tubeLp[0].reset(); tubeLp[1].reset();
        wobble.reset();
        level = 0.0f;
    }

    bool isActive() const noexcept { return active; }
    bool isGateOn() const noexcept { return gate; }
    bool isFree() const noexcept { return ! active && ! pending.valid; }
    int getNote() const noexcept { return pending.valid ? pending.note : note; }
    uint64_t age = 0;
    bool sustained = false;

    /// Start a note. If the voice is sounding and `legato` is false, it fades out first (2 ms).
    void noteOn (int n, float vel, bool legato, float fromPitch, const VoiceContext& c, Rng& rng) noexcept
    {
        if (active && legato)
        {
            glideFrom = currentPitch;
            note = n; glideTo = (float) n; glidePos = 0.0f;
            gate = true; sustained = false;
            if (env1.stage == Adsr::release || env1.stage == Adsr::idle) { env1.gate (true); env2.gate (true); env3.gate (true); }
            computeSplit (c);
            return;
        }
        if (active)
        {
            pending = { true, n, vel, fromPitch };
            fading = true;
            return;
        }
        begin (n, vel, fromPitch, c, rng);
    }

    void noteOff() noexcept
    {
        if (pending.valid) { pending.valid = false; }
        gate = false;
        env1.gate (false); env2.gate (false); env3.gate (false);
        bounceLeft = 0;
    }

    /// Fast fade to silence (all notes off / stolen without replacement).
    void kill() noexcept { pending.valid = false; if (active) fading = true; }

    /// Advance modulation by one control tick and set up the ramps for the next tickLen samples.
    void tick (const VoiceContext& c, bool snap = false) noexcept
    {
        if (! active) return;
        const AmParams& p = *c.p;
        const int n = snap ? 0 : c.tickLen;

        env1.set (p.env1.a, p.env1.d, p.env1.s, p.env1.r, sr2);
        env2.set (p.env2.a, p.env2.d, p.env2.s, p.env2.r, c.controlRate);
        env3.set (p.env3.a, p.env3.d, p.env3.s, p.env3.r, c.controlRate);
        const float e2 = snap ? env2.y : env2.tick();
        const float e3 = snap ? env3.y : env3.tick();
        if (! snap) wobble.tick (p.wobRate, p.wobDamp);
        const float wobP = wobble.pitchValue(), wobA = wobble.ampValue();

        // ---- modulation matrix
        float src[(int) ModSrc::count];
        src[(int) ModSrc::off] = 0.0f;
        src[(int) ModSrc::env2] = e2;
        src[(int) ModSrc::env3] = e3;
        src[(int) ModSrc::lfo1] = c.lfo[0];
        src[(int) ModSrc::lfo2] = c.lfo[1];
        src[(int) ModSrc::velocity] = velocity;
        src[(int) ModSrc::keyTrack] = ((float) note - 60.0f) / 36.0f;
        src[(int) ModSrc::modWheel] = c.modWheel;
        src[(int) ModSrc::aftertouch] = c.aftertouch;
        src[(int) ModSrc::tiltX] = c.tiltX;
        src[(int) ModSrc::tiltY] = c.tiltY;
        src[(int) ModSrc::wobble] = wobP;
        src[(int) ModSrc::random] = randomVal;
        src[(int) ModSrc::pulse] = c.pulseDuck;
        float dst[(int) ModDst::count] {};
        for (const auto& m : p.mod)
            dst[clampv (m.dst, 0, (int) ModDst::count - 1)] += m.amount * src[clampv (m.src, 0, (int) ModSrc::count - 1)];

        // ---- split envelope
        float e;
        if (p.splitCycle > 0) e = c.splitCycle;
        else
        {
            if (! snap) splitT += 1.0f / (std::max (0.02f, p.splitTime) * c.controlRate);
            const float u = clampv ((splitT - 0.15f) / 0.85f, 0.0f, 1.0f);
            e = 1.0f - smoothstep (u);
        }
        e *= clampv (p.splitAmount + dst[(int) ModDst::split], 0.0f, 1.0f);
        splitNow = e;

        // ---- pitch
        if (! snap && glidePos < 1.0f)
            glidePos = p.glide <= 0.0005f ? 1.0f : std::min (1.0f, glidePos + 1.0f / (p.glide * c.controlRate));
        const float pm = dst[(int) ModDst::pitch];
        const float common = p.masterTune * 0.01f + c.bend + wobP * p.wobPitch + 24.0f * pm * std::abs (pm);
        const int nd = clampv (p.droplets, 1, kMaxDroplets);
        if (nd != numDroplets) { numDroplets = nd; }
        const float pmB = dst[(int) ModDst::pitchB];
        const float panBase = c.tiltX * p.tiltToPan + dst[(int) ModDst::pan];
        const float norm = 1.0f / std::sqrt ((float) nd);
        float centre = glideTo;
        for (int i = 0; i < nd; ++i)
        {
            const float u = nd == 1 ? 0.0f : 2.0f * (float) i / (float) (nd - 1) - 1.0f;
            const float gp = p.glide <= 0.0005f ? 1.0f : glideShape (glidePos / (1.0f + 0.4f * (float) i / (float) nd), p.glideCurve);
            const float base = glideTo + (glideFrom - glideTo) * (1.0f - gp);
            if (i == 0) centre = base;
            const float pitch = base + common + u * p.detune * 0.01f + e * (float) splitSemis[i];
            const float fa = midiToHz (pitch + 12.0f * (float) p.octaveA);
            const float fb = midiToHz (pitch + p.semiB + p.fineB * 0.01f + 24.0f * pmB * std::abs (pmB));
            incA[i] = std::min (0.45f, fa / sr2);
            incB[i] = std::min (0.45f, fb / sr2);
            const float pan = clampv (u * p.spread * (0.6f + 0.4f * e) + panBase, -1.0f, 1.0f);
            const float th = (pan + 1.0f) * kPi * 0.25f;
            panL[i].begin (std::cos (th) * norm * 1.4142f, n);
            panR[i].begin (std::sin (th) * norm * 1.4142f, n);
        }
        currentPitch = centre;
        subInc = std::min (0.45f, midiToHz (centre + common - 12.0f * (float) clampv (p.subOctave, 1, 2)) / sr2);

        // ---- timbre
        shapeA.begin (clampv (p.shapeA + 2.0f * c.tiltX * p.tiltToShape + 4.0f * dst[(int) ModDst::shapeA], 0.0f, 4.0f), n);
        shapeB.begin (clampv (p.shapeB + 4.0f * dst[(int) ModDst::shapeB], 0.0f, 4.0f), n);
        const float metal = clampv (p.metal + dst[(int) ModDst::metal], 0.0f, 1.0f);
        fm.begin (metal * metal * 1.6f, n);
        fold.begin (clampv (p.sheen + c.tiltY * p.tiltToSheen + dst[(int) ModDst::sheen], 0.0f, 1.0f), n);
        // mixer levels move over ~25 ms so a jump from the host or a preset never steps
        const float lk = snap ? 1.0f : std::min (1.0f, 1.0f / (0.025f * c.controlRate));
        lvlAS += (p.levelA - lvlAS) * lk; lvlBS += (p.levelB - lvlBS) * lk; lvlSubS += (p.levelSub - lvlSubS) * lk;
        lvlA.begin (lvlAS, n);
        lvlB.begin (lvlBS, n);
        lvlSub.begin (lvlSubS, n);
        lvlNoise.begin (clampv (p.levelNoise + dst[(int) ModDst::noise], 0.0f, 1.0f), n);

        // ---- filter
        const float oct = p.envAmount * 5.0f * e2 + p.keyTrack * ((float) note - 60.0f) / 12.0f
                        + wobP * p.wobFilter * 2.0f + c.tiltY * p.tiltToCutoff * 3.0f
                        + dst[(int) ModDst::cutoff] * 5.0f - p.pulseFilter * 4.0f * c.pulseDuck;
        const float fc = clampv (p.cutoff * std::exp2 (oct), 20.0f, std::min (20000.0f, sr2 * 0.24f));
        gRamp.begin (std::tan (kPi * fc / sr2), n);
        const float res = clampv (p.reso + dst[(int) ModDst::reso], 0.0f, 1.0f);
        kRamp.begin (2.0f * (1.0f - 0.97f * res), n);
        float wl, wb, wh;
        morphWeights (p.morph + dst[(int) ModDst::morph], wl, wb, wh);
        const float comp = 1.0f - 0.35f * res;
        wLp.begin (wl * comp, n); wBp.begin (wb * comp * 1.4f, n); wHp.begin (wh * comp, n);

        // ---- tube (comb tuned to the note)
        const float period = sr2 / midiToHz (centre + common);
        tubeDelay.begin (clampv (period - 1.0f, 2.0f, (float) tube[0].capacity() - 2.0f), n);
        tubeS = snap ? p.tube : tubeS + (p.tube - tubeS) * std::min (1.0f, 1.0f / (0.025f * c.controlRate));
        tubeMix.begin (tubeS, n);
        tubeLp[0].setCutoff (clampv (fc * 2.0f, 800.0f, 12000.0f), sr2);
        tubeLp[1].a = tubeLp[0].a;

        // ---- amplitude
        const float velGain = lerp (1.0f, velocity * velocity, p.velSens);
        const float lev = std::max (0.0f, 1.0f + dst[(int) ModDst::level]) * std::max (0.0f, 1.0f + wobA * p.wobAmp);
        amp.begin (0.28f * velGain * bounceGain * lev, n);
    }

    /// Bounce timing in base-rate samples. The engine schedules the re-strike as a sample-accurate
    /// event when bounceDue() falls inside the chunk it is about to render.
    void advanceBounce (int n) noexcept
    {
        if (bounceLeft > 0 && gate) bounceCountdown -= (double) n;
    }
    bool bounceArmed() const noexcept { return bounceLeft > 0 && gate; }
    double bounceDue() const noexcept { return bounceCountdown; }
    void bounceStrike (const VoiceContext& c) noexcept
    {
        if (! bounceArmed() || bounceCountdown >= 1.0) return;
        --bounceLeft;
        bounceGain *= c.p->bounceDecay;
        env1.gate (true); env2.gate (true);
        wobble.kick (0.5f * velocity);
        bounceInterval = std::max (bounceInterval * bounceRatio, 0.002 * (double) c.sr2);
        bounceCountdown += bounceInterval;
    }

    /// Render n oversampled samples, adding into the bus.
    void render (float* busL, float* busR, int n, Rng& noiseRng) noexcept
    {
        if (! active) return;
        const int nd = numDroplets;
        float peak = 0.0f;

        // Oscillators first, one droplet at a time, into a local stereo buffer.
        float bufL[kMaxRender], bufR[kMaxRender], rsA[kMaxRender], rsB[kMaxRender], rFm[kMaxRender], rFo[kMaxRender], rLa[kMaxRender], rLb[kMaxRender];
        n = std::min (n, kMaxRender);
        for (int s = 0; s < n; ++s)
        {
            rsA[s] = shapeA.next(); rsB[s] = shapeB.next(); rFm[s] = fm.next(); rFo[s] = fold.next();
            rLa[s] = lvlA.next(); rLb[s] = lvlB.next();
            const float mono = lvlSub.next() * fastSin01 (subPh) + lvlNoise.next() * noiseRng.bi() * 0.7f;
            subPh += subInc; if (subPh >= 1.0f) subPh -= 1.0f;
            bufL[s] = mono; bufR[s] = mono;
        }
        const bool useB = lvlB.y > 0.0f || lvlB.d != 0.0f || fm.y > 0.0f || fm.d != 0.0f || rLb[0] > 0.0f || rFm[0] > 0.0f;
        for (int i = 0; i < nd; ++i)
        {
            float pa = phA[i], pb = phB[i];
            const float ia = incA[i], ib = incB[i];
            float gl = panL[i].y, gr = panR[i].y;
            const float dl = panL[i].d, dr = panR[i].d;
            if (useB)
            {
                for (int s = 0; s < n; ++s)
                {
                    const float b = morphOsc (pb, ib, rsB[s]);
                    const float a = morphOsc (wrap01 (pa + rFm[s] * b), ia, rsA[s]);
                    const float x = sheenFold (rLa[s] * a + rLb[s] * b, rFo[s]);
                    gl += dl; gr += dr;
                    bufL[s] += x * gl; bufR[s] += x * gr;
                    pa += ia; if (pa >= 1.0f) pa -= 1.0f;
                    pb += ib; if (pb >= 1.0f) pb -= 1.0f;
                }
            }
            else
            {
                for (int s = 0; s < n; ++s)
                {
                    const float x = sheenFold (rLa[s] * morphOsc (pa, ia, rsA[s]), rFo[s]);
                    gl += dl; gr += dr;
                    bufL[s] += x * gl; bufR[s] += x * gr;
                    pa += ia; if (pa >= 1.0f) pa -= 1.0f;
                }
                pb = wrap01 (pb + ib * (float) n);
            }
            phA[i] = pa; phB[i] = pb;
            panL[i].y = gl; panR[i].y = gr;
        }

        for (int s = 0; s < n; ++s)
        {
            float l = bufL[s], r = bufR[s];

            const float g = gRamp.next(), k = kRamp.next();
            const float wl = wLp.next(), wb = wBp.next(), wh = wHp.next();
            const float a1 = 1.0f / (1.0f + g * (g + k));
            float lp, bp, hp;
            svf[0].process (l, g, k, a1, lp, bp, hp);
            l = wl * lp + wb * bp + wh * hp;
            svf[1].process (r, g, k, a1, lp, bp, hp);
            r = wl * lp + wb * bp + wh * hp;

            const float td = tubeDelay.next(), tm = tubeMix.next();
            if (tm > 0.0f || tubeBusy)
            {
                const float tl = tubeLp[0].process (tube[0].tapLinear (td));
                const float tr = tubeLp[1].process (tube[1].tapLinear (td * 1.003f));
                tube[0].write (clampv (l + 0.86f * tl, -4.0f, 4.0f));
                tube[1].write (clampv (r + 0.86f * tr, -4.0f, 4.0f));
                l += tm * 0.6f * tl;
                r += tm * 0.6f * tr;
                tubeBusy = tm > 0.0f;
            }

            float a = env1.tick() * amp.next();
            if (fading)
            {
                fade -= fadeStep;
                if (fade <= 0.0f) { fade = 0.0f; }
            }
            a *= fade;
            l *= a; r *= a;
            busL[s] += l;
            busR[s] += r;
            peak = std::max (peak, std::max (std::abs (l), std::abs (r)));

            if ((fading && fade <= 0.0f) || ! env1.active())
            {
                finish();
                level = peak;
                needsRestart = pending.valid;
                return;
            }
        }
        level = peak;
    }

    /// After render(): true if a queued note should start now (the engine calls startPending).
    bool wantsRestart() const noexcept { return needsRestart; }
    void startPending (const VoiceContext& c, Rng& rng) noexcept
    {
        needsRestart = false;
        if (! pending.valid) return;
        const auto q = pending;
        pending.valid = false;
        begin (q.note, q.vel, q.from, c, rng);
    }

    // read by the engine for visualisation
    float level = 0.0f, splitNow = 0.0f, currentPitch = 60.0f, velocity = 0.0f;
    float wobbleValue() const noexcept { return wobble.pitchValue(); }
    int droplets() const noexcept { return numDroplets; }
    int splitSemis[kMaxDroplets] {};

private:
    struct Pending { bool valid = false; int note = 0; float vel = 0.0f; float from = 0.0f; };

    void computeSplit (const VoiceContext& c) noexcept
    {
        static constexpr int kDeg[kMaxDroplets] = { 0, 2, 4, -3, 7, -5 };
        const int d0 = degreeOfNote (note, c.p->key, c.p->scale);
        const int n0 = noteOfDegree (d0, c.p->key, c.p->scale);
        for (int i = 0; i < kMaxDroplets; ++i)
            splitSemis[i] = noteOfDegree (d0 + kDeg[i], c.p->key, c.p->scale) - n0;
    }

    void begin (int n, float vel, float fromPitch, const VoiceContext& c, Rng& rng) noexcept
    {
        const AmParams& p = *c.p;
        note = n; velocity = vel;
        active = gate = true; sustained = false;
        fading = false; fade = 1.0f;
        glideTo = (float) n;
        glideFrom = p.glide > 0.0005f ? fromPitch : (float) n;
        glidePos = p.glide > 0.0005f ? 0.0f : 1.0f;
        currentPitch = glideFrom;
        for (int i = 0; i < kMaxDroplets; ++i) { phA[i] = i == 0 ? 0.0f : rng.uni(); phB[i] = i == 0 ? 0.0f : rng.uni(); }
        subPh = 0.0f;
        for (auto& f : svf) f.reset();
        for (auto& t : tube) t.clear();
        tubeLp[0].reset(); tubeLp[1].reset();
        tubeBusy = false;
        env1.kill(); env2.kill(); env3.kill();
        env1.gate (true); env2.gate (true); env3.gate (true);
        wobble.reset();
        wobble.kick (0.35f + 0.65f * vel);
        randomVal = rng.bi();
        splitT = 0.0f;
        computeSplit (c);
        bounceGain = 1.0f;
        bounceLeft = 0;
        if (p.bounceOn && p.bounceCount > 0)
        {
            // geometric intervals that fit inside one division; ratio < 1 accelerates
            const double total = divisionBeats (p.bounceDivision) * c.samplesPerBeat;
            const double r = std::pow (2.0, -(double) p.bounceAccel * 0.6);
            const int cnt = clampv (p.bounceCount, 1, 16);
            double sum = 0.0, t = 1.0;
            for (int i = 0; i <= cnt; ++i) { sum += t; t *= r; }
            bounceInterval = total / sum;
            bounceRatio = r;
            bounceCountdown = bounceInterval;
            bounceLeft = cnt;
        }
        tick (c, true);
    }

    void finish() noexcept
    {
        active = gate = false;
        fading = false; fade = 1.0f;
        env1.kill(); env2.kill(); env3.kill();
        bounceLeft = 0;
        if (! pending.valid) note = -1;
    }

    float sr2 = 96000.0f;
    bool active = false, gate = false, fading = false, needsRestart = false, tubeBusy = false;
    float tubeS = 0.0f, lvlAS = 0.0f, lvlBS = 0.0f, lvlSubS = 0.0f;
    int note = -1, numDroplets = 1;
    float fade = 1.0f, fadeStep = 0.01f;
    Pending pending;

    float phA[kMaxDroplets] {}, phB[kMaxDroplets] {}, incA[kMaxDroplets] {}, incB[kMaxDroplets] {};
    Ramp panL[kMaxDroplets], panR[kMaxDroplets];
    float subPh = 0.0f, subInc = 0.0f;
    Ramp shapeA, shapeB, fm, fold, lvlA, lvlB, lvlSub, lvlNoise, gRamp, kRamp, wLp, wBp, wHp, tubeDelay, tubeMix, amp;
    Svf svf[2];
    DelayLine tube[2];
    OnePoleLP tubeLp[2];
    Adsr env1, env2, env3;
    Wobble wobble;
    float glideFrom = 60.0f, glideTo = 60.0f, glidePos = 1.0f;
    float splitT = 0.0f, randomVal = 0.0f;
    float bounceGain = 1.0f;
    int bounceLeft = 0;
    double bounceInterval = 0.0, bounceRatio = 1.0, bounceCountdown = 0.0;
};

} // namespace am
