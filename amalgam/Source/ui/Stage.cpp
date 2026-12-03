#include "Stage.h"

namespace am::ui
{
namespace
{
constexpr int kMaxImagePixels = 620000;
constexpr float kPerspective = 0.42f;      // far edge is 1 / (1 + k) as wide as the near edge
constexpr float kSlabThickness = 9.0f;
constexpr float kFlatten = 0.80f;          // droplets seen from above the horizon: slightly oblate
constexpr float kPoolRadius = 40.0f;

inline float pitchToX (float pitch) noexcept
{
    return juce::jlimit (-0.90f, 0.90f, (pitch - 60.0f) / 36.0f * 0.86f);
}

inline float depthFor (int note) noexcept
{
    const float h = (float) (((note % 12) + 12) % 12) * 0.6180339f;
    return 0.30f + 0.40f * (h - std::floor (h));
}

juce::String noteName (int note)
{
    static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[((note % 12) + 12) % 12]) + juce::String (note / 12 - 2);
}
} // namespace

Stage::Stage (AmalgamProcessor& p)
    : proc (p),
      tiltXParam (*p.apvts.getParameter ("tilt_x")),
      tiltYParam (*p.apvts.getParameter ("tilt_y")),
      tiltXAttach (tiltXParam, [this] (float) { repaint(); }, nullptr),
      tiltYAttach (tiltYParam, [this] (float) { repaint(); }, nullptr)
{
    setOpaque (true);
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
    pulse.reset (1.0f);
}

float Stage::rnd() noexcept
{
    rng = rng * 1664525u + 1013904223u;
    return (float) (rng >> 8) * (1.0f / 16777216.0f);
}

void Stage::resized()
{
    const auto b = getLocalBounds().toFloat();
    tray = b.reduced (3.0f, 2.0f).withTrimmedBottom (3.0f);
    inner = tray.reduced (7.0f);
    cx = inner.getCentreX();
    nearY = inner.getBottom() - 30.0f;
    depthPx = juce::jmax (30.0f, inner.getHeight() - 30.0f - 24.0f);
    halfW = juce::jmax (60.0f, inner.getWidth() * 0.5f - 44.0f);
    span = depthPx * (1.0f + kPerspective) / kPerspective;
    handleCentre = { cx, nearY - span * (1.0f - 1.0f / (1.0f + kPerspective * 0.5f)) };
    rangeX = halfW * 0.62f;
    rangeY = depthPx * 0.40f;
    floorDirty = blobDirty = true;
    imgScale = 0.0f;
}

float Stage::depthScale (float Z) const noexcept { return 1.0f / (1.0f + kPerspective * Z); }

juce::Point<float> Stage::project (float X, float Z) const noexcept
{
    // One-point perspective onto the slab. Tilt X rolls it (one side dips), tilt Y pitches it.
    const float tx = tiltSX.x, ty = tiltSY.x;
    const float s = depthScale (Z);
    return { cx + X * halfW * s - tx * (Z - 0.5f) * 16.0f,
             nearY - span * (1.0f - s) + (Z - 0.5f) * ty * 15.0f + X * tx * 13.0f * s };
}

juce::Point<float> Stage::handlePoint (float tx, float ty) const noexcept
{
    return { handleCentre.x + tx * rangeX, handleCentre.y - ty * rangeY };
}

void Stage::computeGrid()
{
    for (int i = 0; i <= kCols; ++i)
        for (int j = 0; j <= kRows; ++j)
            grid[i][j] = project (-1.0f + 2.0f * (float) i / (float) kCols, (float) j / (float) kRows);
}

void Stage::tilePath (juce::Path& p, int col, int row, float inset) const
{
    juce::Point<float> q[4] = { grid[col][row], grid[col + 1][row], grid[col + 1][row + 1], grid[col][row + 1] };
    const auto c = (q[0] + q[1] + q[2] + q[3]) * 0.25f;
    for (auto& pt : q)
    {
        const auto d = c - pt;
        pt += juce::Point<float> (d.x > 0.0f ? inset : -inset, d.y > 0.0f ? inset : -inset);
    }
    p.clear();
    p.startNewSubPath (q[0]); p.lineTo (q[1]); p.lineTo (q[2]); p.lineTo (q[3]);
    p.closeSubPath();
}

//==============================================================================
void Stage::advance (const FrameData& f, float dt)
{
    dt = juce::jlimit (0.001f, 0.1f, dt);
    const bool phaseMoved = std::abs (f.beatPhase - frame.beatPhase) > 1.0e-5f || std::abs (f.pulseGain - frame.pulseGain) > 1.0e-4f;
    frame = f;
    time += dt;

    if (firstFrame)
    {
        firstFrame = false;
        tiltSX.reset (f.tiltX); tiltSY.reset (f.tiltY);
        pulse.reset (f.pulseGain);
        lastBeatPhase = f.beatPhase;
    }
    const float beforeX = tiltSX.x, beforeY = tiltSY.x;
    tiltSX.step (juce::jlimit (-1.0f, 1.0f, f.tiltX), dt, 0.050f);
    tiltSY.step (juce::jlimit (-1.0f, 1.0f, f.tiltY), dt, 0.050f);
    pulse.step (juce::jlimit (0.0f, 1.2f, f.pulseGain), dt, 0.018f);

    bool moving = dragging;
    if (std::abs (tiltSX.x - beforeX) + std::abs (tiltSY.x - beforeY) > 2.0e-4f) moving = true;

    // ---- beat bookkeeping
    if (f.beatPhase < lastBeatPhase - 0.4f) ++beatCount;
    lastBeatPhase = f.beatPhase;

    // ---- pattern / glitch lights
    const float decay = std::exp (-dt / 0.16f);
    for (auto& c : colGlow)
    {
        c *= decay;
        if (c > 0.01f) moving = true; else c = 0.0f;
    }
    if (f.patternStep >= 0 && f.patternStep != lastPatternStep)
        colGlow[((f.patternStep % kCols) + kCols) % kCols] = 1.0f;
    lastPatternStep = f.patternStep;

    if (f.glitchType != 0)
    {
        glitchGlow = 1.0f;
        glitchKind = f.glitchType;
        glitchCol = ((f.glitchStep % kCols) + kCols) % kCols;
    }
    else
        glitchGlow *= std::exp (-dt / 0.09f);
    if (glitchGlow > 0.02f) moving = true; else glitchGlow = 0.0f;

    // ---- the idle pool slides downhill
    poolX = juce::jlimit (-0.8f, 0.8f, tiltSX.x * 0.50f);
    poolZ = juce::jlimit (0.18f, 0.82f, 0.50f + tiltSY.x * 0.24f);

    // ---- droplets
    float massOut = 0.0f, wobbleSum = 0.0f;
    int sounding = 0;
    for (int i = 0; i < kMaxVoices; ++i)
    {
        auto& d = drops[i];
        const auto& v = f.voice[i];
        d.on = v.note >= 0;
        if (d.on)
        {
            ++sounding;
            if (! d.alive)
            {
                d.alive = true;
                d.x.reset (poolX); d.z.reset (poolZ); d.r.reset (3.0f); d.split.reset (0.0f);
            }
            d.note = v.note;
            d.count = juce::jlimit (1, kMaxDroplets, v.droplets);
            d.level = juce::jlimit (0.0f, 1.0f, v.level);
            d.wobble = juce::jlimit (-1.0f, 1.0f, v.wobble);
            d.x.step (pitchToX (v.pitch), dt, 0.060f);
            d.z.step (depthFor (v.note), dt, 0.075f);
            d.r.step (12.0f + 21.0f * std::sqrt (d.level), dt, 0.045f);
            d.split.step (juce::jlimit (0.0f, 1.0f, v.split), dt, 0.035f);
            wobbleSum += d.wobble;
        }
        else if (d.alive)
        {
            // melts back into the pool
            d.wobble *= std::exp (-dt / 0.08f);
            d.x.step (poolX, dt, 0.10f);
            d.z.step (poolZ, dt, 0.10f);
            d.r.step (7.0f, dt, 0.10f);
            d.split.step (0.0f, dt, 0.05f);
            const float dx = (d.x.x - poolX) * halfW, dz = (d.z.x - poolZ) * depthPx;
            if (dx * dx + dz * dz < poolR * poolR * 0.20f) d.alive = false;
        }
        if (d.alive)
        {
            moving = true;
            massOut += d.r.x * d.r.x;
        }
    }
    activity += ((sounding > 0 ? 1.0f : 0.0f) - activity) * juce::jmin (1.0f, dt * 5.0f);
    poolWobble.step (wobbleSum * 0.35f, dt, 0.02f);
    const float mass = 1.0f - juce::jmin (0.62f, massOut / (kPoolRadius * kPoolRadius) * 0.30f);
    poolR = kPoolRadius * std::sqrt (mass) * (0.93f + 0.07f * juce::jlimit (0.0f, 1.2f, pulse.x));

    if (std::abs (pulse.x - 1.0f) > 0.003f || std::abs (pulse.v) > 0.01f || activity > 0.02f) moving = true;
    busy = moving;

    if (std::abs (tiltSX.x - floorTiltX) > 0.002f || std::abs (tiltSY.x - floorTiltY) > 0.002f)
        floorDirty = true;

    if (moving || phaseMoved || floorDirty)
    {
        blobDirty = true;
        repaint();
    }
}

//==============================================================================
void Stage::addLight (int c, int r, juce::Colour colour, float alpha)
{
    if (c < 0 || c >= kCols || r < 0 || r >= kRows || alpha <= 0.0f) return;
    auto& l = lights[c][r];
    l.r += colour.getFloatRed() * alpha;
    l.g += colour.getFloatGreen() * alpha;
    l.b += colour.getFloatBlue() * alpha;
    l.a += alpha;
}

void Stage::computeLights()
{
    for (auto& column : lights)
        for (auto& l : column)
            l = {};

    // the beat: alternate tiles flash on the beat and fade; the Pulse duck drives the depth
    const float env = std::pow (1.0f - juce::jlimit (0.0f, 1.0f, frame.beatPhase), 2.2f);
    const float duck = juce::jlimit (0.0f, 1.0f, 1.0f - pulse.x);
    const float onBeat = env * (0.05f + 0.09f * activity) + 0.62f * duck;
    const float offBeat = 0.20f * duck;
    for (int c = 0; c < kCols; ++c)
        for (int r = 0; r < kRows; ++r)
            addLight (c, r, accent, ((c + r + beatCount) & 1) == 0 ? onBeat : offBeat);

    // the pattern step: a column of light that fades behind the playhead
    for (int c = 0; c < kCols; ++c)
        if (colGlow[c] > 0.0f)
            for (int r = 0; r < kRows; ++r)
                addLight (c, r, accent, 0.55f * colGlow[c] * (0.65f + 0.35f * (float) (kRows - r) / (float) kRows));

    // droplets light the tile they sit on
    for (const auto& d : drops)
        if (d.alive && d.on)
        {
            const int c = juce::jlimit (0, kCols - 1, (int) ((d.x.x + 1.0f) * 0.5f * (float) kCols));
            const int r = juce::jlimit (0, kRows - 1, (int) (d.z.x * (float) kRows));
            addLight (c, r, col::pitchClass (d.note), 0.20f + 0.40f * d.level);
        }

    // glitch: the active step flashes in the colour of its edit, stray tiles flicker
    if (glitchGlow > 0.0f)
    {
        const auto gc = col::glitch (glitchKind);
        if (glitchCol >= 0)
            for (int r = 0; r < kRows; ++r)
                addLight (glitchCol, r, gc, glitchGlow * (0.55f + 0.4f * rnd()));
        for (int k = 0; k < 7; ++k)
        {
            const int c = (int) (rnd() * (float) kCols), r = (int) (rnd() * (float) kRows);
            addLight (c, r, (k & 1) != 0 ? gc : col::ink, glitchGlow * (0.25f + 0.5f * rnd()));
        }
    }
}

void Stage::buildScene()
{
    const float S = imgScale;
    scene.clear();
    scene.lightX = juce::jlimit (-1.0f, 1.0f, -tiltSX.x * 0.8f);
    scene.lightY = juce::jlimit (-1.0f, 1.0f, tiltSY.x * 0.8f);
    scene.frost = 0.0f;
    scene.shadow = 1.0f;
    scene.reflection = 0.26f;

    const float jitter = glitchGlow > 0.3f ? 3.0f * glitchGlow : 0.0f;

    auto put = [&] (float X, float Z, float radius, float squash, float amp, int note, float tint)
    {
        if (amp < 0.02f || radius < 0.5f) return;
        auto* b = scene.add();
        if (b == nullptr) return;
        X = juce::jlimit (-0.95f, 0.95f, X);
        Z = juce::jlimit (0.10f, 0.92f, Z);
        const float s = depthScale (Z);
        auto p = project (X, Z);
        if (jitter > 0.0f) p.x += (rnd() - 0.5f) * 2.0f * jitter;
        const float rx = radius * s * (1.0f + squash), ry = radius * s * kFlatten / (1.0f + squash);
        b->x = p.x * S;
        b->y = (p.y - ry * 0.55f) * S;
        b->rx = rx * S; b->ry = ry * S;
        b->angle = 0.0f; b->amp = amp; b->lift = 0.0f;
        b->contactY = (p.y + ry * 0.45f) * S;
        b->castsShadow = true;
        if (note >= 0 && tint > 0.0f)
        {
            const auto c = col::pitchClass (note);
            b->tintR = c.getFloatRed(); b->tintG = c.getFloatGreen(); b->tintB = c.getFloatBlue();
            b->tint = tint;
        }
        else
            b->tint = 0.0f;
    };

    // ---- the pool: a calm body with a slow breathing rim
    const float pw = juce::jlimit (-0.28f, 0.28f, poolWobble.x * 0.25f);
    const float breathe = 1.0f + 0.014f * std::sin ((float) time * 0.9f);
    put (poolX, poolZ, poolR * breathe, pw, 1.0f, -1, 0.0f);
    const float lobeDist = poolR * 0.46f / halfW;
    for (int i = 0; i < 5; ++i)
    {
        const float th = (float) i * 1.2566f + (float) time * 0.11f;
        const float rr = 1.0f + 0.07f * std::sin ((float) time * (0.9f + 0.17f * (float) i) + (float) i * 2.1f) + 0.35f * poolWobble.x * std::cos (2.0f * th);
        put (poolX + std::cos (th) * lobeDist * rr, poolZ + std::sin (th) * lobeDist * rr * 1.6f * halfW / depthPx * 0.5f,
             poolR * 0.52f, pw, 0.5f, -1, 0.0f);
        scene.balls[(size_t) scene.numBalls - 1].castsShadow = false;
    }

    // ---- one droplet per voice; it fans out into its unison droplets with Split
    for (const auto& d : drops)
    {
        if (! d.alive) continue;
        const float squash = juce::jlimit (-0.3f, 0.3f, d.wobble * 0.30f);
        const float tint = d.on ? 0.30f + 0.28f * d.level : 0.22f;
        const float e = d.count > 1 ? smoothstep01 (d.split.x * 1.15f) : 0.0f;
        put (d.x.x, d.z.x, d.r.x * std::sqrt (1.0f - 0.72f * e), squash, 1.0f, d.note, tint);
        if (e > 0.02f)
        {
            const float sub = d.r.x * (0.50f + 0.34f / std::sqrt ((float) d.count)) * (0.55f + 0.45f * e);
            for (int k = 0; k < d.count; ++k)
            {
                const float fan = ((float) k / (float) (d.count - 1) - 0.5f) * 2.0f;
                const float dx = fan * e * (0.050f + 0.022f * (float) d.count);
                const float dz = ((k & 1) != 0 ? 0.085f : -0.085f) * e * (1.0f - 0.5f * std::abs (fan));
                put (d.x.x + dx, d.z.x + dz, sub, squash * 0.6f, juce::jmin (1.0f, e * 1.4f), d.note, juce::jmin (1.0f, tint + 0.15f));
            }
        }
    }
}

//==============================================================================
void Stage::renderFloor()
{
    floorTiltX = tiltSX.x; floorTiltY = tiltSY.x;
    floorDirty = false;
    computeGrid();

    juce::Graphics g (floorImage);
    g.addTransform (juce::AffineTransform::scale (imgScale));
    g.fillAll (col::background);

    // ---- tray
    softShadow (g, tray, 13.0f, 8.0f, 0.10f, 2.5f);
    g.setColour (juce::Colours::white);
    g.fillRoundedRectangle (tray, 13.0f);
    g.setColour (col::line);
    g.drawRoundedRectangle (tray.reduced (0.5f), 13.0f, 1.0f);

    juce::Path clip;
    clip.addRoundedRectangle (inner, 8.0f);
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (clip);

        // the void the slab floats in
        juce::ColourGradient sky (juce::Colour (0xfffbfcfe), 0.0f, inner.getY(), juce::Colour (0xffe1e6ee), 0.0f, inner.getBottom(), false);
        sky.addColour (0.55, juce::Colour (0xfff1f4f8));
        g.setGradientFill (sky);
        g.fillRect (inner);

        const auto nl = grid[0][0], nr = grid[kCols][0], fl = grid[0][kRows], fr = grid[kCols][kRows];

        // shadow far below
        for (int i = 5; i >= 1; --i)
        {
            const float e = (float) i * 5.0f;
            juce::Path sh;
            sh.startNewSubPath (nl.x + 30.0f - e, nl.y + 17.0f);
            sh.lineTo (nr.x - 30.0f + e, nr.y + 17.0f);
            sh.lineTo (nr.x - 60.0f + e, nr.y + 23.0f + e * 0.35f);
            sh.lineTo (nl.x + 60.0f - e, nl.y + 23.0f + e * 0.35f);
            sh.closeSubPath();
            g.setColour (col::shadow.withAlpha (0.028f));
            g.fillPath (sh);
        }

        // slab: front face, accent seam, top
        juce::Path front;
        front.startNewSubPath (nl); front.lineTo (nr);
        front.lineTo (nr.x - 1.5f, nr.y + kSlabThickness); front.lineTo (nl.x + 1.5f, nl.y + kSlabThickness);
        front.closeSubPath();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd3d9e2), 0.0f, nl.y, juce::Colour (0xffaeb6c3), 0.0f, nl.y + kSlabThickness + 6.0f, false));
        g.fillPath (front);
        g.setColour (accent);
        g.drawLine ({ { nl.x + 1.0f, nl.y + kSlabThickness - 2.2f }, { nr.x - 1.0f, nr.y + kSlabThickness - 2.2f } }, 2.0f);

        juce::Path top;
        top.startNewSubPath (nl); top.lineTo (nr); top.lineTo (fr); top.lineTo (fl);
        top.closeSubPath();
        g.setColour (juce::Colour (0xffd6dbe3));
        g.fillPath (top);

        // tiles: two pale tones, a touch hazier with distance
        juce::Path tile;
        for (int r = 0; r < kRows; ++r)
            for (int c = 0; c < kCols; ++c)
            {
                tilePath (tile, c, r, 0.9f);
                const float haze = (float) r / (float) (kRows - 1);
                const auto base = ((c + r) & 1) == 0 ? juce::Colour (0xfffcfdfe) : juce::Colour (0xfff1f3f7);
                g.setColour (base.interpolatedWith (juce::Colour (0xffe9edf3), 0.45f * haze));
                g.fillPath (tile);
            }

        // bar markers along the front edge: one notch per step, longer every four
        for (int c = 0; c <= kCols; ++c)
        {
            const auto p = grid[c][0];
            g.setColour (col::inkSoft.withAlpha ((c % 4) == 0 ? 0.75f : 0.35f));
            g.fillRect (p.x - 0.5f, p.y + 1.0f, 1.0f, (c % 4) == 0 ? 4.5f : 2.5f);
        }

        g.setColour (col::inkFaint.withAlpha (0.9f));
        g.setFont (font (8.5f, false, 0.14f));
        g.drawText ("DRAG TO TILT  /  DOUBLE-CLICK TO LEVEL", inner.reduced (11.0f, 5.0f), juce::Justification::bottomLeft, false);
    }
    g.setColour (col::lineStrong.withAlpha (0.85f));
    g.drawRoundedRectangle (inner.reduced (0.25f), 8.0f, 1.0f);
}

void Stage::ensureBuffers (float physicalScale)
{
    const float w = (float) getWidth(), h = (float) getHeight();
    float s = juce::jlimit (0.5f, 4.0f, physicalScale);
    const float maxScale = std::sqrt ((float) kMaxImagePixels / juce::jmax (1.0f, w * h));
    s = juce::jmin (s, maxScale);
    if (std::abs (s - imgScale) < 0.002f && floorImage.isValid()) return;
    imgScale = s;
    const int iw = juce::jmax (8, juce::roundToInt (w * s)), ih = juce::jmax (8, juce::roundToInt (h * s));
    floorImage = juce::Image (juce::Image::RGB, iw, ih, true, juce::SoftwareImageType());
    renderer.setSize (iw, ih, s < 1.25f ? 2 : 3);
    floorDirty = blobDirty = true;
}

double Stage::benchmark (int frames, float pixelScale)
{
    const int w = juce::jmax (8, juce::roundToInt ((float) getWidth() * pixelScale));
    const int h = juce::jmax (8, juce::roundToInt ((float) getHeight() * pixelScale));
    juce::Image target (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
    double total = 0.0;
    for (int i = 0; i < frames; ++i)
    {
        advance (frame, 1.0f / 60.0f);
        blobDirty = true;
        const auto t0 = juce::Time::getHighResolutionTicks();
        {
            juce::Graphics g (target);
            g.addTransform (juce::AffineTransform::scale (pixelScale));
            paint (g);
        }
        total += juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
    }
    return total * 1000.0 / (double) juce::jmax (1, frames);
}

void Stage::paint (juce::Graphics& g)
{
    const float phys = g.getInternalContext().getPhysicalPixelScaleFactor();
    ensureBuffers (phys);
    if (floorDirty) renderFloor();
    if (blobDirty)
    {
        buildScene();
        renderer.render (scene);
        blobDirty = false;
    }
    computeGrid();
    computeLights();

    // Place the images on whole physical pixels so they are blitted 1:1 whenever possible.
    juce::Point<float> origin;
    if (auto* top = getTopLevelComponent())
    {
        const float display = phys / juce::jmax (0.01f, rootScale);
        const auto p = top->getLocalPoint (this, juce::Point<float>()) * display;
        origin = { (std::round (p.x) - p.x) / phys, (std::round (p.y) - p.y) / phys };
    }
    const auto t = juce::AffineTransform::scale (1.0f / imgScale).translated (origin);

    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
    g.setOpacity (1.0f);
    g.drawImageTransformed (floorImage, t);

    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (inner.toNearestInt());

        // ---- lit tiles
        juce::Path tile;
        for (int r = 0; r < kRows; ++r)
            for (int c = 0; c < kCols; ++c)
            {
                const auto& l = lights[c][r];
                if (l.a < 0.012f) continue;
                const float inv = 1.0f / l.a;
                tilePath (tile, c, r, 0.9f);
                g.setColour (juce::Colour::fromFloatRGBA (l.r * inv, l.g * inv, l.b * inv, juce::jmin (0.92f, l.a)));
                g.fillPath (tile);
            }

        // the playhead notch on the front edge
        if (frame.patternStep >= 0)
        {
            const int c = ((frame.patternStep % kCols) + kCols) % kCols;
            const auto a = grid[c][0], b = grid[c + 1][0];
            g.setColour (col::ink);
            g.fillRect (juce::Rectangle<float> (a.x + 2.0f, juce::jmin (a.y, b.y) + 1.5f, b.x - a.x - 4.0f, 2.5f));
        }

        g.setOpacity (1.0f);
        g.drawImageTransformed (renderer.getImage(), t);

        // glitch: a couple of scanline bands tear sideways
        if (glitchGlow > 0.3f)
            for (int k = 0; k < 3; ++k)
            {
                const float bandH = 5.0f + 14.0f * rnd();
                const float y = inner.getY() + rnd() * (inner.getHeight() - bandH);
                const float dx = (rnd() - 0.5f) * 30.0f * glitchGlow;
                juce::Graphics::ScopedSaveState band (g);
                g.reduceClipRegion (juce::Rectangle<float> (inner.getX(), y, inner.getWidth(), bandH).toNearestInt());
                g.setOpacity (1.0f);
                g.drawImageTransformed (floorImage, t.translated (dx, 0.0f));
                g.drawImageTransformed (renderer.getImage(), t.translated (dx, 0.0f));
                g.setColour (col::glitch (glitchKind).withAlpha (0.10f));
                g.fillRect (inner.getX(), y, inner.getWidth(), bandH);
            }
    }

    // ---- captions in the corners of the void
    {
        auto caption = inner.reduced (12.0f, 8.0f).withHeight (12.0f);
        g.setFont (font (9.0f, true, 0.12f));
        juce::String notes;
        int shown = 0;
        float x = caption.getX();
        for (const auto& d : drops)
        {
            if (! (d.alive && d.on) || shown >= 6) continue;
            const auto name = noteName (d.note);
            g.setColour (col::pitchClass (d.note));
            g.fillEllipse (x, caption.getCentreY() - 2.5f, 5.0f, 5.0f);
            g.setColour (col::inkSoft);
            g.drawText (name, juce::Rectangle<float> (x + 8.0f, caption.getY(), 26.0f, caption.getHeight()), juce::Justification::centredLeft, false);
            x += 36.0f;
            ++shown;
        }
        if (shown == 0)
        {
            g.setColour (col::inkFaint);
            g.drawText ("AT REST", caption, juce::Justification::centredLeft, false);
        }

        juce::String right;
        if (glitchGlow > 0.3f)
        {
            static const char* const names[7] = { "", "REPEAT 1/8", "REPEAT 1/16", "REPEAT 1/32", "REVERSE", "TAPE DROP", "GATE" };
            right = names[juce::jlimit (0, 6, glitchKind)];
            g.setColour (col::glitch (glitchKind));
        }
        else if (frame.patternStep >= 0)
        {
            right = "STEP " + juce::String (((frame.patternStep % kCols) + kCols) % kCols + 1).paddedLeft ('0', 2);
            g.setColour (col::inkSoft);
        }
        if (right.isNotEmpty())
            g.drawText (right, caption, juce::Justification::centredRight, false);
    }

    // ---- tilt target handle
    const float tx = tiltXParam.convertFrom0to1 (tiltXParam.getValue());
    const float ty = tiltYParam.convertFrom0to1 (tiltYParam.getValue());
    const auto h = handlePoint (tx, ty);
    const bool active = hover || dragging;
    if (active || std::abs (tx) + std::abs (ty) > 0.004f)
    {
        const float hr = dragging ? 8.0f : (active ? 7.0f : 5.5f);
        const auto ring = juce::Rectangle<float> (hr * 2.0f, hr * 2.0f).withCentre (h);
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.fillEllipse (ring);
        g.setColour (accent.withAlpha (dragging ? 0.25f : 0.10f));
        g.fillEllipse (ring);
        g.setColour (accent);
        g.drawEllipse (ring, 1.4f);
        g.fillEllipse (juce::Rectangle<float> (3.2f, 3.2f).withCentre (h));
        static const juce::Point<float> dirs[4] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
        for (auto d : dirs)
            g.drawLine ({ h + d * (hr + 2.0f), h + d * (hr + 5.5f) }, 1.2f);
    }
    if (active)
    {
        g.setColour (col::inkSoft);
        g.setFont (font (9.5f, true, 0.06f));
        const auto text = "TILT  X " + juce::String (tx, 2) + "   Y " + juce::String (ty, 2);
        g.drawText (text, inner.reduced (12.0f, 5.0f), juce::Justification::bottomRight, false);
    }
}

//==============================================================================
void Stage::setTiltFromMouse (juce::Point<float> p)
{
    const float tx = juce::jlimit (-1.0f, 1.0f, (p.x - handleCentre.x) / rangeX);
    const float ty = juce::jlimit (-1.0f, 1.0f, (handleCentre.y - p.y) / rangeY);
    tiltXAttach.setValueAsPartOfGesture (tx);
    tiltYAttach.setValueAsPartOfGesture (ty);
}

void Stage::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || e.getNumberOfClicks() > 1) return;   // the double-click handler recentres
    dragging = true;
    tiltXAttach.beginGesture();
    tiltYAttach.beginGesture();
    setTiltFromMouse (e.position);
    repaint();
}

void Stage::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging) setTiltFromMouse (e.position);
}

void Stage::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    tiltXAttach.endGesture();
    tiltYAttach.endGesture();
    repaint();
}

void Stage::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    tiltXAttach.setValueAsCompleteGesture (0.0f);
    tiltYAttach.setValueAsCompleteGesture (0.0f);
    repaint();
}

void Stage::mouseEnter (const juce::MouseEvent&) { hover = true; repaint(); }
void Stage::mouseExit (const juce::MouseEvent&) { hover = false; repaint(); }

} // namespace am::ui
