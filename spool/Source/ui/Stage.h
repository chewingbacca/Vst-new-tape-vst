// The hero: a slab of pale tiles in perspective carrying the tape. Every sounding voice is one
// closed loop of liquid-chrome ribbon standing on its edge (size = level, order = pitch): a red
// record head prints the first pass, playback heads travel round it, and the ribbon tarnishes
// and thins pass after pass. At rest a single calm loop runs round two slowly turning reels.
// The tiles strobe with the beat and flash on splices. Dragging tilts the slab (Tilt X / Tilt Y).
#pragma once
#include "Theme.h"
#include "../PluginProcessor.h"

namespace sp::ui
{
class Stage final : public juce::Component,
                    public AccentClient
{
public:
    static constexpr int kCols = 16, kRows = 5;

    explicit Stage (SpoolProcessor&);

    /// Steps the animation and schedules a repaint when something visibly changed.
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
    /// One loop of ribbon on the floor (floor pixels: x across, z into the picture).
    struct Loop
    {
        bool alive = false, on = false, printing = false;
        int note = 60, heads = 1, passes = 0;
        Damped x, z, r;
        float straight = 0.5f;            // half length of the straights, in radii
        float level = 0, phase = 0, split = 0, speed = 0, tarnish = 0, flash = 0;
        float drift[kMaxHeads] {};        // how far Split has carried each head from its place
        float seed = 0;
    };
    struct Light { float r = 0, g = 0, b = 0, a = 0; };
    struct Sample { juce::Point<float> floor, top; float scale; };

    void ensureBuffers (float physicalScale);
    void renderFloor();
    void computeGrid();
    void computeLights();
    void layoutLoops (float dt);
    void addLight (int col, int row, juce::Colour, float alpha);
    void tilePath (juce::Path&, int col, int row, float inset) const;
    float depthScale (float Z) const noexcept;
    juce::Point<float> project (float X, float Z) const noexcept;
    juce::Point<float> projectFloor (float fx, float fz) const noexcept;
    juce::Point<float> handlePoint (float tx, float ty) const noexcept;
    void setTiltFromMouse (juce::Point<float>);
    float rnd() noexcept;

    Sample sampleLoop (const Loop&, float s, float height) const noexcept;
    void bandPath (juce::Path&, const Loop&, float s0, float s1, float height, float lowFrac, float highFrac) const;
    void drawLoopShadow (juce::Graphics&, const Loop&, float height) const;
    void drawLoopHalf (juce::Graphics&, const Loop&, bool back, float height, float alpha) const;
    void drawHeads (juce::Graphics&, const Loop&, bool back, float height) const;
    void drawReel (juce::Graphics&, float fx, float fz, float radius, float angle, float alpha) const;
    void drawLoopLabel (juce::Graphics&, const Loop&, bool compact) const;
    float ribbonHeight (const Loop&) const noexcept;

    SpoolProcessor& proc;
    juce::RangedAudioParameter& tiltXParam;
    juce::RangedAudioParameter& tiltYParam;
    juce::ParameterAttachment tiltXAttach, tiltYAttach;
    std::atomic<float>* wearParam = nullptr;
    std::atomic<float>* fadeParam = nullptr;
    std::atomic<float>* ageParam = nullptr;
    std::atomic<float>* offsetParam = nullptr;
    juce::Colour accent { col::copper };

    // geometry (base pixels, local)
    juce::Rectangle<float> tray, inner;
    float cx = 0, nearY = 0, halfW = 100, depthPx = 100, span = 300, floorDepth = 400;
    juce::Point<float> handleCentre;
    float rangeX = 100, rangeY = 40;
    float rootScale = 1.0f;
    juce::Point<float> grid[kCols + 1][kRows + 1];

    // simulation
    FrameData frame;
    Damped tiltSX, tiltSY, pulse, wowS;
    Loop loops[kMaxVoices];
    Loop idle;
    float colGlow[kCols] {}, spliceGlow = 0, activity = 0, lastBeatPhase = 0, reelAngle = 0, jitter = 0;
    int beatCount = 0, lastSpliceStep = -1, spliceCol = -1, spliceKind = 0, sounding = 0;
    Light lights[kCols][kRows];
    double time = 0;
    uint32_t rng = 0x2545f491u;
    bool busy = false, firstFrame = true;

    // rendering
    juce::Image floorImage;
    float imgScale = 0.0f;
    bool floorDirty = true;
    float floorTiltX = 100, floorTiltY = 100;
    bool hover = false, dragging = false;
};

} // namespace sp::ui
