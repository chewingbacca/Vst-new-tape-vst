#include "Engine.h"

namespace rs
{
namespace
{
inline float blep (float t, float dt) noexcept
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
inline float sin01 (float t) noexcept
{
    const float x = t < 0.5f ? t : t - 1.0f;
    const float y = 8.0f * x * (1.0f - 2.0f * std::abs (x));
    return y * (0.775f + 0.225f * std::abs (y));
}
inline float wave (int w, float t, float dt, bool bl) noexcept
{
    if (w == 0) return 2.0f * t - 1.0f - (bl ? blep (t, dt) : 0.0f);
    if (w == 1)
    {
        float t2 = t + 0.5f; if (t2 >= 1.0f) t2 -= 1.0f;
        return (t < 0.5f ? 1.0f : -1.0f) + (bl ? blep (t, dt) - blep (t2, dt) : 0.0f);
    }
    return sin01 (t);
}
inline void slew (float& y, float target, float a) noexcept { y += a * (target - y); }
inline float frac (float x) noexcept { return x - std::floor (x); }
constexpr float kTick = (float) kControlInterval;
// vowel formants A E I O U (F1, F2)
constexpr float kFormant[5][2] = { { 730, 1090 }, { 530, 1840 }, { 270, 2290 }, { 570, 840 }, { 300, 870 } };

inline float gore (int type, float x, float g) noexcept
{
    switch (type)
    {
        case 0:  { static const float bias = fastTanh (0.3f); return 0.6f * (fastTanh (g * x + 0.3f) - bias); }
        case 1:  return 0.45f * softClipCubic (3.0f * g * x);
        case 2:  return 0.55f * sin01 (frac (0.25f * (1.0f + 0.4f * (g - 1.0f)) * x));
        default: return 0.9f * fastTanh (g * (0.4f * x + 0.6f * std::abs (x)));
    }
}
} // namespace

//==============================================================================
void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate; srf = (float) sampleRate;
    clock.prepare (sr);
    glitch.prepare (srf); echo.prepare (srf); reverb.prepare (srf); limiter.prepare (srf);
    for (auto* s : { &synthLvl, &brkLvl, &pumpS, &cabS, &outGainS, &goreS, &loudS }) s->setTime (0.02f, srf);
    goreFadeStep = 1.0f / (0.015f * srf);
    bendS.setTime (0.004f, srf / kTick);
    followA = 1.0f - std::exp (-1.0f / (0.002f * srf));
    followR = 1.0f - std::exp (-1.0f / (0.11f * srf));
    dcCoef = 1.0f - kTwoPi * 15.0f / srf;
    cabPkL.set (2300.0f, 0.5f, srf); cabPkR.set (2300.0f, 0.5f, srf);
    cabLpL.set (4200.0f, 1.0f, srf); cabLpR.set (4200.0f, 1.0f, srf);
    reset();
}

void Engine::reset()
{
    clock.prepare (sr);
    stepper = {}; havePending = false;
    now = 0; tickPhase = 0; curPos = 0; firstBlock = true;
    allOff (true);
    bend = 0; bendS.reset (0); wub = 0; kickFollow = 0;
    for (int i = 0; i < kVoices; ++i) voice[i].rng.seed (0x51ABu + (uint32_t) i * 977u);
    kick = {}; snare = {}; hat = {}; roll = {};
    toneL[0] = toneL[1] = toneR[0] = toneR[1] = cabHpL = cabHpR = 0;
    cabPkL.reset(); cabPkR.reset(); cabLpL.reset(); cabLpR.reset();
    dcL = dcR = dcXl = dcXr = 0; peakL = peakR = 0;
    brkCrusher.reset(); masterCrusher.reset();
    glitch.reset(); echo.hardReset(); reverb.hardReset(); limiter.reset();
    echoWet = revWet = 0;
}

void Engine::allOff (bool hard) noexcept
{
    std::fill (std::begin (keyDown), std::end (keyDown), false);
    std::fill (std::begin (keySus), std::end (keySus), false);
    heldCount = 0; monoCount = 0; sustain = false; roll.left = 0;
    for (auto& v : voice)
    {
        v.held = false; v.pending = -1;
        if (hard) { v.env.kill(); v.note = -1; for (auto& c : v.f) for (auto& f : c) f.reset(); } else v.env.off();
    }
}

//==============================================================================
void Engine::startVoice (Voice& v, int note, float vel, bool legato) noexcept
{
    v.note = note; v.vel = vel; v.target = (float) note; v.held = true; v.pending = -1; v.age = ++ageCounter;
    if (! legato)
    {
        if (! v.env.active()) { v.cur = v.target; for (auto& c : v.f) for (auto& f : c) f.reset(); for (int u = 0; u < 3; ++u) { v.ph[u] = v.rng.uni(); v.slave[u] = 0; } }
        v.fenv = 1.0f; v.penv = 1.0f;
        v.env.on();
    }
}

void Engine::noteOn (int note, float velocity, const Params& p) noexcept
{
    logEvent (2, note);
    const float vel = lerp (1.0f, velocity, p.vel_sens);
    if (p.voice_mode == 1)
    {
        auto& v = voice[0];
        if (monoCount < 16) monoStack[monoCount++] = note;
        const bool legato = v.env.active() && v.held;
        if (! legato && p.glide <= 0.001f) v.cur = (float) note;
        startVoice (v, note, vel, legato);
        return;
    }
    Voice* pick = nullptr;
    for (auto& v : voice) if (v.note == note && v.env.active() && v.pending < 0) { pick = &v; break; }
    if (pick == nullptr) for (auto& v : voice) if (! v.env.active()) { pick = &v; break; }
    if (pick != nullptr) { pick->cur = (float) note; startVoice (*pick, note, vel, false); return; }
    for (auto& v : voice) if (! v.held && (pick == nullptr || v.age < pick->age)) pick = &v;
    if (pick == nullptr) for (auto& v : voice) if (pick == nullptr || v.age < pick->age) pick = &v;
    pick->pending = note; pick->pendingVel = vel; pick->held = true; pick->age = ++ageCounter;
    pick->env.rCoef = 1.0f - std::exp (-1.0f / (0.0015f * srf));
    pick->env.off();
}

void Engine::noteOff (int note, const Params& p) noexcept
{
    if (p.voice_mode == 1)
    {
        int w = 0; for (int i = 0; i < monoCount; ++i) if (monoStack[i] != note) monoStack[w++] = monoStack[i];
        monoCount = w;
        auto& v = voice[0];
        if (monoCount > 0) { v.note = monoStack[monoCount - 1]; v.target = (float) v.note; }
        else if (v.held) { v.held = false; v.env.off(); }
        return;
    }
    for (auto& v : voice)
    {
        if (v.pending == note) { v.pending = -1; v.held = false; }
        else if (v.note == note && v.held && v.pending < 0) { v.held = false; v.env.off(); }
    }
}

void Engine::handleMidi (const MidiEvent& e, const Params& p, int pos) noexcept
{
    const int type = e.status & 0xF0;
    auto recount = [this] { heldCount = 0; for (int n = 0; n < 128; ++n) heldCount += (keyDown[n] || keySus[n]) ? 1 : 0; if (heldCount == 0) roll.left = 0; };
    if (type == 0x90 && e.d2 > 0)
    {
        const int n = e.d1 & 127;
        const bool first = heldCount == 0;
        if (keySus[n]) noteOff (n, p);
        keyDown[n] = true; keySus[n] = false; keyVel[n] = (float) e.d2 / 127.0f;
        recount();
        if (first && ! hostPlaying && p.brk_run == 0)
        {   // stopped host: the break starts on this note
            clock.ppq = -(double) pos * clock.ppqPerSample;
            ++clock.jumpCounter;
            stepper.begin (clock.ppq, divisionBeats (p.brk_div), p.brk_swing, clock.jumpCounter);
            havePending = false;
        }
        noteOn (n, keyVel[n], p);
    }
    else if (type == 0x80 || type == 0x90)
    {
        const int n = e.d1 & 127;
        if (! keyDown[n]) return;
        keyDown[n] = false;
        if (sustain) keySus[n] = true; else noteOff (n, p);
        recount();
    }
    else if (type == 0xB0)
    {
        if (e.d1 == 64)
        {
            sustain = e.d2 >= 64;
            if (! sustain) { for (int n = 0; n < 128; ++n) if (keySus[n]) { keySus[n] = false; noteOff (n, p); } recount(); }
        }
        else if (e.d1 == 120 || e.d1 == 123) allOff (e.d1 == 120);
    }
    else if (type == 0xE0)
        bend = (float) (((int) e.d2 << 7 | (int) e.d1) - 8192) / 8192.0f;
}

//==============================================================================
void Engine::hit (int k, int s, int h, float pm, float vel, int64_t step, const Params& p) noexcept
{
    auto arm = [vel] (Drum& d, float amp) { d.amp = amp * vel; d.target = std::max (1.0f, d.env + 0.001f); };
    const uint32_t salt = (uint32_t) (roll.left * 131 + 7);
    if (k != KNone)
    {
        const bool hard = k == KHard;
        kick.kind = k; kick.pm = pm; kick.penv = 1.0f;
        kick.dec = std::exp (-4.6f / ((0.08f + 0.5f * p.kick_decay) * (hard ? 1.3f : 1.0f) * srf));
        kick.dec2 = std::exp (-1.0f / ((hard ? 0.03f : 0.018f) * srf));
        arm (kick, 1.0f);
        logEvent (0, 1); viz.hits[0].fetch_add (1, std::memory_order_relaxed);
    }
    if (s != SNone)
    {
        snare.kind = s; snare.pm = pm * (s == SRim ? 1.7f : 1.0f); snare.env2 = 1.0f;
        const float len = (0.06f + 0.3f * p.snare_decay) * (s == SRim ? 0.5f : 1.0f);
        snare.dec = std::exp (-4.6f / (len * srf)); snare.dec2 = std::exp (-4.6f / ((0.05f + 0.1f * p.snare_decay) * srf));
        snare.f.set (1400.0f + 2600.0f * p.snare_snap, 1.2f, srf);
        snare.rng.seed (hash32 (hashKey (step, 40u + salt)));
        arm (snare, s == SGhost ? 0.3f : 0.9f);
        logEvent (0, 2); viz.hits[1].fetch_add (1, std::memory_order_relaxed);
    }
    if (h != HNone)
    {
        hat.kind = h; hat.pm = pm * (h == HRide ? 0.72f : 1.0f);
        const float len = h == HClosed ? 0.02f + 0.06f * p.hat_decay : (h == HOpen ? 0.12f + 0.5f * p.hat_decay : 0.5f + 1.0f * p.hat_decay);
        hat.dec = std::exp (-4.6f / (len * srf));
        hat.f.set ((h == HRide ? 4200.0f : 6500.0f) + 3500.0f * p.hat_tone, 1.0f, srf);
        arm (hat, h == HRide ? 0.45f : 0.5f);
        logEvent (0, 3); viz.hits[2].fetch_add (1, std::memory_order_relaxed);
    }
}

void Engine::handleStep (int64_t step, const Params& p) noexcept
{
    const int len = clampv (p.brk_len, 1, kSteps);
    const int idx = (int) (((step % len) + len) % len);
    viz.step.store (idx, std::memory_order_relaxed);
    if (! breakRunning (p)) { roll.left = 0; return; }
    int k = p.lane[LaneKick][idx], s = p.lane[LaneSnare][idx], h = p.lane[LaneHat][idx], x = p.lane[LaneChop][idx];
    const float chaos = p.brk_chaos;
    if (chaos > 0.0f)
    {   // the same "random" every time round a given bar position in song time, so a take can be repeated
        if (x == XNone && hashUni (hashKey (step, 5u)) < chaos * 0.4f) x = 1 + (int) (hash32 (hashKey (step, 9u)) % 5u);
        if (k == KNone && s == SNone && hashUni (hashKey (step, 6u)) < chaos * 0.3f) s = SGhost;
        if (h == HNone && hashUni (hashKey (step, 7u)) < chaos * 0.3f) h = HClosed;
    }
    roll.left = 0;
    if (k == KNone && s == SNone && h == HNone) return;
    static constexpr int count[kXValues] = { 1, 2, 3, 4, 8, 1 };
    const int n = count[x];
    const float pm = x == XDrop ? 0.55f : 1.0f;
    hit (k, s, h, pm, 1.0f, step, p);
    if (n > 1)
    {
        const int interval = std::max (8, (int) (divisionBeats (p.brk_div) / clock.ppqPerSample / (double) n));
        roll = { n - 1, interval, interval, k, s, h, pm, x == XBuzz ? 1.09f : 1.0f, 1.0f, x == XBuzz ? 0.95f : 0.88f, step };
    }
}

//==============================================================================
void Engine::controlTick (const Params& p) noexcept
{
    const float tickSec = kTick / srf;
    const float bendSemis = bendS.next (bend * p.bend_range);
    tuneMul = std::exp2 (p.master_tune / 1200.0f + bendSemis / 12.0f);
    octMul = std::exp2 ((float) (p.osc_octave - 2));
    det = 0.02f + 0.42f * p.osc_detune;
    glideCoef = (p.voice_mode == 1 && p.glide > 0.001f) ? 1.0f - std::exp (-tickSec / (p.glide * 0.33f)) : 1.0f;
    penvCoef = std::exp (-tickSec / (p.pitch_time * 0.35f));
    fenvCoef = std::exp (-tickSec / (p.flt_decay * 0.35f));
    const float rage = 0.5f + p.rage;

    // wub: a host-locked LFO that closes the filter
    const float ph = (float) frac ((float) std::fmod (clock.ppq / divisionBeats (p.wub_div), 1.0) + 1.0f);
    const float shape = p.wub_shape == 0 ? 0.5f - 0.5f * sin01 (frac (ph + 0.25f)) : (p.wub_shape == 1 ? ph : (ph < 0.5f ? 0.0f : 1.0f));
    slew (wub, shape, 0.25f);

    fltK = 2.0f - 1.9f * p.flt_reso;
    int active = 0;
    for (auto& v : voice)
    {
        if (! v.env.active()) continue;
        ++active;
        v.fenv *= fenvCoef; v.penv *= penvCoef;
        v.cur += glideCoef * (v.target - v.cur);
        const float oct = 5.0f * p.flt_env * v.fenv - 3.5f * p.wub_amt * wub + (v.cur - 60.0f) * (0.4f / 12.0f);
        const float cut = clampv (p.flt_cutoff * std::exp2 (oct), 30.0f, 18000.0f);
        if (p.flt_type == 2)
        {
            const float pos = clampv (std::log (cut / 40.0f) / std::log (400.0f), 0.0f, 0.999f) * 4.0f;
            const int a = (int) pos; const float t = pos - (float) a;
            const float f1 = lerp (kFormant[a][0], kFormant[a + 1][0], t), f2 = lerp (kFormant[a][1], kFormant[a + 1][1], t);
            const float k = 0.35f - 0.27f * p.flt_reso;
            for (auto& c : v.f) { c[0].set (f1, k, srf); c[1].set (f2, k, srf); }
        }
        else for (auto& c : v.f) c[0].set (cut, fltK, srf);
        if (v.pending < 0) v.env.set (p.amp_attack, p.amp_decay, p.amp_sustain, p.amp_release, srf);
    }

    goreGain = (1.0f + 60.0f * p.gore_drive * p.gore_drive) * rage;
    toneA = 1.0f - std::exp (-kTwoPi * std::min (700.0f * std::exp2 (4.3f * p.gore_tone), srf * 0.45f) / srf);
    brkGain = 1.0f + 8.0f * p.brk_drive * rage; brkNorm = 1.0f / fastTanh (brkGain);
    loudGain = 1.0f + 5.0f * p.loud * rage;
    slew (echoWet, p.echo_on ? p.echo_mix : 0.0f, 0.05f);
    slew (revWet, p.rev_on ? p.rev_mix : 0.0f, 0.05f);
    slew (crushRate, p.crush_rate, 0.05f); slew (crushBits, p.crush_bits, 0.05f); slew (brkCrush, p.brk_crush, 0.05f);

    viz.voices.store (active, std::memory_order_relaxed);
    viz.kick.store (kick.env, std::memory_order_relaxed);
    viz.bpm.store ((float) clock.bpm, std::memory_order_relaxed);
    viz.outL.store (peakL, std::memory_order_relaxed); viz.outR.store (peakR, std::memory_order_relaxed);
    peakL *= 0.97f; peakR *= 0.97f;
    viz.limiterGR.store (limiter.currentGain(), std::memory_order_relaxed);
    viz.glitchType.store (p.gl_on ? glitch.currentType : 0, std::memory_order_relaxed);
}

//==============================================================================
void Engine::render (int from, int to, const Params& p) noexcept
{
    if (to <= from) return;

    // ---- blade
    const int w = p.osc_wave;
    const float sub = 0.7f * p.osc_sub, noise = 0.6f * p.osc_noise;
    const bool sync = p.osc_sync > 0.01f;
    static constexpr float gl[3] = { 0.6f, 0.85f, 0.15f }, gr[3] = { 0.6f, 0.15f, 0.85f };
    for (auto& v : voice)
    {
        if (! v.env.active() && v.pending < 0) continue;
        float inc[3] {}, ratio = 1, amp = 0;
        auto tune = [&]
        {
            const float f = std::min (0.3f, midiToHz (v.cur + p.pitch_env * v.penv) * tuneMul * octMul / srf);
            inc[0] = f; inc[1] = f * semisToRatio (-det); inc[2] = f * semisToRatio (det);
            ratio = 1.0f + 6.0f * p.osc_sync * (0.25f + 0.75f * v.fenv);
            amp = 0.3f * v.vel;
        };
        tune();
        for (int i = from; i < to; ++i)
        {
            if (v.pending >= 0 && (! v.env.active() || v.env.y < 0.004f))
            {
                const int n = v.pending;
                v.cur = (float) n;
                for (auto& c : v.f) for (auto& f : c) f.reset();
                v.env.set (p.amp_attack, p.amp_decay, p.amp_sustain, p.amp_release, srf);
                startVoice (v, n, v.pendingVel, false);
                tune();
            }
            const float e = v.env.tick();
            if (! v.env.active()) break;
            float l = 0.0f, r = 0.0f;
            for (int u = 0; u < 3; ++u)
            {
                float t = v.ph[u] + inc[u];
                float s;
                if (sync)
                {   // hard sync: the audible oscillator restarts every cycle of the played pitch
                    float sl = v.slave[u] + inc[u] * ratio;
                    if (t >= 1.0f) { t -= 1.0f; sl = t * ratio; }
                    sl -= std::floor (sl); v.slave[u] = sl;
                    s = wave (w, sl, 0.0f, false);
                }
                else { if (t >= 1.0f) t -= 1.0f; s = wave (w, t, inc[u], true); }
                v.ph[u] = t;
                l += gl[u] * s; r += gr[u] * s;
            }
            v.phSub += 0.5f * inc[0]; if (v.phSub >= 1.0f) v.phSub -= 1.0f;
            const float extra = sub * (v.phSub < 0.5f ? 1.0f : -1.0f) + noise * v.rng.bi();
            l += extra; r += extra;
            float yl, yr;
            if (p.flt_type == 0) { yl = v.f[0][0].tick (l).lp; yr = v.f[1][0].tick (r).lp; }
            else if (p.flt_type == 1) { yl = 1.5f * v.f[0][0].tick (l).bp; yr = 1.5f * v.f[1][0].tick (r).bp; }
            else { yl = 0.5f * (v.f[0][0].tick (l).bp + 0.6f * v.f[0][1].tick (l).bp); yr = 0.5f * (v.f[1][0].tick (r).bp + 0.6f * v.f[1][1].tick (r).bp); }
            synL[i] += yl * e * amp; synR[i] += yr * e * amp;
        }
    }

    // ---- break
    const float kBase = (38.0f + 45.0f * p.kick_tune) / srf, kDrive = 1.0f + 8.0f * p.kick_drive;
    const float sT = (0.7f + 0.8f * p.snare_tune) / srf, hT = (0.8f + 0.8f * p.hat_tone) / srf, snap = p.snare_snap;
    static constexpr float hatHz[6] = { 2053.0f, 3044.0f, 3696.0f, 5227.0f, 5400.0f, 8000.0f };
    const float atk = 1.0f / (0.0004f * srf);
    auto envTick = [atk] (Drum& d) { if (d.target > 0.0f) { d.env += atk; if (d.env >= d.target) { d.env = d.target; d.target = 0.0f; } } else { d.env *= d.dec; if (d.env < 1.0e-4f) d.env = 0.0f; } return d.env; };
    for (int i = from; i < to; ++i)
    {
        if (roll.left > 0 && --roll.ctr <= 0)
        {
            roll.ctr = roll.interval; --roll.left;
            roll.pm *= roll.pmMul; roll.vel *= roll.velMul;
            curPos = i;
            hit (roll.k, roll.s, roll.h, roll.pm, roll.vel, roll.step, p);
        }
        float d = 0.0f, hh = 0.0f;
        if (kick.env > 0.0f || kick.target > 0.0f)
        {
            const float e = envTick (kick), hard = kick.kind == KHard ? 1.0f : 0.0f;
            kick.penv *= kick.dec2;
            kick.ph[0] += kBase * kick.pm * (1.0f + (5.0f + 5.0f * hard) * kick.penv); if (kick.ph[0] >= 1.0f) kick.ph[0] -= 1.0f;
            const float g = kDrive + 4.0f * hard;
            d += 0.95f * fastTanh (sin01 (kick.ph[0]) * g) / fastTanh (g) * e * kick.amp;
        }
        if (snare.env > 0.0f || snare.target > 0.0f)
        {
            const float e = envTick (snare);
            snare.env2 *= snare.dec2;
            snare.ph[0] += 185.0f * sT * snare.pm; if (snare.ph[0] >= 1.0f) snare.ph[0] -= 1.0f;
            snare.ph[1] += 330.0f * sT * snare.pm; if (snare.ph[1] >= 1.0f) snare.ph[1] -= 1.0f;
            const float tone = (sin01 (snare.ph[0]) + 0.6f * sin01 (snare.ph[1])) * snare.env2 * (1.0f - 0.5f * snap);
            d += (0.55f * tone + 1.1f * snap * snare.f.tick (snare.rng.bi()).hp) * e * snare.amp;
        }
        if (hat.env > 0.0f || hat.target > 0.0f)
        {
            const float e = envTick (hat);
            float sum = 0.0f;
            for (int k = 0; k < 6; ++k) { hat.ph[k] += hatHz[k] * hT * hat.pm; if (hat.ph[k] >= 1.0f) hat.ph[k] -= 1.0f; sum += hat.ph[k] < 0.5f ? 1.0f : -1.0f; }
            hh = hat.f.tick (sum * (1.0f / 6.0f)).hp * e * hat.amp;
        }
        kickFollow += (kick.env > kickFollow ? followA : followR) * (kick.env - kickFollow);
        drm[i] = fastTanh ((d + 0.8f * hh) * brkGain) * brkNorm;
        drmR[i] = fastTanh ((d + 1.0f * hh) * brkGain) * brkNorm;

        // ---- gore, cabinet, pump
        const float gg = goreS.next (goreGain);
        if (p.gore_type != goreNow) { gorePrev = goreNow; goreNow = p.gore_type; goreFade = 0.0f; }
        float xl = gore (goreNow, synL[i], gg), xr = gore (goreNow, synR[i], gg);
        if (goreFade < 1.0f)
        {   // a change of shaper is cross-faded over 15 ms, or it clicks
            xl = gore (gorePrev, synL[i], gg) + goreFade * (xl - gore (gorePrev, synL[i], gg));
            xr = gore (gorePrev, synR[i], gg) + goreFade * (xr - gore (gorePrev, synR[i], gg));
            goreFade += goreFadeStep;
        }
        toneL[0] += toneA * (xl - toneL[0]); toneL[1] += toneA * (toneL[0] - toneL[1]); xl = toneL[1];
        toneR[0] += toneA * (xr - toneR[0]); toneR[1] += toneA * (toneR[0] - toneR[1]); xr = toneR[1];
        cabHpL += 0.004f * (xl - cabHpL); cabHpR += 0.004f * (xr - cabHpR);   // also removes the DC a lopsided shaper makes
        xl -= cabHpL; xr -= cabHpR;
        const float cab = cabS.next (p.gore_cab);
        const float cl = cabLpL.tick (xl + 1.4f * cabPkL.tick (xl).bp).lp, cr = cabLpR.tick (xr + 1.4f * cabPkR.tick (xr).bp).lp;
        const float g = (1.0f - pumpS.next (0.9f * p.pump) * kickFollow) * synthLvl.next (p.synth_level);
        synL[i] = (xl + cab * (cl - xl)) * g; synR[i] = (xr + cab * (cr - xr)) * g;
    }
    brkCrusher.process (drm + from, drmR + from, to - from, brkCrush * 0.7f, brkCrush * 0.6f, srf);
    for (int i = from; i < to; ++i) { const float g = brkLvl.next (p.brk_level); drm[i] *= g; drmR[i] *= g; }
}

//==============================================================================
void Engine::process (float* outL, float* outR, int n, const MidiEvent* midi, int numMidi,
                      const TransportInfo& transport, const Params& p) noexcept
{
    clock.beginBlock (transport);
    hostPlaying = transport.playing && transport.hasPpq;
    glitchParams.glitchOn = p.gl_on; glitchParams.glitchDivision = p.gl_div; glitchParams.glitchProb = p.gl_prob; glitchParams.glitchMix = p.gl_mix;
    for (int i = 0; i < kSteps; ++i) glitchParams.glitchType[i] = p.lane[LaneGlitch][i];
    if (firstBlock)
    {
        firstBlock = false;
        synthLvl.reset (p.synth_level); brkLvl.reset (p.brk_level); pumpS.reset (0.9f * p.pump); cabS.reset (p.gore_cab);
        outGainS.reset (dbToGain (p.out_gain));
        echoWet = p.echo_on ? p.echo_mix : 0.0f; revWet = p.rev_on ? p.rev_mix : 0.0f;
        crushRate = p.crush_rate; crushBits = p.crush_bits; brkCrush = p.brk_crush;
        controlTick (p);
        goreS.reset (goreGain); loudS.reset (loudGain); goreNow = gorePrev = p.gore_type; goreFade = 1.0f;
    }

    int done = 0, mi = 0;
    while (done < n)
    {
        const int m = std::min (n - done, kControlInterval - tickPhase);
        std::fill (synL, synL + m, 0.0f); std::fill (synR, synR + m, 0.0f);

        stepper.begin (clock.ppq, divisionBeats (p.brk_div), p.brk_swing, clock.jumpCounter);
        int pos = 0;
        for (;;)
        {
            if (! havePending) havePending = stepper.pop (clock.ppq, clock.ppqPerSample, m, pendOff, pendStep);
            const bool midiDue = mi < numMidi && midi[mi].offset < done + m;
            const int tMidi = midiDue ? std::max (pos, midi[mi].offset - done) : m;
            const int tStep = havePending ? std::max (pos, pendOff) : m;
            const int to = std::min (tMidi, tStep);
            render (pos, to, p);
            pos = to; curPos = pos;
            if (midiDue && tMidi <= tStep) { handleMidi (midi[mi], p, pos); ++mi; }
            else if (havePending) { havePending = false; handleStep (pendStep, p); }
            else break;
        }

        float* l = outL + done;
        float* r = outR + done;
        for (int i = 0; i < m; ++i) { l[i] = synL[i] + drm[i]; r[i] = synR[i] + drmR[i]; }
        glitch.process (l, r, m, clock, glitchParams);
        echo.process (l, r, m, echoWet, (float) (divisionBeats (p.echo_div) / clock.ppqPerSample), p.echo_fb, 0.5f, 0.8f);
        reverb.process (l, r, m, revWet, { 1, p.rev_decay, p.rev_size, 0.55f, 0.0f });
        masterCrusher.process (l, r, m, crushRate, crushBits, srf);
        const float ogT = dbToGain (p.out_gain);
        for (int i = 0; i < m; ++i)
        {
            const float lg = 0.35f * loudS.next (loudGain);
            float xl = softClipCubic (l[i] * lg), xr = softClipCubic (r[i] * lg);
            dcL = xl - dcXl + dcCoef * dcL; dcXl = xl;
            dcR = xr - dcXr + dcCoef * dcR; dcXr = xr;
            const float og = outGainS.next (ogT);
            l[i] = sanitize (dcL * og); r[i] = sanitize (dcR * og);
        }
        limiter.process (l, r, m, p.lim_on);
        int sp = viz.scopePos.load (std::memory_order_relaxed);
        for (int i = 0; i < m; ++i)
        {
            peakL = std::max (peakL, std::abs (l[i])); peakR = std::max (peakR, std::abs (r[i]));
            if (++scopeDecim >= 3) { scopeDecim = 0; viz.scope[(size_t) sp].store (0.5f * (l[i] + r[i]), std::memory_order_relaxed); sp = (sp + 1) % kScope; }
        }
        viz.scopePos.store (sp, std::memory_order_relaxed);

        clock.advance (m);
        now += m; done += m; tickPhase += m;
        if (tickPhase >= kControlInterval) { tickPhase = 0; controlTick (p); }
    }
    curPos = 0;
}

} // namespace rs
