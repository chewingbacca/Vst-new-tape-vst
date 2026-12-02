// Parameter definitions, APVTS layout and the macro mapping that produces EngineParams.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/EngineParams.h"

namespace qs
{
struct ParamInfo
{
    enum Type { Float, Bool, Choice, Int };
    juce::String id, name;
    Type type = Float;
    float min = 0.0f, max = 1.0f, def = 0.0f;
    float mid = 0.0f;              // value at the centre of the control (0 = linear)
    juce::String unit;             // "", "%", "ms", "s", "Hz", "dB", "st", "x"
    juce::StringArray choices;
    juce::String group;            // UI grouping hint
};

/// Every parameter, in host order. Stream parameters use ids "s1_size" .. "s4_size".
const std::vector<ParamInfo>& allParams();
const ParamInfo* findParam (const juce::String& id);
inline juce::String streamId (int streamIndex, const char* suffix) { return "s" + juce::String (streamIndex + 1) + "_" + suffix; }

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

/// Reads the parameter atomics and applies the macros.
class ParamReader
{
public:
    explicit ParamReader (juce::AudioProcessorValueTreeState&);
    void read (EngineParams& out) const noexcept;

private:
    struct StreamPtrs
    {
        std::atomic<float>*on, *level, *pan, *size, *density, *jitter, *position, *spray, *pitch, *scatter, *reverse,
            *spread, *shape, *bubble, *sync, *division, *swing, *prob, *pitchMode, *splitAmount, *splitRate,
            *splitVoices, *glide, *glideCurve, *bounceProb, *bounceCount, *bounceAccel, *bounceDecay;
    };
    StreamPtrs st[kNumStreams];
    std::atomic<float>*viscosity, *droplets, *flow, *chrome, *pulseMacro, *space, *mix, *inGain, *outGain, *freeze,
        *feedback, *key, *scale, *chord, *wobPitch, *wobAmp, *wobRate, *wobDamp, *wobSens, *tiltX, *tiltY,
        *tiltInertia, *tiltSlosh, *tiltPos, *tiltPitch, *tiltPan, *driftRate, *driftDepth, *resOn, *resMix,
        *resDecay, *resBright, *resStructure, *resPing, *resOctave, *choOn, *choMix, *choRate, *choDepth, *dlyOn,
        *dlyMix, *dlyTime, *dlyFeedback, *dlyTone, *dlyWidth, *revOn, *revMode, *revMix, *revDecay, *revSize,
        *revBright, *revShimmer, *pulseOn, *pulseDepth, *pulseRate, *pulseShape, *eqOn, *eqTilt, *widthOn, *width,
        *limOn;
};

} // namespace qs
