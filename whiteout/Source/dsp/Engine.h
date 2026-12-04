// WHITEOUT engine: a bright, detuned synth buried in echo and reverb, then pumped, gated and blown out.
//   Snow     8 voices of super saw (7 per voice) / pulse / 4-bit "chip" triangle, an octave layer, sub, noise, a filter
//   Flurry   a host-locked arpeggiator with a step lane (rest, note, octave up / down, ratchet) and a glitch chance
//   Space    chorus -> echo -> reverb, placed BEFORE everything below, so the whole wet sound gets cut up and crushed
//   Gate     a 16-step trance gate, then a tempo-locked pump (the "sidechain" without needing a kick)
//   Blowout  distortion, bit and rate crush, then a three-band squash that drags every quiet detail up, then a limiter
#pragma once
#include "WoParams.h"
#include "dsp/FxDynamics.h"
#include "dsp/FxSpace.h"
#include <atomic>
#include <vector>

namespace wo
{
inline constexpr int kScope = 512;
inline constexpr int kMaxUni = 7;

struct Viz
{
    std::atomic<int> step { -1 }, gateStep { -1 }, voices { 0 };
    std::atomic<float> pump { 1 }, gate { 1 }, outL { 0 }, outR { 0 }, limiterGR { 1 }, bpm { 120 };
    std::atomic<float> band[3] { { 1 }, { 1 }, { 1 } };
    std::atomic<float> scope[kScope];
    std::atomic<int> scopePos { 0 };
    Viz() { for (auto& s : scope) s.store (0.0f); }
};

/// Test hook. kind 2 = synth note on (value = MIDI note).
struct LogEvent { int64_t sample; int kind; int value; };

struct Svf
{
    float ic1 = 0, ic2 = 0, a1 = 1, a2 = 0, a3 = 0, k = 1;
    void reset() noexcept { ic1 = ic2 = 0; }
    void set (float hz, float kDamp, float sr) noexcept
    {
        const float g = std::tan (kPi * clampv (hz, 10.0f, sr * 0.45f) / sr);
        k = kDamp; a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    struct Out { float lp, bp, hp; };
    Out tick (float x) noexcept
    {
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
        return { v2, v1, x - k * v1 - v2 };
    }
};

struct Adsr
{
    enum Stage { Idle, Attack, Decay, Release };
    Stage stage = Idle;
    float y = 0, aInc = 1, dCoef = 0, rCoef = 0, sus = 1;
    void set (float a, float d, float s, float r, float sr) noexcept
    {
        aInc = 1.0f / std::max (1.0f, a * sr);
        dCoef = 1.0f - std::exp (-4.6f / std::max (1.0f, d * sr));
        rCoef = 1.0f - std::exp (-4.6f / std::max (1.0f, r * sr));
        sus = s;
    }
    void on() noexcept { stage = Attack; }
    void off() noexcept { if (stage != Idle) stage = Release; }
    void kill() noexcept { stage = Idle; y = 0; }
    bool active() const noexcept { return stage != Idle; }
    float tick() noexcept
    {
        switch (stage)
        {
            case Attack:  y += aInc; if (y >= 1.0f) { y = 1.0f; stage = Decay; } break;
            case Decay:   y += dCoef * (sus - y); break;
            case Release: y -= rCoef * y; if (y < 1.0e-4f) { y = 0; stage = Idle; } break;
            case Idle:    break;
        }
        return y;
    }
};

/// Sample-and-hold rate reduction plus bit reduction.
struct Crusher
{
    float hl = 0, hr = 0, ctr = 0;
    void reset() noexcept { hl = hr = ctr = 0; }
    void process (float* l, float* r, int n, float rateAmt, float bitsAmt, float sr) noexcept
    {
        if (rateAmt <= 0.001f && bitsAmt <= 0.001f) { ctr = 0; if (n > 0) { hl = l[n - 1]; hr = r[n - 1]; } return; }
        const float period = 1.0f + 40.0f * rateAmt * rateAmt * sr / 48000.0f;
        const float levels = std::exp2 (15.0f - 12.5f * bitsAmt), inv = 1.0f / levels;
        for (int i = 0; i < n; ++i)
        {
            ctr += 1.0f;
            if (ctr >= period) { ctr -= period; hl = l[i]; hr = r[i]; }
            l[i] = bitsAmt > 0.001f ? std::round (hl * levels) * inv : hl;
            r[i] = bitsAmt > 0.001f ? std::round (hr * levels) * inv : hr;
        }
    }
};

/// Three bands; each is pushed towards one loudness, quiet parts up and loud parts down.
struct Squash
{
    Svf lp[2], hp[2];
    float env[3] {}, gain[3] { 1, 1, 1 }, atk = 0, rel = 0, gs = 0;
    void prepare (float sr) noexcept
    {
        for (auto& f : lp) f.set (160.0f, 1.4142f, sr);
        for (auto& f : hp) f.set (2800.0f, 1.4142f, sr);
        atk = 1.0f - std::exp (-1.0f / (0.002f * sr)); rel = 1.0f - std::exp (-1.0f / (0.07f * sr)); gs = 1.0f - std::exp (-1.0f / (0.008f * sr));
        reset();
    }
    void reset() noexcept { for (auto& f : lp) f.reset(); for (auto& f : hp) f.reset(); for (auto& e : env) e = 0; for (auto& g : gain) g = 1; }
    void process (float* l, float* r, int n, float amt) noexcept
    {
        static constexpr float target[3] = { -22.0f, -24.0f, -27.0f };
        for (int i = 0; i < n; ++i)
        {
            float b[3][2];
            b[0][0] = lp[0].tick (l[i]).lp; b[0][1] = lp[1].tick (r[i]).lp;
            b[2][0] = hp[0].tick (l[i]).hp; b[2][1] = hp[1].tick (r[i]).hp;
            b[1][0] = l[i] - b[0][0] - b[2][0]; b[1][1] = r[i] - b[0][1] - b[2][1];
            float ol = 0.0f, orr = 0.0f;
            for (int k = 0; k < 3; ++k)
            {
                const float pk = std::max (std::abs (b[k][0]), std::abs (b[k][1]));
                env[k] += (pk > env[k] ? atk : rel) * (pk - env[k]);
                const float db = 8.6859f * std::log (env[k] + 1.0e-7f);
                const float over = target[k] - db;
                float g = over > 0.0f ? std::min (0.7f * over, 24.0f) : 0.5f * over;
                if (db < -70.0f) g *= clampv ((db + 95.0f) * 0.04f, 0.0f, 1.0f);   // silence is not dragged up
                gain[k] += gs * (std::exp (0.11513f * g * amt) - gain[k]);
                ol += b[k][0] * gain[k]; orr += b[k][1] * gain[k];
            }
            l[i] = ol; r[i] = orr;
        }
    }
};

class Engine
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset();
    void process (float* outL, float* outR, int n, const MidiEvent* midi, int numMidi,
                  const TransportInfo& transport, const Params& params) noexcept;
    void enableLog (size_t capacity) { log.clear(); log.reserve (capacity); logOn = true; }
    const std::vector<LogEvent>& getLog() const noexcept { return log; }
    Viz viz;

private:
    struct Voice
    {
        int note = -1, pending = -1;
        float vel = 1, pendingVel = 1, cur = 60, target = 60, fenv = 0;
        uint64_t age = 0;
        bool held = false;
        Adsr env;
        float ph[kMaxUni] {}, phLayer = 0, phSub = 0;
        Svf f[2];
        Rng rng;
    };
    struct ArpEvent { int left; int note; float vel; bool on; int id; };

    void controlTick (const Params& p) noexcept;
    void handleMidi (const MidiEvent& e, const Params& p, int pos) noexcept;
    void handleStep (int64_t step, const Params& p) noexcept;
    void fireArp (const ArpEvent& e, const Params& p) noexcept;
    void render (int from, int to, const Params& p) noexcept;
    void noteOn (int note, float vel, const Params& p) noexcept;
    void noteOff (int note, const Params& p) noexcept;
    void startVoice (Voice& v, int note, float vel, bool legato) noexcept;
    void allOff (bool hard) noexcept;
    void releaseVoices() noexcept;
    void logEvent (int kind, int value) noexcept { if (logOn && log.size() < log.capacity()) log.push_back ({ now + curPos, kind, value }); }

    double sr = 48000.0;
    float srf = 48000.0f;
    int64_t now = 0;
    int tickPhase = 0, curPos = 0;
    bool firstBlock = true, hostPlaying = false;

    Clock clock;
    GridStepper stepper;
    bool havePending = false;
    int pendOff = 0;
    int64_t pendStep = 0;

    bool keyDown[128] {}, keySus[128] {};
    float keyVel[128] {};
    int heldCount = 0, monoStack[16] {}, monoCount = 0;
    int order[32] {}, orderCount = 0;      // keys in the order they were pressed
    bool sustain = false, arpWas = false;
    float bend = 0;
    Smooth bendS;

    ArpEvent ev[48];
    int evCount = 0, arpPos = 0, lastArpNote = 60, genCounter = 0, arpGen[128] {};
    float lastVel = 0.8f;

    Voice voice[kVoices];
    uint64_t ageCounter = 0;

    // per tick
    float tuneMul = 1, octMul = 1, det = 0, fltK = 1, glideCoef = 1, fenvCoef = 0, driftSemis = 0, driftPh[2] {};
    float blowGain = 1, toneA = 1;
    float toneL[2] {}, toneR[2] {};
    Smooth blowS, outGainS, pumpS, gateS;
    int blowNow = 0, blowPrev = 0;
    float blowFade = 1.0f, blowFadeStep = 0.001f;
    float chorusWet = 0, echoWet = 0, revWet = 0, crushRate = 0, crushBits = 0, squashAmt = 0, gateA = 1;
    Crusher crusher;
    Squash squasher;

    float synL[kControlInterval] {}, synR[kControlInterval] {};
    float dcL = 0, dcR = 0, dcXl = 0, dcXr = 0, dcCoef = 0.999f;
    Chorus chorus;
    PingPongDelay echo;
    Reverb reverb;
    Limiter limiter;
    float peakL = 0, peakR = 0;
    int scopeDecim = 0;

    std::vector<LogEvent> log;
    bool logOn = false;
};

} // namespace wo
