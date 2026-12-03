#include "Engine.h"

namespace sp
{
namespace
{
inline void chunkSmooth (float& y, float target, int n, float tau, float sr) noexcept
{
    y += (1.0f - std::exp (-(float) n / (tau * sr))) * (target - y);
    if (target == 0.0f && std::abs (y) < 1.0e-4f) y = 0.0f;
    else if (std::abs (y - target) < 1.0e-5f) y = target;
}

inline float lfoWave (int shape, float ph, float hold) noexcept
{
    switch ((LfoShape) shape)
    {
        case LfoShape::sine:       return am::fastSin01 (ph);
        case LfoShape::triangle:   return am::triNaive (ph);
        case LfoShape::saw:        return 1.0f - 2.0f * ph;
        case LfoShape::square:     return ph < 0.5f ? 1.0f : -1.0f;
        case LfoShape::sampleHold: return hold;
        default:                   return 0.0f;
    }
}
}

void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate;
    srf = (float) sampleRate;
    clock.prepare (sr);
    const float controlRate = srf / (float) kControlInterval;
    ctx.sr = srf;
    ctx.controlRate = controlRate;
    dcR1 = 1.0f - 2.0f * kPi * 8.0f / srf;
    for (auto& v : voices) v.prepare (srf, controlRate);
    tilt.prepare (controlRate);
    tiltXs.setTime (0.03f, controlRate);
    tiltYs.setTime (0.03f, controlRate);
    bendS.setTime (0.005f, controlRate);
    splice.prepare (srf);
    echo.prepare (srf);
    reverb.prepare (srf);
    pulse.prepare (srf);
    tiltEq.prepare (srf);
    limiter.prepare (srf);
    outGainS.setTime (0.02f, srf);
    reset();
}

void Engine::reset()
{
    now = 0; tickPhase = 0; firstBlock = true;
    clock.prepare (sr);
    for (auto& v : voices) v.reset();
    ageCounter = 0;
    rng.seed (0x2468ACEu); noiseRng.seed (0x13579BDu);
    std::fill (std::begin (keyDown), std::end (keyDown), false);
    sustain = false; monoCount = 0;
    bendNorm = 0.0f; bendS.reset (0.0f);
    lfoPhase = 0.0f; lfoHold = 0.0f; wowPh = 0.0f; fluPh = 0.0f;
    tilt.reset();
    dcL = dcR = dcXl = dcXr = 0.0f;
    splice.reset();
    echo.hardReset(); reverb.hardReset();
    pulse.reset(); tiltEq.reset(); limiter.reset();
    pulseGainNow = 1.0f; outPeakL = outPeakR = 0.0f;
}

int Engine::activeVoices() const noexcept
{
    int n = 0;
    for (auto& v : voices) n += v.isActive() ? 1 : 0;
    return n;
}

//==============================================================================
void Engine::startNote (int note, float vel, bool legato, const SpParams& p) noexcept
{
    note = clampv (note, 0, 127);
    if (p.voiceMode == (int) VoiceMode::mono)
    {
        auto& v = voices[0];
        const bool slide = legato && v.isActive();
        if (logEnabled && noteLog.size() < noteLog.capacity()) noteLog.push_back ({ now + chunkStart, note, vel, slide });
        v.age = ++ageCounter;
        if (slide) v.retune (note, vel);
        else v.noteOn (note, vel, ctx, rng);
        return;
    }
    if (logEnabled && noteLog.size() < noteLog.capacity()) noteLog.push_back ({ now + chunkStart, note, vel, false });

    Voice* pick = nullptr;
    for (auto& v : voices) if (v.isFree()) { pick = &v; break; }
    if (pick == nullptr)
    {
        uint64_t best = ~0ull;
        for (auto& v : voices) if (! v.isGateOn() && v.age < best) { best = v.age; pick = &v; }
        if (pick == nullptr)
            for (auto& v : voices) if (v.age < best) { best = v.age; pick = &v; }
    }
    pick->age = ++ageCounter;
    pick->noteOn (note, vel, ctx, rng);
}

void Engine::releaseNote (int note, const SpParams& p) noexcept
{
    if (p.voiceMode == (int) VoiceMode::mono)
    {
        if (sustain) voices[0].sustained = true; else voices[0].noteOff();
        return;
    }
    for (auto& v : voices)
        if (v.getNote() == note && v.isGateOn())
        {
            if (sustain) v.sustained = true;
            else v.noteOff();
        }
}

void Engine::allNotesOff (bool hard) noexcept
{
    for (auto& v : voices) { if (hard) v.kill(); else v.noteOff(); v.sustained = false; }
    monoCount = 0;
}

void Engine::handleMidi (const MidiEvent& e, const SpParams& p) noexcept
{
    const int type = e.status & 0xF0;
    const bool mono = p.voiceMode == (int) VoiceMode::mono;
    auto unstack = [&] (int note)
    {
        for (int i = 0; i < monoCount; ++i)
            if (monoStack[i] == note) { for (int j = i; j < monoCount - 1; ++j) monoStack[j] = monoStack[j + 1]; --monoCount; break; }
    };
    if (type == 0x90 && e.d2 > 0)
    {
        const int note = e.d1 & 127;
        const float vel = (float) e.d2 / 127.0f;
        keyDown[note] = true; keyVel[note] = vel;
        if (mono)
        {
            const bool wasHeld = monoCount > 0;
            unstack (note);
            if (monoCount < 16) monoStack[monoCount++] = note;
            startNote (note, vel, wasHeld, p);
        }
        else startNote (note, vel, false, p);
    }
    else if (type == 0x80 || (type == 0x90 && e.d2 == 0))
    {
        const int note = e.d1 & 127;
        keyDown[note] = false;
        if (mono)
        {
            const bool wasTop = monoCount > 0 && monoStack[monoCount - 1] == note;
            unstack (note);
            if (wasTop && monoCount > 0) startNote (monoStack[monoCount - 1], keyVel[monoStack[monoCount - 1]], true, p);
            else if (monoCount == 0) releaseNote (note, p);
        }
        else releaseNote (note, p);
    }
    else if (type == 0xB0)
    {
        if (e.d1 == 64)
        {
            sustain = e.d2 >= 64;
            if (! sustain)
                for (auto& v : voices) if (v.sustained) { v.sustained = false; v.noteOff(); }
        }
        else if (e.d1 == 123 || e.d1 == 120)
        {
            std::fill (std::begin (keyDown), std::end (keyDown), false);
            allNotesOff (e.d1 == 120);
        }
    }
    else if (type == 0xE0) bendNorm = (float) (((int) e.d2 << 7 | (int) e.d1) - 8192) / 8192.0f;
}

//==============================================================================
void Engine::controlTick (const SpParams& p) noexcept
{
    ctx.p = &p;
    ctx.samplesPerBeat = 1.0 / clock.ppqPerSample;
    ctx.bend = bendS.next (bendNorm) * p.bendRange;

    tilt.tick (tiltXs.next (p.tiltX), tiltYs.next (p.tiltY), p.tiltInertia, p.tiltSlosh, p.driftRate, p.driftDepth);
    ctx.tiltX = clampv (tilt.x, -1.0f, 1.0f);
    ctx.tiltY = clampv (tilt.y, -1.0f, 1.0f);

    if (p.lfoSync)
    {
        const double x = clock.ppq / divisionBeats (p.lfoDivision);
        const double fl = std::floor (x);
        lfoPhase = (float) (x - fl);
        lfoHold = hashUni (hashKey ((int64_t) fl, 0x2F0u)) * 2.0f - 1.0f;
    }
    else
    {
        lfoPhase += p.lfoRate / ctx.controlRate;
        if (lfoPhase >= 1.0f) { lfoPhase -= std::floor (lfoPhase); lfoHold = rng.bi(); }
    }
    ctx.lfo = lfoWave (p.lfoShape, lfoPhase, lfoHold);

    // the shared part of the transport (one capstan for every loop)
    wowPh += p.wowRate / ctx.controlRate; wowPh -= std::floor (wowPh);
    fluPh += 9.3f / ctx.controlRate; fluPh -= std::floor (fluPh);
    ctx.wowShared = am::fastSin01 (wowPh);
    ctx.flutterShared = am::fastSin01 (fluPh);

    for (auto& v : voices) if (v.isActive()) v.tick (ctx, false);

    int act = 0;
    for (int i = 0; i < kMaxVoices; ++i)
    {
        auto& v = voices[i];
        auto& z = viz.voice[i];
        const bool on = v.isActive();
        act += on ? 1 : 0;
        z.note.store (on ? v.getNote() : -1, std::memory_order_relaxed);
        z.level.store (on ? v.level : 0.0f, std::memory_order_relaxed);
        z.loopPhase.store (v.loopPhase(), std::memory_order_relaxed);
        z.passes.store (v.passCount(), std::memory_order_relaxed);
        z.heads.store (v.numHeads(), std::memory_order_relaxed);
        z.split.store (v.splitNow(), std::memory_order_relaxed);
        z.speed.store (v.speedSemis(), std::memory_order_relaxed);
        z.printing.store (on && v.isPrinting(), std::memory_order_relaxed);
    }
    viz.activeVoices.store (act, std::memory_order_relaxed);
    viz.tiltX.store (tilt.x, std::memory_order_relaxed);
    viz.tiltY.store (tilt.y, std::memory_order_relaxed);
    viz.pulseGain.store (pulseGainNow, std::memory_order_relaxed);
    viz.beatPhase.store ((float) (clock.ppq - std::floor (clock.ppq)), std::memory_order_relaxed);
    viz.bpm.store ((float) clock.bpm, std::memory_order_relaxed);
    viz.lfo.store (ctx.lfo, std::memory_order_relaxed);
    viz.wow.store (ctx.wowShared * p.wow, std::memory_order_relaxed);
    viz.spliceStep.store (p.spliceOn ? (int) (((splice.currentStep % kSteps) + kSteps) % kSteps) : -1, std::memory_order_relaxed);
    viz.spliceType.store (splice.currentType, std::memory_order_relaxed);
    viz.outLevelL.store (outPeakL, std::memory_order_relaxed);
    viz.outLevelR.store (outPeakR, std::memory_order_relaxed);
    viz.limiterGR.store (limiter.currentGain(), std::memory_order_relaxed);
    outPeakL *= 0.9f; outPeakR *= 0.9f;
}

void Engine::process (float* outL, float* outR, int n, const MidiEvent* midi, int numMidi,
                      const TransportInfo& transport, const SpParams& p) noexcept
{
    clock.beginBlock (transport);
    ctx.p = &p;
    ctx.samplesPerBeat = 1.0 / clock.ppqPerSample;

    spliceParams.glitchOn = p.spliceOn; spliceParams.glitchDivision = p.spliceDivision;
    spliceParams.glitchProb = p.spliceProb; spliceParams.glitchMix = p.spliceMix;
    for (int i = 0; i < kSteps; ++i) spliceParams.glitchType[i] = p.spliceType[i];

    if (firstBlock)
    {
        firstBlock = false;
        tiltXs.reset (p.tiltX); tiltYs.reset (p.tiltY);
        outGainS.reset (p.outGain);
        echoWet = p.echoOn ? p.echoMix : 0.0f;
        revWet = p.revOn ? p.revMix : 0.0f;
        pulseDepth = p.pulseOn ? p.pulseDepth : 0.0f;
        eqTilt = p.eqTilt * 6.0f;
        widthS = p.width;
        controlTick (p);
    }

    int done = 0, mi = 0;
    while (done < n)
    {
        const int m = std::min (n - done, kControlInterval - tickPhase);
        std::fill (busL, busL + m, 0.0f);
        std::fill (busR, busR + m, 0.0f);

        // render voices between MIDI events (already ordered by offset)
        int pos = 0;
        auto renderTo = [&] (int to)
        {
            if (to <= pos) return;
            for (auto& v : voices)
            {
                if (! v.isActive()) continue;
                v.render (busL + pos, busR + pos, to - pos, noiseRng);
                if (v.wantsRestart()) v.startPending (ctx, rng);
            }
            pos = to;
        };
        while (mi < numMidi && midi[mi].offset < done + m)
        {
            renderTo (std::max (0, midi[mi].offset - done));
            chunkStart = pos;
            handleMidi (midi[mi], p);
            ++mi;
        }
        renderTo (m);

        float* l = outL + done;
        float* r = outR + done;
        for (int i = 0; i < m; ++i)
        {
            const float xl = busL[i], xr = busR[i];
            dcL = xl - dcXl + dcR1 * dcL; dcXl = xl; l[i] = dcL;
            dcR = xr - dcXr + dcR1 * dcR; dcXr = xr; r[i] = dcR;
        }

        splice.process (l, r, m, clock, spliceParams);

        const float tauFx = 0.03f;
        chunkSmooth (echoWet, p.echoOn ? p.echoMix : 0.0f, m, tauFx, srf);
        chunkSmooth (revWet, p.revOn ? p.revMix : 0.0f, m, tauFx, srf);
        chunkSmooth (pulseDepth, p.pulseOn ? p.pulseDepth : 0.0f, m, tauFx, srf);
        chunkSmooth (eqTilt, p.eqTilt * 6.0f, m, tauFx, srf);
        chunkSmooth (widthS, p.width, m, tauFx, srf);

        echo.process (l, r, m, echoWet, (float) (divisionBeats (p.echoDivision) / clock.ppqPerSample), p.echoFeedback, p.echoTone, p.echoWidth);
        reverb.process (l, r, m, revWet, { p.revMode, p.revDecay, p.revSize, p.revBright, p.revShimmer });
        pulseGainNow = pulse.process (l, r, m, clock.ppq, clock.ppqPerSample, divisionBeats (p.pulseDivision), pulseDepth, p.pulseShape);
        tiltEq.process (l, r, m, eqTilt);
        for (int i = 0; i < m; ++i)
        {
            const float mid = 0.5f * (l[i] + r[i]), side = 0.5f * (l[i] - r[i]) * widthS;
            const float og = outGainS.next (p.outGain);
            l[i] = sanitize ((mid + side) * og);
            r[i] = sanitize ((mid - side) * og);
        }
        limiter.process (l, r, m, p.limOn);
        for (int i = 0; i < m; ++i)
        {
            outPeakL = std::max (outPeakL, std::abs (l[i]));
            outPeakR = std::max (outPeakR, std::abs (r[i]));
        }

        clock.advance (m);
        now += m;
        done += m;
        tickPhase += m;
        if (tickPhase >= kControlInterval)
        {
            tickPhase = 0;
            controlTick (p);
        }
    }
    chunkStart = 0;
}

} // namespace sp
