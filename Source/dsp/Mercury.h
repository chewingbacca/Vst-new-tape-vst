// Global "liquid" behaviours: Wobble (transient-driven jelly) and Tilt (2-D inertia).
#pragma once
#include "Util.h"

namespace qs
{
/// Detects onsets from the ratio of a fast and a slow envelope follower.
class TransientDetector
{
public:
    void prepare (float sr) noexcept
    {
        fastA = 1.0f - std::exp (-1.0f / (0.001f * sr));
        fastR = 1.0f - std::exp (-1.0f / (0.030f * sr));
        slowA = 1.0f - std::exp (-1.0f / (0.120f * sr));
        slowR = 1.0f - std::exp (-1.0f / (0.250f * sr));
        holdSamples = (int) (0.06f * sr);
        reset();
    }
    void reset() noexcept { fast = slow = 0.0f; hold = 0; kick = 0.0f; }

    /// Feed one sample of |input|. Accumulates kick strength until takeKick().
    void process (float mag, float sens) noexcept
    {
        fast += (mag > fast ? fastA : fastR) * (mag - fast);
        slow += (mag > slow ? slowA : slowR) * (mag - slow);
        if (hold > 0) { --hold; return; }
        const float thresh = lerp (3.2f, 1.12f, sens);
        if (fast > 0.003f && fast > slow * thresh + 0.002f)
        {
            const float strength = clampv ((fast - slow) / (fast + 0.02f), 0.0f, 1.0f);
            kick += strength * clampv (0.35f + 2.5f * fast, 0.0f, 1.0f);
            hold = holdSamples;
        }
    }
    float takeKick() noexcept { const float k = kick; kick = 0.0f; return k; }
    float level() const noexcept { return slow; }

private:
    float fast = 0, slow = 0, fastA = 0, fastR = 0, slowA = 0, slowR = 0, kick = 0;
    int hold = 0, holdSamples = 0;
};

/// Two damped resonant modes ("jelly"). Advanced once per control tick.
class Wobble
{
public:
    void prepare (float controlRate) noexcept { dt = 1.0f / controlRate; reset(); }
    void reset() noexcept { ax = ay = bx = by = 0.0f; }

    void kick (float amount) noexcept
    {
        ax += amount;
        bx += amount * 0.8f;
        const float m = std::sqrt (ax * ax + ay * ay);
        if (m > 1.5f) { ax *= 1.5f / m; ay *= 1.5f / m; }
        const float n = std::sqrt (bx * bx + by * by);
        if (n > 1.5f) { bx *= 1.5f / n; by *= 1.5f / n; }
    }

    void tick (float rateHz, float damp) noexcept
    {
        const float zeta = lerp (0.02f, 0.6f, damp * damp);
        rotate (ax, ay, kTwoPi * rateHz, zeta);
        rotate (bx, by, kTwoPi * rateHz * 1.31f, zeta * 1.2f);
    }

    /// Pitch-like displacement (starts at 0 after a kick, then swings).
    float pitchValue() const noexcept { return ay; }
    /// Amplitude-like displacement.
    float ampValue() const noexcept { return by; }
    float energy() const noexcept { return std::sqrt (ax * ax + ay * ay); }

private:
    void rotate (float& x, float& y, float w, float zeta) const noexcept
    {
        const float decay = std::exp (-zeta * w * dt);
        const float c = std::cos (w * dt) * decay, s = std::sin (w * dt) * decay;
        const float nx = x * c - y * s, ny = x * s + y * c;
        x = nx; y = ny;
    }
    float ax = 0, ay = 0, bx = 0, by = 0, dt = 0.001f;
};

/// The blob: a mass on a damped spring chasing the tilt target, plus slow autonomous drift.
class Tilt
{
public:
    void prepare (float controlRate) noexcept { dt = 1.0f / controlRate; reset(); }
    void reset() noexcept { x = y = vx = vy = 0.0f; ph1 = 0.0f; ph2 = 1.7f; impact = 0.0f; }

    void tick (float tx, float ty, float inertia, float slosh, float driftRate, float driftDepth) noexcept
    {
        ph1 += kTwoPi * driftRate * dt;
        ph2 += kTwoPi * driftRate * 0.731f * dt;
        if (ph1 > kTwoPi) ph1 -= kTwoPi;
        if (ph2 > kTwoPi) ph2 -= kTwoPi;
        tx = clampv (tx + driftDepth * std::sin (ph1), -1.0f, 1.0f);
        ty = clampv (ty + driftDepth * std::sin (ph2) * std::cos (ph1 * 0.5f), -1.0f, 1.0f);

        const float f = lerp (5.0f, 0.2f, std::pow (clampv (inertia, 0.0f, 1.0f), 0.6f));
        const float w = kTwoPi * f;
        const float zeta = lerp (1.1f, 0.07f, clampv (slosh, 0.0f, 1.0f));
        const float axc = w * w * (tx - x) - 2.0f * zeta * w * vx;
        const float ayc = w * w * (ty - y) - 2.0f * zeta * w * vy;
        vx += axc * dt;
        vy += ayc * dt;
        x += vx * dt;
        y += vy * dt;
        impact = 0.0f;
        // soft walls of the dish
        if (x > 1.15f) { x = 1.15f; if (vx > 0) { impact += vx; vx *= -0.35f; } }
        if (x < -1.15f) { x = -1.15f; if (vx < 0) { impact -= vx; vx *= -0.35f; } }
        if (y > 1.15f) { y = 1.15f; if (vy > 0) { impact += vy; vy *= -0.35f; } }
        if (y < -1.15f) { y = -1.15f; if (vy < 0) { impact -= vy; vy *= -0.35f; } }
    }

    float x = 0, y = 0, vx = 0, vy = 0;
    float impact = 0; // wall hit speed this tick (shakes the wobble)

private:
    float dt = 0.001f, ph1 = 0, ph2 = 1.7f;
};

} // namespace qs
