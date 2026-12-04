#include "Engine.h"

namespace wo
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
inline void slew (float& y, float target, float a) noexcept { y += a * (target - y); }
inline float frac (float x) noexcept { return x - std::floor (x); }
constexpr float kTick = (float) kControlInterval;

// unison layout per wave: how many oscillators, how far each is detuned (in units of Detune), where it sits, how loud
constexpr int   kUni[3] = { 7, 3, 2 };
constexpr float kOff[3][kMaxUni]  = { { 0.0f, -0.19f, 0.19f, -0.57f, 0.57f, -1.0f, 1.0f }, { 0.0f, -1.0f, 1.0f }, { -0.5f, 0.5f } };
constexpr float kPan[3][kMaxUni]  = { { 0.0f, -0.35f, 0.35f, 0.7f, -0.7f, -1.0f, 1.0f }, { 0.0f, -1.0f, 1.0f }, { -0.6f, 0.6f } };
constexpr float kGain[3][kMaxUni] = { { 1.0f, 0.8f, 0.8f, 0.7f, 0.7f, 0.6f, 0.6f }, { 1.0f, 0.7f, 0.7f }, { 1.0f, 1.0f } };
constexpr float kNorm[3] = { 0.52f, 0.72f, 0.75f };

inline float blow (int type, float x, float g) noexcept
{
    switch (type)
    {
        case 0:  return fastTanh (g * x);
        case 1:  return clampv (0.8f * g * x, -0.85f, 0.85f);
        default: return 0.8f * sin01 (frac (0.25f * (1.0f + 0.35f * (g - 1.0f)) * x));
    }
}
} // namespace

//==============================================================================
void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate; srf = (float) sampleRate;
    clock.prepare (sr);
    chorus.prepare (srf); echo.prepare (srf); reverb.prepare (srf); limiter.prepare (srf); squasher.prepare (srf);
    for (auto* s : { &blowS, &outGainS }) s->setTime (0.02f, srf);
    pumpS.setTime (0.003f, srf);
    blowFadeStep = 1.0f / (0.015f * srf);
    bendS.setTime (0.004f, srf / kTick);
    dcCoef = 1.0f - kTwoPi * 15.0f / srf;
    reset();
}

void Engine::reset()
{
    clock.prepare (sr);
    stepper = {}; havePending = false;
    now = 0; tickPhase = 0; curPos = 0; firstBlock = true;
    allOff (true);
    bend = 0; bendS.reset (0); driftPh[0] = driftPh[1] = 0; driftSemis = 0;
    for (int i = 0; i < kVoices; ++i) voice[i].rng.seed (0x5A0Bu + (uint32_t) i * 977u);
    toneL[0] = toneL[1] = toneR[0] = toneR[1] = 0;
    dcL = dcR = dcXl = dcXr = 0; peakL = peakR = 0;
    crusher.reset(); squasher.reset();
    chorus.hardReset(); echo.hardReset(); reverb.hardReset(); limiter.reset();
    chorusWet = echoWet = revWet = 0;
    pumpS.reset (1.0f); gateS.reset (1.0f);
    arpPos = 0; genCounter = 0; std::fill (std::begin (arpGen), std::end (arpGen), 0);
}

void Engine::allOff (bool hard) noexcept
{
    std::fill (std::begin (keyDown), std::end (keyDown), false);
    std::fill (std::begin (keySus), std::end (keySus), false);
    heldCount = 0; monoCount = 0; orderCount = 0; sustain = false; evCount = 0;
    for (auto& v : voice)
    {
        v.held = false; v.pending = -1;
        if (hard) { v.env.kill(); v.note = -1; for (auto& f : v.f) f.reset(); } else v.env.off();
    }
}

void Engine::releaseVoices() noexcept
{
    monoCount = 0; evCount = 0;
    for (auto& v : voice) { v.held = false; v.pending = -1; v.env.off(); }
}

//==============================================================================
void Engine::startVoice (Voice& v, int note, float vel, bool legato) noexcept
{
    v.note = note; v.vel = vel; v.target = (float) note; v.held = true; v.pending = -1; v.age = ++ageCounter;
    if (! legato)
    {
        if (! v.env.active()) { v.cur = v.target; for (auto& f : v.f) f.reset(); for (auto& ph : v.ph) ph = v.rng.uni(); v.phLayer = v.rng.uni(); }
        v.fenv = 1.0f;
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
        int w = 0; for (int i = 0; i < monoCount; ++i) if (monoStack[i] != note) monoStack[w++] = monoStack[i];
        monoCount = w;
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
    auto recount = [this]
    {
        heldCount = 0; for (int n = 0; n < 128; ++n) heldCount += (keyDown[n] || keySus[n]) ? 1 : 0;
        if (heldCount == 0)
        {   // nothing held: ratchets still waiting to start are dropped, note-offs are kept
            int w = 0; for (int i = 0; i < evCount; ++i) if (! ev[i].on) ev[w++] = ev[i];
            evCount = w; orderCount = 0;
        }
    };
    if (type == 0x90 && e.d2 > 0)
    {
        const int n = e.d1 & 127;
        const bool first = heldCount == 0;
        if (keySus[n] && ! p.arp_on) noteOff (n, p);
        keyDown[n] = true; keySus[n] = false; keyVel[n] = (float) e.d2 / 127.0f; lastVel = keyVel[n];
        int w = 0; for (int i = 0; i < orderCount; ++i) if (order[i] != n) order[w++] = order[i];
        orderCount = w; if (orderCount < 32) order[orderCount++] = n;
        recount();
        if (first)
        {
            arpPos = 0;
            if (! hostPlaying)
            {   // stopped host: the arp, the gate and the pump all start on this note
                clock.ppq = -(double) pos * clock.ppqPerSample;
                ++clock.jumpCounter;
                stepper.begin (clock.ppq, divisionBeats (p.arp_div), p.arp_swing, clock.jumpCounter);
                havePending = false;
            }
        }
        if (! p.arp_on) noteOn (n, keyVel[n], p);
    }
    else if (type == 0x80 || type == 0x90)
    {
        const int n = e.d1 & 127;
        if (! keyDown[n]) return;
        keyDown[n] = false;
        if (sustain) keySus[n] = true; else if (! p.arp_on) noteOff (n, p);
        recount();
    }
    else if (type == 0xB0)
    {
        if (e.d1 == 64)
        {
            sustain = e.d2 >= 64;
            if (! sustain) { for (int n = 0; n < 128; ++n) if (keySus[n]) { keySus[n] = false; if (! p.arp_on) noteOff (n, p); } recount(); }
        }
        else if (e.d1 == 120 || e.d1 == 123) allOff (e.d1 == 120);
    }
    else if (type == 0xE0)
        bend = (float) (((int) e.d2 << 7 | (int) e.d1) - 8192) / 8192.0f;
}

//==============================================================================
void Engine::fireArp (const ArpEvent& e, const Params& p) noexcept
{
    if (e.on) { arpGen[e.note] = e.id; noteOn (e.note, e.vel, p); }
    else if (arpGen[e.note] == e.id) noteOff (e.note, p);   // a note that was struck again since is left alone
}

void Engine::handleStep (int64_t step, const Params& p) noexcept
{
    const int len = clampv (p.arp_len, 1, kSteps);
    const int idx = (int) (((step % len) + len) % len);
    viz.step.store (idx, std::memory_order_relaxed);
    if (! p.arp_on || heldCount == 0) return;
    const int lv = p.lane[LaneArp][idx];
    if (lv == ARest) return;

    int notes[32], n = 0;
    if (p.arp_mode == 4) { for (int i = 0; i < orderCount && n < 16; ++i) if (keyDown[order[i]] || keySus[order[i]]) notes[n++] = order[i]; }
    else for (int k = 0; k < 128 && n < 16; ++k) if (keyDown[k] || keySus[k]) notes[n++] = k;
    if (n == 0) return;

    const int stepSamp = std::max (16, (int) (divisionBeats (p.arp_div) / clock.ppqPerSample));
    int shift = lv == AUp ? 12 : (lv == ADown ? -12 : 0), rat = lv == ARatchet ? 2 : 1;
    bool repeat = false;
    if (hashUni (hashKey (step, 11u)) < 0.6f * p.arp_glitch)
    {   // the glitch is chosen from the step number, so a song plays back the same every time
        const uint32_t h = hash32 (hashKey (step, 23u));
        switch (h % 5u)
        {
            case 0:  shift += 12; break;
            case 1:  rat = 2 + (int) ((h >> 8) % 3u); break;
            case 2:  shift -= 12; break;
            case 3:  shift += 7; break;
            default: repeat = true; break;
        }
    }
    const int oct = clampv (p.arp_oct, 1, 4), total = n * oct;
    int chosen[16], count = 1;
    if (p.arp_mode == 5)
    {
        count = std::min (n, 8);
        for (int i = 0; i < count; ++i) chosen[i] = notes[i] + 12 * (arpPos % oct);
        ++arpPos;
    }
    else
    {
        int k = arpPos % total;
        if (p.arp_mode == 1) k = total - 1 - k;
        else if (p.arp_mode == 2) { const int per = std::max (1, 2 * total - 2), q = arpPos % per; k = q < total ? q : per - q; }
        else if (p.arp_mode == 3) k = (int) (hash32 (hashKey (step, 5u)) % (uint32_t) total);
        const int nn = repeat ? lastArpNote : notes[k % n] + 12 * (k / n);
        if (! repeat) { ++arpPos; lastArpNote = nn; }
        chosen[0] = nn;
    }
    const int sub = std::max (8, stepSamp / rat);
    const int gateLen = p.arp_gate >= 0.99f ? sub + 2 : std::max (8, (int) (p.arp_gate * (float) sub));   // a full gate overlaps the next note: legato
    for (int c = 0; c < count; ++c)
    {
        const int note = clampv (chosen[c] + shift, 0, 127);
        for (int r = 0; r < rat; ++r)
        {
            if (evCount + 2 > (int) (sizeof (ev) / sizeof (ev[0]))) return;
            const int id = ++genCounter;
            const ArpEvent on { r * sub, note, lastVel, true, id };
            if (r == 0) fireArp (on, p); else ev[evCount++] = on;
            ev[evCount++] = { r * sub + gateLen, note, 0.0f, false, id };
        }
    }
}

//==============================================================================
void Engine::controlTick (const Params& p) noexcept
{
    const float tickSec = kTick / srf;
    if (p.arp_on != arpWas) { arpWas = p.arp_on; releaseVoices(); }
    driftPh[0] = frac (driftPh[0] + 0.55f * tickSec); driftPh[1] = frac (driftPh[1] + 0.17f * tickSec);
    driftSemis = 0.3f * p.drift * (sin01 (driftPh[0]) + 0.6f * sin01 (driftPh[1]));
    const float bendV = bendS.next (bend);
    tuneMul = semisToRatio (bendV * p.bend_range + p.master_tune * 0.01f + driftSemis);
    octMul = std::exp2 ((float) (p.osc_octave - 2));
    det = 0.02f + 0.55f * p.osc_detune * std::sqrt (p.osc_detune);
    glideCoef = (p.voice_mode == 1 && p.glide > 0.001f) ? 1.0f - std::exp (-tickSec / (p.glide * 0.33f)) : 1.0f;
    fenvCoef = std::exp (-tickSec / (p.flt_decay * 0.35f));
    fltK = 2.0f - 1.9f * p.flt_reso;
    int active = 0;
    for (auto& v : voice)
    {
        if (! v.env.active()) continue;
        ++active;
        v.fenv *= fenvCoef;
        v.cur += glideCoef * (v.target - v.cur);
        const float oct = 5.0f * p.flt_env * v.fenv + (v.cur - 60.0f) * (0.35f / 12.0f);
        const float cut = clampv (p.flt_cutoff * std::exp2 (oct), 30.0f, 19000.0f);
        for (auto& f : v.f) f.set (cut, fltK, srf);
        if (v.pending < 0) v.env.set (p.amp_attack, p.amp_decay, p.amp_sustain, p.amp_release, srf);
    }
    blowGain = 1.0f + 30.0f * p.blow_drive * p.blow_drive;
    toneA = 1.0f - std::exp (-kTwoPi * std::min (900.0f * std::exp2 (4.4f * p.blow_tone), srf * 0.45f) / srf);
    gateA = 1.0f - std::exp (-1.0f / ((0.0006f + 0.03f * p.gate_smooth) * srf));
    slew (chorusWet, p.chorus, 0.05f);
    slew (echoWet, p.echo_on ? p.echo_mix : 0.0f, 0.05f);
    slew (revWet, p.rev_on ? p.rev_mix : 0.0f, 0.05f);
    slew (crushRate, p.crush_rate, 0.05f); slew (crushBits, p.crush_bits, 0.05f); slew (squashAmt, p.squash, 0.05f);
    viz.voices.store (active, std::memory_order_relaxed);
    viz.bpm.store ((float) clock.bpm, std::memory_order_relaxed);
    viz.pump.store (pumpS.y, std::memory_order_relaxed); viz.gate.store (gateS.y, std::memory_order_relaxed);
    for (int k = 0; k < 3; ++k) viz.band[k].store (squasher.gain[k], std::memory_order_relaxed);
    viz.outL.store (peakL, std::memory_order_relaxed); viz.outR.store (peakR, std::memory_order_relaxed);
    peakL *= 0.97f; peakR *= 0.97f;
    viz.limiterGR.store (limiter.currentGain(), std::memory_order_relaxed);
}

//==============================================================================
void Engine::render (int from, int to, const Params& p) noexcept
{
    if (to <= from) return;
    const int w = clampv (p.osc_wave, 0, 2), nu = kUni[w];
    const float sub = 0.5f * p.osc_sub, noise = 0.4f * p.osc_noise, layer = 0.45f * p.osc_layer, pw = p.osc_pw;
    float gl[kMaxUni], gr[kMaxUni];
    for (int u = 0; u < nu; ++u)
    {
        const float pan = kPan[w][u] * p.osc_width;
        gl[u] = kGain[w][u] * kNorm[w] * std::sqrt (0.5f * (1.0f - pan)) * 1.4142f; gr[u] = kGain[w][u] * kNorm[w] * std::sqrt (0.5f * (1.0f + pan)) * 1.4142f;
    }
    for (auto& v : voice)
    {
        if (! v.env.active() && v.pending < 0) continue;
        float inc[kMaxUni] {}, base = 0, amp = 0;
        auto tune = [&]
        {
            base = std::min (0.24f, midiToHz (v.cur) * tuneMul * octMul / srf);
            for (int u = 0; u < nu; ++u) inc[u] = base * semisToRatio (det * kOff[w][u]);
            amp = 0.3f * v.vel;
        };
        tune();
        for (int i = from; i < to; ++i)
        {
            if (v.pending >= 0 && (! v.env.active() || v.env.y < 0.004f))
            {
                const int n = v.pending;
                v.cur = (float) n;
                for (auto& f : v.f) f.reset();
                v.env.set (p.amp_attack, p.amp_decay, p.amp_sustain, p.amp_release, srf);
                startVoice (v, n, v.pendingVel, false);
                tune();
            }
            const float e = v.env.tick();
            if (! v.env.active()) break;
            float l = 0.0f, r = 0.0f;
            for (int u = 0; u < nu; ++u)
            {
                float t = v.ph[u] + inc[u]; if (t >= 1.0f) t -= 1.0f;
                v.ph[u] = t;
                float s;
                if (w == 0) s = 2.0f * t - 1.0f - blep (t, inc[u]);
                else if (w == 1)
                {
                    float t2 = t + 1.0f - pw; if (t2 >= 1.0f) t2 -= 1.0f;
                    s = (t < pw ? 1.0f : -1.0f) + blep (t, inc[u]) - blep (t2, inc[u]) - (2.0f * pw - 1.0f);
                }
                else s = std::round ((2.0f * std::abs (2.0f * t - 1.0f) - 1.0f) * 7.5f) * (1.0f / 7.5f);   // a 4-bit triangle, steps and all
                l += gl[u] * s; r += gr[u] * s;
            }
            float tl = v.phLayer + 2.0f * base; if (tl >= 1.0f) tl -= 1.0f; v.phLayer = tl;
            v.phSub += 0.5f * base; if (v.phSub >= 1.0f) v.phSub -= 1.0f;
            const float extra = layer * (2.0f * tl - 1.0f - blep (tl, 2.0f * base)) + sub * sin01 (v.phSub) + noise * v.rng.bi();
            l += extra; r += extra;
            const auto a = v.f[0].tick (l), b = v.f[1].tick (r);
            const float yl = p.flt_type == 0 ? a.lp : (p.flt_type == 1 ? a.hp : 1.5f * a.bp), yr = p.flt_type == 0 ? b.lp : (p.flt_type == 1 ? b.hp : 1.5f * b.bp);
            synL[i] += yl * e * amp; synR[i] += yr * e * amp;
        }
    }
}

//==============================================================================
void Engine::process (float* outL, float* outR, int n, const MidiEvent* midi, int numMidi,
                      const TransportInfo& transport, const Params& p) noexcept
{
    clock.beginBlock (transport);
    hostPlaying = transport.playing && transport.hasPpq;
    if (firstBlock)
    {
        firstBlock = false;
        arpWas = p.arp_on;
        outGainS.reset (dbToGain (p.out_gain));
        chorusWet = p.chorus; echoWet = p.echo_on ? p.echo_mix : 0.0f; revWet = p.rev_on ? p.rev_mix : 0.0f;
        crushRate = p.crush_rate; crushBits = p.crush_bits; squashAmt = p.squash;
        controlTick (p);
        blowS.reset (blowGain); blowNow = blowPrev = p.blow_type; blowFade = 1.0f;
    }

    int done = 0, mi = 0;
    while (done < n)
    {
        const int m = std::min (n - done, kControlInterval - tickPhase);
        std::fill (synL, synL + m, 0.0f); std::fill (synR, synR + m, 0.0f);

        stepper.begin (clock.ppq, divisionBeats (p.arp_div), p.arp_swing, clock.jumpCounter);
        int pos = 0;
        for (;;)
        {
            if (! havePending) havePending = stepper.pop (clock.ppq, clock.ppqPerSample, m, pendOff, pendStep);
            const bool midiDue = mi < numMidi && midi[mi].offset < done + m;
            const int tMidi = midiDue ? std::max (pos, midi[mi].offset - done) : m;
            const int tStep = havePending ? std::max (pos, pendOff) : m;
            int tArp = m; for (int k = 0; k < evCount; ++k) tArp = std::min (tArp, pos + std::max (0, ev[k].left));
            const int to = std::min (tMidi, std::min (tStep, tArp));
            render (pos, to, p);
            for (int k = 0; k < evCount; ++k) ev[k].left -= to - pos;
            pos = to; curPos = pos;
            if (midiDue && tMidi == to) { handleMidi (midi[mi], p, pos); ++mi; continue; }
            if (havePending && tStep == to) { havePending = false; handleStep (pendStep, p); continue; }
            // arp events that are due: note-offs first, so a ratchet re-strikes cleanly
            bool fired = false;
            for (int pass = 0; pass < 2; ++pass)
                for (int k = 0; k < evCount;)
                {
                    if (ev[k].left <= 0 && ev[k].on == (pass == 1)) { const ArpEvent e = ev[k]; ev[k] = ev[--evCount]; fireArp (e, p); fired = true; }
                    else ++k;
                }
            if (! fired) break;
        }

        float* l = outL + done;
        float* r = outR + done;
        std::copy (synL, synL + m, l); std::copy (synR, synR + m, r);

        // ---- space first
        chorus.process (l, r, m, chorusWet, 0.45f, 0.6f);
        echo.process (l, r, m, echoWet, (float) (divisionBeats (p.echo_div) / clock.ppqPerSample), p.echo_fb, 0.6f, 0.9f);
        reverb.process (l, r, m, revWet, { 1, p.rev_decay, p.rev_size, 0.65f, p.rev_shimmer });

        // ---- gate, pump, blowout: all of it, tails included
        const double pd = divisionBeats (p.pump_div), gd = divisionBeats (p.gate_div);
        const float rel = 0.15f + 0.8f * p.pump_shape;
        int gateIdx = -1;
        for (int i = 0; i < m; ++i)
        {
            const double ppq = clock.ppq + (double) i * clock.ppqPerSample;
            const double x = ppq / pd + 1.0e-9;   // the nudge keeps a step edge on the same sample whatever rounding the host's position has
            const float ph = (float) (x - std::floor (x));
            const float duck = ph < rel ? (1.0f - ph / rel) * (1.0f - ph / rel) : 0.0f;
            float g = pumpS.next (1.0f - p.pump_amt * duck);
            float open = 1.0f;
            if (p.gate_on)
            {
                const double y = ppq / gd + 1.0e-9, fl = std::floor (y);
                gateIdx = (int) ((((int64_t) fl % kSteps) + kSteps) % kSteps);
                const int v = p.lane[LaneGate][gateIdx];
                open = v == GOpen ? 1.0f : (v == GHalf && y - fl < 0.5 ? 1.0f : 0.0f);
            }
            gateS.y += gateA * (1.0f - p.gate_depth * (1.0f - open) - gateS.y);
            g *= gateS.y;

            const float gg = blowS.next (blowGain), norm = 1.0f / (1.0f + 0.08f * (gg - 1.0f));
            if (p.blow_type != blowNow) { blowPrev = blowNow; blowNow = p.blow_type; blowFade = 0.0f; }
            const float il = l[i] * g, ir = r[i] * g;
            float xl = blow (blowNow, il, gg), xr = blow (blowNow, ir, gg);
            if (blowFade < 1.0f)
            {   // a change of shaper is cross-faded, or it clicks
                const float pl = blow (blowPrev, il, gg), pr = blow (blowPrev, ir, gg);
                xl = pl + blowFade * (xl - pl); xr = pr + blowFade * (xr - pr);
                blowFade += blowFadeStep;
            }
            xl *= norm; xr *= norm;
            toneL[0] += toneA * (xl - toneL[0]); toneL[1] += toneA * (toneL[0] - toneL[1]);
            toneR[0] += toneA * (xr - toneR[0]); toneR[1] += toneA * (toneR[0] - toneR[1]);
            l[i] = toneL[1]; r[i] = toneR[1];
        }
        viz.gateStep.store (gateIdx, std::memory_order_relaxed);
        crusher.process (l, r, m, crushRate, crushBits, srf);
        squasher.process (l, r, m, squashAmt);
        const float ogT = dbToGain (p.out_gain), makeup = 1.0f + 2.0f * squashAmt;
        for (int i = 0; i < m; ++i)
        {
            dcL = l[i] - dcXl + dcCoef * dcL; dcXl = l[i];
            dcR = r[i] - dcXr + dcCoef * dcR; dcXr = r[i];
            const float og = outGainS.next (ogT) * makeup;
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

} // namespace wo
