// One grain layer: sample-accurate scheduler plus the split / roll / bounce behaviours.
#pragma once
#include "CaptureBuffer.h"
#include "Clock.h"
#include "EngineParams.h"
#include "Grain.h"
#include "Scale.h"
#include "Viz.h"

namespace qs
{
struct PingEvent
{
    float semis = 0.0f;
    float amp = 0.0f;
    int offset = 0;
};

/// Ground-truth record of a spawned grain, used by the offline tests.
struct GrainLogEvent
{
    int64_t sample = 0;     // engine sample clock at grain onset
    int stream = 0;
    int flags = 0;          // bit0 bounce, bit1 split droplet, bit2 reverse
    float pitchStart = 0.0f, pitchEnd = 0.0f; // semitones
    float lengthSec = 0.0f;
    float pan = 0.0f;
    float gain = 0.0f;
    float delaySec = 0.0f;  // how far behind the write head the slice starts
};

struct StreamContext
{
    const CaptureBuffer* cap = nullptr;
    GrainPool* pool = nullptr;
    float sr = 48000.0f;
    int scale = 1;
    const ChordTones* chord = nullptr;
    float tiltPosSec = 0.0f, tiltPitch = 0.0f, tiltPan = 0.0f;
    double ppq0 = 0.0, ppqPerSample = 0.0;
    uint32_t jump = 0;
    int64_t now = 0;            // engine sample clock at chunk start
    int64_t head0 = 0;          // capture write head at chunk start
    bool headMoving = true;     // false while the buffer is frozen
    float rateModMax = 1.0f;    // head-room for wobble when keeping clear of the write head
    VizState* viz = nullptr;
    PingEvent* pings = nullptr;
    int* numPings = nullptr;
    int maxPings = 0;
    std::vector<GrainLogEvent>* log = nullptr;
};

/// Split/merge envelope over one cycle: burst apart, hold, glide together, rest.
inline float splitEnvelope (float phase) noexcept
{
    if (phase < 0.07f)
    {
        const float x = phase * (1.0f / 0.07f);
        const float inv = 1.0f - x;
        return 1.0f - inv * inv * inv;          // fast ease-out: droplets fly apart
    }
    if (phase < 0.50f) return 1.0f;
    if (phase < 0.90f) return 1.0f - smoothstep ((phase - 0.50f) * (1.0f / 0.40f)); // glide back together
    return 0.0f;
}

inline float glideCurveValue (float u, float curve) noexcept
{
    const float v = 1.0f - u;
    const float a4 = u * u * u * u;
    const float b4 = 1.0f - v * v * v * v;
    return u + std::max (0.0f, curve) * (a4 - u) + std::max (0.0f, -curve) * (b4 - u);
}

class GrainStream
{
public:
    void prepare (int streamIndex, float sampleRate) noexcept
    {
        index = streamIndex;
        sr = sampleRate;
        salt = 0x51ED270Bu * (uint32_t) (streamIndex + 1);
        reset();
    }

    void reset() noexcept
    {
        rng.seed (0xC0FFEEu + 7919u * (uint32_t) index);
        stepper.valid = false;
        freeValid = false;
        nextFree = 0;
        lastInterval = 0.0f;
        arpCounter = 0;
        glideActive = false;
        hasPrev = false;
        for (auto& c : chains) c.active = false;
        splitNow = 0.0f;
    }

    float splitNow = 0.0f;

    void process (const StreamContext& c, const StreamParams& p, int n) noexcept
    {
        if (! p.on)
        {
            stepper.valid = false;
            freeValid = false;
            hasPrev = false;
            for (auto& ch : chains) ch.active = false;
            splitNow = 0.0f;
            return;
        }

        if (p.splitAmount > 0.001f)
        {
            const double x = c.ppq0 / periodBeats (p.splitRate);
            splitNow = splitEnvelope ((float) (x - std::floor (x)));
        }
        else
            splitNow = 0.0f;

        // --- bounce repeats that fall inside this chunk
        for (auto& ch : chains)
        {
            while (ch.active && ch.nextTime < c.now + n)
            {
                const int off = (int) std::max<int64_t> (0, ch.nextTime - c.now);
                spawnBounce (c, ch, off);
            }
        }

        // --- primary triggers
        if (p.sync)
        {
            const double D = divisionBeats (p.division);
            stepper.begin (c.ppq0, D, (double) p.swing, c.jump);
            int off;
            int64_t step;
            while (stepper.pop (c.ppq0, c.ppqPerSample, n, off, step))
            {
                if (hashUni (hashKey (step, salt ^ 0xA5A5u)) < p.prob)
                    trigger (c, p, off, step, true, (float) (D / c.ppqPerSample));
            }
            freeValid = false;
        }
        else
        {
            stepper.valid = false;
            // Triggers are scheduled on the absolute sample clock, so the pattern does not
            // depend on how the host slices its buffers.
            const float interval = sr / clampv (p.density, 0.05f, 400.0f);
            if (! freeValid) { nextFree = c.now; freeValid = true; }
            if (interval < lastInterval * 0.99f)                                   // follow a density increase promptly
                nextFree = std::min (nextFree, c.now + (int64_t) interval);
            lastInterval = interval;
            while (nextFree < c.now + n)
            {
                const int off = (int) std::max<int64_t> (0, nextFree - c.now);
                if (rng.uni() < p.prob)
                    trigger (c, p, off, arpCounter, false, interval);
                ++arpCounter;
                const float e = clampv (-std::log (std::max (1.0e-6f, rng.uni())), 0.08f, 3.0f);
                nextFree += std::max<int64_t> (1, (int64_t) (interval * lerp (1.0f, e, p.jitter)));
            }
        }
    }

private:
    struct BounceChain
    {
        bool active = false;
        int64_t nextTime = 0;
        float interval = 0.0f, ratio = 1.0f, gainMul = 1.0f;
        int remaining = 0;
        GrainSpec spec;
        float pitch = 0.0f;
        int baseLength = 0;
    };

    static float fanPos (int i, int n) noexcept { return n <= 1 ? 0.0f : -1.0f + 2.0f * (float) i / (float) (n - 1); }

    float choosePitch (const StreamContext& c, const StreamParams& p, float base, Rng& r, int64_t step) const noexcept
    {
        const auto mode = (PitchMode) clampv (p.pitchMode, 0, (int) PitchMode::count - 1);
        switch (mode)
        {
            case PitchMode::free:
                return base + p.scatter * r.bi();
            case PitchMode::scale:
                return quantizeToScale (base + p.scatter * r.bi(), c.scale);
            case PitchMode::chord:
            {
                float tones[40];
                const int nt = c.chord->inRange (base - p.scatter, base + p.scatter, tones, 40);
                if (nt == 0) return c.chord->nearest (base);
                return tones[std::min (nt - 1, (int) (r.uni() * (float) nt))];
            }
            default:
            {
                float tones[40];
                const float range = std::max (11.5f, p.scatter);
                const int nt = c.chord->inRange (base - 0.5f, base + range, tones, 40);
                if (nt == 0) return c.chord->nearest (base);
                int64_t k = 0;
                if (mode == PitchMode::arpUp) k = ((step % nt) + nt) % nt;
                else if (mode == PitchMode::arpDown) k = nt - 1 - (((step % nt) + nt) % nt);
                else if (mode == PitchMode::arpUpDown)
                {
                    const int per = std::max (1, 2 * nt - 2);
                    const int64_t m = ((step % per) + per) % per;
                    k = m < nt ? m : per - m;
                }
                else k = std::min (nt - 1, (int) (r.uni() * (float) nt));
                return tones[k];
            }
        }
    }

    float quantizeOffset (const StreamContext& c, const StreamParams& p, float off) const noexcept
    {
        const auto mode = (PitchMode) p.pitchMode;
        if (mode == PitchMode::free) return off;
        if (mode == PitchMode::scale) return quantizeToScale (off, c.scale);
        return c.chord->nearest (off);
    }

    float glideNow (int64_t t) const noexcept
    {
        if (! glideActive) return glideTarget;
        const float x = (float) (t - glideT0) / glideDur;
        if (x >= 1.0f) return glideTarget;
        return glideTarget + (glideStart - glideTarget) * glideCurveValue (1.0f - x, glideCurve);
    }

    /// Keep the read range inside valid, already-written audio. Returns false if impossible.
    static bool place (const StreamContext& c, int64_t headAt, double& start, float len, float rmax, bool reverse) noexcept
    {
        const double guard = 8.0;
        const double span = (double) len * (double) rmax + 4.0;
        const double size = (double) c.cap->getSize();
        const double adv = c.headMoving ? (double) len : 0.0;
        double lo, hi;
        if (! reverse)
        {
            hi = (double) headAt - guard - (c.headMoving ? std::max (0.0, span - (double) len) : span);
            lo = (double) headAt - size + guard + (double) len + adv;
        }
        else
        {
            hi = (double) headAt - guard;
            lo = (double) headAt - size + guard + span + (double) len + adv;
        }
        if (lo > hi) return false;
        start = clampv (start, lo, hi);
        return true;
    }

    void emit (const StreamContext& c, const GrainSpec& s, float pitchStart, float pitchEnd, int flags, float delaySec) noexcept
    {
        const int lev = s.level;
        if (! c.pool->start (s, c.cap->channel (lev, 0), c.cap->channel (lev, 1), c.cap->getMask()))
            return;
        if (c.viz != nullptr)
        {
            GrainEvent e;
            e.stream = (uint8_t) index;
            e.flags = (uint8_t) flags;
            e.pitch = pitchEnd;
            e.pan = s.panEnd;
            e.gain = s.gain;
            e.lengthSec = (float) s.length / sr;
            e.position = clampv (delaySec / c.cap->seconds(), 0.0f, 1.0f);
            c.viz->events.push (e);
        }
        if (c.log != nullptr && c.log->size() < c.log->capacity())
            c.log->push_back ({ c.now + s.delay, index, flags, pitchStart, pitchEnd, (float) s.length / sr, s.panEnd, s.gain, delaySec });
        if (c.pings != nullptr && *c.numPings < c.maxPings)
            c.pings[(*c.numPings)++] = { pitchEnd, s.gain, s.delay };
    }

    void trigger (const StreamContext& c, const StreamParams& p, int offset, int64_t step, bool synced, float intervalSamples) noexcept
    {
        Rng local;
        if (synced) local.seed (hash32 (hashKey (step, salt)));
        Rng& r = synced ? local : rng;

        const float len = clampv (p.sizeMs * 0.001f * sr, 16.0f, sr);
        const int64_t tAbs = c.now + offset;
        const double tPpq = c.ppq0 + c.ppqPerSample * (double) offset;

        // ---- pitch
        const float semis = clampv (choosePitch (c, p, p.pitch + c.tiltPitch, r, step), -36.0f, 36.0f);
        const float rT = semisToRatio (semis);

        // ---- roll (portamento from wherever the stream's pitch currently is)
        const float glideSamples = p.glideMs * 0.001f * sr;
        const bool rollOn = glideSamples >= 8.0f && hasPrev;
        const float rollStart = rollOn ? glideNow (tAbs) : rT;
        glideActive = glideSamples >= 8.0f;
        glideStart = rollStart;
        glideTarget = rT;
        glideT0 = tAbs;
        glideDur = std::max (8.0f, glideSamples);
        glideCurve = p.glideCurve;
        hasPrev = true;

        // ---- split state at the start and end of this grain's life
        float s0 = 0.0f, s1 = 0.0f;
        if (p.splitAmount > 0.001f)
        {
            const double P = periodBeats (p.splitRate);
            const double x0 = tPpq / P, x1 = (tPpq + c.ppqPerSample * (double) len) / P;
            s0 = splitEnvelope ((float) (x0 - std::floor (x0)));
            s1 = splitEnvelope ((float) (x1 - std::floor (x1)));
        }
        const int numDroplets = (s0 > 0.002f || s1 > 0.002f) ? clampv (p.splitVoices, 2, 6) : 1;
        const float sAvg = 0.5f * (s0 + s1);

        // ---- shared per-trigger values
        const bool reverse = r.uni() < p.reverse;
        const float panBase = r.bi() * p.spread + c.tiltPan;
        const float posJitter = r.bi() * p.spray * p.spray * 2.0f;
        const float overlap = std::min ((float) GrainPool::kMaxPerStream, len / std::max (1.0f, intervalSamples));
        const float norm = 1.0f / std::sqrt (std::max (1.0f, overlap));

        GrainSpec spec;
        spec.stream = index;
        spec.length = (int) len;
        spec.reverse = reverse;
        spec.delay = offset;
        const float sh = clampv (p.shape, 0.0f, 1.0f);
        if (sh <= 0.5f)
        {
            spec.attackFrac = spec.releaseFrac = lerp (0.5f, 0.04f, sh * 2.0f);
            spec.pluck = 0.0f;
        }
        else
        {
            const float t = (sh - 0.5f) * 2.0f;
            spec.attackFrac = lerp (0.04f, 0.0f, t);
            spec.releaseFrac = lerp (0.04f, 0.25f, t);
            spec.pluck = t;
        }
        spec.minFadeSamples = sr * lerp (0.0015f, 0.0001f, sh);
        const float makeup = windowMakeup (spec.attackFrac, spec.releaseFrac, spec.pluck);
        const float dropletGain = numDroplets > 1
            ? lerp (1.0f / (float) numDroplets, 1.0f / std::sqrt ((float) numDroplets), sAvg) : 1.0f;
        const float bubbleSemis = -p.bubble * 12.0f;
        const int64_t headAt = c.head0 + (c.headMoving ? offset : 0);

        for (int i = 0; i < numDroplets; ++i)
        {
            float offSemis = 0.0f, panFan = 0.0f;
            if (numDroplets > 1)
            {
                const float f = fanPos (i, numDroplets);
                offSemis = quantizeOffset (c, p, f * p.splitAmount * 12.0f);
                panFan = ((i & 1) ? 1.0f : -1.0f) * std::max (std::abs (f), 0.35f) * std::sqrt (p.splitAmount);
                if (std::abs (f) < 1.0e-3f) panFan = 0.0f;
            }
            float rs = rollStart * semisToRatio (offSemis * s0 + bubbleSemis);
            float rt = rT * semisToRatio (offSemis * s1);
            rs = clampv (rs, 0.125f, 8.0f);
            rt = clampv (rt, 0.125f, 8.0f);

            spec.glideSamples = 0.0f;
            spec.glideCurve = 0.0f;
            if (numDroplets > 1 && std::abs (s1 - s0) > 1.0e-3f && offSemis != 0.0f)
            {
                spec.glideSamples = len;                 // follow the split envelope over the grain
            }
            else if (rollOn && std::abs (rollStart - rT) > 1.0e-5f)
            {
                spec.glideSamples = glideDur;
                spec.glideCurve = p.glideCurve;
            }
            else if (std::abs (bubbleSemis) > 0.01f)
            {
                spec.glideSamples = std::max (16.0f, len * 0.4f);
                spec.glideCurve = 1.0f;                  // quick "bloop" that settles
            }
            else
                rs = rt;
            spec.rateStart = rs;
            spec.rateTarget = rt;

            const float rmax = std::max (rs, rt) * c.rateModMax;
            spec.level = c.cap->levelForRatio (rmax);

            const float delaySec = std::max (0.0f, p.position + c.tiltPosSec + posJitter + (float) i * sAvg * 0.004f);
            double start = (double) headAt - (double) delaySec * (double) sr;
            if (reverse) start += (double) len * (double) rt;
            if (! place (c, headAt, start, len, rmax, reverse)) continue;

            spec.start = start;
            spec.panStart = clampv (panBase + panFan * s0, -1.0f, 1.0f);
            spec.panEnd = clampv (panBase + panFan * s1, -1.0f, 1.0f);
            spec.gain = norm * makeup * dropletGain;

            const int flags = (numDroplets > 1 ? 2 : 0) | (reverse ? 4 : 0);
            emit (c, spec, ratioToSemis (rs), ratioToSemis (rt), flags, (float) (((double) headAt - start) / (double) sr));

            // ---- bounce: the first droplet may start a chain of repeats of the same slice
            if (i == 0 && p.bounceProb > 0.0f && r.uni() < p.bounceProb)
                startBounce (p, spec, tAbs, intervalSamples, ratioToSemis (rt));
        }
    }

    void startBounce (const StreamParams& p, const GrainSpec& spec, int64_t tAbs, float intervalSamples, float pitch) noexcept
    {
        BounceChain* ch = nullptr;
        for (auto& c : chains)
            if (! c.active) { ch = &c; break; }
        if (ch == nullptr) return;

        const int count = clampv (p.bounceCount, 1, 24);
        const float ratio = std::exp2 (-0.6f * clampv (p.bounceAccel, -1.0f, 1.0f)); // <1 accelerates
        // The whole chain fits inside one trigger interval, so bounces stay locked to the grid:
        // first * (1 + r + r^2 + ...) = interval.
        const float base = clampv (intervalSamples, 0.03f * sr, 2.0f * sr) * 0.96f;
        const float sum = std::abs (ratio - 1.0f) < 1.0e-3f ? (float) count
                                                            : (1.0f - std::pow (ratio, (float) count)) / (1.0f - ratio);
        const float first = base / sum;
        ch->active = true;
        ch->interval = first;
        ch->ratio = ratio;
        ch->gainMul = clampv (p.bounceDecay, 0.1f, 0.98f);
        ch->remaining = count;
        ch->spec = spec;
        ch->spec.rateStart = spec.rateTarget;   // repeats sit on the settled pitch
        ch->spec.glideSamples = 0.0f;
        ch->spec.panStart = spec.panEnd;
        ch->spec.gain = spec.gain * ch->gainMul;
        ch->baseLength = spec.length;
        ch->pitch = pitch;
        ch->nextTime = tAbs + (int64_t) first;
    }

    void spawnBounce (const StreamContext& c, BounceChain& ch, int offset) noexcept
    {
        GrainSpec s = ch.spec;
        s.delay = offset;
        // Each bounce is no longer than the gap to the next one, so repeats stay distinct.
        const float nextInterval = ch.interval * ch.ratio;
        s.length = (int) clampv (std::min ((float) ch.baseLength, nextInterval * 1.25f), 0.002f * sr, sr);

        const int64_t headAt = c.head0 + (c.headMoving ? offset : 0);
        const float len = (float) s.length;
        const float rmax = s.rateTarget * c.rateModMax;
        double start = s.start;
        const bool ok = place (c, headAt, start, len, rmax, s.reverse) && std::abs (start - s.start) < 1.0;
        if (ok)
            emit (c, s, ch.pitch, ch.pitch, 1 | (s.reverse ? 4 : 0), (float) (((double) headAt - s.start) / (double) sr));

        ch.spec.gain *= ch.gainMul;
        ch.interval = nextInterval;
        ch.nextTime += (int64_t) std::max (1.0f, ch.interval);
        if (! ok || --ch.remaining <= 0 || ch.interval < 0.002f * sr || ch.spec.gain < 1.0e-3f)
            ch.active = false;
    }

    int index = 0;
    float sr = 48000.0f;
    uint32_t salt = 0;
    Rng rng;
    GridStepper stepper;
    int64_t nextFree = 0;
    float lastInterval = 0.0f;
    bool freeValid = false;
    int64_t arpCounter = 0;

    bool glideActive = false, hasPrev = false;
    float glideStart = 1.0f, glideTarget = 1.0f, glideDur = 1.0f, glideCurve = 0.0f;
    int64_t glideT0 = 0;

    std::array<BounceChain, 8> chains {};
};

} // namespace qs
