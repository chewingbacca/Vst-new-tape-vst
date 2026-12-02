// The complete Quicksilver signal path.
#pragma once
#include "CaptureBuffer.h"
#include "Clock.h"
#include "EngineParams.h"
#include "FxDynamics.h"
#include "FxResonator.h"
#include "FxSpace.h"
#include "Grain.h"
#include "GrainStream.h"
#include "Mercury.h"
#include "Scale.h"
#include "Viz.h"

namespace qs
{
class Engine
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    /// in/out may alias. All four pointers must be valid for n samples.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n,
                  const TransportInfo& transport, const EngineParams& params) noexcept;

    /// Test hook: record every spawned grain (preallocates; call before processing).
    void enableGrainLog (size_t capacity) { grainLog.clear(); grainLog.reserve (capacity); logEnabled = true; }
    const std::vector<GrainLogEvent>& getGrainLog() const noexcept { return grainLog; }
    void clearGrainLog() noexcept { grainLog.clear(); }

    int64_t sampleClock() const noexcept { return now; }
    int activeGrains() const noexcept { return pool.activeCount(); }
    int droppedGrains() const noexcept { return pool.dropped; }
    double getSampleRate() const noexcept { return sr; }
    const Clock& getClock() const noexcept { return clock; }

    VizState viz;

private:
    void controlTick (const EngineParams& p) noexcept;
    void processChunk (const float* inL, const float* inR, float* outL, float* outR, int n, const EngineParams& p) noexcept;

    double sr = 48000.0;
    float srf = 48000.0f;
    int64_t now = 0;
    int tickPhase = 0;
    bool firstBlock = true;

    Clock clock;
    CaptureBuffer capture;
    GrainPool pool;
    GrainStream streams[kNumStreams];
    ChordTones chord;

    TransientDetector detector;
    Wobble wobble;
    Tilt tilt;
    Smooth tiltXs, tiltYs;
    float rateMod = 1.0f, rateModStep = 0.0f;
    float ampMod = 1.0f, ampModStep = 0.0f;

    OnePoleHP dcIn[2], fbHp[2];
    float fbRing[2][kControlInterval] {};
    int fbIdx = 0;
    float fbGrainMs = 0.0f, fbWriteMs = 0.0f, fbMsCoef = 0.0f;
    Smooth fbGain, inGainS, outGainS, mixS;
    Smooth streamGL[kNumStreams], streamGR[kNumStreams];

    Resonator resonator;
    Chorus chorus;
    PingPongDelay delay;
    Reverb reverb;
    Pulse pulse;
    TiltEQ tiltEq;
    Limiter limiter;
    float resWet = 0, choWet = 0, dlyWet = 0, revWet = 0, pulseDepth = 0, eqTilt = 0, widthS = 1.0f;
    float grainEnv = 0.0f, grainEnvTick = 0.0f;
    float pulseGainNow = 1.0f;

    // metering
    float inPeak = 0, outPeakL = 0, outPeakR = 0, streamPeak[kNumStreams] {};
    int64_t written = 0;

    std::vector<GrainLogEvent> grainLog;
    bool logEnabled = false;
};

} // namespace qs
