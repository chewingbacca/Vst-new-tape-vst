// Pulse (tempo-locked volume shaper), tilt EQ, stereo width, soft limiter.
#pragma once
#include "Util.h"

namespace qs
{
/// Sidechain-style duck curve over one cycle. phase in [0,1), 0 = on the beat.
/// The dive is centred just before the beat so the gain is already down when the beat lands.
inline float pulseCurve (float phase, float depth, float shape, float attackFrac, float leadFrac) noexcept
{
    float p = phase + attackFrac + leadFrac;
    if (p >= 1.0f) p -= 1.0f;
    if (p < attackFrac)
        return 1.0f - depth * smoothstep (p / attackFrac);
    const float q = (p - attackFrac) / (1.0f - attackFrac);
    // shape 0: slow, late recovery (deep pump). shape 1: quick recovery (tight duck).
    const float gamma = lerp (0.8f, 9.0f, shape * shape);
    const float hold = lerp (0.12f, 0.0f, shape);
    const float x = clampv ((q - hold) / (1.0f - hold), 0.0f, 1.0f);
    // leave room at the end of the cycle so the next dive starts from (almost) full level
    return 1.0f - depth * std::pow (1.0f - x, gamma);
}

class Pulse
{
public:
    void prepare (float sampleRate) noexcept { sr = sampleRate; smooth.setTime (0.0015f, sr); smooth.reset (1.0f); depthRamp.reset (0.0f); }
    void reset() noexcept { smooth.reset (1.0f); depthRamp.reset (0.0f); }

    /// In-place gain. ppq0: position of the first sample. Returns the last gain (for the UI).
    float process (float* l, float* r, int n, double ppq0, double ppqPerSample, double divBeats,
                   float depthTarget, float shape) noexcept
    {
        depthRamp.begin (depthTarget, n);
        if (depthTarget <= 0.0f && depthRamp.y <= 1.0e-5f && std::abs (smooth.y - 1.0f) < 1.0e-4f)
        {
            depthRamp.reset (0.0f);
            smooth.reset (1.0f);
            return 1.0f;
        }
        const double inv = 1.0 / divBeats;
        const float periodSamples = (float) (divBeats / ppqPerSample);
        const float attackFrac = clampv (0.005f * sr / periodSamples, 0.002f, 0.25f);
        const float leadFrac = clampv (0.003f * sr / periodSamples, 0.0f, 0.1f);   // covers the smoother's lag
        float g = 1.0f;
        for (int i = 0; i < n; ++i)
        {
            const double x = (ppq0 + ppqPerSample * (double) i) * inv;
            const float phase = (float) (x - std::floor (x));
            g = smooth.next (pulseCurve (phase, depthRamp.next(), shape, attackFrac, leadFrac));
            l[i] *= g;
            r[i] *= g;
        }
        return g;
    }

private:
    float sr = 48000.0f;
    Smooth smooth;
    Ramp depthRamp;
};

/// First-order tilt around ~900 Hz: positive tilts bright.
class TiltEQ
{
public:
    void prepare (float sampleRate) noexcept
    {
        sr = sampleRate;
        lp[0].setCutoff (900.0f, sr); lp[1].setCutoff (900.0f, sr);
        reset();
    }
    void reset() noexcept { lp[0].reset(); lp[1].reset(); lo.reset (1.0f); hi.reset (1.0f); }
    void process (float* l, float* r, int n, float tiltDb) noexcept
    {
        // asymmetric so that tilting does not read as a volume change: the highs move the
        // full amount, the lows counter-move by a half (brighter) or a quarter (darker)
        lo.begin (dbToGain (tiltDb > 0.0f ? -0.5f * tiltDb : -0.25f * tiltDb), n);
        hi.begin (dbToGain (tiltDb), n);
        for (int i = 0; i < n; ++i)
        {
            const float gl = lo.next(), gh = hi.next();
            const float a = lp[0].process (l[i]), b = lp[1].process (r[i]);
            l[i] = a * gl + (l[i] - a) * gh;
            r[i] = b * gl + (r[i] - b) * gh;
        }
    }

private:
    float sr = 48000.0f;
    OnePoleLP lp[2];
    Ramp lo, hi;
};

/// Linear up to `knee`, then saturates smoothly towards `ceiling`.
inline float kneeClip (float x, float knee, float ceiling) noexcept
{
    const float ax = std::abs (x);
    if (ax <= knee) return x;
    const float range = ceiling - knee;
    const float y = knee + range * fastTanh ((ax - knee) / range);
    return x < 0.0f ? -y : y;
}

/// Peak limiter with fast attack, plus a soft-knee clip that guarantees |out| <= ceiling.
class Limiter
{
public:
    void prepare (float sampleRate) noexcept
    {
        att = 1.0f - std::exp (-1.0f / (0.00015f * sampleRate));
        rel = 1.0f - std::exp (-1.0f / (0.12f * sampleRate));
        gain = 1.0f;
    }
    void reset() noexcept { gain = 1.0f; lastMin = 1.0f; }
    float currentGain() const noexcept { return gain; }

    void process (float* l, float* r, int n, bool enabled) noexcept
    {
        constexpr float thresh = 0.93f;   // about -0.6 dBFS: anything below passes untouched
        constexpr float ceiling = 0.995f;
        float minGain = 1.0f;
        for (int i = 0; i < n; ++i)
        {
            float a = sanitize (l[i]), b = sanitize (r[i]);
            if (enabled)
            {
                const float peak = std::max (std::abs (a), std::abs (b));
                const float want = peak > thresh ? thresh / peak : 1.0f;
                gain += (want < gain ? att : rel) * (want - gain);
                a *= gain;
                b *= gain;
                // soft knee into the ceiling for whatever the envelope let through
                a = kneeClip (a, thresh + 0.015f, ceiling);
                b = kneeClip (b, thresh + 0.015f, ceiling);
                minGain = std::min (minGain, gain);
            }
            else
            {
                a = clampv (a, -4.0f, 4.0f);
                b = clampv (b, -4.0f, 4.0f);
            }
            l[i] = a;
            r[i] = b;
        }
        lastMin = minGain;
    }
    float lastMin = 1.0f;

private:
    float att = 1.0f, rel = 0.001f, gain = 1.0f;
};

} // namespace qs
