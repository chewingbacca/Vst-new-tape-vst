#include "Engine.h"

namespace qs
{
namespace
{
/// Make-up so that one stream at overlap ~1 with a Hann-like window lands near the input level.
inline constexpr float kStreamTrim = 1.9f;

/// One-pole approach over a chunk of n samples; snaps to zero so effects can go idle.
inline void chunkSmooth (float& y, float target, int n, float tau, float sr) noexcept
{
    y += (1.0f - std::exp (-(float) n / (tau * sr))) * (target - y);
    if (target == 0.0f && std::abs (y) < 1.0e-4f) y = 0.0f;
    else if (std::abs (y - target) < 1.0e-5f) y = target;
}
}

void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate;
    srf = (float) sampleRate;
    clock.prepare (sr);
    capture.prepare (sr, 10.0);
    for (int s = 0; s < kNumStreams; ++s) streams[s].prepare (s, srf);

    const float controlRate = srf / (float) kControlInterval;
    detector.prepare (srf);
    wobble.prepare (controlRate);
    tilt.prepare (controlRate);
    tiltXs.setTime (0.03f, controlRate);
    tiltYs.setTime (0.03f, controlRate);

    for (int c = 0; c < 2; ++c)
    {
        dcIn[c].setCutoff (8.0f, srf);
        fbHp[c].setCutoff (90.0f, srf);
    }
    fbGain.setTime (0.03f, srf);
    fbMsCoef = 1.0f - std::exp (-1.0f / (0.25f * srf));
    inGainS.setTime (0.02f, srf);
    outGainS.setTime (0.02f, srf);
    mixS.setTime (0.02f, srf);
    for (int s = 0; s < kNumStreams; ++s) { streamGL[s].setTime (0.02f, srf); streamGR[s].setTime (0.02f, srf); }

    resonator.prepare (srf);
    chorus.prepare (srf);
    delay.prepare (srf);
    reverb.prepare (srf);
    pulse.prepare (srf);
    tiltEq.prepare (srf);
    limiter.prepare (srf);
    reset();
}

void Engine::reset()
{
    now = 0;
    tickPhase = 0;
    firstBlock = true;
    clock.prepare (sr);
    capture.clear();
    pool.reset();
    for (auto& s : streams) s.reset();
    detector.reset();
    wobble.reset();
    tilt.reset();
    rateMod = 1.0f; rateModStep = 0.0f;
    ampMod = 1.0f; ampModStep = 0.0f;
    for (int c = 0; c < 2; ++c) { dcIn[c].reset(); fbHp[c].reset(); std::fill (std::begin (fbRing[c]), std::end (fbRing[c]), 0.0f); }
    fbIdx = 0;
    fbGrainMs = fbWriteMs = 0.0f;
    resonator.hardReset(); chorus.hardReset(); delay.hardReset(); reverb.hardReset();
    pulse.reset(); tiltEq.reset(); limiter.reset();
    grainEnv = grainEnvTick = 0.0f;
    pulseGainNow = 1.0f;
    written = 0;
    inPeak = outPeakL = outPeakR = 0.0f;
    for (auto& p : streamPeak) p = 0.0f;
}

void Engine::process (const float* inL, const float* inR, float* outL, float* outR, int n,
                      const TransportInfo& transport, const EngineParams& p) noexcept
{
    clock.beginBlock (transport);

    if (firstBlock)
    {
        // start smoothed values at their targets so the first block does not fade/zip
        firstBlock = false;
        inGainS.reset (p.inGain); outGainS.reset (p.outGain); mixS.reset (p.mix);
        fbGain.reset (p.feedback);
        tiltXs.reset (p.tiltX); tiltYs.reset (p.tiltY);
        for (int s = 0; s < kNumStreams; ++s)
        {
            float gl, gr;
            panGains (p.stream[s].pan, gl, gr);
            const float lev = p.stream[s].on ? p.stream[s].level : 0.0f;
            streamGL[s].reset (gl * lev * 0.7071f * kStreamTrim);
            streamGR[s].reset (gr * lev * 0.7071f * kStreamTrim);
        }
        resWet = p.resOn ? p.resMix : 0.0f;
        choWet = p.choOn ? p.choMix : 0.0f;
        dlyWet = p.dlyOn ? p.dlyMix : 0.0f;
        revWet = p.revOn ? p.revMix : 0.0f;
        pulseDepth = p.pulseOn ? p.pulseDepth : 0.0f;
        eqTilt = p.eqOn ? p.eqTilt * 6.0f : 0.0f;
        widthS = p.widthOn ? p.width : 1.0f;
        controlTick (p);
        rateMod += rateModStep * (float) kControlInterval; rateModStep = 0.0f;
        ampMod += ampModStep * (float) kControlInterval; ampModStep = 0.0f;
    }

    int done = 0;
    while (done < n)
    {
        const int m = std::min (n - done, kControlInterval - tickPhase);
        processChunk (inL + done, inR + done, outL + done, outR + done, m, p);
        done += m;
        tickPhase += m;
        if (tickPhase >= kControlInterval)
        {
            tickPhase = 0;
            controlTick (p);
        }
    }
}

void Engine::controlTick (const EngineParams& p) noexcept
{
    chord.build (p.scale, p.chord);
    resonator.setTuning (p.key, chord, p.resOctave);
    grainEnvTick = grainEnv;   // latched so ping strength does not depend on host block slicing

    // --- tilt
    tilt.tick (tiltXs.next (p.tiltX), tiltYs.next (p.tiltY), p.tiltInertia, p.tiltSlosh, p.driftRate, p.driftDepth);

    // --- wobble
    const float kick = detector.takeKick() + std::min (1.0f, tilt.impact * 0.12f);
    if (kick > 0.0f) wobble.kick (kick);
    wobble.tick (p.wobRate, p.wobDamp);
    const float pv = fastTanh (wobble.pitchValue());
    const float av = fastTanh (wobble.ampValue());
    const float rateTarget = semisToRatio (p.wobPitch * pv);
    const float ampTarget = clampv (1.0f + p.wobAmp * 0.75f * av, 0.2f, 1.75f);
    // rateMod / ampMod hold the value at the start of the current control interval; the ramp
    // inside it is evaluated from the tick phase, so it is identical for any host block size.
    rateMod += rateModStep * (float) kControlInterval;
    ampMod += ampModStep * (float) kControlInterval;
    rateModStep = (rateTarget - rateMod) / (float) kControlInterval;
    ampModStep = (ampTarget - ampMod) / (float) kControlInterval;

    // --- UI state
    viz.blobX.store (tilt.x, std::memory_order_relaxed);
    viz.blobY.store (tilt.y, std::memory_order_relaxed);
    viz.blobVX.store (tilt.vx, std::memory_order_relaxed);
    viz.blobVY.store (tilt.vy, std::memory_order_relaxed);
    viz.wobbleX.store (wobble.pitchValue(), std::memory_order_relaxed);
    viz.wobbleY.store (wobble.ampValue(), std::memory_order_relaxed);
    for (int s = 0; s < kNumStreams; ++s)
    {
        viz.split[s].store (streams[s].splitNow, std::memory_order_relaxed);
        viz.splitVoices[s].store (p.stream[s].on ? p.stream[s].splitVoices : 0, std::memory_order_relaxed);
        viz.streamLevel[s].store (streamPeak[s], std::memory_order_relaxed);
        streamPeak[s] *= 0.985f;
    }
    viz.activeGrains.store (pool.activeCount(), std::memory_order_relaxed);
    viz.pulseGain.store (pulseGainNow, std::memory_order_relaxed);
    viz.beatPhase.store ((float) (clock.ppq - std::floor (clock.ppq)), std::memory_order_relaxed);
    viz.inLevel.store (inPeak, std::memory_order_relaxed);
    viz.outLevelL.store (outPeakL, std::memory_order_relaxed);
    viz.outLevelR.store (outPeakR, std::memory_order_relaxed);
    inPeak *= 0.985f; outPeakL *= 0.985f; outPeakR *= 0.985f;
    viz.limiterGR.store (limiter.lastMin, std::memory_order_relaxed);
    viz.bufferFill.store (std::min (1.0f, (float) written / (float) capture.getSize()), std::memory_order_relaxed);
    viz.frozen.store (capture.isHolding(), std::memory_order_relaxed);
    viz.bpm.store ((float) clock.bpm, std::memory_order_relaxed);
}

void Engine::processChunk (const float* inL, const float* inR, float* outL, float* outR, int n, const EngineParams& p) noexcept
{
    float dryL[kControlInterval], dryR[kControlInterval];
    float wetL[kControlInterval], wetR[kControlInterval];
    float busLs[kNumStreams][kControlInterval], busRs[kNumStreams][kControlInterval];

    // ---------------------------------------------------------------- input, detector, capture
    capture.setFreeze (p.freeze);
    const int64_t head0 = capture.head();
    const bool wasHolding = capture.isHolding();
    for (int i = 0; i < n; ++i)
    {
        const float g = inGainS.next (p.inGain);
        const float l = sanitize (inL[i]) * g, r = sanitize (inR[i]) * g;
        dryL[i] = l;
        dryR[i] = r;
        const float mag = std::max (std::abs (l), std::abs (r));
        inPeak = std::max (inPeak, mag);
        detector.process (mag, p.wobSens);

        const float fb = fbGain.next (p.feedback);
        const int slot = (fbIdx + i) & (kControlInterval - 1);   // grain bus from exactly 32 samples ago
        // Regeneration is normalised by the cloud's own gain (grain bus level / level of what
        // is being recorded), so one trip round the loop can never exceed `feedback` (< 1).
        const float norm = fbGrainMs > fbWriteMs ? std::sqrt (fbWriteMs / (fbGrainMs + 1.0e-12f)) : 1.0f;
        const float gl = fbRing[0][slot], gr = fbRing[1][slot];
        const float fl = softSat (fbHp[0].process (gl) * fb * norm);
        const float fr = softSat (fbHp[1].process (gr) * fb * norm);
        const float wl = dcIn[0].process (l) + fl, wr = dcIn[1].process (r) + fr;
        fbGrainMs += fbMsCoef * (0.5f * (gl * gl + gr * gr) - fbGrainMs);
        fbWriteMs += fbMsCoef * (0.5f * (wl * wl + wr * wr) - fbWriteMs);
        capture.write (wl, wr);
    }
    if (! wasHolding) written += n;

    // ---------------------------------------------------------------- schedule grains
    PingEvent pings[48];
    int numPings = 0;
    StreamContext ctx;
    ctx.cap = &capture;
    ctx.pool = &pool;
    ctx.sr = srf;
    ctx.scale = p.scale;
    ctx.chord = &chord;
    ctx.tiltPosSec = tilt.x * p.tiltToPos * 2.0f;
    ctx.tiltPitch = tilt.y * p.tiltToPitch;
    ctx.tiltPan = tilt.x * p.tiltToPan;
    ctx.ppq0 = clock.ppq;
    ctx.ppqPerSample = clock.ppqPerSample;
    ctx.jump = clock.jumpCounter;
    ctx.now = now;
    ctx.head0 = head0;
    ctx.headMoving = ! wasHolding;
    ctx.rateModMax = semisToRatio (std::abs (p.wobPitch)) * 1.01f;
    ctx.viz = &viz;
    ctx.pings = pings;
    ctx.numPings = &numPings;
    ctx.maxPings = 48;
    ctx.log = logEnabled ? &grainLog : nullptr;
    for (int s = 0; s < kNumStreams; ++s)
        streams[s].process (ctx, p.stream[s], n);

    // ---------------------------------------------------------------- render grains
    float* busL[kNumStreams];
    float* busR[kNumStreams];
    for (int s = 0; s < kNumStreams; ++s)
    {
        busL[s] = busLs[s];
        busR[s] = busRs[s];
        std::fill (busL[s], busL[s] + n, 0.0f);
        std::fill (busR[s], busR[s] + n, 0.0f);
    }
    const float rm0 = rateMod + rateModStep * (float) tickPhase, rm1 = rateMod + rateModStep * (float) (tickPhase + n);
    pool.render (busL, busR, n, rm0, rm1);

    std::fill (wetL, wetL + n, 0.0f);
    std::fill (wetR, wetR + n, 0.0f);
    for (int s = 0; s < kNumStreams; ++s)
    {
        float tl, tr;
        panGains (p.stream[s].pan, tl, tr);
        const float lev = p.stream[s].on ? p.stream[s].level : 0.0f;
        tl *= lev * 0.7071f * kStreamTrim;
        tr *= lev * 0.7071f * kStreamTrim;
        if (pool.streamCount (s) == 0 && lev == 0.0f && streamGL[s].y < 1.0e-5f && streamGR[s].y < 1.0e-5f)
            continue;
        float pk = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float a = busL[s][i] * streamGL[s].next (tl);
            const float b = busR[s][i] * streamGR[s].next (tr);
            wetL[i] += a;
            wetR[i] += b;
            pk = std::max (pk, std::max (std::abs (a), std::abs (b)));
        }
        streamPeak[s] = std::max (streamPeak[s], pk);
    }

    // amplitude wobble + feedback tap + envelope for pings
    {
        for (int i = 0; i < n; ++i)
        {
            const float am = ampMod + ampModStep * (float) (tickPhase + i + 1);
            wetL[i] *= am;
            wetR[i] *= am;
            const float mag = std::max (std::abs (wetL[i]), std::abs (wetR[i]));
            grainEnv += (mag > grainEnv ? 0.05f : 0.0005f) * (mag - grainEnv);
        }
        for (int i = 0; i < n; ++i)
        {
            const int slot = (fbIdx + i) & (kControlInterval - 1);
            fbRing[0][slot] = wetL[i];
            fbRing[1][slot] = wetR[i];
        }
        fbIdx = (fbIdx + n) & (kControlInterval - 1);
    }

    // ---------------------------------------------------------------- effects
    const float tauFx = 0.03f;
    chunkSmooth (resWet, p.resOn ? p.resMix : 0.0f, n, tauFx, srf);
    chunkSmooth (choWet, p.choOn ? p.choMix : 0.0f, n, tauFx, srf);
    chunkSmooth (dlyWet, p.dlyOn ? p.dlyMix : 0.0f, n, tauFx, srf);
    chunkSmooth (revWet, p.revOn ? p.revMix : 0.0f, n, tauFx, srf);
    chunkSmooth (pulseDepth, p.pulseOn ? p.pulseDepth : 0.0f, n, tauFx, srf);
    chunkSmooth (eqTilt, p.eqOn ? p.eqTilt * 6.0f : 0.0f, n, tauFx, srf);
    chunkSmooth (widthS, p.widthOn ? p.width : 1.0f, n, tauFx, srf);

    Resonator::Ping resPings[48];
    int numResPings = 0;
    if (p.resOn && p.resPing > 0.0f)
    {
        const float strength = p.resPing * std::min (1.0f, grainEnvTick * 4.0f);
        for (int k = 0; k < numPings; ++k)
            resPings[numResPings++] = { pings[k].semis, pings[k].amp * strength, pings[k].offset };
    }
    resonator.process (wetL, wetR, n, resWet, { p.resMix, p.resDecay, p.resBright, p.resStructure }, resPings, numResPings);
    chorus.process (wetL, wetR, n, choWet, p.choRate, p.choDepth);
    delay.process (wetL, wetR, n, dlyWet, (float) (divisionBeats (p.dlyDivision) / clock.ppqPerSample),
                   p.dlyFeedback, p.dlyTone, p.dlyWidth);
    reverb.process (wetL, wetR, n, revWet, { p.revMode, p.revDecay, p.revSize, p.revBright, p.revShimmer });
    tiltEq.process (wetL, wetR, n, eqTilt);
    for (int i = 0; i < n; ++i)
    {
        const float m = 0.5f * (wetL[i] + wetR[i]), s = 0.5f * (wetL[i] - wetR[i]) * widthS;
        wetL[i] = m + s;
        wetR[i] = m - s;
    }
    pulseGainNow = pulse.process (wetL, wetR, n, clock.ppq, clock.ppqPerSample, divisionBeats (p.pulseDivision), pulseDepth, p.pulseShape);

    // ---------------------------------------------------------------- mix, output, limiter
    for (int i = 0; i < n; ++i)
    {
        const float m = mixS.next (p.mix);
        const float og = outGainS.next (p.outGain);
        outL[i] = (dryL[i] + m * (wetL[i] - dryL[i])) * og;
        outR[i] = (dryR[i] + m * (wetR[i] - dryR[i])) * og;
    }
    limiter.process (outL, outR, n, p.limOn);
    for (int i = 0; i < n; ++i)
    {
        outPeakL = std::max (outPeakL, std::abs (outL[i]));
        outPeakR = std::max (outPeakR, std::abs (outR[i]));
    }

    clock.advance (n);
    now += n;
}

} // namespace qs
