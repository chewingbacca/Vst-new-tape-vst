#include "Engine.h"

namespace pbj
{
namespace
{
inline float blep (float t, float dt) noexcept
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
inline float sawBl (float t, float dt) noexcept { return 2.0f * t - 1.0f - blep (t, dt); }
inline float sqrBl (float t, float dt) noexcept
{
    float t2 = t + 0.5f; if (t2 >= 1.0f) t2 -= 1.0f;
    return (t < 0.5f ? 1.0f : -1.0f) + blep (t, dt) - blep (t2, dt);
}
/// sin(2*pi*t) for t in [0,1): parabolic approximation with one correction pass (error < 0.1 %).
inline float sin01 (float t) noexcept
{
    const float x = t < 0.5f ? t : t - 1.0f;                   // [-0.5, 0.5)
    const float y = 8.0f * x * (1.0f - 2.0f * std::abs (x));   // crude
    return y * (0.775f + 0.225f * std::abs (y));
}
inline void slew (float& y, float target, float a) noexcept { y += a * (target - y); }
constexpr float kTick = (float) kControlInterval;
} // namespace

//==============================================================================
void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate; srf = (float) sampleRate;
    clock.prepare (sr);
    chorus.prepare (srf); echo.prepare (srf); reverb.prepare (srf); tilt.prepare (srf); limiter.prepare (srf);
    for (auto* s : { &mixPb, &mixJelly, &mixJam, &outGainS, &squishS, &chopDepthS, &widthS, &spaceS }) s->setTime (0.02f, srf);
    toastS.setTime (0.03f, srf / kTick);
    bendS.setTime (0.004f, srf / kTick);
    followA = 1.0f - std::exp (-1.0f / (0.004f * srf));
    followR = 1.0f - std::exp (-1.0f / (0.13f * srf));
    chopUp = 1.0f - std::exp (-1.0f / (0.003f * srf));
    chopDn = 1.0f - std::exp (-1.0f / (0.012f * srf));
    dcCoef = 1.0f - kTwoPi * 12.0f / srf;
    reset();
}

void Engine::reset()
{
    clock.prepare (sr);
    stepper = {}; havePending = false;
    now = 0; tickPhase = 0; curPos = 0; firstBlock = true;
    allOff (true);
    bend = 0; bendS.reset (0);
    rng.seed (0x50426A21u); bass.rng.seed (0xBA55u); for (int c = 0; c < 3; ++c) crumb[c].rng.seed (0xC0FFEEu + (uint32_t) c);
    wobPh = 0; wobNow = 0; padAccent = 0; follow = 0; padBody = 0;
    chopTarget = 1; chopSm = 1; chopClose = -1;
    carveSm = carveHz = 20; carveL.reset(); carveR.reset();
    dcL = dcR = dcXl = dcXr = 0; peakL = peakR = 0;
    chorus.hardReset(); echo.hardReset(); reverb.hardReset(); tilt.reset(); limiter.reset();
    echoWet = revWet = chorusWet = crustDb = 0;
}

void Engine::allOff (bool hard) noexcept
{
    std::fill (std::begin (keyDown), std::end (keyDown), false);
    std::fill (std::begin (keySus), std::end (keySus), false);
    heldCount = 0; sustain = false;
    for (auto& v : pad)
    {
        v.held = false; v.pending = -1;
        if (hard) { v.env.kill(); v.note = -1; v.fl.reset(); v.fr.reset(); } else v.env.off();
    }
    bass.gate = false;
    if (hard) { bass.env.kill(); bass.f1.reset(); bass.f2.reset(); bass.fenv = bass.burst = 0; } else bass.env.off();
    for (auto& c : crumb) { c.target = 0; if (hard) { c.env = 0; c.f.reset(); } }
}

//==============================================================================
int Engine::chordRoot (const bool* held) noexcept
{
    bool pc[12] {};
    int lowest = -1;
    for (int n = 0; n < 128; ++n)
        if (held[n]) { pc[n % 12] = true; if (lowest < 0) lowest = n % 12; }
    if (lowest < 0) return -1;
    int best = lowest; float bestScore = -1.0f;
    for (int r = 0; r < 12; ++r)
    {
        if (! pc[r]) continue;
        float s = 0.0f;
        if (pc[(r + 7) % 12]) s += 3.0f;                          // fifth
        if (pc[(r + 4) % 12] || pc[(r + 3) % 12]) s += 2.0f;      // third
        if (pc[(r + 10) % 12] || pc[(r + 11) % 12]) s += 1.0f;    // seventh
        if (r == lowest) s += 1.5f;                               // the bottom note has a say
        if (s > bestScore) { bestScore = s; best = r; }
    }
    return best;
}

void Engine::updateBassNote (const Params& p, bool noteOn) noexcept
{
    bool held[128]; int lowest = -1, splitNote = -1; uint64_t splitStamp = 0; float vel = 1.0f;
    for (int n = 0; n < 128; ++n)
    {
        held[n] = keyDown[n] || keySus[n];
        if (! held[n]) continue;
        if (lowest < 0) lowest = n;
        if (n < p.pb_split && keyStamp[n] >= splitStamp) { splitStamp = keyStamp[n]; splitNote = n; }
    }
    int note = -1;
    const int base = 24 + 12 * p.pb_octave;
    if (p.pb_follow == 2) note = splitNote;
    else if (lowest >= 0) note = base + (p.pb_follow == 0 ? lowest % 12 : chordRoot (held));
    viz.bassNote.store (note, std::memory_order_relaxed);
    if (note < 0)
    {
        if (p.pb_follow == 2 && bass.gate) { bass.gate = false; bass.env.off(); }
        return;
    }
    vel = keyVel[p.pb_follow == 2 ? splitNote : lowest];
    bass.vel = lerp (1.0f, vel, p.vel_sens);
    const bool changed = std::abs (bass.target - (float) note) > 0.01f;
    bass.target = (float) note;
    // a chord arrives as several notes: while the bass is still in its first few milliseconds, follow without a slide
    if (! bass.env.active() || now + curPos - bass.trigSample < (int64_t) (0.012f * srf)) bass.note = bass.target;
    if (changed) logEvent (3, note);
    if (! p.jam_on && (noteOn || changed) && ! bass.gate) triggerBass (false, false);
}

void Engine::triggerBass (bool accent, bool octave) noexcept
{
    bass.accent = accent ? 1.0f : 0.0f;
    bass.octave = octave ? 12.0f : 0.0f;
    if (! bass.env.active()) bass.note = bass.target;
    bass.gate = true;
    bass.env.on();
    bass.fenv = 1.0f; bass.burst = 1.0f; bass.trigSample = now + curPos;
    bass.rng.seed (0xBA55u + viz.bassHits.load (std::memory_order_relaxed));
    logEvent (0, (int) std::lround (bass.target + bass.octave));
    viz.bassHits.fetch_add (1, std::memory_order_relaxed);
}

void Engine::triggerCrumb (int type, float vel, int64_t step, const Params& p) noexcept
{
    auto& c = crumb[type - 1];
    const float d = p.c_decay;
    float seconds = 0.05f;
    if (type == CSeed)   { seconds = 0.012f + 0.09f * d * d;  c.f.set (4500.0f + 7000.0f * p.c_tone, 1.2f, srf); c.pan = 0.45f * (hashUni (hashKey (step, 77u)) * 2.0f - 1.0f); }
    if (type == CCrunch) { seconds = 0.05f + 0.28f * d;       c.f.set (700.0f + 2200.0f * p.c_tone, 0.9f, srf);  c.pan = 0.15f * (hashUni (hashKey (step, 78u)) * 2.0f - 1.0f); }
    if (type == CThump)  { seconds = 0.10f + 0.40f * d;       c.pan = 0.0f; c.penv = 1.0f; }
    c.dec = std::exp (-4.6f / (seconds * srf));
    c.target = std::max (vel, c.env + 0.001f);
    c.gain = vel;
    c.rng.seed (hash32 (hashKey (step, 90u + (uint32_t) type)));   // each hit has its own noise, whatever the block size
    logEvent (1, type);
    viz.crumbHits[type - 1].fetch_add (1, std::memory_order_relaxed);
}

//==============================================================================
void Engine::padNoteOn (int note, float vel, const Params& p) noexcept
{
    logEvent (2, note);
    const float g = lerp (1.0f, vel, p.vel_sens);
    PadVoice* pick = nullptr;
    for (auto& v : pad) if (v.note == note && v.env.active() && v.pending < 0) { pick = &v; break; }
    if (pick == nullptr) for (auto& v : pad) if (! v.env.active()) { pick = &v; break; }
    if (pick != nullptr)
    {
        if (pick->note != note || ! pick->env.active()) { pick->fl.reset(); pick->fr.reset(); for (auto& ph : pick->ph) ph = rng.uni(); pick->phSweet = rng.uni(); }
        pick->note = note; pick->vel = g; pick->held = true; pick->pending = -1; pick->age = ++ageCounter;
        pick->env.on();
        return;
    }
    // steal: the oldest released voice, else the oldest; it fades quickly and then takes the new note
    for (auto& v : pad) if (! v.held && (pick == nullptr || v.age < pick->age)) pick = &v;
    if (pick == nullptr) for (auto& v : pad) if (pick == nullptr || v.age < pick->age) pick = &v;
    pick->pending = note; pick->pendingVel = g; pick->held = true; pick->age = ++ageCounter;
    pick->env.rCoef = 1.0f - std::exp (-1.0f / (0.0015f * srf));
    pick->env.off();
}

void Engine::padNoteOff (int note) noexcept
{
    for (auto& v : pad)
    {
        if (v.pending == note) { v.pending = -1; v.held = false; }
        else if (v.note == note && v.held && v.pending < 0) { v.held = false; v.env.off(); }
    }
}

void Engine::handleMidi (const MidiEvent& e, const Params& p, int pos) noexcept
{
    const int type = e.status & 0xF0;
    auto recount = [this] { heldCount = 0; for (int n = 0; n < 128; ++n) heldCount += (keyDown[n] || keySus[n]) ? 1 : 0; };
    auto release = [&] (int n) { if (sounding[n]) { sounding[n] = false; padNoteOff (n); } };

    if (type == 0x90 && e.d2 > 0)
    {
        const int n = e.d1 & 127;
        const bool first = heldCount == 0;
        keyDown[n] = true; keySus[n] = false; keyVel[n] = (float) e.d2 / 127.0f; keyStamp[n] = ++stamp;
        recount();
        if (first)
        {
            chopTarget = 1.0f; chopClose = -1;
            if (! hostPlaying)
            {   // stopped host: the groove starts on this note
                clock.ppq = -(double) pos * clock.ppqPerSample;
                ++clock.jumpCounter;
                stepper.begin (clock.ppq, divisionBeats (p.jam_div), p.jam_swing, clock.jumpCounter);
                havePending = false;
            }
        }
        if (! (p.pb_follow == 2 && n < p.pb_split)) { sounding[n] = true; padNoteOn (n, keyVel[n], p); }
        updateBassNote (p, true);
    }
    else if (type == 0x80 || type == 0x90)
    {
        const int n = e.d1 & 127;
        if (! keyDown[n]) return;
        keyDown[n] = false;
        if (sustain) keySus[n] = true; else release (n);
        recount();
        if (heldCount == 0) { bass.gate = false; bass.env.off(); }
        else updateBassNote (p, false);
    }
    else if (type == 0xB0)
    {
        if (e.d1 == 64)
        {
            sustain = e.d2 >= 64;
            if (! sustain)
            {
                for (int n = 0; n < 128; ++n) if (keySus[n]) { keySus[n] = false; release (n); }
                recount();
                if (heldCount == 0) { bass.gate = false; bass.env.off(); } else updateBassNote (p, false);
            }
        }
        else if (e.d1 == 120 || e.d1 == 123) { allOff (e.d1 == 120); std::fill (std::begin (sounding), std::end (sounding), false); }
    }
    else if (type == 0xE0)
        bend = (float) (((int) e.d2 << 7 | (int) e.d1) - 8192) / 8192.0f;
}

void Engine::handleStep (int64_t step, const Params& p) noexcept
{
    const int len = clampv (p.jam_len, 1, kSteps);
    const int idx = (int) (((step % len) + len) % len);
    viz.step.store (idx, std::memory_order_relaxed);
    if (! p.jam_on || ! anyHeld()) return;

    const float mess = p.jam_mess;
    auto dropped = [&] (uint32_t salt) { return mess > 0.0f && hashUni (hashKey (step, salt)) < mess * 0.55f; };

    // peanut butter lane
    const int b = p.lane[LanePB][idx];
    const bool hasNote = viz.bassNote.load (std::memory_order_relaxed) >= 0;
    if (b == PbRest || ! hasNote || (b != PbTie && dropped (11u))) { if (bass.gate) { bass.gate = false; bass.env.off(); } }
    else if (b == PbTie) { if (! bass.gate) triggerBass (false, false); }
    else triggerBass (b == PbAccent, b == PbOctave);

    // jelly lane
    const int j = p.lane[LaneJelly][idx];
    if (j == JRest) { chopTarget = 0.0f; chopClose = -1; }
    else
    {
        chopTarget = 1.0f;
        chopClose = p.jam_gate < 0.98f ? (int) (p.jam_gate * divisionBeats (p.jam_div) / clock.ppqPerSample) : -1;
        if (j == JAccent) padAccent = 1.0f;
    }

    // crumbs lane
    const int c = p.lane[LaneCrumbs][idx];
    if (c != CNone && ! dropped (23u))
        triggerCrumb (c, 1.0f - 0.5f * mess * hashUni (hashKey (step, 31u)), step, p);
}

//==============================================================================
void Engine::controlTick (const Params& p) noexcept
{
    const float tickSec = kTick / srf;
    const float bendSemis = bendS.next (bend * p.bend_range);
    tuneMul = std::exp2 (p.master_tune / 1200.0f + bendSemis / 12.0f);
    const float bread = p.bread;

    // wobble
    wobPh += p.j_wobble_rate * tickSec; if (wobPh >= 1.0f) wobPh -= 1.0f;
    wobNow = sin01 (wobPh);
    padAccent *= std::exp (-tickSec / 0.12f);

    // jelly
    padOctMul = std::exp2 ((float) (p.j_octave - 1));
    padDet = 0.03f + 0.27f * p.j_detune + 0.10f * p.j_wobble * wobNow;
    const float padOct = 0.7f * p.j_wobble * wobNow + 2.2f * p.spread * bread * follow + 1.3f * padAccent;
    slew (padCutSm, p.j_cutoff * std::exp2 (padOct), 0.3f);
    padK = 2.0f - 1.8f * p.j_reso;
    float body = 0.0f; int active = 0;
    for (auto& v : pad)
    {
        if (! v.env.active()) continue;
        ++active; body += v.env.y;
        const float cut = padCutSm * std::exp2 ((float) (v.note - 60) * (0.3f / 12.0f));
        v.fl.set (cut, padK, srf); v.fr.set (cut, padK, srf);
        if (v.pending < 0) v.env.set (p.j_attack, p.j_decay, p.j_sustain, p.j_release, srf);
    }
    slew (padBody, std::min (1.0f, body / 3.0f), 0.02f);

    // peanut butter
    bass.env.set (0.002f, p.pb_decay, p.pb_sustain, p.pb_release, srf);
    bass.fenv *= std::exp (-tickSec / (0.02f + 0.4f * p.pb_decay));
    bass.burst *= std::exp (-tickSec / 0.035f);
    const float gl = p.pb_glide <= 0.001f ? 1.0f : 1.0f - std::exp (-tickSec / (p.pb_glide * 0.33f));
    bass.note += gl * (bass.target - bass.note);
    const float bOct = 4.0f * p.pb_env * bass.fenv + 2.0f * p.stick * bread * padBody + 0.9f * bass.accent * bass.fenv
                     + 0.5f * (bass.note - 36.0f) / 12.0f;
    slew (bass.cutSm, clampv (p.pb_cutoff * std::exp2 (bOct), 30.0f, 16000.0f), 0.5f);
    bass.f1.set (bass.cutSm, 1.414f, srf);
    bass.f2.set (bass.cutSm, 2.0f - 1.9f * p.pb_reso, srf);

    // carve: the pad makes room above the bass note
    const float bassHz = midiToHz (bass.note + bass.octave) * tuneMul;
    carveHz = bass.env.active() ? 20.0f * std::pow (clampv (bassHz * 3.0f, 20.0f, 1200.0f) / 20.0f, clampv (p.carve * bread * 1.3f, 0.0f, 1.0f)) : 20.0f;
    slew (carveSm, carveHz, 0.03f);
    carveL.set (carveSm, 1.3f, srf); carveR.set (carveSm, 1.3f, srf);

    toastS.next (p.toast);
    slew (echoWet, p.echo_on ? p.echo_mix : 0.0f, 0.05f);
    slew (revWet, p.rev_on ? p.rev_mix : 0.0f, 0.05f);
    slew (chorusWet, 0.55f * p.j_chorus, 0.05f);
    slew (crustDb, 5.0f * p.crust, 0.05f);

    viz.padVoices.store (active, std::memory_order_relaxed);
    viz.bassEnv.store (bass.env.y, std::memory_order_relaxed);
    viz.padLevel.store (padBody, std::memory_order_relaxed);
    viz.duck.store (1.0f - squishS.y * follow, std::memory_order_relaxed);
    viz.chop.store (1.0f - chopDepthS.y * (1.0f - chopSm), std::memory_order_relaxed);
    viz.wobble.store (wobNow * p.j_wobble, std::memory_order_relaxed);
    viz.bpm.store ((float) clock.bpm, std::memory_order_relaxed);
    viz.outL.store (peakL, std::memory_order_relaxed); viz.outR.store (peakR, std::memory_order_relaxed);
    peakL *= 0.97f; peakR *= 0.97f;
    viz.limiterGR.store (limiter.currentGain(), std::memory_order_relaxed);
}

//==============================================================================
void Engine::render (int from, int to, const Params& p) noexcept
{
    if (to <= from) return;

    // ---- jelly
    const float shape = p.j_shape, w = p.j_width, sweet = 0.3f * p.j_sweet;
    const float gl[3] = { 0.6f, 0.5f * (1.0f + w), 0.5f * (1.0f - w) }, gr[3] = { 0.6f, 0.5f * (1.0f - w), 0.5f * (1.0f + w) };
    for (auto& v : pad)
    {
        if (! v.env.active() && v.pending < 0) continue;
        float f = 0, inc[3] {}, amp = 0;
        auto tune = [&]
        {
            f = midiToHz ((float) v.note) * tuneMul * padOctMul / srf;
            inc[0] = f; inc[1] = f * semisToRatio (-padDet); inc[2] = f * semisToRatio (padDet);
            amp = 0.36f * v.vel;
        };
        tune();
        for (int i = from; i < to; ++i)
        {
            if (v.pending >= 0 && (! v.env.active() || v.env.y < 0.004f))
            {   // a stolen voice has faded: hand it to the waiting note, on this exact sample
                v.note = v.pending; v.vel = v.pendingVel; v.pending = -1;
                v.fl.reset(); v.fr.reset();
                v.env.set (p.j_attack, p.j_decay, p.j_sustain, p.j_release, srf);
                v.env.on();
                const float cut = padCutSm * std::exp2 ((float) (v.note - 60) * (0.3f / 12.0f));
                v.fl.set (cut, padK, srf); v.fr.set (cut, padK, srf);
                tune();
            }
            const float e = v.env.tick();
            if (! v.env.active()) break;   // stop on the sample the envelope ends, so the state never depends on block size
            float l = 0.0f, r = 0.0f;
            for (int u = 0; u < 3; ++u)
            {
                float t = v.ph[u] + inc[u]; if (t >= 1.0f) t -= 1.0f; v.ph[u] = t;
                const float saw = sawBl (t, inc[u]);
                const float tri = 1.0f - 4.0f * std::abs (t - 0.5f);
                const float s = saw + shape * (tri - saw);
                l += gl[u] * s; r += gr[u] * s;
            }
            v.phSweet += 2.0f * f; if (v.phSweet >= 1.0f) v.phSweet -= 1.0f;
            const float sw = sweet * sin01 (v.phSweet);
            padL[i] += (v.fl.tick (l).lp + sw) * e * amp;
            padR[i] += (v.fr.tick (r).lp + sw) * e * amp;
        }
    }

    // ---- peanut butter
    const float jamAmt = p.jam_on ? 1.0f : 0.0f;
    if (bass.env.active())
    {
        const float inc = std::min (0.25f, midiToHz (bass.note + bass.octave) * tuneMul / srf);
        const float crunch = p.pb_crunch, d = 1.0f + 5.0f * crunch, norm = 1.0f / fastTanh (d);
        const float amp = 0.8f * bass.vel * (1.0f + 0.3f * bass.accent), subG = 0.5f * p.pb_sub;
        for (int i = from; i < to; ++i)
        {
            const float e = bass.env.tick();
            if (! bass.env.active()) break;
            float t = bass.ph + inc; if (t >= 1.0f) t -= 1.0f; bass.ph = t;
            bass.phSub += 0.5f * inc; if (bass.phSub >= 1.0f) bass.phSub -= 1.0f;
            const float saw = sawBl (t, inc);
            const float o = saw + p.pb_shape * (sqrBl (t, inc) - saw);
            const float grit = bass.rng.bi() * crunch * (0.6f * bass.burst + 0.12f * std::abs (o));
            const float x = fastTanh ((o + grit) * d) * norm;
            const float y = bass.f2.tick (bass.f1.tick (x).lp).lp;
            bassB[i] = (0.55f * y + subG * sin01 (bass.phSub)) * e * amp;
        }
    }

    // ---- crumbs
    const float atk = 1.0f / (0.0008f * srf);
    for (int c = 0; c < 3; ++c)
    {
        auto& h = crumb[c];
        if (h.env <= 0.0f && h.target <= 0.0f) continue;
        const float pl = 0.5f * (1.0f - h.pan), pr = 0.5f * (1.0f + h.pan);
        const float f0 = midiToHz (24.0f + std::fmod (std::max (0.0f, bass.target), 12.0f)) / srf;
        const float pdec = std::exp (-1.0f / (0.022f * srf));
        for (int i = from; i < to; ++i)
        {
            if (h.target > 0.0f) { h.env += atk; if (h.env >= h.target) { h.env = h.target; h.target = 0.0f; } }
            else { h.env *= h.dec; if (h.env < 1.0e-4f) { h.env = 0.0f; break; } }
            float y;
            if (c == 2)
            {
                h.penv *= pdec;
                h.ph += f0 * (1.0f + 3.5f * h.penv); if (h.ph >= 1.0f) h.ph -= 1.0f;
                y = 0.75f * sin01 (h.ph);
            }
            else
            {
                const auto o = h.f.tick (h.rng.bi());
                y = c == 0 ? 0.75f * o.hp : 1.0f * o.bp;
            }
            y *= h.env;
            crL[i] += y * pl * 2.0f; crR[i] += y * pr * 2.0f;
        }
    }

    // ---- bread: follow the bass, squish and chop the jelly
    const float squishT = 0.92f * p.squish * p.bread, chopT = jamAmt * p.jam_chop * std::min (1.0f, p.mix_jam * 1.5f);
    const float thumpSide = 0.8f * p.c_level * p.mix_jam;
    for (int i = from; i < to; ++i)
    {
        const float src = std::max (bass.env.y, thumpSide * crumb[2].env);
        follow += (src > follow ? followA : followR) * (src - follow);
        if (chopClose >= 0 && --chopClose < 0) chopTarget = 0.0f;
        chopSm += (chopTarget > chopSm ? chopUp : chopDn) * (chopTarget - chopSm);
        const float g = (1.0f - squishS.next (squishT) * follow) * (1.0f - chopDepthS.next (chopT) * (1.0f - chopSm)) * mixJelly.next (p.mix_jelly);
        padL[i] = carveL.tick (padL[i]).hp * g;
        padR[i] = carveR.tick (padR[i]).hp * g;
        bassB[i] *= mixPb.next (p.mix_pb);
        const float cg = mixJam.next (p.c_level * p.mix_jam);
        crL[i] *= cg; crR[i] *= cg;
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
        mixPb.reset (p.mix_pb); mixJelly.reset (p.mix_jelly); mixJam.reset (p.c_level * p.mix_jam);
        outGainS.reset (dbToGain (p.out_gain)); squishS.reset (0.92f * p.squish * p.bread);
        chopDepthS.reset (p.jam_on ? p.jam_chop * std::min (1.0f, p.mix_jam * 1.5f) : 0.0f);
        spaceS.reset (p.pb_space); toastS.reset (p.toast);
        padCutSm = p.j_cutoff; bass.cutSm = p.pb_cutoff;
        echoWet = p.echo_on ? p.echo_mix : 0.0f; revWet = p.rev_on ? p.rev_mix : 0.0f;
        chorusWet = 0.55f * p.j_chorus; crustDb = 5.0f * p.crust;
        controlTick (p);
    }

    int done = 0, mi = 0;
    while (done < n)
    {
        const int m = std::min (n - done, kControlInterval - tickPhase);
        std::fill (padL, padL + m, 0.0f); std::fill (padR, padR + m, 0.0f);
        std::fill (bassB, bassB + m, 0.0f);
        std::fill (crL, crL + m, 0.0f); std::fill (crR, crR + m, 0.0f);

        stepper.begin (clock.ppq, divisionBeats (p.jam_div), p.jam_swing, clock.jumpCounter);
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
        chorus.process (padL, padR, m, chorusWet, 0.35f, 0.55f);
        for (int i = 0; i < m; ++i)
        {
            const float sp = spaceS.next (p.pb_space), b = bassB[i];
            l[i] = padL[i] + crL[i] + b * sp;
            r[i] = padR[i] + crR[i] + b * sp;
            bassB[i] = b * (1.0f - sp);
        }
        echo.process (l, r, m, echoWet, (float) (divisionBeats (p.echo_div) / clock.ppqPerSample), p.echo_fb, p.echo_tone, 0.8f);
        reverb.process (l, r, m, revWet, { 0, p.rev_decay, p.rev_size, p.rev_bright, 0.0f });

        const float t = toastS.y, drive = 1.0f + 6.0f * t, tn = 1.0f / std::pow (drive, 0.6f), tm = std::min (1.0f, t * 4.0f);
        for (int i = 0; i < m; ++i)
        {
            float xl = l[i] + bassB[i], xr = r[i] + bassB[i];
            xl += tm * (fastTanh (xl * drive) * tn - xl);
            xr += tm * (fastTanh (xr * drive) * tn - xr);
            // DC blocker after the toaster: a saturator makes DC out of any lopsided wave
            dcL = xl - dcXl + dcCoef * dcL; dcXl = xl; l[i] = dcL;
            dcR = xr - dcXr + dcCoef * dcR; dcXr = xr; r[i] = dcR;
        }
        tilt.process (l, r, m, crustDb);
        const float ogT = dbToGain (p.out_gain);
        for (int i = 0; i < m; ++i)
        {
            const float og = outGainS.next (ogT);
            l[i] = sanitize (l[i] * og); r[i] = sanitize (r[i] * og);
        }
        limiter.process (l, r, m, p.lim_on);
        for (int i = 0; i < m; ++i) { peakL = std::max (peakL, std::abs (l[i])); peakR = std::max (peakR, std::abs (r[i])); }

        clock.advance (m);
        now += m; done += m; tickPhase += m;
        if (tickPhase >= kControlInterval) { tickPhase = 0; controlTick (p); }
    }
    curPos = 0;
}

} // namespace pbj
