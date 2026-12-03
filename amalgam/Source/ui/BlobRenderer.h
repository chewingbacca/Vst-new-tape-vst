// Software metaball renderer for the mercury blob.
//
// A scalar field (sum of compact kernels, one per "ball") and its analytic gradient are
// accumulated on a coarse grid, bilinearly interpolated to every pixel and shaded as chrome:
// the gradient gives a pseudo-normal, which indexes a procedural sphere-mapped environment.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <vector>

namespace am::ui
{
struct BlobBall
{
    float x = 0, y = 0;          // centre on the floor, image pixels
    float rx = 10, ry = 10;      // radii of the visible outline along its principal axes, pixels
    float angle = 0;             // rotation of the rx axis, radians
    float amp = 1.0f;            // field strength (1 = outline exactly at rx/ry when isolated)
    float lift = 0;              // height above the floor: drawn displaced upwards, shadow stays put
    float contactY = 0;          // y of the line where the drop (or the body it is part of) meets the floor
    float tintR = 1, tintG = 1, tintB = 1;
    float tint = 0;              // 0 = neutral silver .. 1 = strongly coloured reflection
    bool castsShadow = true;     // parts of a bigger body can leave the shadow to its core
};

struct BlobScene
{
    static constexpr int kMaxBalls = 128;
    std::array<BlobBall, kMaxBalls> balls;
    int numBalls = 0;
    float lightX = 0, lightY = 0;   // shifts the reflected environment (follows the dish tilt), -1..1
    float frost = 0;                // 0 = liquid chrome .. 1 = frozen
    float shadow = 1.0f;            // contact shadow strength
    float reflection = 0.22f;       // strength of the mirror image on the glossy floor (0 = off)

    void clear() noexcept { numBalls = 0; }
    BlobBall* add() noexcept { return numBalls < kMaxBalls ? &balls[(size_t) numBalls++] : nullptr; }
};

class BlobRenderer
{
public:
    BlobRenderer();

    /// Allocates the buffers (message thread, on resize only). cell = coarse grid pitch in pixels.
    void setSize (int widthPx, int heightPx, int cellPx);
    int getWidth() const noexcept { return width; }
    int getHeight() const noexcept { return height; }

    /// Renders the scene into the image (premultiplied ARGB, transparent where there is no liquid).
    void render (const BlobScene&);
    const juce::Image& getImage() const noexcept { return image; }

private:
    struct Node { float f, fx, fy, s, tr, tg, tb, tw, hr; };

    void buildEnvironment();
    void blendEnvironment (float frost);
    void splat (const BlobBall&, bool mirror);
    void addField (float cx, float cy, float a, float b, float c, float ext, float amp, float rMin,
                   float tintR, float tintG, float tintB, float tint);
    void addShadow (float cx, float cy, float a, float b, float c, float ext, float amp);
    void shade (juce::Image::BitmapData&, const BlobScene&, bool mirror);
    void resetGrid();

    int width = 0, height = 0, cell = 2, gw = 0, gh = 0;
    std::vector<Node> grid, rowBuf;
    std::vector<int> spanMin, spanMax;
    std::vector<uint8_t> rowDirty;
    std::vector<uint32_t> envChrome, envFrost, env;
    float currentFrost = -1.0f;
    juce::Image image;
};

} // namespace am::ui
