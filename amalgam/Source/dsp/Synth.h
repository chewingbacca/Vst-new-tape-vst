// The complete Amalgam instrument: MIDI -> pattern player -> voices (2x oversampled) -> drive
// -> glitch lane -> chorus / delay / reverb / pulse / EQ / width / limiter.
#pragma once
#include "AmParams.h"
#include "Glitch.h"
#include "Voice.h"
#include "dsp/FxDynamics.h"
#include "dsp/FxResonator.h"
#include "dsp/FxSpace.h"

namespace am
{
/// Audio -> UI, lock-free.
struct AmViz
{
    struct VoiceViz
    {
        std::atomic<int> note { -1 };          // -1 = silent
        std::atomic<float> level { 0 }, split { 0 }, wobble { 0 }, pitch { 60 };
        std::atomic<int> droplets { 1 };
    };
    VoiceViz voice[kMaxVoices];
    std::atomic<float> tiltX { 0 }, tiltY { 0 }, pulseGain { 1 }, beatPhase { 0 }, bpm { 120 };
    std::atomic<float> outLevelL { 0 }, outLevelR { 0 }, limiterGR { 1 };
    std::atomic<float> lfo1 { 0 }, lfo2 { 0 };
    std::atomic<int> patternStep { -1 }, glitchStep { -1 }, glitchType { 0 }, activeVoices { 0 };
};

/// Test hook: every note the engine starts.
struct NoteLogEvent { int64_t sample; int note; float velocity; bool legato; };

class Synth
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset();
    void process (float* outL, float* outR, int n, const MidiEvent* midi, int numMidi,
                  const TransportInfo& transport, const AmParams& params) noexcept;

    void enableNoteLog (size_t capacity) { noteLog.clear(); noteLog.reserve (capacity); logEnabled = true; }
    const std::vector<NoteLogEvent>& getNoteLog() const noexcept { return noteLog; }
    int activeVoices() const noexcept;
    const Clock& getClock() const noexcept { return clock; }

    AmViz viz;

private:
    struct Event { int offset; int kind; int a; float b; int64_t step; };   // kind 0 midi, 1 pattern step, 2 pattern note-off
    void controlTick (const AmParams& p) noexcept;
    void renderVoices (int from, int to) noexcept;
    void handleMidi (const MidiEvent& e, const AmParams& p) noexcept;
    void patternStep (int64_t step, const AmParams& p) noexcept;
    void startNote (int note, float vel, bool legato, const AmParams& p) noexcept;
    void releaseNote (int note, const AmParams& p) noexcept;
    void allNotesOff (bool hard) noexcept;
    int heldNotes (int* out, float* vel) const noexcept;

    double sr = 48000.0;
    float srf = 48000.0f;
    int64_t now = 0;
    int tickPhase = 0, chunkStart = 0, os = 2;
    float driveCoef = 1.0f;
    float dcL = 0.0f, dcR = 0.0f, dcXl = 0.0f, dcXr = 0.0f, dcR1 = 0.999f;
    bool firstBlock = true;

    Clock clock;
    Voice voices[kMaxVoices];
    VoiceContext ctx;
    uint64_t ageCounter = 0;
    float lastPitch = 60.0f;
    Rng rng, noiseRng;

    // keyboard state
    bool keyDown[128] {};
    float keyVel[128] {};
    bool sustain = false;
    int monoStack[16] {};
    int monoCount = 0;
    float modWheel = 0.0f, aftertouch = 0.0f, bendNorm = 0.0f;
    Smooth bendS, wheelS, touchS;

    // pattern player
    GridStepper patStepper;
    struct PatNote { int note = -1; double remaining = 0.0; };
    PatNote patNotes[8];
    int lastPatMode = 0;
    int vizPatStep = -1;

    // modulation
    float lfoPhase[2] {}, lfoHold[2] {};
    Tilt tilt;
    Smooth tiltXs, tiltYs;

    // bus
    float busL[2 * kControlInterval] {}, busR[2 * kControlInterval] {};
    Decimator2 decL, decR;
    float driveS = 0.0f;
    Glitch glitch;
    Chorus chorus;
    PingPongDelay delay;
    Reverb reverb;
    Pulse pulse;
    TiltEQ tiltEq;
    Limiter limiter;
    float choWet = 0, dlyWet = 0, revWet = 0, pulseDepth = 0, eqTilt = 0, widthS = 1.0f;
    Smooth outGainS;
    float pulseGainNow = 1.0f, outPeakL = 0, outPeakR = 0;

    std::vector<NoteLogEvent> noteLog;
    bool logEnabled = false;
};

} // namespace am
