// Oscillator maths, wavefolder, envelope, filter and the 2x decimator. Everything here runs at
// the oversampled rate.
#pragma once
#include "dsp/Util.h"

namespace am
{
using namespace qs;

/// sin(2*pi*x) for any x; parabolic approximation with one correction step (error < 0.1 %).
/// Branch-light floor for audio-range values (std::floor is a library call without SSE4.1).
inline float fastFloor (float x) noexcept
{
    const int i = (int) x;
    return (float) (i - (x < (float) i ? 1 : 0));
}

inline float fastSin01 (float x) noexcept
{
    x -= fastFloor (x + 0.5f);                        // [-0.5, 0.5)
    const float y = x * (8.0f - 16.0f * std::abs (x));
    return y * (0.775f + 0.225f * std::abs (y));
}

inline float polyBlep (float ph, float dt) noexcept
{
    if (ph < dt) { const float t = ph / dt; return t + t - t * t - 1.0f; }
    if (ph > 1.0f - dt) { const float t = (ph - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

inline float wrap01 (float x) noexcept { return x - fastFloor (x); }
inline float sawBl (float ph, float dt) noexcept { return 2.0f * ph - 1.0f - polyBlep (ph, dt); }
inline float triNaive (float ph) noexcept { const float t = wrap01 (ph + 0.25f); return 1.0f - 4.0f * std::abs (t - 0.5f); }
inline float pulseBl (float ph, float dt, float width) noexcept { return sawBl (ph, dt) - sawBl (wrap01 (ph + width), dt); }

/// Continuous shape: 0 sine, 1 triangle, 2 saw, 3 square, 4 narrow pulse. ph in [0,1).
/// The saw and pulses are inverted so every shape's fundamental has the same sign as the
/// sine's: blending neighbours then never cancels the fundamental half-way.
inline float morphOsc (float ph, float dt, float shape) noexcept
{
    const int seg = (int) shape;
    const float fr = shape - (float) seg;
    if (fr < 1.0e-4f)                                  // exactly on a basic waveform: the common case
    {
        switch (seg)
        {
            case 0:  return fastSin01 (ph);
            case 1:  return triNaive (ph);
            case 2:  return -sawBl (ph, dt);
            case 3:  return -pulseBl (ph, dt, 0.5f);
            default: return pulseBl (ph, dt, 0.12f) * -1.5f;
        }
    }
    switch (seg)
    {
        case 0:  return lerp (fastSin01 (ph), triNaive (ph), fr);
        case 1:  return lerp (triNaive (ph), -sawBl (ph, dt), fr);
        case 2:  return -lerp (sawBl (ph, dt), pulseBl (ph, dt, 0.5f), fr);
        default: return pulseBl (ph, dt, 0.5f - 0.38f * fr) * -(1.0f + 0.5f * fr);
    }
}

/// Smooth sine wavefolder. amount 0 is clean; more folds add glossy upper partials.
inline float sheenFold (float x, float amount) noexcept
{
    if (amount <= 0.0f) return x;
    const float blend = std::min (1.0f, amount * 6.0f);
    const float g = 0.25f * (1.0f + 4.5f * amount);
    return x + blend * (fastSin01 (x * g) - x);
}

//==============================================================================
/// ADSR with exponential segments. tick() advances by one step of the rate it was set up for.
struct Adsr
{
    enum Stage { idle, attack, decay, sustain, release };
    Stage stage = idle;
    float y = 0.0f;
    float ca = 1.0f, cd = 1.0f, cr = 1.0f, sus = 1.0f;

    void set (float a, float d, float s, float r, float rate) noexcept
    {
        ca = 1.0f - std::exp (-1.0f / (std::max (a, 0.0005f) * rate * 0.35f));
        cd = 1.0f - std::exp (-1.0f / (std::max (d, 0.002f) * rate * 0.22f));
        cr = 1.0f - std::exp (-1.0f / (std::max (r, 0.003f) * rate * 0.22f));
        sus = s;
    }
    void gate (bool on) noexcept
    {
        if (on) stage = attack;
        else if (stage != idle) stage = release;
    }
    void kill() noexcept { stage = idle; y = 0.0f; }
    bool active() const noexcept { return stage != idle; }
    float tick() noexcept
    {
        switch (stage)
        {
            case attack:
                y += ca * (1.25f - y);                 // overshoot target so the curve reaches 1 in finite time
                if (y >= 1.0f) { y = 1.0f; stage = decay; }
                break;
            case decay:
                y += cd * (sus - y);
                if (std::abs (y - sus) < 1.0e-4f) { y = sus; stage = sustain; }
                break;
            case sustain: y += 0.01f * (sus - y); break;
            case release:
                y += cr * (-0.001f - y);
                if (y <= 0.0f) { y = 0.0f; stage = idle; }
                break;
            case idle: break;
        }
        return y;
    }
};

//==============================================================================
/// Zero-delay-feedback state-variable filter (Zavalishin). g and k are supplied per sample so
/// the caller can ramp them.
struct Svf
{
    float s1 = 0.0f, s2 = 0.0f;
    void reset() noexcept { s1 = s2 = 0.0f; }
    /// a1 = 1 / (1 + g (g + k)), shared by both channels. Returns low, band, high.
    void process (float x, float g, float k, float a1, float& lp, float& bp, float& hp) noexcept
    {
        hp = (x - (g + k) * s1 - s2) * a1;
        const float v1 = g * hp;
        bp = v1 + s1;
        s1 = bp + v1;
        const float v2 = g * bp;
        lp = v2 + s2;
        s2 = lp + v2;
    }
};

/// LP -> BP -> HP crossfade weights for morph in [0,1].
inline void morphWeights (float m, float& wl, float& wb, float& wh) noexcept
{
    m = clampv (m, 0.0f, 1.0f);
    if (m < 0.5f) { const float t = m * 2.0f; wl = 1.0f - t; wb = t; wh = 0.0f; }
    else { const float t = (m - 0.5f) * 2.0f; wl = 0.0f; wb = 1.0f - t; wh = t; }
}

//==============================================================================
/// 2:1 decimator: 8th-order elliptic low-pass (0.03 dB ripple, pass-band to 0.43 of the
/// oversampled Nyquist, < -67 dB beyond 0.56) followed by dropping every other sample.
/// Coefficients designed for this project with scipy.signal.ellip(8, 0.03, 86, 0.43).
class Decimator2
{
public:
    void reset() noexcept { for (auto& s : st) s[0] = s[1] = 0.0f; }
    /// in: 2n samples, out: n samples
    void process (const float* in, float* out, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            (void) step (in[2 * i]);
            out[i] = step (in[2 * i + 1]);
        }
    }

private:
    float step (float x) noexcept
    {
        for (int b = 0; b < 4; ++b)
        {
            const float* c = kCoef[b];
            const float y = c[0] * x + st[b][0];
            st[b][0] = c[1] * x - c[3] * y + st[b][1];
            st[b][1] = c[2] * x - c[4] * y;
            x = y;
        }
        return x;
    }
    static constexpr float kCoef[4][5] = {
        { 0.0062865381747379094f, 0.011837320607313587f, 0.0062865381747379085f, -0.86927276760961436f, 0.23419108791844723f },
        { 1.0f, 1.2575562191641874f, 1.0f, -0.66591246477643629f, 0.43348478961780607f },
        { 1.0f, 0.73158699689049533f, 1.0f, -0.4440837375152461f, 0.68026512958758312f },
        { 1.0f, 0.49078737669170547f, 1.0f, -0.32809094504036523f, 0.89600147692071064f },
    };
    float st[4][2] {};
};

} // namespace am
