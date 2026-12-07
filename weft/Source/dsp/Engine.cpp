#include "Engine.h"

namespace wf
{
namespace
{
constexpr float kTick = (float) kControlInterval;
inline float frac (float x) noexcept { return x - std::floor (x); }
inline float sin01 (float t) noexcept
{
    const float x = t < 0.5f ? t : t - 1.0f;
    const float y = 8.0f * x * (1.0f - 2.0f * std::abs (x));
    return y * (0.775f + 0.225f * std::abs (y));
}
/// Smooth random motion: a different curve for every stream, the same every time for the same x.
inline float valueNoise (float x, int stream) noexcept
{
    const float k = std::floor (x), f = x - k, s = f * f * (3.0f - 2.0f * f);
    const float a = hashUni (hashKey ((int64_t) k, 300u + (uint32_t) stream)), b = hashUni (hashKey ((int64_t) k + 1, 300u + (uint32_t) stream));
    return 2.0f * (a + s * (b - a)) - 1.0f;
}
// what Glide smooths
constexpr float Params::* kGlide[] = {
    &Params::position, &Params::spread, &Params::size, &Params::density, &Params::jitter, &Params::shape, &Params::pitch, &Params::detune,
    &Params::octaves, &Params::reverse, &Params::motion_hz, &Params::motion_amt, &Params::drift, &Params::couple, &Params::react,
    &Params::burst_len, &Params::burst_boost, &Params::burst_prob, &Params::burst_stagger, &Params::width, &Params::tone, &Params::tone_spread, &Params::rev_mix };
} // namespace

//==============================================================================
void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate; srf = (float) sampleRate;
    clock.prepare (sr);
    reverb.prepare (srf); limiter.prepare (srf);
    outGainS.setTime (0.02f, srf);
    dcCoef = 1.0f - kTwoPi * 12.0f / srf;
    envA = 1.0f - std::exp (-1.0f / (0.005f * srf)); envR = 1.0f - std::exp (-1.0f / (0.12f * srf));
    reset();
}

void Engine::reset()
{
    clock.prepare (sr);
    now = 0; tickPhase = 0; firstBlock = true;
    std::fill (std::begin (keyDown), std::end (keyDown), false); std::fill (std::begin (keySus), std::end (keySus), false);
    heldCount = 0; sustain = false;
    for (auto& gr : grain) gr.on = false;
    activeGrains = 0;
    for (int i = 0; i < kMaxStreams; ++i)
    {
        rng[i].seed (0xC0FEu + (uint32_t) i * 7919u);
        wait[i] = 0; open[i] = false; env[i] = 0; reactGain[i] = 1; reactTarget[i] = 1;
        lpS[i][0] = lpS[i][1] = hpS[i][0] = hpS[i][1] = 0;
    }
    freePhase = burstPhase = driftTravel = 0;
    gateEnv = 0; gateTarget = 0; revWet = 0;
    dcL = dcR = dcXl = dcXr = 0; peakL = peakR = 0;
    reverb.hardReset(); limiter.reset();
}

void Engine::setSource (const float* left, const float* right, int length, double sourceRate) noexcept
{
    srcL = left; srcR = right != nullptr ? right : left; srcLen = left != nullptr ? length : 0; srcRate = sourceRate > 0.0 ? sourceRate : 48000.0;
    for (auto& gr : grain) gr.on = false;
    activeGrains = 0;
}

void Engine::handleMidi (const MidiEvent& e) noexcept
{
    const int type = e.status & 0xF0;
    auto rebuild = [this] { heldCount = 0; for (int n = 0; n < 128 && heldCount < 16; ++n) if (keyDown[n] || keySus[n]) held[heldCount++] = n; };
    if (type == 0x90 && e.d2 > 0) { keyDown[e.d1 & 127] = true; keySus[e.d1 & 127] = false; rebuild(); }
    else if (type == 0x80 || type == 0x90)
    {
        const int n = e.d1 & 127;
        if (keyDown[n]) { keyDown[n] = false; if (sustain) keySus[n] = true; rebuild(); }
    }
    else if (type == 0xB0)
    {
        if (e.d1 == 64) { sustain = e.d2 >= 64; if (! sustain) { std::fill (std::begin (keySus), std::end (keySus), false); rebuild(); } }
        else if (e.d1 == 120 || e.d1 == 123)
        {
            std::fill (std::begin (keyDown), std::end (keyDown), false); std::fill (std::begin (keySus), std::end (keySus), false); sustain = false; rebuild();
            if (e.d1 == 120) { for (auto& gr : grain) gr.on = false; activeGrains = 0; gateEnv = 0; }
        }
    }
}

//==============================================================================
void Engine::controlTick (const Params& p) noexcept
{
    const float tickSec = kTick / srf;
    // ---- glide
    const float ga = 1.0f - std::exp (-tickSec / (std::max (0.004f, p.glide) * 0.33f));
    g = p;
    for (int k = 0; k < kNumGlide; ++k) { glideState[k] += ga * (p.*kGlide[k] - glideState[k]); g.*kGlide[k] = glideState[k]; }

    const int N = clampv (p.streams, 1, kMaxStreams);
    numStreams = N;
    gateTarget = (p.hold || heldCount > 0) ? 1.0f : 0.0f;
    atkCoef = 1.0f - std::exp (-1.0f / (std::max (0.002f, p.attack) * 0.33f * srf));
    relCoef = 1.0f - std::exp (-1.0f / (std::max (0.005f, p.release) * 0.33f * srf));

    // ---- where every stream is
    float T;
    if (p.motion_sync) T = (float) std::fmod (clock.ppq / (4.0 * (double) kMotionBars[clampv (p.motion_rate, 0, 10)]), 4096.0);
    else { freePhase += g.motion_hz * tickSec; if (freePhase > 4096.0f) freePhase -= 4096.0f; T = freePhase; }
    driftTravel = frac (driftTravel + g.drift * g.drift * tickSec / 60.0f);
    const float follow = 0.85f * g.couple;
    for (int i = 0; i < N; ++i)
    {
        lane[i] = N > 1 ? 2.0f * (float) i / (float) (N - 1) - 1.0f : 0.0f;
        const float home = g.position + 0.5f * g.spread * lane[i] + driftTravel;
        const float Ti = T * (1.0f + 0.15f * g.drift * (2.0f * hashUni (hashKey (i, 77u)) - 1.0f)) + (float) i / (float) N;
        float off;
        if (p.motion_mode == 0) off = sin01 (frac (Ti));
        else if (p.motion_mode == 1) off = (N > 1 ? lane[i] : 1.0f) * (0.5f - 0.5f * sin01 (frac (T + 0.25f)));
        else off = valueNoise (Ti, i);
        const float own = home + 0.25f * g.motion_amt * off;
        const float target = i > 0 ? own + follow * (posRaw[i - 1] - own) : own;
        const float a = firstBlock ? 1.0f : 1.0f - std::exp (-tickSec / (0.03f + (i > 0 ? 0.6f * g.couple : 0.0f)));
        posRaw[i] += a * (target - posRaw[i]);
        streamPos[i] = frac (posRaw[i]);
    }

    // ---- bursts
    double B;
    if (p.burst_sync) B = clock.ppq / divisionBeats (p.burst_div);
    else { burstPhase += p.burst_hz * tickSec; if (burstPhase > 65536.0f) burstPhase -= 65536.0f; B = burstPhase; }
    const bool sounding = gateTarget > 0.5f && srcLen > 16;
    const float dens = clampv (g.density, 0.2f, 80.0f) * (p.burst_on ? clampv (g.burst_boost, 1.0f, 8.0f) : 1.0f);
    for (int i = 0; i < kMaxStreams; ++i)
    {
        bool o = i < N && sounding;
        if (o && p.burst_on)
        {
            const double Bi = B + (double) (g.burst_stagger * (float) i / (float) N), k = std::floor (Bi + 1.0e-9);
            o = (Bi - k) < (double) g.burst_len && hashUni (hashKey ((int64_t) k, 100u + (uint32_t) i)) < g.burst_prob;
        }
        if (o && ! open[i]) wait[i] = 0.0f;      // a burst starts with a grain, on the tick
        open[i] = o;
        interval[i] = srf / dens;
        if (i < N)
        {
            const float t = clampv (g.tone + 0.7f * g.tone_spread * lane[i], -1.0f, 1.0f);
            lpA[i] = 1.0f - std::exp (-kTwoPi * std::min (20000.0f * std::exp2 (-6.0f * std::max (0.0f, -t)), srf * 0.45f) / srf);
            hpA[i] = 1.0f - std::exp (-kTwoPi * 20.0f * std::exp2 (7.5f * std::max (0.0f, t)) / srf);
            reactTarget[i] = 1.0f - g.react * std::min (1.0f, 6.0f * env[(i + N - 1) % N]) * (N > 1 ? 1.0f : 0.0f);
        }
    }
    edge = 0.5f - 0.47f * clampv (g.shape, 0.0f, 1.0f);
    const float overlap = dens * g.size * 0.001f;
    ampG = 2.1f / std::sqrt ((float) N) / std::sqrt (std::max (1.0f, 0.6f * overlap));
    revWet += 0.05f * ((p.rev_on ? g.rev_mix : 0.0f) - revWet);

    for (int i = 0; i < kMaxStreams; ++i)
    {
        viz.pos[i].store (streamPos[i], std::memory_order_relaxed); viz.env[i].store (i < N ? env[i] : 0.0f, std::memory_order_relaxed);
        viz.open[i].store (open[i] ? 1 : 0, std::memory_order_relaxed);
    }
    viz.streams.store (N, std::memory_order_relaxed); viz.grains.store (activeGrains, std::memory_order_relaxed);
    viz.gate.store (gateEnv, std::memory_order_relaxed); viz.bpm.store ((float) clock.bpm, std::memory_order_relaxed);
    viz.outL.store (peakL, std::memory_order_relaxed); viz.outR.store (peakR, std::memory_order_relaxed);
    peakL *= 0.97f; peakR *= 0.97f;
    viz.limiterGR.store (limiter.currentGain(), std::memory_order_relaxed);
}

//==============================================================================
void Engine::spawn (int i, int at) noexcept
{
    Grain* gr = nullptr;
    for (auto& c : grain) if (! c.on) { gr = &c; break; }
    if (gr == nullptr) return;
    auto& r = rng[i];
    const float lenSec = (float) ((double) srcLen / srcRate);
    const float posN = frac (streamPos[i] + r.bi() * g.jitter * g.jitter * 2.0f / std::max (0.05f, lenSec));
    float semis = g.pitch + 0.5f * g.detune * r.bi();
    if (heldCount > 0) semis += (float) (held[(keyTurn++) % heldCount] - 60);
    if (r.uni() < g.octaves) semis += r.uni() < 0.7f ? 12.0f : -12.0f;
    const bool rev = r.uni() < g.reverse;
    const float ratio = std::exp2 (clampv (semis, -60.0f, 60.0f) / 12.0f) * (float) (srcRate / sr);
    const float sizeSamp = std::max (32.0f, g.size * 0.001f * srf * (1.0f + 0.15f * r.bi()));
    gr->on = true; gr->stream = i; gr->delay = at;
    gr->pos = (double) posN * (double) srcLen; gr->inc = rev ? -(double) ratio : (double) ratio;
    if (rev) { gr->pos += (double) ratio * (double) sizeSamp; while (gr->pos >= (double) srcLen) gr->pos -= (double) srcLen; }
    gr->ph = 0.0f; gr->phInc = 1.0f / sizeSamp;
    const float pan = clampv (g.width * (lane[i] + 0.25f * r.bi()), -1.0f, 1.0f);
    gr->gl = ampG * std::sqrt (0.5f * (1.0f - pan)) * 1.4142f; gr->gr = ampG * std::sqrt (0.5f * (1.0f + pan)) * 1.4142f;
    ++activeGrains;
    if (logOn && log.size() < log.capacity()) log.push_back ({ now + at, 3, i, posN, rev ? -ratio : ratio });
}

void Engine::render (int from, int to) noexcept
{
    const int len = to - from;
    if (len <= 0) return;
    const int N = numStreams;
    for (int i = 0; i < N; ++i)
    {
        std::fill (busL[i] + from, busL[i] + to, 0.0f); std::fill (busR[i] + from, busR[i] + to, 0.0f);
        if (! open[i]) { wait[i] = 0.0f; continue; }
        float w = wait[i];
        while (w < (float) len) { spawn (i, from + (int) w); w += interval[i] * (1.0f + 0.6f * g.jitter * rng[i].bi()); }
        wait[i] = w - (float) len;
    }
    if (activeGrains > 0 && srcLen > 16)
    {
        const double dlen = (double) srcLen;
        const float e = edge, ie = 1.0f / e;
        for (auto& gr : grain)
        {
            if (! gr.on) continue;
            const int start = std::max (from, gr.delay); gr.delay = 0;
            if (gr.stream >= N) { gr.on = false; --activeGrains; continue; }
            float* bl = busL[gr.stream]; float* br = busR[gr.stream];
            double pos = gr.pos; float ph = gr.ph;
            for (int i = start; i < to; ++i)
            {
                float t = ph < e ? ph * ie : (ph > 1.0f - e ? (1.0f - ph) * ie : 1.0f);
                t = t * t * (3.0f - 2.0f * t);
                const int i1 = (int) pos; const float f = (float) (pos - (double) i1);
                int i0 = i1 - 1, i2 = i1 + 1, i3 = i1 + 2;
                if (i0 < 0) i0 += srcLen;
                if (i2 >= srcLen) i2 -= srcLen;
                if (i3 >= srcLen) i3 -= srcLen;
                auto herm = [f] (float a, float b, float c, float d) { const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (b - c); return ((c3 * f + c2) * f + c1) * f + b; };
                bl[i] += t * gr.gl * herm (srcL[i0], srcL[i1], srcL[i2], srcL[i3]);
                br[i] += t * gr.gr * herm (srcR[i0], srcR[i1], srcR[i2], srcR[i3]);
                pos += gr.inc; if (pos >= dlen) pos -= dlen; else if (pos < 0.0) pos += dlen;
                ph += gr.phInc;
                if (ph >= 1.0f) { gr.on = false; --activeGrains; break; }
            }
            gr.pos = pos; gr.ph = ph;
        }
    }
    for (int i = from; i < to; ++i) { mixL[i] = 0.0f; mixR[i] = 0.0f; }
    for (int s = 0; s < N; ++s)
    {
        float l0 = lpS[s][0], l1 = lpS[s][1], h0 = hpS[s][0], h1 = hpS[s][1], en = env[s], rg = reactGain[s];
        const float la = lpA[s], ha = hpA[s], rt = reactTarget[s];
        for (int i = from; i < to; ++i)
        {
            l0 += la * (busL[s][i] - l0); l1 += la * (busR[s][i] - l1);
            h0 += ha * (l0 - h0); h1 += ha * (l1 - h1);
            const float yl = l0 - h0, yr = l1 - h1;
            const float pk = std::max (std::abs (yl), std::abs (yr));
            en += (pk > en ? envA : envR) * (pk - en);
            rg += 0.002f * (rt - rg);
            mixL[i] += yl * rg; mixR[i] += yr * rg;
        }
        lpS[s][0] = l0; lpS[s][1] = l1; hpS[s][0] = h0; hpS[s][1] = h1; env[s] = en < 1.0e-9f ? 0.0f : en; reactGain[s] = rg;
    }
    for (int i = from; i < to; ++i)
    {
        gateEnv += (gateTarget > gateEnv ? atkCoef : relCoef) * (gateTarget - gateEnv);
        if (gateEnv < 1.0e-6f && gateTarget < 0.5f) gateEnv = 0.0f;
        mixL[i] *= gateEnv; mixR[i] *= gateEnv;
    }
}

//==============================================================================
void Engine::process (float* outL, float* outR, int n, const MidiEvent* midi, int numMidi,
                      const TransportInfo& transport, const Params& p) noexcept
{
    clock.beginBlock (transport);
    if (firstBlock)
    {
        for (int k = 0; k < kNumGlide; ++k) glideState[k] = p.*kGlide[k];
        outGainS.reset (dbToGain (p.out_gain));
        revWet = p.rev_on ? p.rev_mix : 0.0f;
        controlTick (p);
        firstBlock = false;
    }

    int done = 0, mi = 0;
    while (done < n)
    {
        const int m = std::min (n - done, kControlInterval - tickPhase);
        int pos = 0;
        while (mi < numMidi && midi[mi].offset < done + m)
        {
            const int at = std::max (pos, midi[mi].offset - done);
            render (pos, at); pos = at;
            handleMidi (midi[mi]); ++mi;
            gateTarget = (p.hold || heldCount > 0) ? 1.0f : 0.0f;
        }
        render (pos, m);

        float* l = outL + done;
        float* r = outR + done;
        std::copy (mixL, mixL + m, l); std::copy (mixR, mixR + m, r);
        reverb.process (l, r, m, revWet, { 1, p.rev_decay, p.rev_size, 0.6f, 0.0f });
        const float ogT = dbToGain (p.out_gain);
        for (int i = 0; i < m; ++i)
        {
            dcL = l[i] - dcXl + dcCoef * dcL; dcXl = l[i];
            dcR = r[i] - dcXr + dcCoef * dcR; dcXr = r[i];
            const float og = outGainS.next (ogT);
            l[i] = sanitize (dcL * og); r[i] = sanitize (dcR * og);
            peakL = std::max (peakL, std::abs (l[i])); peakR = std::max (peakR, std::abs (r[i]));
        }
        limiter.process (l, r, m, p.lim_on);

        clock.advance (m);
        now += m; done += m; tickPhase += m;
        if (tickPhase >= kControlInterval) { tickPhase = 0; controlTick (p); }
    }
}

} // namespace wf
