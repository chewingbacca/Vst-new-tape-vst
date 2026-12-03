#include "Synth.h"

namespace am
{
namespace
{
inline void chunkSmooth (float& y, float target, int n, float tau, float sr) noexcept
{
    y += (1.0f - std::exp (-(float) n / (tau * sr))) * (target - y);
    if (target == 0.0f && std::abs (y) < 1.0e-4f) y = 0.0f;
    else if (std::abs (y - target) < 1.0e-5f) y = target;
}

/// Burst apart, hold, glide back, rest — one cycle of the tempo-locked split.
inline float splitCycleEnv (float ph) noexcept
{
    if (ph < 0.04f) return smoothstep (ph / 0.04f);
    if (ph < 0.45f) return 1.0f;
    if (ph < 0.85f) return 1.0f - smoothstep ((ph - 0.45f) / 0.4f);
    return 0.0f;
}

inline float lfoWave (int shape, float ph, float hold) noexcept
{
    switch ((LfoShape) shape)
    {
        case LfoShape::sine:       return fastSin01 (ph);
        case LfoShape::triangle:   return triNaive (ph);
        case LfoShape::saw:        return 1.0f - 2.0f * ph;
        case LfoShape::square:     return ph < 0.5f ? 1.0f : -1.0f;
        case LfoShape::sampleHold: return hold;
        default:                   return 0.0f;
    }
}
}

void Synth::prepare (double sampleRate, int)
{
    sr = sampleRate;
    srf = (float) sampleRate;
    clock.prepare (sr);
    const float controlRate = srf / (float) kControlInterval;
    // 2x oversampling at 44.1/48 kHz; at 88.2 kHz and above the base rate already leaves the
    // same headroom above the audio band, so the voices run at the host rate.
    os = srf < 70000.0f ? 2 : 1;
    ctx.sr2 = srf * (float) os;
    dcR1 = 1.0f - 2.0f * 3.14159265f * 8.0f / srf;
    driveCoef = 1.0f - std::exp (-1.0f / (0.02f * ctx.sr2));
    ctx.controlRate = controlRate;
    ctx.tickLen = os * kControlInterval;
    for (auto& v : voices) v.prepare (ctx.sr2, controlRate);
    tilt.prepare (controlRate);
    tiltXs.setTime (0.03f, controlRate);
    tiltYs.setTime (0.03f, controlRate);
    bendS.setTime (0.005f, controlRate);
    wheelS.setTime (0.02f, controlRate);
    touchS.setTime (0.02f, controlRate);
    glitch.prepare (srf);
    chorus.prepare (srf);
    delay.prepare (srf);
    reverb.prepare (srf);
    pulse.prepare (srf);
    tiltEq.prepare (srf);
    limiter.prepare (srf);
    outGainS.setTime (0.02f, srf);
    reset();
}

void Synth::reset()
{
    now = 0; tickPhase = 0; firstBlock = true;
    clock.prepare (sr);
    for (auto& v : voices) v.reset();
    ageCounter = 0; lastPitch = 60.0f;
    rng.seed (0x1234567u); noiseRng.seed (0x7654321u);
    std::fill (std::begin (keyDown), std::end (keyDown), false);
    sustain = false; monoCount = 0;
    modWheel = aftertouch = bendNorm = 0.0f;
    bendS.reset (0.0f); wheelS.reset (0.0f); touchS.reset (0.0f);
    patStepper.valid = false;
    for (auto& n : patNotes) n = PatNote();
    lastPatMode = 0; vizPatStep = -1;
    lfoPhase[0] = lfoPhase[1] = 0.0f; lfoHold[0] = lfoHold[1] = 0.0f;
    tilt.reset();
    decL.reset(); decR.reset();
    driveS = 0.0f;
    dcL = dcR = dcXl = dcXr = 0.0f;
    glitch.reset();
    chorus.hardReset(); delay.hardReset(); reverb.hardReset();
    pulse.reset(); tiltEq.reset(); limiter.reset();
    pulseGainNow = 1.0f; outPeakL = outPeakR = 0.0f;
}

int Synth::activeVoices() const noexcept
{
    int n = 0;
    for (auto& v : voices) n += v.isActive() ? 1 : 0;
    return n;
}

int Synth::heldNotes (int* out, float* vel) const noexcept
{
    int n = 0;
    for (int i = 0; i < 128 && n < 8; ++i)
        if (keyDown[i]) { out[n] = i; vel[n] = keyVel[i]; ++n; }
    return n;
}

//==============================================================================
void Synth::startNote (int note, float vel, bool legato, const AmParams& p) noexcept
{
    note = clampv (note, 0, 127);
    if (logEnabled && noteLog.size() < noteLog.capacity()) noteLog.push_back ({ now + chunkStart, note, vel, legato });

    if (p.voiceMode != (int) VoiceMode::poly)
    {
        auto& v = voices[0];
        const float from = v.isActive() ? v.currentPitch : lastPitch;
        v.age = ++ageCounter;
        v.noteOn (note, vel, legato && v.isActive(), from, ctx, rng);
        lastPitch = (float) note;
        return;
    }

    if (legato)
        for (auto& v : voices)
            if (v.isActive() && v.isGateOn()) { v.age = ++ageCounter; v.noteOn (note, vel, true, v.currentPitch, ctx, rng); lastPitch = (float) note; return; }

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
    pick->noteOn (note, vel, false, lastPitch, ctx, rng);
    lastPitch = (float) note;
}

void Synth::releaseNote (int note, const AmParams& p) noexcept
{
    if (p.voiceMode != (int) VoiceMode::poly)
    {
        if (voices[0].getNote() == note) { if (sustain) voices[0].sustained = true; else voices[0].noteOff(); }
        return;
    }
    for (auto& v : voices)
        if (v.getNote() == note && v.isGateOn())
        {
            if (sustain) v.sustained = true;
            else v.noteOff();
        }
}

void Synth::allNotesOff (bool hard) noexcept
{
    for (auto& v : voices) { if (hard) v.kill(); else v.noteOff(); v.sustained = false; }
    for (auto& n : patNotes) n = PatNote();
    monoCount = 0;
}

void Synth::handleMidi (const MidiEvent& e, const AmParams& p) noexcept
{
    const int type = e.status & 0xF0;
    const bool pattern = p.patMode != (int) PatMode::off;
    if (type == 0x90 && e.d2 > 0)
    {
        const int note = e.d1 & 127;
        const float vel = (float) e.d2 / 127.0f;
        keyDown[note] = true; keyVel[note] = vel;
        if (pattern) return;
        if (p.voiceMode != (int) VoiceMode::poly)
        {
            const bool wasHeld = monoCount > 0;
            for (int i = 0; i < monoCount; ++i)
                if (monoStack[i] == note) { for (int j = i; j < monoCount - 1; ++j) monoStack[j] = monoStack[j + 1]; --monoCount; break; }
            if (monoCount < 16) monoStack[monoCount++] = note;
            startNote (note, vel, p.voiceMode == (int) VoiceMode::legato && wasHeld, p);
        }
        else startNote (note, vel, false, p);
    }
    else if (type == 0x80 || (type == 0x90 && e.d2 == 0))
    {
        const int note = e.d1 & 127;
        keyDown[note] = false;
        if (pattern) return;
        if (p.voiceMode != (int) VoiceMode::poly)
        {
            const bool wasTop = monoCount > 0 && monoStack[monoCount - 1] == note;
            for (int i = 0; i < monoCount; ++i)
                if (monoStack[i] == note) { for (int j = i; j < monoCount - 1; ++j) monoStack[j] = monoStack[j + 1]; --monoCount; break; }
            if (wasTop && monoCount > 0) startNote (monoStack[monoCount - 1], keyVel[monoStack[monoCount - 1]], true, p);
            else if (monoCount == 0) releaseNote (note, p);
        }
        else releaseNote (note, p);
    }
    else if (type == 0xB0)
    {
        if (e.d1 == 1) modWheel = (float) e.d2 / 127.0f;
        else if (e.d1 == 64)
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
    else if (type == 0xD0) aftertouch = (float) e.d1 / 127.0f;
    else if (type == 0xE0) bendNorm = (float) (((int) e.d2 << 7 | (int) e.d1) - 8192) / 8192.0f;
}

//==============================================================================
void Synth::patternStep (int64_t step, const AmParams& p) noexcept
{
    const int len = clampv (p.patLength, 1, kSteps);
    int idx = (int) (step % len);
    if (idx < 0) idx += len;
    vizPatStep = idx;

    int held[8]; float hv[8];
    const int hn = heldNotes (held, hv);
    const int type = clampv (p.stepType[idx], 0, (int) StepType::count - 1);
    if (hn == 0 || type == (int) StepType::rest) return;
    if (hashUni (hashKey (step, 0x9A77u)) >= p.patProb) return;

    int notes[8]; float vels[8];
    int nn = 0;
    const int span = hn * clampv (p.patOctaves, 1, 4);
    auto arpNote = [&] (int k) { return held[k % hn] + 12 * (k / hn); };
    int64_t s = step;
    switch ((PatMode) p.patMode)
    {
        case PatMode::up:      { int k = (int) (((s % span) + span) % span); notes[0] = arpNote (k); vels[0] = hv[k % hn]; nn = 1; break; }
        case PatMode::down:    { int k = span - 1 - (int) (((s % span) + span) % span); notes[0] = arpNote (k); vels[0] = hv[k % hn]; nn = 1; break; }
        case PatMode::upDown:
        {
            const int period = std::max (1, 2 * span - 2);
            int k = (int) (((s % period) + period) % period);
            if (k >= span) k = period - k;
            notes[0] = arpNote (k); vels[0] = hv[k % hn]; nn = 1; break;
        }
        case PatMode::random:  { int k = (int) (hash32 (hashKey (step, 0x51EDu)) % (uint32_t) span); notes[0] = arpNote (k); vels[0] = hv[k % hn]; nn = 1; break; }
        case PatMode::chord:   for (int i = 0; i < hn; ++i) { notes[nn] = held[i]; vels[nn] = hv[i]; ++nn; } break;
        case PatMode::sequence:
            for (int i = 0; i < hn; ++i)
            {
                const int d = degreeOfNote (held[i], p.key, p.scale);
                const int base = noteOfDegree (d, p.key, p.scale);
                notes[nn] = held[i] + (noteOfDegree (d + p.stepPitch[idx], p.key, p.scale) - base);
                vels[nn] = hv[i]; ++nn;
            }
            break;
        default: return;
    }

    const double stepSamples = divisionBeats (p.patDivision) / clock.ppqPerSample;
    const double gate = std::max (64.0, (double) p.patGate * stepSamples);
    const bool tie = type == (int) StepType::tie;
    const bool accent = type == (int) StepType::accent;

    bool sounding = false;
    for (auto& n : patNotes) sounding |= n.note >= 0;

    if (tie && sounding)
    {
        // slide the sounding notes to the new pitches without re-striking
        for (int i = 0; i < 8; ++i)
        {
            auto& pn = patNotes[i];
            if (pn.note < 0) continue;
            const int target = notes[std::min (i, nn - 1)];
            if (i < nn && target != pn.note)
            {
                for (auto& v : voices)
                    if (v.getNote() == pn.note && v.isGateOn()) { v.noteOn (target, v.velocity, true, v.currentPitch, ctx, rng); break; }
                pn.note = target;
            }
            pn.remaining = gate + (double) chunkStart;
        }
        return;
    }

    // release whatever the pattern still holds, then strike
    for (auto& pn : patNotes)
        if (pn.note >= 0) { releaseNote (pn.note, p); pn.note = -1; }
    for (int i = 0; i < nn; ++i)
    {
        const float vel = clampv (vels[i] * (accent ? 1.0f : 0.72f) + (accent ? 0.15f : 0.0f), 0.05f, 1.0f);
        startNote (notes[i], vel, false, p);
        patNotes[i].note = clampv (notes[i], 0, 127);
        patNotes[i].remaining = gate + (double) chunkStart;   // the chunk's length is subtracted at its end
    }
}

//==============================================================================
void Synth::controlTick (const AmParams& p) noexcept
{
    ctx.p = &p;
    ctx.samplesPerBeat = 1.0 / clock.ppqPerSample;
    ctx.bend = bendS.next (bendNorm) * p.bendRange;
    ctx.modWheel = wheelS.next (modWheel);
    ctx.aftertouch = touchS.next (aftertouch);

    tilt.tick (tiltXs.next (p.tiltX), tiltYs.next (p.tiltY), p.tiltInertia, p.tiltSlosh, p.driftRate, p.driftDepth);
    ctx.tiltX = clampv (tilt.x, -1.0f, 1.0f);
    ctx.tiltY = clampv (tilt.y, -1.0f, 1.0f);

    for (int i = 0; i < 2; ++i)
    {
        const auto& l = p.lfo[i];
        if (l.sync)
        {
            const double x = clock.ppq / divisionBeats (l.division);
            const double fl = std::floor (x);
            lfoPhase[i] = (float) (x - fl);
            lfoHold[i] = hashUni (hashKey ((int64_t) fl, 0x1F0u + (uint32_t) i)) * 2.0f - 1.0f;
        }
        else
        {
            lfoPhase[i] += l.rate / ctx.controlRate;
            if (lfoPhase[i] >= 1.0f) { lfoPhase[i] -= std::floor (lfoPhase[i]); lfoHold[i] = rng.bi(); }
        }
        ctx.lfo[i] = lfoWave (l.shape, lfoPhase[i], lfoHold[i]);
    }

    {
        const double div = divisionBeats (p.pulseDivision);
        const double x = clock.ppq / div;
        const float ph = (float) (x - std::floor (x));
        const float depth = p.pulseOn ? 1.0f : 0.0f;
        ctx.pulseDuck = 1.0f - pulseCurve (ph, depth, p.pulseShape, 0.02f, 0.01f);
    }
    if (p.splitCycle > 0)
    {
        const double x = clock.ppq / periodBeats (p.splitCycle - 1);
        ctx.splitCycle = splitCycleEnv ((float) (x - std::floor (x)));
    }

    for (auto& v : voices) v.tick (ctx);

    // ---- visualisation
    int act = 0;
    for (int i = 0; i < kMaxVoices; ++i)
    {
        auto& v = voices[i];
        auto& z = viz.voice[i];
        const bool on = v.isActive();
        act += on ? 1 : 0;
        z.note.store (on ? v.getNote() : -1, std::memory_order_relaxed);
        z.level.store (on ? v.level : 0.0f, std::memory_order_relaxed);
        z.split.store (v.splitNow, std::memory_order_relaxed);
        z.wobble.store (v.wobbleValue(), std::memory_order_relaxed);
        z.pitch.store (v.currentPitch, std::memory_order_relaxed);
        z.droplets.store (v.droplets(), std::memory_order_relaxed);
    }
    viz.activeVoices.store (act, std::memory_order_relaxed);
    viz.tiltX.store (tilt.x, std::memory_order_relaxed);
    viz.tiltY.store (tilt.y, std::memory_order_relaxed);
    viz.pulseGain.store (pulseGainNow, std::memory_order_relaxed);
    viz.beatPhase.store ((float) (clock.ppq - std::floor (clock.ppq)), std::memory_order_relaxed);
    viz.bpm.store ((float) clock.bpm, std::memory_order_relaxed);
    viz.lfo1.store (ctx.lfo[0], std::memory_order_relaxed);
    viz.lfo2.store (ctx.lfo[1], std::memory_order_relaxed);
    viz.patternStep.store (p.patMode != 0 ? vizPatStep : -1, std::memory_order_relaxed);
    viz.glitchStep.store (p.glitchOn ? (int) (((glitch.currentStep % kSteps) + kSteps) % kSteps) : -1, std::memory_order_relaxed);
    viz.glitchType.store (glitch.currentType, std::memory_order_relaxed);
    viz.outLevelL.store (outPeakL, std::memory_order_relaxed);
    viz.outLevelR.store (outPeakR, std::memory_order_relaxed);
    viz.limiterGR.store (limiter.currentGain(), std::memory_order_relaxed);
    outPeakL *= 0.93f; outPeakR *= 0.93f;
}

void Synth::renderVoices (int from, int to) noexcept
{
    if (to <= from) return;
    for (auto& v : voices)
    {
        if (! v.isActive()) continue;
        v.advanceBounce (to - from);
        v.render (busL + os * from, busR + os * from, os * (to - from), noiseRng);
        if (v.wantsRestart()) v.startPending (ctx, rng);
    }
}

void Synth::process (float* outL, float* outR, int n, const MidiEvent* midi, int numMidi,
                     const TransportInfo& transport, const AmParams& p) noexcept
{
    clock.beginBlock (transport);
    ctx.p = &p;
    ctx.samplesPerBeat = 1.0 / clock.ppqPerSample;

    if (firstBlock)
    {
        firstBlock = false;
        tiltXs.reset (p.tiltX); tiltYs.reset (p.tiltY);
        outGainS.reset (p.outGain);
        choWet = p.choOn ? p.choMix : 0.0f;
        dlyWet = p.dlyOn ? p.dlyMix : 0.0f;
        revWet = p.revOn ? p.revMix : 0.0f;
        pulseDepth = p.pulseOn ? p.pulseDepth : 0.0f;
        eqTilt = p.eqTilt * 6.0f;
        widthS = p.width;
        driveS = p.drive;
        lastPatMode = p.patMode;
        controlTick (p);
    }

    int done = 0, mi = 0;
    while (done < n)
    {
        const int m = std::min (n - done, kControlInterval - tickPhase);

        // pattern mode switched: drop everything the previous mode was holding
        if (p.patMode != lastPatMode)
        {
            lastPatMode = p.patMode;
            allNotesOff (false);
            patStepper.valid = false;
            // keys still held start sounding directly when the pattern is switched off
            if (p.patMode == (int) PatMode::off)
                for (int k = 0; k < 128; ++k) if (keyDown[k]) { chunkStart = 0; startNote (k, keyVel[k], false, p); }
        }

        // ---- gather this chunk's events, ordered by offset (note-offs first)
        Event ev[96];
        int ne = 0;
        auto push = [&] (Event e)
        {
            if (ne >= 96) return;
            int j = ne++;
            while (j > 0 && (ev[j - 1].offset > e.offset || (ev[j - 1].offset == e.offset && ev[j - 1].kind < e.kind && e.kind == 2)))
            { ev[j] = ev[j - 1]; --j; }
            ev[j] = e;
        };
        while (mi < numMidi && midi[mi].offset < done + m)
        {
            push ({ std::max (0, midi[mi].offset - done), 0, mi, 0.0f, 0 });
            ++mi;
        }
        if (p.patMode != (int) PatMode::off)
        {
            for (int i = 0; i < 8; ++i)
                if (patNotes[i].note >= 0 && patNotes[i].remaining < (double) m)
                    push ({ std::max (0, (int) patNotes[i].remaining), 2, i, 0.0f, 0 });
            patStepper.begin (clock.ppq, divisionBeats (p.patDivision), p.patSwing, clock.jumpCounter);
            int off = 0; int64_t step = 0;
            while (patStepper.pop (clock.ppq, clock.ppqPerSample, m, off, step))
                push ({ off, 1, 0, 0.0f, step });
        }

        for (int i = 0; i < kMaxVoices; ++i)
            if (voices[i].isActive() && voices[i].bounceArmed() && voices[i].bounceDue() < (double) m)
                push ({ std::max (0, (int) voices[i].bounceDue()), 3, i, 0.0f, 0 });

        // ---- render voices between events
        std::fill (busL, busL + os * m, 0.0f);
        std::fill (busR, busR + os * m, 0.0f);
        int pos = 0;
        for (int i = 0; i < ne; ++i)
        {
            renderVoices (pos, ev[i].offset);
            pos = std::max (pos, ev[i].offset);
            chunkStart = pos;
            if (ev[i].kind == 0) handleMidi (midi[ev[i].a], p);
            else if (ev[i].kind == 2)
            {
                auto& pn = patNotes[ev[i].a];
                if (pn.note >= 0 && pn.remaining < (double) m) { releaseNote (pn.note, p); pn.note = -1; }
            }
            else if (ev[i].kind == 3) voices[ev[i].a].bounceStrike (ctx);
            else patternStep (ev[i].step, p);
        }
        renderVoices (pos, m);
        for (auto& pn : patNotes) if (pn.note >= 0) pn.remaining -= (double) m;

        // ---- drive (still oversampled), then down to the base rate
        if (p.drive > 0.0f || driveS > 1.0e-4f)
        {
            for (int i = 0; i < os * m; ++i)
            {
                driveS += driveCoef * (p.drive - driveS);
                const float g = 1.0f + 7.0f * driveS;
                const float blend = std::min (1.0f, driveS * 5.0f);
                const float makeup = 1.0f / (1.0f + 2.2f * driveS);
                busL[i] += blend * (fastTanh (busL[i] * g) * makeup * g / (1.0f + 0.35f * (g - 1.0f)) - busL[i]);
                busR[i] += blend * (fastTanh (busR[i] * g) * makeup * g / (1.0f + 0.35f * (g - 1.0f)) - busR[i]);
            }
        }
        float* l = outL + done;
        float* r = outR + done;
        if (os == 2) { decL.process (busL, l, m); decR.process (busR, r, m); }
        else { std::copy (busL, busL + m, l); std::copy (busR, busR + m, r); }

        // DC blocker (8 Hz): asymmetric shapes through the folder and the drive leave an offset
        for (int i = 0; i < m; ++i)
        {
            const float xl = l[i], xr = r[i];
            dcL = xl - dcXl + dcR1 * dcL; dcXl = xl; l[i] = dcL;
            dcR = xr - dcXr + dcR1 * dcR; dcXr = xr; r[i] = dcR;
        }

        // ---- glitch lane and effects
        glitch.process (l, r, m, clock, p);

        const float tauFx = 0.03f;
        chunkSmooth (choWet, p.choOn ? p.choMix : 0.0f, m, tauFx, srf);
        chunkSmooth (dlyWet, p.dlyOn ? p.dlyMix : 0.0f, m, tauFx, srf);
        chunkSmooth (revWet, p.revOn ? p.revMix : 0.0f, m, tauFx, srf);
        chunkSmooth (pulseDepth, p.pulseOn ? p.pulseDepth : 0.0f, m, tauFx, srf);
        chunkSmooth (eqTilt, p.eqTilt * 6.0f, m, tauFx, srf);
        chunkSmooth (widthS, p.width, m, tauFx, srf);

        chorus.process (l, r, m, choWet, p.choRate, p.choDepth);
        delay.process (l, r, m, dlyWet, (float) (divisionBeats (p.dlyDivision) / clock.ppqPerSample), p.dlyFeedback, p.dlyTone, p.dlyWidth);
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

} // namespace am
