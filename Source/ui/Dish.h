// The hero: a lab dish holding the mercury blob. It is the X/Y tilt control and the
// visualiser for split / roll / bounce / wobble / grains.
#pragma once
#include "BlobRenderer.h"
#include "Theme.h"
#include "../PluginProcessor.h"

namespace qs::ui
{
/// One frame of audio-thread state, copied out of VizState by the editor.
struct FrameData
{
    float blobX = 0, blobY = 0, blobVX = 0, blobVY = 0;
    float wobbleX = 0, wobbleY = 0;
    float split[kNumStreams] {};
    int splitVoices[kNumStreams] {};
    float streamLevel[kNumStreams] {};
    int activeGrains = 0;
    float pulseGain = 1.0f, beatPhase = 0;
    float inLevel = 0, outLevelL = 0, outLevelR = 0, limiterGR = 1.0f;
    float bufferFill = 0;
    bool frozen = false;
    float bpm = 120.0f;
};

class Dish final : public juce::Component
{
public:
    explicit Dish (QuicksilverProcessor&);

    void addEvent (const GrainEvent&);
    /// Steps the liquid simulation and schedules a repaint when something visibly changed.
    void advance (const FrameData&, float dt);
    void setRootScale (float s) { rootScale = s; }
    /// True while something is moving (the editor halves the frame rate otherwise).
    bool isBusy() const noexcept { return busy; }
    /// Steps and renders the blob n times; returns the mean cost of one render in milliseconds.
    double benchmark (int frames, float pixelScale);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

private:
    struct Particle
    {
        bool alive = false;
        int stream = 0, parentDrop = -1;
        float age = 0, life = 0.5f, radius = 5, spin = 0;
        juce::Point<float> offset;
    };
    struct Bouncer
    {
        bool active = false, returning = false;
        Damped x, y;
        float hopT = 0, hopDur = 0.3f, height = 30, sinceEvent = 10, squash = 0, gain0 = 1, pan = 0;
        bool landed = true;
    };
    struct Drop { Damped x, y; bool placed = false; };

    void ensureBuffers (float physicalScale);
    void renderFloor();
    void buildScene();
    juce::Point<float> blobCentre() const;
    juce::Point<float> tiltToPoint (float tx, float ty) const;
    juce::Point<float> project (float X, float Y, float tx, float ty) const;
    void setTiltFromMouse (juce::Point<float>);
    float mainRadius() const;
    static juce::Point<float> sectorDir (int stream) noexcept;

    QuicksilverProcessor& proc;
    juce::RangedAudioParameter& tiltXParam;
    juce::RangedAudioParameter& tiltYParam;
    juce::ParameterAttachment tiltXAttach, tiltYAttach;

    // geometry (base pixels, local)
    juce::Rectangle<float> tray, floorArea;
    juce::Point<float> centre;
    float rangeX = 100, rangeY = 60;
    float rootScale = 1.0f;

    // simulation
    FrameData frame;
    Damped bx, by, wx, wy, pulse, frost, tiltSX, tiltSY;
    Damped split[kNumStreams], level[kNumStreams];
    float velX = 0, velY = 0;
    double time = 0;
    Drop drops[kNumStreams][6];
    std::array<Particle, 44> particles;
    Bouncer bouncers[kNumStreams];
    int spawnedThisFrame = 0;
    uint32_t rng = 0x2545f491u;
    bool busy = false, firstFrame = true;
    float lastSignature = -1.0e9f;

    // rendering
    BlobRenderer renderer;
    BlobScene scene;
    juce::Image floorImage;
    float imgScale = 0.0f;
    bool floorDirty = true, blobDirty = true;
    float floorTiltX = 100, floorTiltY = 100, floorFrost = -1;
    bool hover = false, dragging = false;
};

} // namespace qs::ui
