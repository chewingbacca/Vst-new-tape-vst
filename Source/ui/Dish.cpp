#include "Dish.h"

namespace qs::ui
{
namespace
{
constexpr float kPi = juce::MathConstants<float>::pi;
constexpr int kMaxImagePixels = 620000;

inline float ease (float t) noexcept { return smoothstep01 (t); }

inline juce::Point<float> rotated (juce::Point<float> p, float a) noexcept
{
    const float c = std::cos (a), s = std::sin (a);
    return { p.x * c - p.y * s, p.x * s + p.y * c };
}
} // namespace

Dish::Dish (QuicksilverProcessor& p)
    : proc (p),
      tiltXParam (*p.apvts.getParameter ("tilt_x")),
      tiltYParam (*p.apvts.getParameter ("tilt_y")),
      tiltXAttach (tiltXParam, [] (float) {}, nullptr),
      tiltYAttach (tiltYParam, [] (float) {}, nullptr)
{
    setOpaque (true);
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
    pulse.reset (1.0f);
}

juce::Point<float> Dish::sectorDir (int stream) noexcept
{
    // stream 1 upper-left, 2 upper-right, 3 lower-right, 4 lower-left
    static const float a[4] = { -0.75f * kPi, -0.25f * kPi, 0.25f * kPi, 0.75f * kPi };
    const float t = a[stream & 3];
    return { std::cos (t), std::sin (t) };
}

void Dish::resized()
{
    const auto b = getLocalBounds().toFloat();
    tray = b.reduced (4.0f, 4.0f).withTrimmedBottom (3.0f);
    floorArea = tray.reduced (9.0f);
    centre = floorArea.getCentre();
    rangeX = floorArea.getWidth() * 0.5f - 104.0f;
    rangeY = floorArea.getHeight() * 0.5f - 84.0f;
    floorDirty = blobDirty = true;
    imgScale = 0.0f;
}

juce::Point<float> Dish::tiltToPoint (float tx, float ty) const
{
    return { centre.x + tx * rangeX, centre.y - ty * rangeY };
}

juce::Point<float> Dish::blobCentre() const
{
    return tiltToPoint (bx.x, by.x);
}

float Dish::mainRadius() const
{
    int n = 0;
    float out = 0.0f;
    for (int s = 0; s < kNumStreams; ++s)
        if (frame.splitVoices[s] > 0) { ++n; out += ease (split[s].x); }
    const float mass = 1.0f - 0.5f * out / (float) juce::jmax (1, n);
    return (50.0f + 3.0f * (float) n) * std::sqrt (mass) * (0.90f + 0.10f * juce::jlimit (0.0f, 1.2f, pulse.x));
}

//==============================================================================
void Dish::addEvent (const GrainEvent& e)
{
    const int s = e.stream & 3;
    auto rnd = [this]
    {
        rng = rng * 1664525u + 1013904223u;
        return (float) (rng >> 8) * (1.0f / 16777216.0f);
    };

    if ((e.flags & 1) != 0)
    {
        // a bounce repeat: (re)launch this stream's bouncing droplet
        auto& b = bouncers[s];
        const auto c = blobCentre();
        if (! b.active)
        {
            b.active = true;
            b.x.reset (c.x); b.y.reset (c.y);
            b.gain0 = juce::jmax (1.0e-4f, e.gain);
            b.hopDur = 0.34f;
        }
        else if (b.sinceEvent > 0.02f)
        {
            b.hopDur = juce::jlimit (0.07f, 0.5f, b.sinceEvent * 0.94f);
        }
        if (e.gain > b.gain0) b.gain0 = e.gain;
        b.returning = false;
        b.hopT = 0.0f;
        b.landed = false;
        b.height = 46.0f * std::pow (juce::jlimit (0.05f, 1.0f, e.gain / b.gain0), 0.7f) * juce::jlimit (0.35f, 1.0f, b.hopDur / 0.3f);
        b.sinceEvent = 0.0f;
        b.pan = e.pan;
        return;
    }

    if (spawnedThisFrame >= 4) return;
    for (auto& p : particles)
    {
        if (p.alive) continue;
        ++spawnedThisFrame;
        const float R = mainRadius();
        const float sp = ease (split[s].x);
        const int voices = frame.splitVoices[s];
        p.alive = true;
        p.stream = s;
        p.age = 0.0f;
        p.life = juce::jlimit (0.22f, 1.4f, 0.18f + e.lengthSec * 1.3f);
        p.radius = 3.0f + 6.5f * std::sqrt (juce::jlimit (0.0f, 1.0f, e.gain));
        p.spin = (0.45f + 0.5f * rnd()) * ((e.flags & 4) != 0 ? -1.0f : 1.0f) * (rnd() < 0.75f ? 1.0f : -1.0f);
        const auto dir = rotated (sectorDir (s), (rnd() - 0.5f) * 1.3f);
        const float pitch = juce::jlimit (-1.0f, 1.0f, e.pitch / 24.0f);
        juce::Point<float> off (e.pan * 118.0f + (rnd() - 0.5f) * 14.0f, -pitch * 76.0f + (rnd() - 0.5f) * 14.0f);
        if (sp > 0.35f && voices > 0)
        {
            p.parentDrop = juce::jmin (voices - 1, (int) (rnd() * (float) voices));
            p.offset = off * 0.4f + dir * 20.0f + juce::Point<float> ((rnd() - 0.5f) * 22.0f, (rnd() - 0.5f) * 22.0f);
        }
        else
        {
            p.parentDrop = -1;
            p.offset = off + juce::Point<float> (dir.x * (R * 1.05f + 20.0f), dir.y * (R * 0.85f + 14.0f));
        }
        return;
    }
}

void Dish::advance (const FrameData& f, float dt)
{
    dt = juce::jlimit (0.001f, 0.1f, dt);
    frame = f;
    time += dt;
    spawnedThisFrame = 0;

    const float tx = tiltXParam.convertFrom0to1 (tiltXParam.getValue());
    const float ty = tiltYParam.convertFrom0to1 (tiltYParam.getValue());

    if (firstFrame)
    {
        firstFrame = false;
        bx.reset (f.blobX); by.reset (f.blobY);
        wx.reset (f.wobbleX); wy.reset (f.wobbleY);
        pulse.reset (f.pulseGain);
        frost.reset (f.frozen ? 1.0f : 0.0f);
        tiltSX.reset (tx); tiltSY.reset (ty);
        for (int s = 0; s < kNumStreams; ++s)
            split[s].reset (f.splitVoices[s] > 0 ? f.split[s] : 0.0f);
    }

    bx.step (f.blobX, dt, 0.030f);
    by.step (f.blobY, dt, 0.030f);
    const float vk = juce::jmin (1.0f, dt * 16.0f);
    velX += (f.blobVX - velX) * vk;
    velY += (f.blobVY - velY) * vk;
    wx.step (f.wobbleX, dt, 0.012f);
    wy.step (f.wobbleY, dt, 0.012f);
    pulse.step (f.pulseGain, dt, 0.022f);
    frost.step (f.frozen ? 1.0f : 0.0f, dt, 0.16f);
    tiltSX.step (tx, dt, 0.045f);
    tiltSY.step (ty, dt, 0.045f);

    bool moving = dragging;
    const auto c = blobCentre();
    const float R = mainRadius();
    const auto bounds = floorArea.reduced (14.0f);

    for (int s = 0; s < kNumStreams; ++s)
    {
        const bool on = f.splitVoices[s] > 0;
        const float before = split[s].x;
        split[s].step (on ? juce::jlimit (0.0f, 1.0f, f.split[s]) : 0.0f, dt, 0.040f);
        if (std::abs (split[s].x - before) > 1.0e-4f) moving = true;

        const float lv = juce::jlimit (0.0f, 1.0f, std::sqrt (juce::jmax (0.0f, f.streamLevel[s])));
        if (lv > level[s].x) level[s].reset (lv); else level[s].step (lv, dt, 0.08f);
        if (level[s].x > 0.01f) moving = true;

        // split droplets chase their place on the fan with a little lag
        const int n = juce::jlimit (0, 6, f.splitVoices[s]);
        const float e = ease (split[s].x);
        const auto dir = sectorDir (s);
        const float base = std::atan2 (dir.y, dir.x);
        for (int j = 0; j < 6; ++j)
        {
            auto& d = drops[s][j];
            if (j >= n || e < 0.005f)
            {
                d.placed = false;
                continue;
            }
            const float fan = n > 1 ? ((float) j / (float) (n - 1) - 0.5f) * 1.36f : 0.0f;
            const float a = base + fan + 0.55f * (1.0f - e) * ((s & 1) != 0 ? 1.0f : -1.0f);
            const float dist = (R + 44.0f + 21.0f * (float) ((j * 7 + s * 3) % 5) * 0.25f) * std::pow (e, 0.6f);
            juce::Point<float> target (c.x + std::cos (a) * dist * 1.55f, c.y + std::sin (a) * dist * 0.90f);
            target.x = juce::jlimit (bounds.getX(), bounds.getRight(), target.x);
            target.y = juce::jlimit (bounds.getY(), bounds.getBottom(), target.y);
            if (! d.placed) { d.placed = true; d.x.reset (c.x); d.y.reset (c.y); }
            d.x.step (target.x, dt, 0.05f + 0.012f * (float) j);
            d.y.step (target.y, dt, 0.05f + 0.012f * (float) j);
        }

        // bouncing droplet
        auto& b = bouncers[s];
        if (b.active)
        {
            moving = true;
            b.sinceEvent += dt;
            b.hopT += dt;
            if (! b.landed && b.hopT >= b.hopDur) { b.landed = true; b.squash = 1.0f; }
            b.squash *= std::exp (-dt / 0.07f);
            juce::Point<float> target (c.x + dir.x * (R + 40.0f) * 1.5f + b.pan * 46.0f, c.y + dir.y * (R + 30.0f) + 18.0f);
            if (b.sinceEvent > juce::jmax (0.55f, b.hopDur * 2.5f)) b.returning = true;
            if (b.returning) target = c;
            target.x = juce::jlimit (bounds.getX(), bounds.getRight(), target.x);
            target.y = juce::jlimit (bounds.getY() + 30.0f, bounds.getBottom(), target.y);
            b.x.step (target.x, dt, b.returning ? 0.10f : 0.07f);
            b.y.step (target.y, dt, b.returning ? 0.10f : 0.07f);
            if (b.returning && juce::Point<float> (b.x.x, b.y.x).getDistanceFrom (c) < R * 0.45f)
                b.active = false;
        }
    }

    for (auto& p : particles)
        if (p.alive)
        {
            p.age += dt;
            if (p.age >= p.life) p.alive = false;
            moving = true;
        }

    if (std::abs (velX) + std::abs (velY) > 0.004f || std::abs (wx.x) + std::abs (wy.x) > 0.004f) moving = true;
    if (std::abs (frost.x - (f.frozen ? 1.0f : 0.0f)) > 0.002f) moving = true;
    if (std::abs (pulse.x - 1.0f) > 0.002f || std::abs (pulse.v) > 0.01f) moving = true;
    if (std::abs (tiltSX.x - tx) + std::abs (tiltSY.x - ty) > 0.001f) moving = true;
    busy = moving;

    if (std::abs (tiltSX.x - floorTiltX) > 0.003f || std::abs (tiltSY.x - floorTiltY) > 0.003f
        || std::abs (frost.x - floorFrost) > 0.01f)
        floorDirty = true;

    // fully frozen and still: nothing changes on screen, skip the work
    const float signature = (float) (frost.x > 0.995f ? 0.0 : time) + bx.x * 3.1f + by.x * 7.7f + R;
    if (moving || floorDirty || std::abs (signature - lastSignature) > 1.0e-6f)
    {
        lastSignature = signature;
        blobDirty = true;
        repaint();
    }
}

//==============================================================================
void Dish::buildScene()
{
    const float S = imgScale;
    scene.clear();
    scene.lightX = juce::jlimit (-1.0f, 1.0f, -tiltSX.x * 0.85f - velX * 0.04f);
    scene.lightY = juce::jlimit (-1.0f, 1.0f, tiltSY.x * 0.85f + velY * 0.04f);
    scene.frost = frost.x;
    scene.shadow = 1.0f;

    const auto c = blobCentre();
    const float R = mainRadius();
    const float live = 1.0f - 0.9f * frost.x;
    const auto bounds = floorArea.reduced (6.0f);

    // Beads inside the main body would dent its mirror surface: they only gain substance as they
    // cross the rim, which reads as budding off / melting back in.
    auto emergeFrom = [] (juce::Point<float> p, juce::Point<float> parent, float parentRadius)
    {
        return smoothstep01 ((p.getDistanceFrom (parent) / parentRadius - 0.93f) / 0.36f);
    };
    auto emerge = [&] (juce::Point<float> p) { return emergeFrom (p, c, R); };

    // contact < 0: a free drop resting on the floor at its own lowest point
    auto put = [&] (juce::Point<float> p, float rx, float ry, float angle, float amp, float lift, int tintStream, float tint,
                    float contact = -1.0f)
    {
        if (amp < 0.02f) return;
        auto* b = scene.add();
        if (b == nullptr) return;
        const float r = juce::jmax (rx, ry);
        const float px = juce::jlimit (bounds.getX() + r, bounds.getRight() - r, p.x);
        const float py = juce::jlimit (bounds.getY() + r, bounds.getBottom() - r, p.y);
        if (contact >= 0.0f) contact += py - p.y;
        p = { px, py };
        const float sn = std::sin (angle), cs = std::cos (angle);
        b->contactY = (contact >= 0.0f ? contact : p.y + std::sqrt (rx * rx * sn * sn + ry * ry * cs * cs)) * S;
        b->x = p.x * S; b->y = p.y * S;
        b->rx = rx * S; b->ry = ry * S;
        b->angle = angle; b->amp = amp; b->lift = lift * S;
        b->castsShadow = true;
        if (tintStream >= 0 && tint > 0.0f)
        {
            const auto col = col::stream (tintStream);
            b->tintR = col.getFloatRed(); b->tintG = col.getFloatGreen(); b->tintB = col.getFloatBlue();
            b->tint = tint;
        }
        else
            b->tint = 0.0f;
    };

    // ---- main body: squash (wobble) and stretch (velocity) as one ellipse
    const float sq = juce::jlimit (-0.30f, 0.30f, wx.x * 0.17f);
    const float svx = velX * rangeX, svy = -velY * rangeY;
    const float speed = std::sqrt (svx * svx + svy * svy);
    const float st = juce::jmin (0.20f, speed * 0.0011f);
    const float phi = std::atan2 (svy, svx);
    const float ex = sq + st * std::cos (2.0f * phi), ey = st * std::sin (2.0f * phi);
    const float aniso = std::sqrt (ex * ex + ey * ey);
    const float angle = 0.5f * std::atan2 (ey, ex);
    const float l1 = 1.0f + aniso, l2 = 1.0f / (1.0f + aniso);
    const float breathe = 1.0f + 0.012f * live * std::sin ((float) time * 0.9f);

    const float bodyRx = R * 0.90f * l1 * breathe, bodyRy = R * 0.90f * l2 * breathe;
    const float bodyContact = c.y + 1.06f * std::sqrt (bodyRx * bodyRx * std::sin (angle) * std::sin (angle)
                                                       + bodyRy * bodyRy * std::cos (angle) * std::cos (angle));
    put (c, bodyRx, bodyRy, angle, 1.0f, 0.0f, -1, 0.0f, bodyContact);

    // ring of lobes: carries the low-order ripple and the stream tints
    const float ripple = juce::jlimit (-1.0f, 1.0f, wy.x * 0.62f);
    for (int i = 0; i < 8; ++i)
    {
        const float th = (float) i * 0.25f * kPi + 0.25f * kPi;       // odd i: stream sectors
        const int stream = (i & 1) == 0 ? ((i / 2 + 2) & 3) : -1;     // i=0 -> 45deg -> stream 3
        float rr = 1.0f + 0.50f * ripple * std::cos (3.0f * th + 0.6f)
                 + 0.045f * live * std::sin ((float) time * (1.05f + 0.13f * (float) i) + (float) i * 1.9f);
        juce::Point<float> local (std::cos (th) * R * 0.50f * rr, std::sin (th) * R * 0.50f * rr);
        local = rotated (local, -angle);
        local = { local.x * l1, local.y * l2 };
        local = rotated (local, angle);
        float tint = 0.0f;
        if (stream >= 0 && frame.splitVoices[stream] > 0)
            tint = (0.55f + 0.45f * level[stream].x) * (1.0f - 0.85f * ease (split[stream].x));
        put (c + local, R * 0.50f, R * 0.50f, 0.0f, 0.55f, 0.0f, stream, tint, bodyContact);
        scene.balls[(size_t) scene.numBalls - 1].castsShadow = false;   // the core's shadow covers the lobes
    }

    // ---- split droplets
    float dropRadius[kNumStreams] {};
    for (int s = 0; s < kNumStreams; ++s)
    {
        const int n = juce::jlimit (0, 6, frame.splitVoices[s]);
        const float e = ease (split[s].x);
        if (e < 0.02f) continue;
        const float rd = (17.0f - 1.1f * (float) n) * (0.92f + 0.16f * level[s].x) * (0.55f + 0.45f * e);
        dropRadius[s] = rd;
        for (int j = 0; j < n; ++j)
        {
            const auto& d = drops[s][j];
            if (! d.placed) continue;
            const float vx = d.x.v, vy = d.y.v;
            const float sp = juce::jmin (0.35f, std::sqrt (vx * vx + vy * vy) * 0.0009f);
            const juce::Point<float> pos (d.x.x, d.y.x);
            const float em = emerge (pos);
            put (pos, rd * (1.0f + sp) * (0.6f + 0.4f * em), rd / (1.0f + sp) * (0.6f + 0.4f * em), std::atan2 (vy, vx), em, 0.0f, s, 1.0f);
        }
    }

    // ---- grain droplets: thrown out, orbit a little, fall back and merge
    for (const auto& p : particles)
    {
        if (! p.alive) continue;
        const float t = p.age / p.life;
        const float env = std::pow (std::sin (kPi * std::pow (t, 0.55f)), 0.8f);
        juce::Point<float> origin = c;
        if (p.parentDrop >= 0 && drops[p.stream][p.parentDrop].placed)
            origin = { drops[p.stream][p.parentDrop].x.x, drops[p.stream][p.parentDrop].y.x };
        const auto pos = origin + rotated (p.offset, p.spin * t) * env;
        const float r = p.radius * juce::jmin (1.0f, t * 9.0f + 0.25f) * (0.55f + 0.45f * env);
        const float em = origin != c ? juce::jmin (emerge (pos), emergeFrom (pos, origin, juce::jmax (4.0f, dropRadius[p.stream])))
                                     : emerge (pos);
        put (pos, r * (0.6f + 0.4f * em), r * (0.6f + 0.4f * em), 0.0f, em, 0.0f, p.stream, 1.0f);
    }

    // ---- bouncing droplets
    for (int s = 0; s < kNumStreams; ++s)
    {
        const auto& b = bouncers[s];
        if (! b.active) continue;
        const float t = juce::jlimit (0.0f, 1.0f, b.hopT / b.hopDur);
        const float z = b.landed ? 0.0f : b.height * 4.0f * t * (1.0f - t);
        const float air = b.landed ? 0.0f : 0.12f * (1.0f - std::abs (2.0f * t - 1.0f));
        const float r = 8.5f;
        const float em = juce::jmax (emerge ({ b.x.x, b.y.x }), juce::jmin (1.0f, z / 12.0f));
        put ({ b.x.x, b.y.x }, r * (1.0f + 0.40f * b.squash - air), r * (1.0f - 0.30f * b.squash + air), 0.0f, em, z, s, 1.0f);
    }
}

//==============================================================================
juce::Point<float> Dish::project (float X, float Y, float tx, float ty) const
{
    // The dish plane tips away from the viewer on its low side; a simple one-point perspective.
    const float z = -(tx * X - ty * Y) * 0.40f;
    const float s = 760.0f / (760.0f - z);
    return { centre.x + X * s + tx * 9.0f, centre.y + Y * s - ty * 7.0f };
}

void Dish::renderFloor()
{
    const float tx = tiltSX.x, ty = tiltSY.x, fr = juce::jlimit (0.0f, 1.0f, frost.x);
    floorTiltX = tx; floorTiltY = ty; floorFrost = fr;
    floorDirty = false;

    juce::Graphics g (floorImage);
    g.addTransform (juce::AffineTransform::scale (imgScale));
    g.fillAll (col::background);

    // ---- tray
    softShadow (g, tray, 15.0f, 9.0f, 0.11f, 3.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white, 0.0f, tray.getY(), juce::Colour (0xffeff1f5), 0.0f, tray.getBottom(), false));
    g.fillRoundedRectangle (tray, 15.0f);
    g.setColour (col::line);
    g.drawRoundedRectangle (tray.reduced (0.5f), 15.0f, 1.0f);

    juce::Path floorPath;
    floorPath.addRoundedRectangle (floorArea, 8.0f);
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (floorPath);

        // surface: light falls off towards the low side
        const float tl = std::sqrt (tx * tx + ty * ty);
        const juce::Colour hi (0xfff8fafc), lo (0xffe3e8ef);
        if (tl > 0.01f)
        {
            const juce::Point<float> d (tx / tl, -ty / tl);
            const float reach = floorArea.getWidth() * 0.5f;
            const auto a = centre - d * reach, b = centre + d * reach;
            g.setGradientFill (juce::ColourGradient (hi.interpolatedWith (juce::Colours::white, tl * 0.6f), a.x, a.y,
                                                     lo.interpolatedWith (juce::Colour (0xffcbd3de), juce::jmin (1.0f, tl)), b.x, b.y, false));
        }
        else
            g.setGradientFill (juce::ColourGradient (hi, 0.0f, floorArea.getY(), lo, 0.0f, floorArea.getBottom(), false));
        g.fillRect (floorArea);

        // grid
        const float step = 30.0f;
        const int nx = (int) (floorArea.getWidth() / step) + 4, ny = (int) (floorArea.getHeight() / step) + 4;
        const float ex = (float) nx * step, ey = (float) ny * step;
        for (int i = -nx; i <= nx; ++i)
        {
            const bool major = (i % 4) == 0;
            g.setColour (juce::Colour (0xffb9c2cf).withAlpha (i == 0 ? 0.95f : (major ? 0.62f : 0.30f)));
            g.drawLine ({ project ((float) i * step, -ey, tx, ty), project ((float) i * step, ey, tx, ty) }, i == 0 ? 1.1f : 0.9f);
        }
        for (int j = -ny; j <= ny; ++j)
        {
            const bool major = (j % 4) == 0;
            g.setColour (juce::Colour (0xffb9c2cf).withAlpha (j == 0 ? 0.95f : (major ? 0.62f : 0.30f)));
            g.drawLine ({ project (-ex, (float) j * step, tx, ty), project (ex, (float) j * step, tx, ty) }, j == 0 ? 1.1f : 0.9f);
        }

        // range rings and registration marks
        for (int ring = 1; ring <= 3; ++ring)
        {
            juce::Path p;
            const float rx = rangeX * (float) ring / 3.0f * 1.0f, ry = rangeY * (float) ring / 3.0f;
            for (int k = 0; k <= 72; ++k)
            {
                const float a = (float) k / 72.0f * 2.0f * kPi;
                const auto pt = project (std::cos (a) * rx, std::sin (a) * ry, tx, ty);
                if (k == 0) p.startNewSubPath (pt); else p.lineTo (pt);
            }
            g.setColour (col::accent.withAlpha (ring == 3 ? 0.26f : 0.11f));
            const float dashes[2] = { 3.0f, 4.0f };
            juce::Path dashed;
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, p, dashes, 2);
            if (ring == 3) g.fillPath (dashed); else g.strokePath (p, juce::PathStrokeType (0.9f));
        }
        g.setColour (col::inkSoft.withAlpha (0.55f));
        for (int i = -nx / 4; i <= nx / 4; ++i)
            for (int j = -ny / 4; j <= ny / 4; ++j)
            {
                const auto pt = project ((float) i * step * 4.0f, (float) j * step * 4.0f, tx, ty);
                g.fillRect (pt.x - 3.0f, pt.y - 0.5f, 6.0f, 1.0f);
                g.fillRect (pt.x - 0.5f, pt.y - 3.0f, 1.0f, 6.0f);
            }

        // frost creeping in from the walls
        if (fr > 0.01f)
        {
            juce::ColourGradient vg (juce::Colour (0x00dff1fd), centre.x, centre.y,
                                     juce::Colour (0xffd3ebfb).withAlpha (0.85f * fr), floorArea.getX(), centre.y, true);
            vg.addColour (0.45, juce::Colour (0xffe6f4fd).withAlpha (0.25f * fr));
            g.setGradientFill (vg);
            g.fillRect (floorArea);

            uint32_t seed = 0x9e3779b9u;
            auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return (float) (seed >> 8) * (1.0f / 16777216.0f); };
            juce::Path crystals;
            for (int i = 0; i < 64; ++i)
            {
                const float u = rnd();
                const int side = i % 4;
                juce::Point<float> p0, dir;
                if (side == 0) { p0 = { floorArea.getX() + u * floorArea.getWidth(), floorArea.getY() }; dir = { 0, 1 }; }
                else if (side == 1) { p0 = { floorArea.getX() + u * floorArea.getWidth(), floorArea.getBottom() }; dir = { 0, -1 }; }
                else if (side == 2) { p0 = { floorArea.getX(), floorArea.getY() + u * floorArea.getHeight() }; dir = { 1, 0 }; }
                else { p0 = { floorArea.getRight(), floorArea.getY() + u * floorArea.getHeight() }; dir = { -1, 0 }; }
                dir = rotated (dir, (rnd() - 0.5f) * 1.1f);
                const float len = (10.0f + 34.0f * rnd() * rnd()) * fr;
                const auto p1 = p0 + dir * len;
                crystals.startNewSubPath (p0); crystals.lineTo (p1);
                for (int k = 0; k < 3; ++k)
                {
                    const float at = 0.3f + 0.22f * (float) k;
                    const auto q = p0 + dir * (len * at);
                    const float bl = len * (0.34f - 0.07f * (float) k);
                    crystals.startNewSubPath (q); crystals.lineTo (q + rotated (dir, 1.05f) * bl);
                    crystals.startNewSubPath (q); crystals.lineTo (q + rotated (dir, -1.05f) * bl);
                }
            }
            g.setColour (juce::Colours::white.withAlpha (0.9f * fr));
            g.strokePath (crystals, juce::PathStrokeType (1.6f));
            g.setColour (col::ice.withAlpha (0.55f * fr));
            g.strokePath (crystals, juce::PathStrokeType (0.7f));
        }

        // inner wall shadow, shifted by the tilt (parallax of the rim over the floor)
        juce::Path wall;
        wall.addRoundedRectangle (floorArea.translated (-tx * 3.0f, ty * 3.0f + 1.5f), 8.0f);
        for (int i = 5; i >= 1; --i)
        {
            g.setColour (col::shadow.withAlpha (0.030f));
            g.strokePath (wall, juce::PathStrokeType ((float) i * 3.2f));
        }

        g.setColour (col::inkFaint.withAlpha (0.85f));
        g.setFont (font (8.5f, false, 0.14f));
        g.drawText ("DRAG TO TILT  /  DOUBLE-CLICK TO LEVEL", floorArea.reduced (12.0f, 8.0f), juce::Justification::bottomLeft, false);
    }
    g.setColour (col::lineStrong.withAlpha (0.9f));
    g.drawRoundedRectangle (floorArea.reduced (0.25f), 8.0f, 1.0f);
}

void Dish::ensureBuffers (float physicalScale)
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

double Dish::benchmark (int frames, float pixelScale)
{
    ensureBuffers (pixelScale);
    double total = 0.0;
    for (int i = 0; i < frames; ++i)
    {
        advance (frame, 1.0f / 60.0f);
        const auto t0 = juce::Time::getHighResolutionTicks();
        buildScene();
        renderer.render (scene);
        total += juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
    }
    blobDirty = false;
    return total * 1000.0 / (double) juce::jmax (1, frames);
}

void Dish::paint (juce::Graphics& g)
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

    // Place the images on whole physical pixels so they are blitted 1:1 whenever possible.
    juce::Point<float> origin;
    if (auto* top = getTopLevelComponent())
    {
        const float display = phys / juce::jmax (0.01f, rootScale);
        const auto p = top->getLocalPoint (this, juce::Point<float>()) * display;
        origin = { (std::round (p.x) - p.x) / phys, (std::round (p.y) - p.y) / phys };
    }
    const auto t = juce::AffineTransform::scale (1.0f / imgScale).translated (origin);

    g.fillAll (col::background);
    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
    g.setOpacity (1.0f);
    g.drawImageTransformed (floorImage, t);

    const auto c = blobCentre();
    const float R = mainRadius();
    const float fr = frost.x;

    // the beat: a ring that breathes with the pulse gain
    const float duck = juce::jlimit (0.0f, 1.0f, 1.0f - pulse.x);
    if (duck > 0.01f)
    {
        g.setColour (col::accent.withAlpha (0.42f * duck));
        const float rr = R * 1.25f + 26.0f * (1.0f - duck);
        g.drawEllipse (juce::Rectangle<float> (rr * 2.6f, rr * 1.9f).withCentre (c), 1.0f + 1.5f * duck);
    }

    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (floorArea.toNearestInt());
        g.setOpacity (1.0f);
        g.drawImageTransformed (renderer.getImage(), t);
    }

    // ---- tilt target handle
    const float tx = tiltXParam.convertFrom0to1 (tiltXParam.getValue());
    const float ty = tiltYParam.convertFrom0to1 (tiltYParam.getValue());
    const auto h = tiltToPoint (tx, ty);
    const bool active = hover || dragging;
    const auto hc = fr > 0.5f ? col::ice.darker (0.25f) : col::accent;
    if (h.getDistanceFrom (c) > R * 0.9f)
    {
        juce::Path link, dashed;
        link.startNewSubPath (h);
        link.lineTo (c + (h - c) * (R * 0.9f / h.getDistanceFrom (c)));
        const float dashes[2] = { 2.5f, 3.5f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, link, dashes, 2);
        g.setColour (hc.withAlpha (0.45f));
        g.fillPath (dashed);
    }
    const float hr = dragging ? 10.0f : (active ? 9.0f : 7.5f);
    g.setColour (juce::Colours::white.withAlpha (0.85f));
    g.fillEllipse (juce::Rectangle<float> (hr * 2.0f, hr * 2.0f).withCentre (h));
    g.setColour (hc.withAlpha (dragging ? 0.22f : 0.10f));
    g.fillEllipse (juce::Rectangle<float> (hr * 2.0f, hr * 2.0f).withCentre (h));
    g.setColour (hc);
    g.drawEllipse (juce::Rectangle<float> (hr * 2.0f, hr * 2.0f).withCentre (h), 1.5f);
    g.fillEllipse (juce::Rectangle<float> (3.6f, 3.6f).withCentre (h));
    for (int i = 0; i < 4; ++i)
    {
        const auto d = rotated ({ 1.0f, 0.0f }, (float) i * 0.5f * kPi);
        g.drawLine ({ h + d * (hr + 2.0f), h + d * (hr + 6.0f) }, 1.3f);
    }

    if (active)
    {
        g.setColour (col::inkSoft);
        g.setFont (font (10.0f, true, 0.06f));
        const auto text = "X " + juce::String (tx, 2) + "   Y " + juce::String (ty, 2);
        g.drawText (text, floorArea.reduced (12.0f, 8.0f), juce::Justification::bottomRight, false);
    }
}

//==============================================================================
void Dish::setTiltFromMouse (juce::Point<float> p)
{
    const float tx = juce::jlimit (-1.0f, 1.0f, (p.x - centre.x) / rangeX);
    const float ty = juce::jlimit (-1.0f, 1.0f, (centre.y - p.y) / rangeY);
    tiltXAttach.setValueAsPartOfGesture (tx);
    tiltYAttach.setValueAsPartOfGesture (ty);
}

void Dish::mouseDown (const juce::MouseEvent& e)
{
    if (e.getNumberOfClicks() > 1) return;   // the double-click handler recentres
    dragging = true;
    tiltXAttach.beginGesture();
    tiltYAttach.beginGesture();
    setTiltFromMouse (e.position);
    repaint();
}

void Dish::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging) setTiltFromMouse (e.position);
}

void Dish::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    tiltXAttach.endGesture();
    tiltYAttach.endGesture();
    repaint();
}

void Dish::mouseDoubleClick (const juce::MouseEvent&)
{
    tiltXAttach.setValueAsCompleteGesture (0.0f);
    tiltYAttach.setValueAsCompleteGesture (0.0f);
    repaint();
}

} // namespace qs::ui
