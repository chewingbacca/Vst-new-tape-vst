// The hero: a slab of pale tiles in perspective carrying the liquid metal. Every sounding voice
// is a chrome droplet (size = level, position = pitch) that buds off the idle pool, splits,
// wobbles and melts back. The tiles strobe with the beat, light the pattern step and flash on
// glitches. Dragging tilts the slab (Tilt X / Tilt Y).
#pragma once
#include "BlobRenderer.h"
#include "Theme.h"
#include "../PluginProcessor.h"

namespace am::ui
{
class Stage final : public juce::Component,
                    public AccentClient
{
public:
    static constexpr int kCols = 16, kRows = 5;

    explicit Stage (AmalgamProcessor&);

    /// Steps the liquid simulation and schedules a repaint when something visibly changed.
    void advance (const FrameData&, float dt);
    void setRootScale (float s) { rootScale = s; }
    void setAccent (juce::Colour c) override { accent = c; floorDirty = true; repaint(); }
    /// True while something is moving (the editor halves the frame rate otherwise).
    bool isBusy() const noexcept { return busy; }
    /// Steps and renders the stage n times into an offscreen image of the given pixel scale;
    /// returns the mean cost of one complete paint in milliseconds.
    double benchmark (int frames, float pixelScale);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    struct Drop
    {
        bool alive = false, on = false;
        int note = 60, count = 1;
        Damped x, z, r, split;
        float wobble = 0, level = 0;
    };
    struct Light { float r = 0, g = 0, b = 0, a = 0; };

    void ensureBuffers (float physicalScale);
    void renderFloor();
    void buildScene();
    void computeGrid();
    void computeLights();
    void addLight (int col, int row, juce::Colour, float alpha);
    void tilePath (juce::Path&, int col, int row, float inset) const;
    float depthScale (float Z) const noexcept;
    juce::Point<float> project (float X, float Z) const noexcept;
    juce::Point<float> handlePoint (float tx, float ty) const noexcept;
    void setTiltFromMouse (juce::Point<float>);
    float rnd() noexcept;

    AmalgamProcessor& proc;
    juce::RangedAudioParameter& tiltXParam;
    juce::RangedAudioParameter& tiltYParam;
    juce::ParameterAttachment tiltXAttach, tiltYAttach;
    juce::Colour accent { col::cobalt };

    // geometry (base pixels, local)
    juce::Rectangle<float> tray, inner;
    float cx = 0, nearY = 0, halfW = 100, depthPx = 100, span = 300;
    juce::Point<float> handleCentre;
    float rangeX = 100, rangeY = 40;
    float rootScale = 1.0f;
    juce::Point<float> grid[kCols + 1][kRows + 1];

    // simulation
    FrameData frame;
    Damped tiltSX, tiltSY, pulse, poolWobble;
    Drop drops[kMaxVoices];
    float poolX = 0, poolZ = 0.5f, poolR = 30;
    float colGlow[kCols] {}, glitchGlow = 0, activity = 0, lastBeatPhase = 0;
    int beatCount = 0, lastPatternStep = -1, glitchCol = -1, glitchKind = 0;
    Light lights[kCols][kRows];
    double time = 0;
    uint32_t rng = 0x2545f491u;
    bool busy = false, firstFrame = true;

    // rendering
    BlobRenderer renderer;
    BlobScene scene;
    juce::Image floorImage;
    float imgScale = 0.0f;
    bool floorDirty = true, blobDirty = true;
    float floorTiltX = 100, floorTiltY = 100;
    bool hover = false, dragging = false;
};

} // namespace am::ui
