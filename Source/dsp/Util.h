// Quicksilver DSP utilities. Pure C++20, no framework dependencies.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace qs
{
inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kTwoPi = 6.28318530717958647692f;
inline constexpr double kTwoPiD = 6.28318530717958647692;

inline constexpr int kNumStreams = 4;
inline constexpr int kControlInterval = 32; // samples per control tick / max chunk

template <typename T>
inline T clampv (T x, T lo, T hi) noexcept { return x < lo ? lo : (x > hi ? hi : x); }
inline float lerp (float a, float b, float t) noexcept { return a + (b - a) * t; }
inline float smoothstep (float x) noexcept { return x * x * (3.0f - 2.0f * x); }
inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) noexcept { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
inline float semisToRatio (float semis) noexcept { return std::exp2 (semis * (1.0f / 12.0f)); }
inline float ratioToSemis (float ratio) noexcept { return 12.0f * std::log2 (std::max (ratio, 1.0e-6f)); }
inline float midiToHz (float note) noexcept { return 440.0f * std::exp2 ((note - 69.0f) * (1.0f / 12.0f)); }

inline int nextPow2 (int x) noexcept
{
    int p = 1;
    while (p < x) p <<= 1;
    return p;
}

/// Bounded soft saturator: linear near zero, asymptotically +-1. |softSat(x)| < 1.
inline float softSat (float x) noexcept { return x / (1.0f + std::abs (x)); }

/// Cubic soft clipper: unity gain for small signals, hard ceiling at +-1 for |x| >= 1.5.
inline float softClipCubic (float x) noexcept
{
    const float a = clampv (x * (1.0f / 1.5f), -1.0f, 1.0f);
    return 1.5f * (a - a * a * a * (1.0f / 3.0f));
}

/// Fast tanh approximation (Pade), accurate to ~1e-3 for |x| < 4, clamped beyond.
inline float fastTanh (float x) noexcept
{
    x = clampv (x, -4.0f, 4.0f);
    const float x2 = x * x;
    return clampv (x * (27.0f + x2) / (27.0f + 9.0f * x2), -1.0f, 1.0f);
}

/// 4-point, 3rd-order Hermite (Catmull-Rom) interpolation. t in [0,1) between y0 and y1.
inline float hermite4 (float ym1, float y0, float y1, float y2, float t) noexcept
{
    const float c0 = y0;
    const float c1 = 0.5f * (y1 - ym1);
    const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
    const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
    return ((c3 * t + c2) * t + c1) * t + c0;
}

//==============================================================================
/// Small, fast PRNG (xorshift32). One instance per owner; audio-thread only.
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    void seed (uint32_t v) noexcept { s = v ? v : 0x9E3779B9u; }
    uint32_t nextU32() noexcept
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    /// uniform in [0, 1)
    float uni() noexcept { return (float) (nextU32() >> 8) * (1.0f / 16777216.0f); }
    /// uniform in [-1, 1)
    float bi() noexcept { return uni() * 2.0f - 1.0f; }
};

/// Stateless integer hash (splitmix64 finaliser). Used for repeatable "random" per grid step.
inline uint32_t hash32 (uint64_t x) noexcept
{
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    x ^= x >> 31;
    return (uint32_t) (x >> 16);
}
inline float hashUni (uint64_t x) noexcept { return (float) (hash32 (x) >> 8) * (1.0f / 16777216.0f); }
inline uint64_t hashKey (int64_t step, uint32_t salt) noexcept { return ((uint64_t) step * 0x100000001B3ull) ^ ((uint64_t) salt << 32) ^ salt; }

//==============================================================================
/// One-pole parameter smoother (per-sample or per-tick).
struct Smooth
{
    float y = 0.0f, a = 1.0f;
    void setTime (float seconds, float rateHz) noexcept
    {
        a = seconds <= 0.0f ? 1.0f : 1.0f - std::exp (-1.0f / (seconds * rateHz));
    }
    void reset (float v) noexcept { y = v; }
    float next (float target) noexcept
    {
        y += a * (target - y);
        return y;
    }
};

/// Linear ramp across a chunk: call begin(target, n) then next() n times.
struct Ramp
{
    float y = 0.0f, d = 0.0f;
    void reset (float v) noexcept { y = v; d = 0.0f; }
    void begin (float target, int n) noexcept { d = n > 0 ? (target - y) / (float) n : 0.0f; if (n <= 0) y = target; }
    float next() noexcept { y += d; return y; }
};

//==============================================================================
struct OnePoleLP
{
    float z = 0.0f, a = 1.0f;
    void setCutoff (float hz, float sr) noexcept { a = 1.0f - std::exp (-kTwoPi * std::min (hz, sr * 0.49f) / sr); }
    void reset() noexcept { z = 0.0f; }
    float process (float x) noexcept
    {
        z += a * (x - z);
        return z;
    }
};

struct OnePoleHP
{
    OnePoleLP lp;
    void setCutoff (float hz, float sr) noexcept { lp.setCutoff (hz, sr); }
    void reset() noexcept { lp.reset(); }
    float process (float x) noexcept { return x - lp.process (x); }
};

/// Transposed direct form II biquad with RBJ designs.
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1 = 0, z2 = 0;

    void reset() noexcept { z1 = z2 = 0.0f; }
    float process (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void setLowpass (float hz, float q, float sr) noexcept
    {
        const float w = kTwoPi * clampv (hz, 5.0f, sr * 0.49f) / sr;
        const float cs = std::cos (w), al = std::sin (w) / (2.0f * q);
        const float n = 1.0f / (1.0f + al);
        b0 = (1.0f - cs) * 0.5f * n; b1 = (1.0f - cs) * n; b2 = b0;
        a1 = -2.0f * cs * n; a2 = (1.0f - al) * n;
    }
    void setHighpass (float hz, float q, float sr) noexcept
    {
        const float w = kTwoPi * clampv (hz, 5.0f, sr * 0.49f) / sr;
        const float cs = std::cos (w), al = std::sin (w) / (2.0f * q);
        const float n = 1.0f / (1.0f + al);
        b0 = (1.0f + cs) * 0.5f * n; b1 = -(1.0f + cs) * n; b2 = b0;
        a1 = -2.0f * cs * n; a2 = (1.0f - al) * n;
    }
    void setHighShelf (float hz, float gainDb, float sr) noexcept
    {
        const float A = std::pow (10.0f, gainDb / 40.0f);
        const float w = kTwoPi * clampv (hz, 5.0f, sr * 0.49f) / sr;
        const float cs = std::cos (w), sn = std::sin (w);
        const float al = sn * 0.5f * std::sqrt (2.0f);
        const float sq = 2.0f * std::sqrt (A) * al;
        const float n = 1.0f / ((A + 1.0f) - (A - 1.0f) * cs + sq);
        b0 = A * ((A + 1.0f) + (A - 1.0f) * cs + sq) * n;
        b1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cs) * n;
        b2 = A * ((A + 1.0f) + (A - 1.0f) * cs - sq) * n;
        a1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * cs) * n;
        a2 = ((A + 1.0f) - (A - 1.0f) * cs - sq) * n;
    }
};

//==============================================================================
/// Power-of-two circular delay line.
class DelayLine
{
public:
    void prepare (int maxSamples)
    {
        size = nextPow2 (std::max (16, maxSamples + 8));
        mask = size - 1;
        buf.assign ((size_t) size, 0.0f);
        w = 0;
    }
    void clear() noexcept { std::fill (buf.begin(), buf.end(), 0.0f); }
    int capacity() const noexcept { return size - 8; }

    void write (float x) noexcept
    {
        buf[(size_t) w] = x;
        w = (w + 1) & mask;
    }
    /// Integer tap: delay >= 1 reads the sample written `delay` writes ago.
    float tap (int delay) const noexcept { return buf[(size_t) ((w - delay) & mask)]; }
    /// Linear-interpolated tap (magnitude response <= 1: safe inside feedback loops).
    float tapLinear (float delay) const noexcept
    {
        const int di = (int) delay;
        const float fr = delay - (float) di;
        const float a = buf[(size_t) ((w - di) & mask)];
        const float b = buf[(size_t) ((w - di - 1) & mask)];
        return a + (b - a) * fr;
    }
    /// Hermite tap. delay must be >= 2.
    float tapHermite (float delay) const noexcept
    {
        const int di = (int) delay;
        const float fr = delay - (float) di;
        const float ym1 = buf[(size_t) ((w - di + 1) & mask)];
        const float y0 = buf[(size_t) ((w - di) & mask)];
        const float y1 = buf[(size_t) ((w - di - 1) & mask)];
        const float y2 = buf[(size_t) ((w - di - 2) & mask)];
        return hermite4 (ym1, y0, y1, y2, fr);
    }

private:
    std::vector<float> buf;
    int size = 0, mask = 0, w = 0;
};

/// Sanitise a sample: NaN/Inf -> 0.
inline float sanitize (float x) noexcept { return std::isfinite (x) ? x : 0.0f; }

} // namespace qs
