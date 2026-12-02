// Plain-data parameter block handed to the engine once per host block.
// These are *effective* values: macros have already been applied.
#pragma once
#include "Util.h"

namespace qs
{
struct StreamParams
{
    bool on = false;
    float level = 1.0f;        // linear
    float pan = 0.0f;          // -1..1
    float sizeMs = 80.0f;      // 1..1000
    float density = 12.0f;     // grains per second (free mode)
    float jitter = 0.5f;       // 0 metronomic .. 1 random intervals (free mode)
    float position = 0.1f;     // seconds behind the write head
    float spray = 0.1f;        // 0..1 random position range
    float pitch = 0.0f;        // semitones
    float scatter = 0.0f;      // semitones of random pitch range
    float reverse = 0.0f;      // probability
    float spread = 0.5f;       // random stereo placement
    float shape = 0.25f;       // window: 0 smooth .. 0.5 boxy .. 1 pluck
    float bubble = 0.0f;       // -1..1: pitch chirp at grain onset (+ = rises into pitch)
    bool sync = false;
    int division = 10;         // index into kDivisions
    float swing = 0.0f;        // 0..1
    float prob = 1.0f;         // trigger probability
    int pitchMode = 0;         // PitchMode
    float splitAmount = 0.0f;  // 0..1 how far droplets fly apart
    int splitRate = 3;         // index into kPeriods
    int splitVoices = 3;       // 2..6
    float glideMs = 0.0f;      // roll time
    float glideCurve = 0.5f;   // -1 late .. 0 linear .. 1 settling
    float bounceProb = 0.0f;
    int bounceCount = 6;
    float bounceAccel = 0.6f;  // -1 decelerating .. 1 accelerating
    float bounceDecay = 0.75f; // gain per bounce
};

struct EngineParams
{
    float inGain = 1.0f, outGain = 1.0f, mix = 0.5f;
    bool freeze = false;
    float feedback = 0.0f;     // grains -> buffer, 0..0.95
    int key = 0, scale = 1, chord = 0;
    StreamParams stream[kNumStreams];

    // Wobble
    float wobPitch = 0.0f;     // semitones at full swing
    float wobAmp = 0.0f;       // 0..1
    float wobRate = 6.0f;      // Hz
    float wobDamp = 0.3f;      // 0 rings long .. 1 dead
    float wobSens = 0.5f;      // transient sensitivity

    // Tilt
    float tiltX = 0.0f, tiltY = 0.0f;
    float tiltInertia = 0.5f;  // 0 light .. 1 heavy
    float tiltSlosh = 0.5f;    // 0 damped .. 1 sloshy
    float tiltToPos = 0.0f;    // -1..1 (x 2 s)
    float tiltToPitch = 0.0f;  // semitones at full tilt
    float tiltToPan = 0.0f;    // 0..1
    float driftRate = 0.2f;    // Hz
    float driftDepth = 0.0f;   // 0..1

    // Chrome resonator
    bool resOn = false;
    float resMix = 0.3f, resDecay = 1.5f, resBright = 0.6f, resStructure = 0.3f, resPing = 0.0f;
    int resOctave = 1;

    // Chorus
    bool choOn = false;
    float choMix = 0.4f, choRate = 0.4f, choDepth = 0.4f;

    // Ping-pong delay
    bool dlyOn = false;
    float dlyMix = 0.25f, dlyFeedback = 0.4f, dlyTone = 0.6f, dlyWidth = 1.0f;
    int dlyDivision = 6;

    // Reverb
    bool revOn = false;
    int revMode = 0;           // 0 plate, 1 space
    float revMix = 0.25f, revDecay = 2.0f, revSize = 0.5f, revBright = 0.7f, revShimmer = 0.0f;

    // Pulse
    bool pulseOn = false;
    float pulseDepth = 0.5f, pulseShape = 0.5f;
    int pulseDivision = 4;

    // Tone / output
    bool eqOn = true;
    float eqTilt = 0.0f;       // -1..1 (x 6 dB)
    bool widthOn = true;
    float width = 1.0f;        // 0..2
    bool limOn = true;
};

} // namespace qs
