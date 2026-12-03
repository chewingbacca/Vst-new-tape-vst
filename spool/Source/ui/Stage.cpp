#include "Stage.h"

namespace sp::ui
{
namespace
{
constexpr int kMaxImagePixels = 620000;
constexpr float kPerspective = 0.42f;      // far edge is 1 / (1 + k) as wide as the near edge
constexpr float kSlabThickness = 9.0f;
constexpr float kFloorDepthRatio = 2.8f;   // floor depth in floor pixels per pixel of slab on screen
constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
constexpr float kPi = juce::MathConstants<float>::pi;
// how fast Split carries each head round the loop, in loops per second at full split
constexpr float kHeadRate[kMaxHeads] = { 0.0f, 0.090f, -0.060f, 0.140f };

juce::String noteName (int note)
{
    static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[((note % 12) + 12) % 12]) + juce::String (note / 12 - 2);
}

inline float frac (float x) noexcept { return x - std::floor (x); }
inline float hash01 (float x) noexcept { return frac (std::sin (x * 127.1f + 11.7f) * 43758.547f); }

/// The reflected room on a strip of chrome, left to right: sky, a hard horizon, the pale floor.
/// shift slides the reflection (tilt, wow); tarnish flattens it towards a dull oxide.
juce::ColourGradient chrome (float x0, float x1, float shift, float tarnish, juce::Colour tint, float tintAmount,
                             float darken, float alpha, bool mirrored)
{
    struct Stop { float pos; uint32_t argb; };
    static constexpr Stop stops[] = {
        { 0.00f, 0xff39424f }, { 0.07f, 0xff7f8a9a }, { 0.17f, 0xfff1f4f8 }, { 0.26f, 0xffffffff }, { 0.36f, 0xffc3cbd6 },
        { 0.46f, 0xffe4e8ee }, { 0.57f, 0xff8f99a8 }, { 0.63f, 0xff39414d }, { 0.67f, 0xffaab3c0 }, { 0.78f, 0xfff3f5f8 },
        { 0.90f, 0xff98a2b0 }, { 1.00f, 0xff303844 } };
    const juce::Colour oxide (0xffa39788);
    auto shade = [&] (uint32_t argb)
    {
        auto c = juce::Colour (argb);
        if (tintAmount > 0.0f) c = c.interpolatedWith (tint.withMultipliedSaturation (0.75f).interpolatedWith (c, 0.35f), tintAmount);
        if (tarnish > 0.0f) c = c.interpolatedWith (oxide.interpolatedWith (c, 0.22f), tarnish * 0.92f);
        if (darken > 0.0f) c = c.interpolatedWith (juce::Colour (0xff232a35), darken);
        return c.withMultipliedAlpha (alpha);
    };
    const int n = (int) std::size (stops);
    juce::ColourGradient g (shade (stops[mirrored ? n - 1 : 0].argb), x0, 0.0f, shade (stops[mirrored ? 0 : n - 1].argb), x1, 0.0f, false);
    for (int i = 1; i < n - 1; ++i)
    {
        const auto& st = stops[mirrored ? n - 1 - i : i];
        const float base = mirrored ? 1.0f - st.pos : st.pos;
        // the ends stay put, the middle slides
        const float p = juce::jlimit (0.01f, 0.99f, base + shift * 4.0f * base * (1.0f - base));
        g.addColour ((double) p, shade (st.argb));
    }
    return g;
}
} // namespace

Stage::Stage (SpoolProcessor& p)
    : proc (p),
      tiltXParam (*p.apvts.getParameter ("tilt_x")),
      tiltYParam (*p.apvts.getParameter ("tilt_y")),
      tiltXAttach (tiltXParam, [this] (float) { repaint(); }, nullptr),
      tiltYAttach (tiltYParam, [this] (float) { repaint(); }, nullptr),
      wearParam (p.apvts.getRawParameterValue ("wear")),
      fadeParam (p.apvts.getRawParameterValue ("fade")),
      ageParam (p.apvts.getRawParameterValue ("macro_age")),
      offsetParam (p.apvts.getRawParameterValue ("head_offset"))
{
    setOpaque (true);
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
    pulse.reset (1.0f);
    for (int i = 0; i < kMaxVoices; ++i) loops[i].seed = 1.0f + (float) i * 3.71f;
    idle.alive = true;
    idle.straight = 1.7f;
    idle.seed = 0.5f;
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
    floorDepth = depthPx * kFloorDepthRatio;
    handleCentre = { cx, nearY - span * (1.0f - 1.0f / (1.0f + kPerspective * 0.5f)) };
    rangeX = halfW * 0.62f;
    rangeY = depthPx * 0.40f;
    floorDirty = true;
    imgScale = 0.0f;
    idle.x.reset (0.0f); idle.z.reset (floorDepth * 0.5f); idle.r.reset (floorDepth * 0.19f * (1.0f - activity));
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

juce::Point<float> Stage::projectFloor (float fx, float fz) const noexcept
{
    return project (fx / halfW, fz / floorDepth);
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
void Stage::layoutLoops (float dt)
{
    // sounding voices from low to high, left to right
    int order[kMaxVoices];
    int n = 0;
    for (int i = 0; i < kMaxVoices; ++i)
        if (frame.voice[i].note >= 0) order[n++] = i;
    std::sort (order, order + n, [this] (int a, int b)
    {
        const int na = frame.voice[a].note, nb = frame.voice[b].note;
        return na != nb ? na < nb : a < b;
    });
    sounding = n;

    const float usable = halfW * 1.74f;
    auto weight = [this] (int slot) { return 0.58f + 0.42f * std::sqrt (juce::jlimit (0.0f, 1.0f, frame.voice[slot].level)); };

    float targetX[kMaxVoices] {}, targetZ[kMaxVoices] {}, targetR[kMaxVoices] {}, straight[kMaxVoices] {};
    if (n > 0 && n <= 4)
    {
        // one row of racetracks; fewer loops are longer
        const float st = n == 1 ? 0.95f : (n == 2 ? 0.62f : (n == 3 ? 0.34f : 0.14f));
        const float gap = 0.34f;
        float sum = 0.0f;
        for (int k = 0; k < n; ++k) sum += weight (order[k]);
        const float base = juce::jmin (floorDepth * 0.26f, usable / (sum * (2.0f * (1.0f + st) + gap)));
        float x = -0.5f * base * sum * (2.0f * (1.0f + st) + gap);
        for (int k = 0; k < n; ++k)
        {
            const int slot = order[k];
            const float r = base * weight (slot), w = r * (2.0f * (1.0f + st) + gap);
            targetX[slot] = x + w * 0.5f; targetZ[slot] = floorDepth * 0.5f; targetR[slot] = r; straight[slot] = st;
            x += w;
        }
    }
    else if (n > 4)
    {
        // two staggered rows of rings
        const float slotW = usable / (float) (n + 1);
        const float base = juce::jmin (floorDepth * 0.165f, slotW * 0.94f);
        for (int k = 0; k < n; ++k)
        {
            const int slot = order[k];
            targetX[slot] = -usable * 0.5f + slotW * (float) (k + 1);
            targetZ[slot] = floorDepth * ((k & 1) == 0 ? 0.30f : 0.70f);
            targetR[slot] = base * weight (slot);
            straight[slot] = 0.0f;
        }
    }

    const float A = (ageParam != nullptr ? ageParam->load (std::memory_order_relaxed) : 0.5f) - 0.5f;
    const float wearRaw = wearParam != nullptr ? wearParam->load (std::memory_order_relaxed) : 0.2f;
    const float wear = juce::jlimit (0.0f, 1.0f, wearRaw * (A < 0.0f ? 1.0f + 2.0f * A : 1.0f) + juce::jmax (0.0f, A) * 1.2f);
    const float fade = fadeParam != nullptr ? fadeParam->load (std::memory_order_relaxed) : 0.1f;
    const float tarnishRate = 0.012f + 0.13f * wear + 0.05f * fade;

    for (int i = 0; i < kMaxVoices; ++i)
    {
        auto& l = loops[i];
        const auto& v = frame.voice[i];
        l.on = v.note >= 0;
        if (l.on)
        {
            if (! l.alive)
            {
                l.alive = true;
                l.x.reset (targetX[i]); l.z.reset (targetZ[i]); l.r.reset (targetR[i] * 0.25f);
                l.straight = straight[i];
                l.tarnish = 0.0f;
                for (auto& d : l.drift) d = 0.0f;
            }
            if (v.printing && ! l.printing) { l.tarnish = 0.0f; for (auto& d : l.drift) d = 0.0f; }
            if (! v.printing && l.printing) l.flash = 1.0f;       // the pass is on tape
            l.note = v.note;
            l.heads = juce::jlimit (1, kMaxHeads, v.heads);
            l.passes = juce::jmax (0, v.passes);
            l.printing = v.printing;
            l.level = juce::jlimit (0.0f, 1.0f, v.level);
            l.phase = frac (v.loopPhase);
            l.split = juce::jlimit (0.0f, 1.0f, v.split);
            l.speed = v.speed;
            l.x.step (targetX[i], dt, 0.070f);
            l.z.step (targetZ[i], dt, 0.080f);
            l.r.step (targetR[i], dt, 0.055f);
            l.straight += (straight[i] - l.straight) * juce::jmin (1.0f, dt * 9.0f);
            const float target = 1.0f - std::exp (-(float) juce::jmax (0, l.passes - 1) * tarnishRate);
            l.tarnish += (target - l.tarnish) * juce::jmin (1.0f, dt * 5.0f);
            for (int h = 1; h < kMaxHeads; ++h)
            {
                if (l.split > 0.004f && ! l.printing) l.drift[h] = frac (l.drift[h] + dt * l.split * kHeadRate[h] + 1.0f);
                else l.drift[h] *= std::exp (-dt / 0.25f);
            }
        }
        else if (l.alive)
        {
            // the loop is lifted off the deck
            l.printing = false;
            l.r.step (0.0f, dt, 0.075f);
            if (l.r.x < 3.0f) l.alive = false;
        }
        l.flash *= std::exp (-dt / 0.22f);
    }
}

void Stage::advance (const FrameData& f, float dt)
{
    dt = juce::jlimit (0.001f, 0.1f, dt);
    frame = f;
    time += dt;

    if (firstFrame)
    {
        firstFrame = false;
        tiltSX.reset (f.tiltX); tiltSY.reset (f.tiltY);
        pulse.reset (f.pulseGain);
        wowS.reset (f.wow);
        lastBeatPhase = f.beatPhase;
    }
    const float beforeX = tiltSX.x, beforeY = tiltSY.x;
    tiltSX.step (juce::jlimit (-1.0f, 1.0f, f.tiltX), dt, 0.050f);
    tiltSY.step (juce::jlimit (-1.0f, 1.0f, f.tiltY), dt, 0.050f);
    pulse.step (juce::jlimit (0.0f, 1.2f, f.pulseGain), dt, 0.018f);
    wowS.step (juce::jlimit (-1.0f, 1.0f, f.wow), dt, 0.030f);

    bool moving = dragging;
    if (std::abs (tiltSX.x - beforeX) + std::abs (tiltSY.x - beforeY) > 2.0e-4f) moving = true;

    // ---- beat bookkeeping
    if (f.beatPhase < lastBeatPhase - 0.4f) ++beatCount;
    lastBeatPhase = f.beatPhase;

    // ---- splice lights: the lane's playhead walks the columns, a firing cell flashes
    const float decay = std::exp (-dt / 0.16f);
    for (auto& c : colGlow)
    {
        c *= decay;
        if (c > 0.01f) moving = true; else c = 0.0f;
    }
    if (f.spliceStep >= 0 && f.spliceStep != lastSpliceStep)
        colGlow[((f.spliceStep % kCols) + kCols) % kCols] = 1.0f;
    lastSpliceStep = f.spliceStep;

    if (f.spliceType != 0)
    {
        spliceGlow = 1.0f;
        spliceKind = f.spliceType;
        spliceCol = f.spliceStep >= 0 ? ((f.spliceStep % kCols) + kCols) % kCols : -1;
    }
    else
        spliceGlow *= std::exp (-dt / 0.09f);
    if (spliceGlow > 0.02f) moving = true; else spliceGlow = 0.0f;
    jitter = spliceGlow > 0.3f ? (rnd() - 0.5f) * 7.0f * spliceGlow : 0.0f;

    // ---- loops
    layoutLoops (dt);
    bool anyAlive = false;
    for (const auto& l : loops) anyAlive = anyAlive || l.alive;
    activity += ((sounding > 0 ? 1.0f : 0.0f) - activity) * juce::jmin (1.0f, dt * 6.0f);
    if (activity < 0.002f) activity = 0.0f;

    // the calm loop at rest: it makes room as soon as something plays
    idle.x.step (0.0f, dt, 0.08f);
    idle.z.step (floorDepth * 0.5f, dt, 0.08f);
    idle.r.step (floorDepth * 0.19f * (1.0f - juce::jmin (1.0f, activity * 1.2f)), dt, 0.070f);
    idle.phase = frac (idle.phase + dt * 0.045f);
    reelAngle = std::fmod (reelAngle + dt * 0.45f, kTwoPi);

    if (anyAlive || activity > 0.0f) moving = true;
    if (std::abs (pulse.x - 1.0f) > 0.003f || std::abs (pulse.v) > 0.01f) moving = true;
    busy = moving;

    if (std::abs (tiltSX.x - floorTiltX) > 0.002f || std::abs (tiltSY.x - floorTiltY) > 0.002f)
        floorDirty = true;

    // at rest the reels keep turning slowly (the editor calls at half rate then)
    repaint();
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
    const float onBeat = env * (0.05f + 0.10f * activity) + 0.62f * duck;
    const float offBeat = 0.20f * duck;
    for (int c = 0; c < kCols; ++c)
        for (int r = 0; r < kRows; ++r)
            addLight (c, r, accent, ((c + r + beatCount) & 1) == 0 ? onBeat : offBeat);

    // the splice lane's playhead: a column of light that fades behind it
    for (int c = 0; c < kCols; ++c)
        if (colGlow[c] > 0.0f)
            for (int r = 0; r < kRows; ++r)
                addLight (c, r, accent, 0.34f * colGlow[c] * (0.65f + 0.35f * (float) (kRows - r) / (float) kRows));

    // loops light the tile they stand on; a printing loop glows red
    for (const auto& l : loops)
        if (l.alive && l.on)
        {
            const int c = juce::jlimit (0, kCols - 1, (int) ((l.x.x / halfW + 1.0f) * 0.5f * (float) kCols));
            const int r = juce::jlimit (0, kRows - 1, (int) (l.z.x / floorDepth * (float) kRows));
            addLight (c, r, l.printing ? col::record : col::pitchClass (l.note), (l.printing ? 0.22f : 0.10f) + 0.18f * l.level + 0.3f * l.flash);
        }

    // splice: the firing step flashes in the colour of its edit, stray tiles flicker
    if (spliceGlow > 0.0f)
    {
        const auto gc = col::splice (spliceKind);
        if (spliceCol >= 0)
            for (int r = 0; r < kRows; ++r)
                addLight (spliceCol, r, gc, spliceGlow * (0.55f + 0.4f * rnd()));
        for (int k = 0; k < 7; ++k)
        {
            const int c = (int) (rnd() * (float) kCols), r = (int) (rnd() * (float) kRows);
            addLight (c, r, (k & 1) != 0 ? gc : col::inkSoft, spliceGlow * ((k & 1) != 0 ? 0.25f + 0.5f * rnd() : 0.12f + 0.2f * rnd()));
        }
    }
}

//==============================================================================
float Stage::ribbonHeight (const Loop& l) const noexcept
{
    // worn tape is thinner
    return (10.0f + 0.30f * l.r.x) * (1.0f - 0.46f * l.tarnish);
}

Stage::Sample Stage::sampleLoop (const Loop& l, float s, float height) const noexcept
{
    // A stadium on the floor. s = 0 is the middle of the near straight; the tape runs to the
    // right, round the far side and back. s in 0.25 .. 0.75 is the far half.
    s = frac (s);
    const float r = l.r.x, a = l.straight * r;
    const float perim = 4.0f * a + kTwoPi * r;
    float d = s * perim, lx = 0.0f, lz = 0.0f, nx = 0.0f, nz = -1.0f;
    if (d < a) { lx = d; lz = -r; }
    else if ((d -= a) < kPi * r)
    {
        const float th = d / r;
        nx = std::sin (th); nz = -std::cos (th);
        lx = a + r * nx; lz = r * nz;
    }
    else if ((d -= kPi * r) < 2.0f * a) { lx = a - d; lz = r; nz = 1.0f; }
    else if ((d -= 2.0f * a) < kPi * r)
    {
        const float th = d / r;
        nx = -std::sin (th); nz = std::cos (th);
        lx = -a + r * nx; lz = r * nz;
    }
    else { d -= kPi * r; lx = -a + d; lz = -r; }

    // wow: slow ripples run along the ribbon
    const float ripple = r * (0.004f + juce::jmin (0.05f, std::abs (wowS.x) * 0.06f)) * std::sin (kTwoPi * 3.0f * s + (float) time * 2.4f + l.seed);
    lx += nx * ripple; lz += nz * ripple;

    Sample out;
    const float fx = l.x.x + lx + wowS.x * 5.0f + jitter, fz = juce::jlimit (floorDepth * 0.02f, floorDepth * 0.98f, l.z.x + lz);
    out.scale = depthScale (fz / floorDepth);
    out.floor = projectFloor (fx, fz);
    out.top = { out.floor.x - tiltSX.x * height * 0.12f, out.floor.y - height * out.scale };
    return out;
}

void Stage::bandPath (juce::Path& p, const Loop& l, float s0, float s1, float height, float lowFrac, float highFrac) const
{
    p.clear();
    const float r = l.r.x;
    const float perimPx = (4.0f * l.straight + kTwoPi) * r;
    const int n = juce::jlimit (2, 40, (int) (std::abs (s1 - s0) * perimPx / 4.5f) + 2);
    juce::Point<float> upper[41];
    for (int i = 0; i <= n; ++i)
    {
        const auto sm = sampleLoop (l, s0 + (s1 - s0) * (float) i / (float) n, height);
        const auto lo = sm.floor + (sm.top - sm.floor) * lowFrac;
        upper[i] = sm.floor + (sm.top - sm.floor) * highFrac;
        if (i == 0) p.startNewSubPath (lo); else p.lineTo (lo);
    }
    if (highFrac > lowFrac)
    {
        for (int i = n; i >= 0; --i) p.lineTo (upper[i]);
        p.closeSubPath();
    }
}

void Stage::drawLoopShadow (juce::Graphics& g, const Loop& l, float height) const
{
    juce::Path p;
    bandPath (p, l, 0.0f, 1.0f, height, 0.0f, 0.0f);
    p.closeSubPath();
    const float w = juce::jmax (2.0f, l.r.x * 0.07f);
    g.setColour (col::shadow.withAlpha (0.055f));
    g.strokePath (p, juce::PathStrokeType (w * 2.6f, juce::PathStrokeType::curved), juce::AffineTransform::translation (1.5f, 2.5f));
    g.setColour (col::shadow.withAlpha (0.13f));
    g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved), juce::AffineTransform::translation (0.8f, 1.2f));
}

void Stage::drawLoopHalf (juce::Graphics& g, const Loop& l, bool back, float height, float alpha) const
{
    if (! back)
    {
        // the glossy floor mirrors the near half faintly
        juce::Path mirror;
        bandPath (mirror, l, -0.25f, 0.25f, height, -0.55f, 0.0f);
        const auto mb = mirror.getBounds();
        const float y0 = sampleLoop (l, 0.0f, height).floor.y;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff7d8898).withAlpha (0.20f * alpha * (1.0f - 0.6f * l.tarnish)), 0.0f, y0 - height * 0.2f,
                                                 juce::Colour (0xff7d8898).withAlpha (0.0f), 0.0f, mb.getBottom(), false));
        g.fillPath (mirror);
    }

    // the half's extent in s, and the places where printed tape meets blank tape
    const float lo = back ? 0.25f : -0.25f, hi = back ? 0.75f : 0.25f;
    float cuts[6];
    int numCuts = 0;
    cuts[numCuts++] = lo;
    if (l.printing)
    {
        if (! back) cuts[numCuts++] = 0.0f;
        for (float c : { l.phase, l.phase - 1.0f })
            if (c > lo + 0.004f && c < hi - 0.004f && std::abs (c) > 0.004f) cuts[numCuts++] = c;
    }
    cuts[numCuts++] = hi;
    for (int i = 1; i < numCuts; ++i)          // a handful of values: insertion sort
        for (int j = i; j > 0 && cuts[j] < cuts[j - 1]; --j)
            std::swap (cuts[j], cuts[j - 1]);

    const float xl = sampleLoop (l, 0.75f, height).floor.x, xr = sampleLoop (l, 0.25f, height).floor.x;
    const float pad = (xr - xl) * 0.02f + 1.0f;
    const float shift = juce::jlimit (-0.2f, 0.2f, -tiltSX.x * 0.10f + wowS.x * 0.10f + 0.012f * std::sin ((float) time * 0.7f + l.seed));
    const auto tint = col::pitchClass (l.note);
    const bool isIdle = &l == &idle;

    juce::Path p;
    for (int k = 0; k + 1 < numCuts; ++k)
    {
        const float s0 = cuts[k], s1 = cuts[k + 1];
        if (s1 - s0 < 0.002f) continue;
        const float mid = frac ((s0 + s1) * 0.5f);
        const bool printed = ! l.printing || mid < l.phase;
        bandPath (p, l, s0, s1, height, 0.0f, 1.0f);
        if (printed)
        {
            // the far half shows the inside of the ribbon: the same room, mirrored and in shade
            g.setGradientFill (chrome (xl - pad, xr + pad, back ? -shift : shift, l.tarnish, tint, isIdle ? 0.0f : 0.10f + 0.08f * l.level,
                                       back ? 0.30f : 0.0f, alpha, back));
            g.fillPath (p);
            // lower part of the strip reflects the floor: darker, and warm when the tiles light up
            juce::Path lower;
            bandPath (lower, l, s0, s1, height, 0.0f, 0.44f);
            g.setColour (juce::Colour (0xff1f2530).withAlpha ((back ? 0.10f : 0.16f) * alpha * (1.0f - 0.5f * l.tarnish)));
            g.fillPath (lower);
            if (! back)
            {
                // a soft specular streak along the strip
                bandPath (lower, l, s0, s1, height, 0.60f, 0.78f);
                g.setColour (juce::Colours::white.withAlpha (0.30f * alpha * (1.0f - l.tarnish)));
                g.fillPath (lower);
                bandPath (lower, l, s0, s1, height, 0.0f, 0.44f);
            }
            const float warm = juce::jlimit (0.0f, 1.0f, (1.0f - pulse.x) * 0.5f + l.flash * 0.5f);
            if (warm > 0.02f)
            {
                g.setColour ((l.flash > 0.05f ? col::record : accent).withAlpha (0.45f * warm * alpha));
                g.fillPath (lower);
            }
        }
        else
        {
            // blank tape waiting for the record head
            g.setColour (juce::Colour (back ? 0xffc3cad4 : 0xffdde2e9).withAlpha (0.88f * alpha));
            g.fillPath (p);
        }

        // edges: a bright lip on top, a hairline where the strip meets the floor
        juce::Path edge;
        bandPath (edge, l, s0, s1, height, 1.0f, 1.0f);
        g.setColour ((printed ? juce::Colours::white : col::lineStrong).withAlpha ((back ? 0.55f : 0.95f) * alpha * (1.0f - 0.6f * l.tarnish)));
        g.strokePath (edge, juce::PathStrokeType (back ? 0.8f : 1.1f, juce::PathStrokeType::curved));
        bandPath (edge, l, s0, s1, height, 0.0f, 0.0f);
        g.setColour (col::ink.withAlpha ((printed ? 0.55f : 0.36f) * alpha));
        g.strokePath (edge, juce::PathStrokeType (0.8f, juce::PathStrokeType::curved));
    }

    // wear: scuffed patches where the oxide shows
    if (l.tarnish > 0.06f && ! l.printing)
    {
        for (int k = 0; k < 7; ++k)
        {
            const float c = hash01 (l.seed + (float) k * 1.37f), w = 0.012f + 0.035f * hash01 (l.seed * 3.1f + (float) k);
            for (float off : { 0.0f, -1.0f })
            {
                const float a0 = juce::jmax (lo, c + off - w), a1 = juce::jmin (hi, c + off + w);
                if (a1 - a0 < 0.004f) continue;
                bandPath (p, l, a0, a1, height, 0.08f + 0.3f * hash01 ((float) k * 9.1f), 0.95f);
                g.setColour (juce::Colour (0xff6f6256).withAlpha (juce::jmin (0.6f, l.tarnish * (0.35f + 0.5f * hash01 ((float) k + l.seed))) * alpha));
                g.fillPath (p);
            }
        }
    }

    // at rest: a copper splice mark travels round with the tape
    if (isIdle)
    {
        const float s = frac (l.phase + 0.5f) - 0.5f;   // -0.5 .. 0.5
        const bool onBack = std::abs (s) > 0.25f;
        if (onBack == back)
        {
            bandPath (p, l, l.phase - 0.006f, l.phase + 0.006f, height, 0.0f, 1.0f);
            g.setColour (accent.withAlpha ((back ? 0.6f : 0.95f) * alpha));
            g.fillPath (p);
        }
    }
}

void Stage::drawHeads (juce::Graphics& g, const Loop& l, bool back, float height) const
{
    const float offset = offsetParam != nullptr ? offsetParam->load (std::memory_order_relaxed) : 0.25f;
    const float size = juce::jlimit (0.55f, 1.25f, l.r.x / (floorDepth * 0.16f));
    auto isBack = [] (float s) { s = frac (s); return s > 0.25f && s < 0.75f; };

    for (int h = l.heads - 1; h >= 0; --h)
    {
        const float s = l.phase - (float) h * offset + l.drift[h];
        if (isBack (s) != back) continue;
        const auto sm = sampleLoop (l, s, height);
        const float k = sm.scale * size;
        const auto c = (h == 0 ? accent : accent.interpolatedWith (col::ink, 0.16f + 0.12f * (float) h)).withAlpha (back ? 0.8f : 1.0f);
        const juce::Point<float> tip (sm.top.x, sm.top.y - 7.0f * k);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.drawLine ({ sm.floor.translated (0.0f, 1.0f), tip }, 4.0f * k);
        g.setColour (c);
        g.drawLine ({ sm.floor.translated (0.0f, 1.0f), tip }, 2.3f * k);
        const float d = (h == 0 ? 8.5f : 7.0f) * k;
        g.setColour (juce::Colours::white);
        g.fillEllipse (juce::Rectangle<float> (d + 2.4f, d + 2.4f).withCentre (tip));
        g.setColour (c);
        g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (tip));
        if (d >= 7.0f && l.heads > 1)
        {
            g.setColour (juce::Colours::white);
            g.setFont (font (d * 0.82f, true));
            g.drawText (juce::String (h + 1), juce::Rectangle<float> (d + 4.0f, d + 2.0f).withCentre (tip), juce::Justification::centred, false);
        }
    }

    // the record head rides just ahead of the playback heads during the print
    if (l.printing && isBack (l.phase + 0.004f) == back)
    {
        const auto sm = sampleLoop (l, l.phase + 0.004f, height);
        const float k = sm.scale * size;
        const float throb = 0.5f + 0.5f * std::sin ((float) time * 11.0f);
        const juce::Point<float> tip (sm.top.x, sm.top.y - 5.0f * k);
        const float halo = (13.0f + 5.0f * throb) * k;
        g.setColour (col::record.withAlpha (0.10f + 0.08f * throb));
        g.fillEllipse (juce::Rectangle<float> (halo * 2.0f, halo * 2.0f).withCentre (tip.translated (0.0f, height * sm.scale * 0.4f)));
        g.setColour (col::record.withAlpha (0.22f));
        g.fillEllipse (juce::Rectangle<float> (halo * 1.8f, halo * 0.7f).withCentre (sm.floor));
        g.setColour (juce::Colours::white);
        g.drawLine ({ sm.floor.translated (0.0f, 1.5f), tip }, 6.2f * k);
        g.setColour (col::record);
        g.drawLine ({ sm.floor.translated (0.0f, 1.5f), tip }, 4.2f * k);
        const float d = 10.0f * k;
        g.setColour (juce::Colours::white);
        g.fillEllipse (juce::Rectangle<float> (d + 2.6f, d + 2.6f).withCentre (tip));
        g.setColour (col::record);
        g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (tip));
        g.setColour (juce::Colours::white);
        g.fillEllipse (juce::Rectangle<float> (d * 0.36f, d * 0.36f).withCentre (tip));
    }
}

void Stage::drawReel (juce::Graphics& g, float fx, float fz, float radius, float angle, float alpha) const
{
    auto disc = [&] (juce::Path& p, float ox, float oz, float rad)
    {
        p.clear();
        for (int i = 0; i < 28; ++i)
        {
            const float th = kTwoPi * (float) i / 28.0f;
            const auto pt = projectFloor (fx + ox + rad * std::cos (th) + wowS.x * 5.0f, fz + oz + rad * std::sin (th));
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        p.closeSubPath();
    };
    const float sc = depthScale (fz / floorDepth);
    const float lift = 5.0f * sc;
    juce::Path p;
    disc (p, 0.0f, 0.0f, radius);
    const auto bounds = p.getBounds();
    g.setColour (col::shadow.withAlpha (0.12f * alpha));
    g.fillPath (p, juce::AffineTransform::translation (1.5f, 2.5f));
    // rim, then the top face lifted off the floor
    g.setColour (juce::Colour (0xff6b7584).withAlpha (alpha));
    g.fillPath (p);
    const auto up = juce::AffineTransform::translation (0.0f, -lift);
    juce::ColourGradient face (juce::Colour (0xffffffff).withAlpha (alpha), bounds.getX(), bounds.getY(),
                               juce::Colour (0xffc5ccd6).withAlpha (alpha), bounds.getRight(), bounds.getBottom(), false);
    face.addColour (0.55, juce::Colour (0xffeef1f5).withAlpha (alpha));
    g.setGradientFill (face);
    g.fillPath (p, up);
    g.setColour (col::inkSoft.withAlpha (0.8f * alpha));
    g.strokePath (p, juce::PathStrokeType (0.8f), up);

    // three windows turning with the reel
    for (int k = 0; k < 3; ++k)
    {
        const float th = angle + kTwoPi * (float) k / 3.0f;
        disc (p, std::cos (th) * radius * 0.56f, std::sin (th) * radius * 0.56f, radius * 0.24f);
        g.setColour (juce::Colour (0xffd9dee6).withAlpha (alpha));
        g.fillPath (p, up);
        g.setColour (col::inkSoft.withAlpha (0.55f * alpha));
        g.strokePath (p, juce::PathStrokeType (0.7f), up);
    }
    // hub
    disc (p, 0.0f, 0.0f, radius * 0.22f);
    g.setColour (col::ink.withAlpha (alpha));
    g.fillPath (p, up);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (alpha), bounds.getCentreX() - radius * 0.2f * sc, 0.0f,
                                             juce::Colour (0xff5d6775).withAlpha (alpha), bounds.getCentreX() + radius * 0.25f * sc, 0.0f, false));
    g.fillPath (p, up.translated (0.0f, -lift * 0.6f));
    g.setColour (accent.withAlpha (alpha));
    disc (p, 0.0f, 0.0f, radius * 0.07f);
    g.fillPath (p, up.translated (0.0f, -lift * 0.6f));
}

void Stage::drawLoopLabel (juce::Graphics& g, const Loop& l, bool compact) const
{
    const auto sm = sampleLoop (l, 0.0f, 0.0f);
    juce::String text = noteName (l.note), detail;
    if (! compact)
    {
        if (l.printing) detail = "REC";
        else if (l.passes > 0) detail = "PASS " + juce::String (l.passes);
        if (std::abs (l.speed) >= 0.5f) detail << (detail.isEmpty() ? "" : "  ") << (l.speed > 0.0f ? "+" : "") << juce::String (l.speed, 1);
    }
    const auto fNote = font (9.2f, true, 0.06f), fDetail = font (8.0f, true, 0.08f);
    const float wn = textWidth (fNote, text), wd = detail.isEmpty() ? 0.0f : textWidth (fDetail, detail) + 6.0f;
    auto pill = juce::Rectangle<float> (wn + wd + 20.0f, 13.0f).withCentre ({ sm.floor.x, sm.floor.y + 10.5f });
    pill = pill.constrainedWithin (inner.reduced (4.0f, 3.0f));
    g.setColour (juce::Colours::white.withAlpha (0.86f));
    g.fillRoundedRectangle (pill, 6.5f);
    g.setColour (l.printing ? col::record : col::pitchClass (l.note));
    g.fillEllipse (pill.getX() + 5.0f, pill.getCentreY() - 2.5f, 5.0f, 5.0f);
    g.setColour (col::ink);
    g.setFont (fNote);
    g.drawText (text, pill.withTrimmedLeft (13.0f).withWidth (wn + 2.0f), juce::Justification::centredLeft, false);
    if (detail.isNotEmpty())
    {
        g.setColour (l.printing ? col::record : col::inkFaint);
        g.setFont (fDetail);
        g.drawText (detail, pill.withTrimmedLeft (13.0f + wn + 5.0f), juce::Justification::centredLeft, false);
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

        // the sixteen splice steps along the front edge: one notch per step, longer every four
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
    floorDirty = true;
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
    computeGrid();
    computeLights();

    // Place the image on whole physical pixels so it is blitted 1:1 whenever possible.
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

        // the splice playhead notch on the front edge
        if (frame.spliceStep >= 0)
        {
            const int c = ((frame.spliceStep % kCols) + kCols) % kCols;
            const auto a = grid[c][0], b = grid[c + 1][0];
            g.setColour (col::ink);
            g.fillRect (juce::Rectangle<float> (a.x + 2.0f, juce::jmin (a.y, b.y) + 1.5f, b.x - a.x - 4.0f, 2.5f));
        }

        // splice: a couple of scanline bands of the floor tear sideways
        if (spliceGlow > 0.3f)
            for (int k = 0; k < 3; ++k)
            {
                const float bandH = 5.0f + 14.0f * rnd();
                const float yTop = grid[0][kRows].y, yBottom = grid[0][0].y + kSlabThickness;
                const float y = yTop + rnd() * juce::jmax (1.0f, yBottom - yTop - bandH);
                const float dx = (rnd() - 0.5f) * 30.0f * spliceGlow;
                juce::Graphics::ScopedSaveState band (g);
                g.reduceClipRegion (juce::Rectangle<float> (inner.getX(), y, inner.getWidth(), bandH).toNearestInt());
                g.setOpacity (1.0f);
                g.drawImageTransformed (floorImage, t.translated (dx, 0.0f));
                g.setColour (col::splice (spliceKind).withAlpha (0.10f));
                g.fillRect (inner.getX(), y, inner.getWidth(), bandH);
            }

        // ---- the tape: far loops first
        const Loop* order[kMaxVoices + 1];
        int n = 0;
        if (idle.r.x > 4.0f) order[n++] = &idle;
        for (const auto& l : loops)
            if (l.alive && l.r.x > 2.0f) order[n++] = &l;
        std::sort (order, order + n, [] (const Loop* a, const Loop* b) { return a->z.x > b->z.x; });

        for (int i = 0; i < n; ++i)
        {
            const auto& l = *order[i];
            const bool isIdle = &l == &idle;
            const float h = ribbonHeight (l);
            const float alpha = isIdle ? juce::jlimit (0.0f, 1.0f, l.r.x / (floorDepth * 0.08f)) : juce::jlimit (0.0f, 1.0f, l.r.x / 10.0f);
            drawLoopShadow (g, l, h);
            drawLoopHalf (g, l, true, h, alpha);
            if (isIdle)
            {
                const float a = l.straight * l.r.x;
                drawReel (g, l.x.x - a, l.z.x, l.r.x * 0.80f, reelAngle, alpha);
                drawReel (g, l.x.x + a, l.z.x, l.r.x * 0.80f, reelAngle + 0.7f, alpha);
            }
            else if (l.on)
                drawHeads (g, l, true, h);
            drawLoopHalf (g, l, false, h, alpha);
            if (! isIdle && l.on)
                drawHeads (g, l, false, h);
        }
        for (int i = 0; i < n; ++i)
            if (order[i] != &idle && order[i]->on && order[i]->r.x > 8.0f)
                drawLoopLabel (g, *order[i], sounding > 6);
    }

    // ---- captions in the corners of the void
    {
        auto caption = inner.reduced (12.0f, 8.0f).withHeight (12.0f);
        g.setFont (font (9.0f, true, 0.12f));
        if (sounding == 0)
        {
            g.setColour (col::inkFaint);
            g.drawText ("AT REST", caption, juce::Justification::centredLeft, false);
        }
        else
        {
            int printing = 0, oldest = 0;
            for (const auto& l : loops)
                if (l.alive && l.on) { printing += l.printing ? 1 : 0; oldest = juce::jmax (oldest, l.passes); }
            juce::String text = juce::String (sounding) + (sounding == 1 ? " LOOP" : " LOOPS");
            if (oldest > 0) text << "   OLDEST PASS " << oldest;
            g.setColour (col::inkSoft);
            g.drawText (text, caption, juce::Justification::centredLeft, false);
            if (printing > 0)
            {
                const float w = textWidth (g.getCurrentFont(), text);
                g.setColour (col::record);
                g.fillEllipse (caption.getX() + w + 12.0f, caption.getCentreY() - 3.0f, 6.0f, 6.0f);
                g.drawText ("PRINTING " + juce::String (printing), caption.withTrimmedLeft (w + 22.0f), juce::Justification::centredLeft, false);
            }
        }

        juce::String right;
        if (spliceGlow > 0.3f)
        {
            static const char* const names[7] = { "", "REPEAT 1/8", "REPEAT 1/16", "REPEAT 1/32", "REVERSE", "TAPE STOP", "GATE" };
            right = "SPLICE " + juce::String (juce::jmax (0, spliceCol) + 1).paddedLeft ('0', 2) + "   " + names[juce::jlimit (0, 6, spliceKind)];
            g.setColour (col::splice (spliceKind));
        }
        else if (frame.spliceStep >= 0)
        {
            right = "SPLICE " + juce::String (((frame.spliceStep % kCols) + kCols) % kCols + 1).paddedLeft ('0', 2);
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

} // namespace sp::ui
