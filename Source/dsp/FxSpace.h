// Glassy chorus, bright ping-pong delay, plate / space reverb with shimmer.
#pragma once
#include "FxResonator.h"

namespace qs
{
/// Cheap quadrature sine oscillator (rotating phasor, renormalised).
struct QuadOsc
{
    float c = 1.0f, s = 0.0f, dc = 1.0f, ds = 0.0f;
    void setPhase (float ph) noexcept { c = std::cos (ph); s = std::sin (ph); }
    void setFreq (float hz, float sr) noexcept { const float w = kTwoPi * hz / sr; dc = std::cos (w); ds = std::sin (w); }
    float next() noexcept
    {
        const float nc = c * dc - s * ds, ns = c * ds + s * dc;
        const float corr = 1.5f - 0.5f * (nc * nc + ns * ns);
        c = nc * corr; s = ns * corr;
        return s;
    }
};

//==============================================================================
class Chorus
{
public:
    void prepare (float sampleRate)
    {
        sr = sampleRate;
        for (auto& d : line) d.prepare ((int) (0.06f * sr));
        for (int c = 0; c < 2; ++c)
            for (int t = 0; t < 3; ++t)
                lfo[c][t].setPhase (kTwoPi * ((float) t / 3.0f) + (c == 1 ? kPi * 0.5f : 0.0f));
        wet.prepare (sr);
        reset();
    }
    void reset() noexcept
    {
        for (auto& d : line) d.clear();
        hp[0].reset(); hp[1].reset();
    }
    void hardReset() noexcept
    {
        reset();
        for (int c = 0; c < 2; ++c)
            for (int t = 0; t < 3; ++t)
                lfo[c][t].setPhase (kTwoPi * ((float) t / 3.0f) + (c == 1 ? kPi * 0.5f : 0.0f));
        wet.reset();
    }

    void process (float* l, float* r, int n, float wetTarget, float rateHz, float depth) noexcept
    {
        if (! wet.begin (wetTarget, n))
        {
            if (! wet.idle) { reset(); wet.idle = true; }
            return;
        }
        wet.idle = false;
        static constexpr float rateMul[3] = { 1.0f, 1.137f, 0.871f };
        static constexpr float centreMs[3] = { 7.0f, 11.0f, 15.5f };
        for (int c = 0; c < 2; ++c)
        {
            hp[c].setCutoff (220.0f, sr);
            for (int t = 0; t < 3; ++t) lfo[c][t].setFreq (rateHz * rateMul[t], sr);
        }
        const float depthSamples = clampv (depth, 0.0f, 1.0f) * 0.0045f * sr;
        float* ch[2] = { l, r };
        for (int i = 0; i < n; ++i)
        {
            const float w = wet.next();
            const float fg = wet.nextFeed();
            for (int c = 0; c < 2; ++c)
            {
                const float in = ch[c][i];
                line[c].write (in * fg);
                float sum = 0.0f;
                for (int t = 0; t < 3; ++t)
                {
                    const float d = centreMs[t] * 0.001f * sr + depthSamples * lfo[c][t].next();
                    sum += line[c].tapHermite (std::max (3.0f, d));
                }
                const float wetSig = hp[c].process (sum * 0.5774f); // 1/sqrt(3)
                ch[c][i] = in * (1.0f - 0.35f * w) + wetSig * w * 0.9f;
            }
        }
        wet.finish (wetTarget);
    }

private:
    float sr = 48000.0f;
    DelayLine line[2];
    QuadOsc lfo[2][3];
    OnePoleHP hp[2];
    WetRamp wet;
};

//==============================================================================
class PingPongDelay
{
public:
    void prepare (float sampleRate)
    {
        sr = sampleRate;
        for (auto& d : line) d.prepare ((int) (2.05f * sr));
        timeSmooth = timeSmooth1 = 0.0f;
        wet.prepare (sr);
        reset();
    }
    void reset() noexcept
    {
        for (auto& d : line) d.clear();
        for (auto& f : hp) f.reset();
        for (auto& f : lp) f.reset();
    }
    void hardReset() noexcept { reset(); timeSmooth = timeSmooth1 = 0.0f; wet.reset(); }

    /// delaySamples: one echo interval. width 0 = mono echoes, 1 = full ping-pong.
    void process (float* l, float* r, int n, float wetTarget, float delaySamples, float feedback, float tone, float width) noexcept
    {
        delaySamples = clampv (delaySamples, 16.0f, (float) line[0].capacity() - 4.0f);
        if (timeSmooth <= 0.0f) timeSmooth = timeSmooth1 = delaySamples;
        if (! wet.begin (wetTarget, n))
        {
            if (! wet.idle) { reset(); wet.idle = true; }
            timeSmooth = timeSmooth1 = delaySamples;
            return;
        }
        wet.idle = false;
        const float hpHz = 60.0f * std::pow (12.0f, clampv (tone, 0.0f, 1.0f));     // 60 .. 720 Hz
        const float lpHz = lerp (5000.0f, 19000.0f, clampv (tone, 0.0f, 1.0f));
        for (int c = 0; c < 2; ++c) { hp[c].setCutoff (hpHz, sr); lp[c].setCutoff (lpHz, sr); }
        const float fbk = clampv (feedback, 0.0f, 0.93f);
        const float slew = 1.0f - std::exp (-1.0f / (0.07f * sr));   // two cascaded poles: the read rate never jumps
        const float wd = clampv (width, 0.0f, 1.0f);

        for (int i = 0; i < n; ++i)
        {
            timeSmooth1 += slew * (delaySamples - timeSmooth1);
            timeSmooth += slew * (timeSmooth1 - timeSmooth);
            const float tL = line[0].tapHermite (timeSmooth);
            const float tR = line[1].tapHermite (timeSmooth);
            const float inL = l[i], inR = r[i];
            const float mono = 0.5f * (inL + inR) * wet.nextFeed();
            // width 1: input -> left line only, lines cross-feed (ping-pong).
            // width 0: both lines fed equally and recirculate on themselves.
            const float feedL = lerp (mono, mono * 1.4142f, wd);
            const float feedR = lerp (mono, 0.0f, wd);
            const float fromL = lp[0].process (hp[0].process (tL));
            const float fromR = lp[1].process (hp[1].process (tR));
            const float toL = lerp (fromL, fromR, wd);
            const float toR = lerp (fromR, fromL, wd);
            line[0].write (softClipCubic (feedL + fbk * toL));
            line[1].write (softClipCubic (feedR + fbk * toR));
            const float w = wet.next();
            l[i] = inL + w * tL;
            r[i] = inR + w * tR;
        }
        wet.finish (wetTarget);
    }

private:
    float sr = 48000.0f, timeSmooth = 0.0f, timeSmooth1 = 0.0f;
    DelayLine line[2];
    OnePoleHP hp[2];
    OnePoleLP lp[2];
    WetRamp wet;
};

//==============================================================================
class Reverb
{
public:
    static constexpr int kLines = 8;

    void prepare (float sampleRate)
    {
        sr = sampleRate;
        for (auto& d : line) d.prepare ((int) (0.34f * sr));
        for (auto& c : ap) for (auto& d : c) d.prepare ((int) (0.03f * sr));
        for (auto& d : pre) d.prepare ((int) (0.06f * sr));
        for (auto& d : shift) d.prepare ((int) (0.12f * sr));
        static constexpr float rates[4] = { 0.31f, 0.47f, 0.73f, 0.59f };
        for (int i = 0; i < 4; ++i) { lfo[i].setPhase ((float) i * 1.3f); lfo[i].setFreq (rates[i], sr); }
        lenSmooth.fill (0.0f);
        lenSmooth1.fill (0.0f);
        preSmooth = 0.0f;
        wet.prepare (sr);
        reset();
    }

    void reset() noexcept
    {
        for (auto& d : line) d.clear();
        for (auto& c : ap) for (auto& d : c) d.clear();
        for (auto& d : pre) d.clear();
        for (auto& d : shift) d.clear();
        for (auto& f : dampLp) f.reset();
        for (auto& f : inHp) f.reset();
        for (auto& f : shHp) f.reset();
        for (auto& f : shLp) f.reset();
        shL = shR = 0.0f;
        shPhase = 0.0f;
    }
    void hardReset() noexcept
    {
        reset();
        for (int i = 0; i < 4; ++i) lfo[i].setPhase ((float) i * 1.3f);
        lenSmooth.fill (0.0f);
        lenSmooth1.fill (0.0f);
        preSmooth = apG = modDepth = 0.0f;
        shActive = false;
        wet.reset();
    }

    struct Settings
    {
        int mode = 0;          // 0 plate, 1 space
        float decay = 2.0f;    // RT60 seconds
        float size = 0.5f, bright = 0.7f, shimmer = 0.0f;
    };

    void process (float* l, float* r, int n, float wetTarget, const Settings& st) noexcept
    {
        if (! wet.begin (wetTarget, n))
        {
            if (! wet.idle) { reset(); wet.idle = true; }
            return;
        }
        wet.idle = false;

        static constexpr float plateMs[kLines] = { 19.3f, 23.9f, 28.1f, 33.7f, 38.9f, 44.3f, 51.7f, 58.1f };
        static constexpr float spaceMs[kLines] = { 37.9f, 47.3f, 59.9f, 71.3f, 83.9f, 97.1f, 113.3f, 127.9f };
        static constexpr float apMs[4] = { 4.7f, 7.1f, 10.3f, 13.9f };
        const bool space = st.mode == 1;
        const float size = clampv (st.size, 0.0f, 1.0f);
        const float scale = space ? 0.7f + 1.3f * size : 0.6f + 0.8f * size;
        const float rt = clampv (st.decay, 0.1f, 30.0f);
        const float cutoff = 1800.0f * std::pow (10.0f, clampv (st.bright, 0.0f, 1.0f)); // 1.8 .. 18 kHz
        const float apTarget = space ? 0.6f : 0.7f;
        const float preTarget = (space ? 0.022f : 0.003f) * sr + 1.0f;
        const float modTarget = (space ? 0.0005f : 0.00022f) * sr;
        if (apG <= 0.0f) { apG = apTarget; modDepth = modTarget; }
        const float slew = 1.0f - std::exp (-1.0f / (0.2f * sr));
        const float shAmt = clampv (st.shimmer, 0.0f, 1.0f) * 0.55f;
        const float shWin = 0.07f * sr;
        const float shInc = 1.0f / shWin; // octave up: delay shrinks one sample per sample

        float lenTarget[kLines], gain[kLines];
        for (int i = 0; i < kLines; ++i)
        {
            lenTarget[i] = (space ? spaceMs[i] : plateMs[i]) * 0.001f * sr * scale;
            if (lenSmooth[(size_t) i] <= 0.0f) lenSmooth[(size_t) i] = lenSmooth1[(size_t) i] = lenTarget[i];
            gain[i] = std::exp (-6.908f * lenSmooth[(size_t) i] / (sr * rt));
            dampLp[i].setCutoff (cutoff, sr);
        }
        if (preSmooth <= 0.0f) preSmooth = preTarget;
        for (int c = 0; c < 2; ++c) { inHp[c].setCutoff (45.0f, sr); shHp[c].setCutoff (350.0f, sr); shLp[c].setLowpass (std::min (9000.0f, sr * 0.19f), 0.7071f, sr); }

        for (int i = 0; i < n; ++i)
        {
            const float inL = l[i], inR = r[i];
            preSmooth += slew * (preTarget - preSmooth);
            apG += slew * (apTarget - apG);
            modDepth += slew * (modTarget - modDepth);
            const float fg = wet.nextFeed();
            float xL = pre[0].tapLinear (preSmooth);
            float xR = pre[1].tapLinear (preSmooth);
            pre[0].write (inHp[0].process (inL) * fg + shL);
            pre[1].write (inHp[1].process (inR) * fg + shR);

            // input diffusion
            for (int a = 0; a < 4; ++a)
            {
                const int dl = std::max (1, (int) (apMs[a] * 0.001f * sr));
                const int dr = std::max (1, (int) (apMs[a] * 0.001f * sr * 1.07f));
                const float dL = ap[0][a].tap (dl);
                const float wL = xL - apG * dL;
                ap[0][a].write (wL);
                xL = dL + apG * wL;
                const float dR = ap[1][a].tap (dr);
                const float wR = xR - apG * dR;
                ap[1][a].write (wR);
                xR = dR + apG * wR;
            }

            float o[kLines];
            for (int k = 0; k < kLines; ++k)
            {
                lenSmooth1[(size_t) k] += slew * (lenTarget[k] - lenSmooth1[(size_t) k]);
                lenSmooth[(size_t) k] += slew * (lenSmooth1[(size_t) k] - lenSmooth[(size_t) k]);
                float len = lenSmooth[(size_t) k];
                if (k & 1) len += modDepth * (1.0f + lfo[k >> 1].next());
                o[k] = dampLp[k].process (line[k].tapLinear (std::max (1.0f, len))) * gain[k];
            }
            const float outL = (o[0] - o[2] + o[4] - o[6]) * 0.5f;
            const float outR = (o[1] - o[3] + o[5] - o[7]) * 0.5f;

            // Hadamard mix (orthonormal)
            for (int h = 1; h < kLines; h <<= 1)
                for (int a = 0; a < kLines; a += h << 1)
                    for (int b = a; b < a + h; ++b)
                    {
                        const float u = o[b], v = o[b + h];
                        o[b] = u + v;
                        o[b + h] = u - v;
                    }
            const float norm = 0.35355339f;
            for (int k = 0; k < kLines; ++k)
                line[k].write (o[k] * norm + ((k & 1) ? xR : xL) * 0.5f);

            // shimmer: octave-up of the tail, fed back to the input (bounded by tanh)
            if (shAmt > 0.0f || shActive)
            {
                // band-limit before the octave shift so nothing folds over Nyquist
                shift[0].write (shLp[0].process (outL));
                shift[1].write (shLp[1].process (outR));
                shPhase += shInc;
                if (shPhase >= 1.0f) shPhase -= 1.0f;
                float ph2 = shPhase + 0.5f;
                if (ph2 >= 1.0f) ph2 -= 1.0f;
                const float w1 = 0.5f - 0.5f * std::cos (kTwoPi * shPhase), w2 = 1.0f - w1;
                const float d1 = (1.0f - shPhase) * shWin + 3.0f, d2 = (1.0f - ph2) * shWin + 3.0f;
                const float sL = shift[0].tapLinear (d1) * w1 + shift[0].tapLinear (d2) * w2;
                const float sR = shift[1].tapLinear (d1) * w1 + shift[1].tapLinear (d2) * w2;
                shL = fastTanh (shHp[0].process (sL) * shAmt * 1.6f) * 0.7f;
                shR = fastTanh (shHp[1].process (sR) * shAmt * 1.6f) * 0.7f;
                shActive = shAmt > 0.0f;
            }
            else
                shL = shR = 0.0f;

            const float w = wet.next();
            l[i] = inL * (1.0f - 0.3f * w) + outL * w * 0.8f;
            r[i] = inR * (1.0f - 0.3f * w) + outR * w * 0.8f;
        }
        wet.finish (wetTarget);
    }

private:
    float sr = 48000.0f;
    DelayLine line[kLines], ap[2][4], pre[2], shift[2];
    OnePoleLP dampLp[kLines];
    OnePoleHP inHp[2], shHp[2];
    Biquad shLp[2];
    QuadOsc lfo[4];
    std::array<float, kLines> lenSmooth {}, lenSmooth1 {};
    float preSmooth = 0.0f, shL = 0.0f, shR = 0.0f, shPhase = 0.0f, apG = 0.0f, modDepth = 0.0f;
    bool shActive = false;
    WetRamp wet;
};

} // namespace qs
