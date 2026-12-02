// Grain voice, pool and block renderer.
#pragma once
#include "Util.h"

namespace qs
{
struct Grain
{
    bool active = false;
    uint8_t stream = 0;
    const float* srcL = nullptr;
    const float* srcR = nullptr;
    int mask = 0;
    double pos = 0.0;          // absolute read position in the capture buffer
    float rateT = 1.0f;        // target rate (signed: negative plays backwards)
    float rateD = 0.0f;        // start - target, scaled by the glide coefficient
    float u = 0.0f, du = 0.0f; // glide phase: 1 -> 0
    float kPos = 0.0f, kNeg = 0.0f; // glide curve blend
    int age = 0, length = 0;
    int delay = 0;             // samples until the grain starts
    float invA = 1.0f, invR = 1.0f, invLen = 1.0f, pluck = 0.0f;
    float gL = 1.0f, gR = 1.0f, dgL = 0.0f, dgR = 0.0f;
};

struct GrainSpec
{
    int stream = 0;
    int level = 0;             // capture-buffer band-limited copy
    double start = 0.0;        // absolute start position
    float rateStart = 1.0f, rateTarget = 1.0f; // unsigned ratios
    bool reverse = false;
    float glideSamples = 0.0f; // 0 = no glide
    float glideCurve = 0.0f;   // -1..1
    int length = 1;
    float attackFrac = 0.5f, releaseFrac = 0.5f, pluck = 0.0f;
    float minFadeSamples = 8.0f;
    float gain = 1.0f;
    float panStart = 0.0f, panEnd = 0.0f;
    int delay = 0;
};

inline void panGains (float pan, float& l, float& r) noexcept
{
    const float th = (clampv (pan, -1.0f, 1.0f) + 1.0f) * (kPi * 0.25f);
    l = 1.41421356f * std::cos (th);
    r = 1.41421356f * std::sin (th);
}

/// RMS-style make-up so that window shape is not a volume control (1.0 for a Hann-like window).
inline float windowMakeup (float attackFrac, float releaseFrac, float pluck) noexcept
{
    const float fades = clampv (attackFrac + releaseFrac, 0.0f, 1.0f);
    float ms = (1.0f - fades) + fades * 0.3714f;
    ms = lerp (ms, ms * 0.17f, pluck);
    return clampv (std::sqrt (0.3714f / ms), 0.6f, 1.8f);
}

class GrainPool
{
public:
    static constexpr int kMaxGrains = 192;
    static constexpr int kMaxPerStream = 56;

    void reset() noexcept
    {
        for (auto& g : grains) g.active = false;
        for (auto& c : perStream) c = 0;
        numActive = 0;
        dropped = 0;
        scan = 0;
    }

    int activeCount() const noexcept { return numActive; }
    int streamCount (int s) const noexcept { return perStream[s]; }

    /// Start a grain. Returns false (and plays nothing) if no voice is free.
    bool start (const GrainSpec& s, const float* srcL, const float* srcR, int mask) noexcept
    {
        if (numActive >= kMaxGrains || perStream[s.stream] >= kMaxPerStream) { ++dropped; return false; }
        Grain* g = nullptr;
        for (int i = 0; i < kMaxGrains; ++i)
        {
            scan = (scan + 1) % kMaxGrains;
            if (! grains[(size_t) scan].active) { g = &grains[(size_t) scan]; break; }
        }
        if (g == nullptr) { ++dropped; return false; }

        const float len = (float) std::max (4, s.length);
        g->active = true;
        g->stream = (uint8_t) s.stream;
        g->srcL = srcL;
        g->srcR = srcR;
        g->mask = mask;
        g->pos = s.start;
        const float dir = s.reverse ? -1.0f : 1.0f;
        g->rateT = dir * s.rateTarget;
        if (s.glideSamples >= 1.0f && s.rateStart != s.rateTarget)
        {
            g->rateD = dir * (s.rateStart - s.rateTarget);
            g->u = 1.0f;
            g->du = 1.0f / s.glideSamples;
            g->kPos = std::max (0.0f, s.glideCurve);
            g->kNeg = std::max (0.0f, -s.glideCurve);
        }
        else
        {
            g->rateD = 0.0f; g->u = 0.0f; g->du = 0.0f; g->kPos = g->kNeg = 0.0f;
        }
        g->age = 0;
        g->length = (int) len;
        g->delay = std::max (0, s.delay);
        const float a = std::max (s.minFadeSamples, s.attackFrac * len);
        const float r = std::max (s.minFadeSamples, s.releaseFrac * len);
        g->invA = 1.0f / std::min (a, len * 0.5f);
        g->invR = 1.0f / std::min (r, len * 0.5f);
        g->invLen = 1.0f / len;
        g->pluck = s.pluck;
        float l0, r0, l1, r1;
        panGains (s.panStart, l0, r0);
        panGains (s.panEnd, l1, r1);
        g->gL = l0 * s.gain;
        g->gR = r0 * s.gain;
        g->dgL = (l1 - l0) * s.gain / len;
        g->dgR = (r1 - r0) * s.gain / len;
        ++numActive;
        ++perStream[s.stream];
        return true;
    }

    /// Render all grains of every stream into per-stream stereo buses (accumulating).
    /// rateMod0/1: global read-rate multiplier at the start and end of the chunk (wobble).
    void render (float* const* busL, float* const* busR, int n, float rateMod0, float rateMod1) noexcept
    {
        if (numActive == 0) return;
        const float rmStep = (rateMod1 - rateMod0) / (float) std::max (1, n);
        for (auto& g : grains)
        {
            if (! g.active) continue;
            int i = 0;
            if (g.delay > 0)
            {
                if (g.delay >= n) { g.delay -= n; continue; }
                i = g.delay;
                g.delay = 0;
            }
            const int count = std::min (n - i, g.length - g.age);
            float* oL = busL[g.stream] + i;
            float* oR = busR[g.stream] + i;
            const float* sL = g.srcL;
            const float* sR = g.srcR;
            const int mask = g.mask;
            double pos = g.pos;
            float u = g.u, gL = g.gL, gR = g.gR;
            float age = (float) g.age + 0.5f;
            const float lenF = (float) g.length;
            float rm = rateMod0 + rmStep * (float) i;
            const bool gliding = u > 0.0f;

            for (int k = 0; k < count; ++k)
            {
                const int64_t ip = (int64_t) pos;
                const float fr = (float) (pos - (double) ip);
                const int i0 = (int) (ip & mask);
                const int im = (i0 - 1) & mask, i1 = (i0 + 1) & mask, i2 = (i0 + 2) & mask;
                const float l = hermite4 (sL[im], sL[i0], sL[i1], sL[i2], fr);
                const float r = hermite4 (sR[im], sR[i0], sR[i1], sR[i2], fr);

                const float xa = std::min (1.0f, age * g.invA);
                const float xr = std::min (1.0f, (lenF - age) * g.invR);
                const float q = 1.0f - age * g.invLen;
                const float q2 = q * q;
                const float w = smoothstep (xa) * smoothstep (xr) * (1.0f + g.pluck * (q2 * q2 - 1.0f));

                oL[k] += l * w * gL;
                oR[k] += r * w * gR;

                float rate = g.rateT;
                if (gliding)
                {
                    const float v = 1.0f - u;
                    const float a4 = u * u * u * u;
                    const float b4 = 1.0f - v * v * v * v;
                    const float c = u + g.kPos * (a4 - u) + g.kNeg * (b4 - u);
                    rate += g.rateD * c;
                    u = std::max (0.0f, u - g.du);
                }
                pos += (double) (rate * rm);
                rm += rmStep;
                gL += g.dgL;
                gR += g.dgR;
                age += 1.0f;
            }
            g.pos = pos;
            g.u = u;
            g.gL = gL;
            g.gR = gR;
            g.age += count;
            if (g.age >= g.length)
            {
                g.active = false;
                --numActive;
                --perStream[g.stream];
            }
        }
    }

    int dropped = 0;

private:
    std::array<Grain, kMaxGrains> grains {};
    int perStream[kNumStreams] {};
    int numActive = 0;
    int scan = 0;
};

} // namespace qs
