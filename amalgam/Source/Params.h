// Parameter definitions, APVTS layout and the macro mapping that produces AmParams.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/AmParams.h"

namespace am
{
struct ParamInfo
{
    enum Type { Float, Bool, Choice, Int };
    juce::String id, name;
    Type type = Float;
    float min = 0.0f, max = 1.0f, def = 0.0f;
    float mid = 0.0f;              // value at the centre of the control (0 = linear)
    juce::String unit;             // "", "%", "ms", "s", "Hz", "dB", "st", "ct", "x"
    juce::StringArray choices;
    juce::String group;            // UI grouping hint
};

/// Every parameter, in host order. Step parameters use ids "step1_type" .. "step16_pitch",
/// "glitch1_type" .. "glitch16_type"; modulation slots "mod1_src" .. "mod8_amt".
const std::vector<ParamInfo>& allParams();
const ParamInfo* findParam (const juce::String& id);

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

/// Reads the parameter atomics and applies the macros.
class ParamReader
{
public:
    explicit ParamReader (juce::AudioProcessorValueTreeState&);
    void read (AmParams& out) const noexcept;

private:
    using P = std::atomic<float>*;
    P viscosity, dropletsMacro, chrome, glitchMacro, pulseMacro, space;
    P outGain, key, scale, chord, voiceMode, bendRange, masterTune, velSens;
    P shapeA, octaveA, levelA, shapeB, semiB, fineB, levelB, levelSub, subOctave, levelNoise, metal, sheen;
    P cutoff, reso, morph, envAmount, keyTrack, tube;
    P envA[3], envD[3], envS[3], envR[3];
    P lfoRate[2], lfoSync[2], lfoDiv[2], lfoShape[2];
    P modSrc[kModSlots], modDst[kModSlots], modAmt[kModSlots];
    P droplets, detune, spread, splitAmount, splitCycle, splitTime, glide, glideCurve;
    P bounceOn, bounceCount, bounceDiv, bounceAccel, bounceDecay;
    P wobPitch, wobFilter, wobAmp, wobRate, wobDamp;
    P tiltX, tiltY, tiltInertia, tiltSlosh, driftRate, driftDepth, tiltShape, tiltCutoff, tiltSheen, tiltPan;
    P patMode, patDiv, patOctaves, patLength, patSwing, patGate, patProb;
    P stepType[kSteps], stepPitch[kSteps];
    P glitchOn, glitchDiv, glitchProb, glitchMix, glitchType[kSteps];
    P drive, choOn, choMix, choRate, choDepth, dlyOn, dlyMix, dlyTime, dlyFeedback, dlyTone, dlyWidth;
    P revOn, revMode, revMix, revDecay, revSize, revBright, revShimmer;
    P pulseOn, pulseDepth, pulseRate, pulseShape, pulseFilter, eqTilt, width, limOn;
};

} // namespace am
