// Spool voice: a short loop of tape per note.
//
// For the first pass (the "print") a simple oscillator section is recorded onto the loop
// through a saturating record head while playback heads follow right behind it. After that the
// source stops and the note *is* the tape: up to four heads read the loop at their own speeds
// and positions, the transport wows and flutters on its own, and a wear pointer travelling
// with the tape dulls, fades and scuffs what is on it, pass after pass.
#pragma once
#include "SpParams.h"
#include "../../../amalgam/Source/dsp/Osc.h"
#include "dsp/Clock.h"
#include "dsp/Mercury.h"
#include "dsp/Scale.h"
#include <vector>

namespace sp
{
using am::Adsr; using am::Svf; using am::morphOsc; using am::fastSin01; using am::wrap01;

struct VoiceContext
{
    const SpParams* p = nullptr;
    float sr = 48000.0f, controlRate = 1500.0f;
    float lfo = 0.0f, tiltX = 0.0f, tiltY = 0.0f, bend = 0.0f;   // bend in semitones
    float wowShared = 0.0f, flutterShared = 0.0f;                // capstan position error, -1..1
    double samplesPerBeat = 24000.0;
};

inline int degreeOfNote (int note, int key, int scale) noexcept
{
    const auto& s = kScales[clampv (scale, 0, kNumScales - 1)];
    const int rel = note - key;
    int oct = rel / 12, pc = rel % 12;
    if (pc < 0) { pc += 12; --oct; }
    int best = 0, bestD = 99;
    for (int i = 0; i <= s.n; ++i)          // i == n is the root of the next octave
    {
        const int d = std::abs ((i < s.n ? s.deg[i] : 12) - pc);
        if (d < bestD) { bestD = d; best = i; }
    }
    return oct * s.n + best;
}
inline int noteOfDegree (int degree, int key, int scale) noexcept { return key + scaleDegreeToSemis (scale, degree); }

class Voice
{
public:
    static constexpr int kGuard = 3;      // samples a head stays behind the record head

    void prepare (float sampleRate, float controlRate_)
    {
        sr = sampleRate; controlRate = controlRate_;
        maxLoop = (int) (kMaxLoopSeconds * sr);
        buf.assign ((size_t) (maxLoop + (int) (0.03f * sr) + 16), 0.0f);
        wobble.prepare (controlRate);
        fadeStep = 1.0f / (0.002f * sr);
        reset();
    }

    void reset() noexcept
    {
        active = gate = fading = hasPending = false; sustained = false;
        note = -1; level = 0.0f; fade = 1.0f;
        print.kill(); flt.kill(); amp.kill();
        svf.reset(); toneL.reset(); toneR.reset(); wearLp = 0.0f;
        wobble.reset();
        printing = false; passes = 0;
    }

    bool isActive() const noexcept { return active; }
    bool isFree() const noexcept { return ! active; }
    bool isGateOn() const noexcept { return gate; }
    int getNote() const noexcept { return note; }
    float loopPhase() const noexcept { return loopLen > 0 ? (float) (head[0].pos / (double) loopLen) : 0.0f; }
    bool isPrinting() const noexcept { return printing; }
    int passCount() const noexcept { return passes; }
    int numHeads() const noexcept { return nHeads; }
    float splitNow() const noexcept { return splitEnv; }
    float speedSemis() const noexcept { return speedNow; }

    /// Starts a note. A sounding voice is faded out over 2 ms first.
    void noteOn (int n, float vel, const VoiceContext& c, Rng& rng) noexcept
    {
        if (active)
        {
            pendNote = n; pendVel = vel; hasPending = true; fading = true;
            return;
        }
        begin (n, vel, c, rng);
    }

    /// Mono legato: no new print, the tape changes speed to reach the new note.
    void retune (int n, float vel) noexcept
    {
        note = n; velocity = vel;
        gate = true; sustained = false;
        if (amp.stage == Adsr::release || amp.stage == Adsr::idle) amp.gate (true);
    }

    void noteOff() noexcept { gate = false; amp.gate (false); }
    void kill() noexcept { reset(); }

    /// Once per control tick, before rendering it.
    void tick (const VoiceContext& c, bool snap) noexcept
    {
        const SpParams& p = *c.p;
        const int n = snap ? 0 : kControlInterval;

        print.set (p.printA, p.printD, p.printS, 1.0f, sr);
        flt.set (p.fltA, p.fltD, p.fltS, 1.0f, controlRate);
        amp.set (p.attack, 1.0f, 1.0f, p.release, sr);
        const float fe = snap ? flt.y : flt.tick();
        if (! snap) wobble.tick (p.wobRate, p.wobDamp);
        const float wob = wobble.pitchValue() * p.wobPitch;

        // ---- source (only matters while printing)
        const float srcPitch = (float) printedNote + p.masterTune * 0.01f + (printing ? wob : 0.0f);
        incA = std::min (0.45f, midiToHz (srcPitch + 12.0f * (float) p.octaveA) / sr);
        incB = std::min (0.45f, midiToHz (srcPitch + p.semiB + p.fineB * 0.01f) / sr);
        incSub = std::min (0.45f, midiToHz (srcPitch - 12.0f) / sr);
        shapeA = p.shapeA; shapeB = p.shapeB;
        lvlB = p.levelB; lvlSub = p.levelSub; lvlNoise = p.levelNoise; metal = p.metal * 0.6f;
        const float oct = p.envAmount * 5.0f * fe + p.keyTrack * ((float) printedNote - 60.0f) / 12.0f + c.lfo * p.lfoToCutoff * 3.0f;
        const float fc = clampv (p.cutoff * std::exp2 (oct), 20.0f, 0.45f * sr);
        svfG = std::tan (kPi * fc / sr);
        svfK = 2.0f - 1.9f * clampv (p.reso, 0.0f, 1.0f);
        svfA1 = 1.0f / (1.0f + svfG * (svfG + svfK));
        recGain = 0.15f + 5.0f * p.recLevel * p.recLevel;
        recMakeup = 1.0f / (fastTanh (recGain) * (1.0f + 0.35f * p.recLevel));

        // ---- transport speed, in semitones away from the printed pitch
        const float target = (float) (note - printedNote);
        if (target != glideTarget) { glideFrom = glideCur; glideTarget = target; glidePos = p.glide <= 0.0005f ? 1.0f : 0.0f; }
        if (glidePos < 1.0f && ! snap) glidePos = std::min (1.0f, glidePos + 1.0f / (std::max (0.001f, p.glide) * controlRate));
        glideCur = glideFrom + (glideTarget - glideFrom) * smoothstep (glidePos);
        speedNow = glideCur + c.bend + c.tiltX * p.tiltToSpeed + c.lfo * p.lfoToSpeed + (printing ? 0.0f : wob);

        // ---- heads
        nHeads = clampv (p.heads, 1, kMaxHeads);
        // Split: after the print the extra heads change speed to reach other notes of the scale.
        // The amount picks how far out they go, always landing on a scale note.
        {
            const float amt = clampv (p.splitAmount, 0.0f, 1.0f);
            const float k = (printing || snap) ? 0.0f : 1.0f - std::exp (-4.0f / (std::max (0.02f, p.splitTime) * controlRate));
            float mx = 0.0f, mxT = 0.0f;
            for (int h = 1; h < kMaxHeads; ++h)
            {
                const int deg = (int) std::lround (amt * (float) splitDeg[h]);
                const float tgt = (float) (noteOfDegree (baseDeg + deg, p.key, p.scale) - noteOfDegree (baseDeg, p.key, p.scale));
                splitCur[h] += k * (tgt - splitCur[h]);
                if (std::abs (tgt - splitCur[h]) < 0.002f) splitCur[h] = tgt;
                mx = std::max (mx, std::abs (splitCur[h])); mxT = std::max (mxT, std::abs (tgt));
            }
            splitEnv = mxT > 0.0f ? clampv (mx / mxT, 0.0f, 1.0f) * amt : 0.0f;
        }
        static constexpr float kDet[kMaxHeads] = { 0.0f, 1.0f, -1.0f, 0.5f };
        static constexpr float kPan[kMaxHeads] = { 0.0f, -1.0f, 1.0f, -0.4f };
        const float lev = std::max (0.0f, 1.0f + c.lfo * p.lfoToLevel) * 0.5f * lerp (1.0f, velocity * velocity, p.velSens) / std::sqrt ((float) nHeads);
        for (int h = 0; h < kMaxHeads; ++h)
        {
            auto& hd = head[h];
            const float semis = speedNow + splitCur[h] + kDet[h] * p.headDetune * 0.01f;
            hd.speed.begin (std::exp2 (semis * (1.0f / 12.0f)), n);
            const float on = h < nHeads ? 1.0f : 0.0f;
            const float pan = clampv (kPan[h] * p.spread + c.tiltX * p.tiltToPan, -1.0f, 1.0f);
            const float a = (pan + 1.0f) * 0.25f * kPi;
            // head gains move over about 10 ms: heads can be switched in and out while a note sounds
            const float gk = snap ? 1.0f : 1.0f - std::exp (-1.0f / (0.004f * controlRate));
            hd.glT += gk * (on * lev * std::cos (a) * 1.4142f - hd.glT);
            hd.grT += gk * (on * lev * std::sin (a) * 1.4142f - hd.grT);
            if (hd.glT < 1.0e-6f && on == 0.0f) hd.glT = 0.0f;
            if (hd.grT < 1.0e-6f && on == 0.0f) hd.grT = 0.0f;
            hd.gl.begin (hd.glT, n);
            hd.gr.begin (hd.grT, n);
        }

        // ---- wow and flutter: a bounded position error, part shared (capstan), part this voice's own
        wowPh += p.wowRate * wowRateMul / controlRate; wowPh -= std::floor (wowPh);
        fluPh += 9.3f * fluRateMul / controlRate; fluPh -= std::floor (fluPh);
        // depth as peak speed deviation: 1.0 -> 1.2 % wow, 0.35 % flutter
        const float wowAmp = std::min (0.012f * p.wow * sr / (kTwoPi * std::max (0.05f, p.wowRate)), 0.2f * (float) loopLen);
        const float fluAmp = 0.0035f * p.flutter * sr / (kTwoPi * 9.3f);
        // The error only ever delays (a head cannot read ahead of the record head) and is faded in
        // from zero, so the first sample of a note is on time.
        ownS += (depthSnap ? 1.0f : 1.0f - std::exp (-1.0f / (0.25f * controlRate))) * (clampv (p.drift, 0.0f, 1.0f) - ownS);
        const float own = ownS;
        const float wowPos = lerp (c.wowShared, fastSin01 (wowPh), own);            // -1..1
        const float fluPos = lerp (c.flutterShared, fastSin01 (fluPh), own);
        // depth changes are slewed (about 0.25 s): a jump in depth would be a jump in tape position
        const float dk = depthSnap ? 1.0f : 1.0f - std::exp (-1.0f / (0.25f * controlRate));
        depthSnap = false;
        wowAmpS += dk * (wowAmp - wowAmpS); fluAmpS += dk * (fluAmp - fluAmpS);
        wowOff.begin (wowIn * (wowAmpS * (1.0f + wowPos) + fluAmpS * (1.0f + fluPos)), n);
        if (! snap) wowIn = std::min (1.0f, wowIn + 1.0f / (0.5f * controlRate));

        // ---- playback head tone, wear, hiss
        const float toneHz = clampv (p.tone * std::exp2 (c.tiltY * p.tiltToTone * 2.0f), 300.0f, 0.45f * sr);
        toneS = snap ? toneHz : toneS * std::pow (toneHz / toneS, 1.0f - std::exp (-1.0f / (0.012f * controlRate)));
        toneL.setCutoff (toneS, sr); toneR.a = toneL.a;
        wearK = 0.8f * p.wear * std::sqrt (p.wear);
        const float perPass = 1.0f - 0.6f * p.fade * p.fade;
        fadeG = std::exp (std::log (perPass) / (float) std::max (64, loopLen));
        dropRate = p.dropouts * p.dropouts * 3.0f / sr;        // scuffs per sample
        dropDepth = 0.35f + 0.55f * p.dropouts;
        hissAmt = 0.012f * p.hiss * p.hiss;
    }

    /// Adds n samples (n <= kControlInterval) into the bus.
    void render (float* busL, float* busR, int n, Rng&) noexcept
    {
        if (! active) return;
        Rng& noise = nz;        // each loop has its own noise, so the result does not depend on how voices interleave
        const float L = (float) loopLen;
        float lvlAcc = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            // ---- record head
            if (printing)
            {
                const float b = morphOsc (phB, incB, shapeB);
                const float a = morphOsc (wrap01 (phA + metal * b), incA, shapeA);
                float x = a + lvlB * b + lvlSub * fastSin01 (phSub) + lvlNoise * noise.bi();
                phA += incA; if (phA >= 1.0f) phA -= 1.0f;
                phB += incB; if (phB >= 1.0f) phB -= 1.0f;
                phSub += incSub; if (phSub >= 1.0f) phSub -= 1.0f;
                float lp, bp, hp;
                svf.process (x, svfG, svfK, svfA1, lp, bp, hp);
                x = lp * print.tick();
                buf[(size_t) writePos] = fastTanh (x * recGain) * recMakeup;
                if (++writePos >= loopLen + xfade) { printing = false; wearPos = 0; wearLp = 0.0f; passes = 1; }
            }
            else
            {
                // ---- the tape ages as it runs
                float& s = buf[(size_t) wearPos];
                wearLp += 0.3f * (s - wearLp);
                float gdrop = 1.0f;
                if (dropLeft > 0)
                {
                    const float u = 1.0f - (float) dropLeft / (float) dropLen;
                    gdrop = 1.0f - dropNow * 0.5f * (1.0f - std::cos (kTwoPi * u));     // a scuff: stays on the tape
                    --dropLeft;
                }
                else if (dropRate > 0.0f && noise.uni() < dropRate)
                {
                    dropLen = (int) (sr * (0.01f + 0.05f * noise.uni()));
                    dropLeft = dropLen; dropNow = dropDepth * (0.5f + 0.5f * noise.uni());
                }
                s = (s + wearK * (wearLp - s)) * clampv (gdrop, 0.0f, 1.0f);
                tapeLvl *= fadeG;       // fade is applied at the heads, so there is no step where they cross the wear pointer
                if (++wearPos >= loopLen + xfade) { wearPos = 0; ++passes; }
            }

            // ---- playback heads
            const float off = (float) kGuard + wowOff.next();
            float ol = 0.0f, orr = 0.0f;
            for (int h = 0; h < kMaxHeads; ++h)
            {
                auto& hd = head[h];
                const float sp = hd.speed.next();
                const float gl = hd.gl.next(), gr = hd.gr.next();
                hd.pos += (double) sp;
                if (printing && hd.pos > (double) writePos) hd.pos = (double) writePos;   // cannot overtake the record head
                if (hd.pos >= (double) loopLen) { hd.pos -= (double) loopLen; hd.wrapped = true; }
                if (gl == 0.0f && gr == 0.0f) continue;
                float rp = (float) hd.pos - off;
                if (rp < 0.0f) { if (! hd.wrapped) continue; rp += L; }      // before the start of the tape: nothing yet
                const float v = readTape (rp, hd.wrapped);
                ol += v * gl; orr += v * gr;
            }

            // ---- head tone, hiss, voice envelope
            const float e = amp.tick() * fade;
            if (fading) { fade -= fadeStep; if (fade <= 0.0f) { fade = 0.0f; } }
            const float hs = hissAmt * noise.bi();
            const float yl = toneL.process (ol * tapeLvl + hs) * e, yr = toneR.process (orr * tapeLvl + hs) * e;
            busL[i] += yl; busR[i] += yr;
            lvlAcc = std::max (lvlAcc, std::abs (yl) + std::abs (yr));
        }
        level = std::max (lvlAcc, level * 0.9f);
        if ((fading && fade <= 0.0f) || ! amp.active()) { active = false; note = -1; level = 0.0f; }
    }

    bool wantsRestart() const noexcept { return ! active && hasPending; }
    void startPending (const VoiceContext& c, Rng& rng) noexcept { hasPending = false; begin (pendNote, pendVel, c, rng); }

    float level = 0.0f, velocity = 0.0f;
    bool sustained = false;
    uint64_t age = 0;

private:
    struct Head
    {
        double pos = 0.0;
        bool wrapped = false;
        Ramp speed, gl, gr;
        float glT = 0.0f, grT = 0.0f;
    };

    float at (int i, bool wrapped) const noexcept
    {
        if (i < 0) { if (! wrapped) return 0.0f; i += loopLen; }
        return buf[(size_t) i];
    }

    /// Reads the loop at p in [0, loopLen). On every pass after the first, the first `xfade`
    /// samples are cross-faded with the tape that was printed past the loop end, which hides the splice.
    float readTape (float p, bool wrapped) const noexcept
    {
        const int i = (int) p;
        const float fr = p - (float) i;
        const float v = hermite4 (at (i - 1, wrapped), buf[(size_t) i], buf[(size_t) (i + 1)], buf[(size_t) (i + 2)], fr);
        if (! wrapped || i >= xfade) return v;
        const float f = smoothstep (p / (float) xfade);
        const int j = i + loopLen;
        const float t = hermite4 (buf[(size_t) (j - 1)], buf[(size_t) j], buf[(size_t) (j + 1)], buf[(size_t) (j + 2)], fr);
        return v * f + t * (1.0f - f);
    }

    void begin (int n, float vel, const VoiceContext& c, Rng& rng) noexcept
    {
        const SpParams& p = *c.p;
        note = printedNote = n; velocity = vel;
        active = gate = true; sustained = false; fading = false; fade = 1.0f;

        double len = p.loopSync ? divisionBeats (p.loopDivision) * c.samplesPerBeat : (double) p.loopMs * 0.001 * (double) sr;
        while (len > (double) maxLoop) len *= 0.5;          // stays in rhythm when the tempo is slow
        loopLen = std::max (256, (int) std::lround (len));
        xfade = std::min ((int) (0.006f * sr), loopLen / 4);
        std::fill (buf.begin(), buf.begin() + (loopLen + xfade + 8), 0.0f);
        writePos = 0; printing = true; passes = 0;
        wearPos = 0; wearLp = 0.0f; dropLeft = 0; tapeLvl = 1.0f;

        phA = 0.0f; phB = 0.25f; phSub = 0.0f;
        svf.reset(); toneL.reset(); toneR.reset();
        print.kill(); flt.kill(); amp.kill();
        print.gate (true); flt.gate (true); amp.gate (true);
        wobble.reset(); wobble.kick (0.3f + 0.7f * vel);

        baseDeg = degreeOfNote (n, p.key, p.scale);
        const int scaleN = kScales[clampv (p.scale, 0, kNumScales - 1)].n;
        const int kDeg[kMaxHeads] = { 0, 4, scaleN, -3 };   // unison, a fifth-ish, the octave, a fourth-ish below
        for (int h = 0; h < kMaxHeads; ++h)
        {
            splitDeg[h] = kDeg[h]; splitCur[h] = 0.0f;
            head[h].pos = -(double) (clampv (p.headOffset, 0.0f, 0.5f) * (float) h * (float) loopLen);
            head[h].wrapped = false;
        }
        splitEnv = 0.0f;
        glideFrom = glideTarget = glideCur = 0.0f; glidePos = 1.0f;

        wowRateMul = 0.8f + 0.4f * rng.uni(); fluRateMul = 0.8f + 0.4f * rng.uni();
        wowPh = rng.uni(); fluPh = rng.uni();
        wowIn = 0.0f; depthSnap = true;
        wowOff.reset (0.0f);
        nz.seed (rng.nextU32());

        tick (c, true);
    }

    float sr = 48000.0f, controlRate = 1500.0f, fadeStep = 0.01f;
    bool active = false, gate = false, fading = false, hasPending = false, printing = false;
    int note = -1, printedNote = 60, pendNote = 60;
    float pendVel = 0.0f, fade = 1.0f;

    // tape
    std::vector<float> buf;
    int maxLoop = 96000, loopLen = 24000, xfade = 960, writePos = 0, wearPos = 0, passes = 0;
    float wearLp = 0.0f, wearK = 0.0f, fadeG = 1.0f, tapeLvl = 1.0f;
    float dropRate = 0.0f, dropDepth = 0.5f, dropNow = 0.0f;
    int dropLeft = 0, dropLen = 1;
    Head head[kMaxHeads];
    int nHeads = 1, splitDeg[kMaxHeads] {}, baseDeg = 0;
    float splitCur[kMaxHeads] {}, splitEnv = 0.0f;
    float speedNow = 0.0f, glideFrom = 0.0f, glideTarget = 0.0f, glideCur = 0.0f, glidePos = 1.0f;
    float wowPh = 0.0f, fluPh = 0.0f, wowRateMul = 1.0f, fluRateMul = 1.0f, wowIn = 0.0f;
    Ramp wowOff;
    float wowAmpS = 0.0f, fluAmpS = 0.0f, ownS = 0.0f;
    bool depthSnap = true;
    Rng nz;
    OnePoleLP toneL, toneR;
    float hissAmt = 0.0f, toneS = 9000.0f;

    // source
    float phA = 0.0f, phB = 0.0f, phSub = 0.0f, incA = 0.01f, incB = 0.01f, incSub = 0.005f;
    float shapeA = 1.0f, shapeB = 0.0f, lvlB = 0.0f, lvlSub = 0.0f, lvlNoise = 0.0f, metal = 0.0f;
    float svfG = 0.1f, svfK = 1.8f, svfA1 = 0.5f, recGain = 1.0f, recMakeup = 1.0f;
    Svf svf;
    Adsr print, flt, amp;
    Wobble wobble;
};

} // namespace sp
