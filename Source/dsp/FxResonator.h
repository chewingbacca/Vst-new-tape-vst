// Chrome resonator: tuned feedback combs blended with inharmonic modal "glass" resonators.
#pragma once
#include "Scale.h"
#include "Util.h"

namespace qs
{
/// Click-free wet amount handling shared by the effects.
struct WetRamp
{
    float cur = 0.0f, step = 0.0f;
    float feed = 0.0f, feedStep = 0.0f;   // input gain: ramps up after waking so delay lines never record a step
    bool idle = true;      // true once fully bypassed and state has been cleared
    void prepare (float sampleRate) noexcept { feedStep = 1.0f / (0.025f * sampleRate); }
    /// Returns false if the effect can be skipped for this chunk.
    bool begin (float target, int n) noexcept
    {
        step = (target - cur) / (float) std::max (1, n);
        const bool active = ! (cur <= 0.0f && target <= 0.0f);
        if (active && idle) feed = 0.0f;
        return active;
    }
    float next() noexcept { cur += step; return cur; }
    float nextFeed() noexcept { feed = std::min (1.0f, feed + feedStep); return feed * feed * (3.0f - 2.0f * feed); }
    void finish (float target) noexcept { cur = target; }
    void reset() noexcept { cur = step = feed = 0.0f; idle = true; }
};

class Resonator
{
public:
    static constexpr int kVoices = 5;
    static constexpr int kPartials = 3;

    void prepare (float sampleRate)
    {
        sr = sampleRate;
        for (int v = 0; v < kVoices; ++v)
            for (int c = 0; c < 2; ++c)
                comb[v][c].prepare ((int) (sr / 24.0f) + 16);
        freqSmooth.fill (0.0f);
        wet.prepare (sr);
        envAtt = 1.0f - std::exp (-1.0f / (0.005f * sr));
        envRel = 1.0f - std::exp (-1.0f / (0.2f * sr));
        compCoef = 1.0f - std::exp (-1.0f / (0.004f * sr));
        // Ping "mallet": a unit-area Hann pulse of ~0.25 ms instead of a single-sample impulse, so a
        // strike starts smoothly (no step in the output) and sounds the same at every sample rate.
        malletLen = clampv ((int) std::lround (0.00025f * sr), 4, kMaxMallet);
        for (int k = 0; k < malletLen; ++k)
            malletWin[(size_t) k] = (1.0f - std::cos (kTwoPi * ((float) k + 0.5f) / (float) malletLen)) / (float) malletLen;
        reset();
    }

    void reset() noexcept
    {
        for (auto& v : comb) for (auto& d : v) d.clear();
        for (auto& v : damp) for (auto& f : v) f.reset();
        for (auto& v : mx) v.fill (0.0f);
        for (auto& v : my) v.fill (0.0f);
        dcL.reset(); dcR.reset();
        env = 0.0f; compGain = 1.0f;
        malletAmp.fill (0.0f); malletPos.fill (-1);
    }

    void setTuning (int key, const ChordTones& chord, int octave) noexcept
    {
        for (int v = 0; v < kVoices; ++v)
        {
            toneSemis[v] = chord.tone (v);
            freqTarget[v] = midiToHz ((float) (48 + key + 12 * octave + toneSemis[v]));
        }
    }

    /// Strike the modal voice whose pitch class is closest to `semis` (relative to the root).
    void ping (float semis, float amp) noexcept
    {
        const float pc = semis - 12.0f * std::floor (semis / 12.0f);
        int best = 0;
        float bestD = 99.0f;
        for (int v = 0; v < kVoices; ++v)
        {
            const float t = (float) (((toneSemis[v] % 12) + 12) % 12);
            float d = std::abs (t - pc);
            d = std::min (d, 12.0f - d);
            // prefer higher voices for higher grains when pitch classes tie
            if (d < bestD - 0.01f || (std::abs (d - bestD) <= 0.01f && semis > (float) toneSemis[v] - 0.5f))
            { bestD = d; best = v; }
        }
        if (malletPos[(size_t) best] < 0) { malletPos[(size_t) best] = 0; malletAmp[(size_t) best] = amp; }
        else malletAmp[(size_t) best] += amp * 0.5f;   // strike already in flight: reinforce it
    }

    struct Settings
    {
        float mix = 0.3f, decay = 1.5f, bright = 0.6f, structure = 0.3f;
    };

    struct Ping { float semis, amp; int offset; };

    /// Full state reset (also forgets smoothed tuning and the bypass ramp).
    void hardReset() noexcept
    {
        reset();
        freqSmooth.fill (0.0f);
        wet.reset();
    }

    /// In-place. `wetTarget` is the mix after bypass handling (0 when off).
    /// Pings are applied at their sample offsets, so results do not depend on chunking.
    void process (float* l, float* r, int n, float wetTarget, const Settings& st,
                  const Ping* pings = nullptr, int numPings = 0) noexcept
    {
        if (! wet.begin (wetTarget, n))
        {
            if (! wet.idle) { reset(); wet.idle = true; }
            return;
        }
        wet.idle = false;
        update (st, n);

        const float combAmt = std::cos (st.structure * kPi * 0.5f);
        const float modalAmt = std::sin (st.structure * kPi * 0.5f);

        uint64_t pingMask = 0;
        for (int k = 0; k < numPings; ++k) pingMask |= 1ull << (unsigned) clampv (pings[k].offset, 0, 63);

        for (int i = 0; i < n; ++i)
        {
            if (pingMask & (1ull << (unsigned) i))
                for (int k = 0; k < numPings; ++k)
                    if (clampv (pings[k].offset, 0, 63) == i) ping (pings[k].semis, pings[k].amp);
            const float fg = wet.nextFeed();
            const float inL = l[i], inR = r[i];
            const float xL = inL * fg, xR = inR * fg;
            float cL = 0.0f, cR = 0.0f;
            for (int v = 0; v < kVoices; ++v)
            {
                const float dL = comb[v][0].tapLinear (delay[v][0]);
                const float dR = comb[v][1].tapLinear (delay[v][1]);
                const float fL = damp[v][0].process (dL);
                const float fR = damp[v][1].process (dR);
                comb[v][0].write (clampv (xL * combIn[v] + fb[v] * fL, -8.0f, 8.0f));
                comb[v][1].write (clampv (xR * combIn[v] + fb[v] * fR, -8.0f, 8.0f));
                cL += dL;
                cR += dR;
            }
            float mL = 0.0f, mR = 0.0f;
            const float mono = 0.5f * (xL + xR);
            for (int v = 0; v < kVoices; ++v)
            {
                float sum = 0.0f, strike = 0.0f;
                if (malletPos[(size_t) v] >= 0)
                {
                    strike = malletAmp[(size_t) v] * malletWin[(size_t) malletPos[(size_t) v]];
                    if (++malletPos[(size_t) v] >= malletLen) malletPos[(size_t) v] = -1;
                }
                for (int p = 0; p < kPartials; ++p)
                {
                    const float x = mx[v][p] * mc[v][p] - my[v][p] * ms[v][p] + mono * modalIn[v][p] + strike * partialGain[v][p];
                    const float y = mx[v][p] * ms[v][p] + my[v][p] * mc[v][p];
                    mx[v][p] = x;
                    my[v][p] = y;
                    sum += y;
                }
                mL += sum * panL[v];
                mR += sum * panR[v];
            }
            const float w = wet.next();
            float outL = dcL.process (cL * combAmt + mL * modalAmt);
            float outR = dcR.process (cR * combAmt + mR * modalAmt);
            // Levelling: resonators ring far louder on in-tune material than on noise, so the wet
            // signal goes through a gentle 3:1 compressor (feed-forward, smoothed gain) with make-up.
            const float mag = std::max (std::abs (outL), std::abs (outR));
            env += (mag > env ? envAtt : envRel) * (mag - env);
            const float over = env * (1.0f / kThresh);
            const float want = over > 1.0f ? 1.0f / std::cbrt (over * over) : 1.0f;   // over^(-2/3)
            compGain += compCoef * (want - compGain);
            outL *= compGain * kMakeup;
            outR *= compGain * kMakeup;
            l[i] = inL + w * (outL - inL);
            r[i] = inR + w * (outR - inR);
        }
        wet.finish (wetTarget);
    }

private:
    static constexpr int kMaxMallet = 64;
    std::array<float, kMaxMallet> malletWin {};
    std::array<float, kVoices> malletAmp {};
    std::array<int, kVoices> malletPos {};
    int malletLen = 12;

    void update (const Settings& st, int n) noexcept
    {
        const float slew = 1.0f - std::exp (-(float) n / (0.05f * sr));
        const float t60 = clampv (st.decay, 0.03f, 20.0f);
        const float cutoff = 700.0f * std::pow (26.0f, clampv (st.bright, 0.0f, 1.0f)); // 700 Hz .. 18 kHz
        static constexpr float ratios[kPartials] = { 1.0f, 2.756f, 5.404f };
        static constexpr float gains[kPartials] = { 1.0f, 0.5f, 0.28f };
        static constexpr float pans[kVoices] = { 0.0f, -0.7f, 0.7f, -0.35f, 0.35f };

        for (int v = 0; v < kVoices; ++v)
        {
            if (freqSmooth[v] <= 0.0f) freqSmooth[v] = freqTarget[v];
            freqSmooth[v] *= std::pow (freqTarget[v] / freqSmooth[v], slew); // glide in log pitch
            const float f = clampv (freqSmooth[v], 25.0f, sr * 0.2f);

            const float period = sr / f;
            delay[v][0] = std::max (2.0f, period - 0.5f);                 // -0.5: mean delay of the damping one-pole (approx.)
            delay[v][1] = std::max (2.0f, period * 0.9983f - 0.5f);       // +3 cents on the right for width
            const float g = std::exp (-6.908f / (f * t60));
            fb[v] = std::min (g, 0.9995f);
            combIn[v] = std::sqrt (1.0f - fb[v] * fb[v]) * 0.5f;
            damp[v][0].setCutoff (cutoff, sr);
            damp[v][1].setCutoff (cutoff, sr);

            if (v == 0) { dcL.setCutoff (f * 0.6f, sr); dcR.setCutoff (f * 0.6f, sr); }   // no boom below the lowest voice
            const float th = (pans[v] + 1.0f) * kPi * 0.25f;
            panL[v] = std::cos (th);
            panR[v] = std::sin (th);
            for (int p = 0; p < kPartials; ++p)
            {
                const float pf = f * 2.0f * ratios[p];
                const float pt = std::max (0.02f, t60 * 0.8f / ratios[p]);
                const float rho = std::exp (-6.908f / (pt * sr));
                const float w = kTwoPi * pf / sr;
                const bool audible = pf < sr * 0.45f;
                mc[v][p] = rho * std::cos (w);
                ms[v][p] = rho * std::sin (w);
                const float tilt = lerp (0.35f, 1.0f, st.bright);
                partialGain[v][p] = audible ? gains[p] * (p == 0 ? 1.0f : tilt) : 0.0f;
                modalIn[v][p] = partialGain[v][p] * std::sqrt (1.0f - rho * rho) * 0.6f;   // noise-normalised, like the combs
            }
        }
    }

    float sr = 48000.0f;
    DelayLine comb[kVoices][2];
    OnePoleLP damp[kVoices][2];
    OnePoleHP dcL, dcR;
    std::array<float, kVoices> freqSmooth {};
    float freqTarget[kVoices] { 130.8f, 164.8f, 196.0f, 261.6f, 329.6f };
    int toneSemis[kVoices] { 0, 4, 7, 12, 16 };
    float delay[kVoices][2] {};
    float fb[kVoices] {}, combIn[kVoices] {}, panL[kVoices] {}, panR[kVoices] {};
    std::array<std::array<float, kPartials>, kVoices> mx {}, my {};
    float mc[kVoices][kPartials] {}, ms[kVoices][kPartials] {}, modalIn[kVoices][kPartials] {}, partialGain[kVoices][kPartials] {};
    static constexpr float kThresh = 0.03f, kMakeup = 3.5f;
    float env = 0.0f, compGain = 1.0f, envAtt = 0.0f, envRel = 0.0f, compCoef = 0.0f;
    WetRamp wet;
};

} // namespace qs
