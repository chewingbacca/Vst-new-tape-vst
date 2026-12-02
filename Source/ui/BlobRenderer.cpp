#include "BlobRenderer.h"
#include <cmath>
#include <cstring>

namespace qs::ui
{
namespace
{
constexpr float kIso = 0.30f;          // field value of the liquid surface
constexpr float kEdge = 0.05f;         // below this a pixel can never be covered
constexpr int kEnvSize = 256;
constexpr float kDome = 0.52f;         // dome height relative to the drop radius
constexpr float kMirrorSquash = 0.60f; // vertical foreshortening of the floor reflection
// kernel k(d2) = (1 - d2)^3 reaches kIso at d2 = 1 - cbrt(kIso): support radius = outline radius * kSupport
const float kIsoD2 = 1.0f - std::cbrt (kIso);
const float kSupport = 1.0f / std::sqrt (kIsoD2);

inline float clamp01 (float v) noexcept { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

/// 1/sqrt(x) for x > 0, relative error < 0.2 % (bit trick + one Newton step): plenty for shading.
inline float rsqrtFast (float x) noexcept
{
    uint32_t i;
    std::memcpy (&i, &x, sizeof (i));
    i = 0x5f375a86u - (i >> 1);
    float y;
    std::memcpy (&y, &i, sizeof (y));
    return y * (1.5f - 0.5f * x * y * y);
}
inline float mixf (float a, float b, float t) noexcept { return a + (b - a) * t; }
inline float sstep (float a, float b, float x) noexcept
{
    const float t = clamp01 ((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}

struct Rgb { float r, g, b; };
inline Rgb mixc (Rgb a, Rgb b, float t) noexcept { return { mixf (a.r, b.r, t), mixf (a.g, b.g, t), mixf (a.b, b.b, t) }; }

/// Soft-edged rotated rectangle in sphere-map space (a "soft box" light).
float softBox (float x, float y, float cx, float cy, float hw, float hh, float rot, float soft) noexcept
{
    const float c = std::cos (rot), s = std::sin (rot);
    const float dx = x - cx, dy = y - cy;
    const float u = dx * c + dy * s, v = -dx * s + dy * c;
    return (1.0f - sstep (hw - soft, hw + soft, std::abs (u))) * (1.0f - sstep (hh - soft, hh + soft, std::abs (v)));
}

/// The picture a chrome sphere would show in the "lab": what a surface with screen-space
/// normal (nx, ny) reflects. ny < 0 is the top of the blob.
Rgb environment (float nx, float ny, bool frost) noexcept
{
    float rho = std::sqrt (nx * nx + ny * ny);
    if (rho > 1.0f) { nx /= rho; ny /= rho; rho = 1.0f; }

    // Horizon: a crisp line that bends over the surface, low on the blob.
    const float horizon = 0.36f + 0.20f * nx * nx - 0.05f * nx;
    const float d = ny - horizon;                       // > 0: below the horizon (floor side)

    // Ceiling: cool gradient, darker towards the top rim, glowing just above the horizon.
    const float up = clamp01 ((horizon - ny) / (horizon + 1.0f));
    Rgb sky = mixc ({ 1.0f, 1.0f, 1.0f }, { 0.89f, 0.91f, 0.95f }, sstep (0.0f, 0.22f, up));
    sky = mixc (sky, { 0.68f, 0.72f, 0.79f }, sstep (0.18f, 0.66f, up));
    sky = mixc (sky, { 0.28f, 0.32f, 0.40f }, sstep (0.62f, 1.0f, up));

    // Soft boxes: a large key light upper-left, a slim strip upper-right, a small kicker.
    float lights = softBox (nx, ny, -0.34f, -0.36f, 0.20f, 0.105f, -0.42f, 0.018f);
    lights = std::max (lights, softBox (nx, ny, 0.40f, -0.27f, 0.045f, 0.17f, 0.50f, 0.014f));
    lights = std::max (lights, 0.85f * softBox (nx, ny, -0.02f, -0.66f, 0.26f, 0.028f, 0.0f, 0.02f));
    // window bars across the key light
    const float c = std::cos (-0.42f), s = std::sin (-0.42f);
    const float ku = (nx + 0.34f) * c + (ny + 0.36f) * s;
    lights *= 1.0f - 0.55f * (1.0f - sstep (0.006f, 0.016f, std::abs (ku + 0.065f)));
    sky = mixc (sky, { 1.0f, 1.0f, 1.0f }, lights);

    // Floor: graphite right under the horizon, opening up to the pale bench below.
    const float down = clamp01 (d / (1.0f - horizon));
    Rgb ground = mixc ({ 0.045f, 0.055f, 0.085f }, { 0.25f, 0.28f, 0.34f }, sstep (0.0f, 0.60f, down));
    ground = mixc (ground, { 0.70f, 0.73f, 0.79f }, sstep (0.50f, 1.0f, down));

    Rgb col = mixc (sky, ground, sstep (-0.006f, 0.006f, d));

    // Grazing angles reflect the dim far walls: a dark outline that makes the silhouette read.
    const float rim = sstep (0.68f, 1.0f, rho);
    col = mixc (col, { 0.08f, 0.10f, 0.145f }, rim * 0.80f);
    // a thin bright fresnel lip on the lit side
    const float lip = sstep (0.90f, 0.97f, rho) * (1.0f - sstep (0.985f, 1.0f, rho)) * clamp01 (-(nx * 0.55f + ny * 0.83f));
    col = mixc (col, { 1.0f, 1.0f, 1.0f }, lip * 0.85f);

    if (frost)
    {
        // Ice: milky, low contrast, blue, with a broad sheen instead of sharp reflections.
        const float lum = 0.3f * col.r + 0.5f * col.g + 0.2f * col.b;
        Rgb ice = mixc ({ 0.56f, 0.72f, 0.88f }, { 0.95f, 0.98f, 1.0f }, sstep (0.15f, 0.9f, lum));
        ice = mixc (ice, { 0.42f, 0.60f, 0.82f }, rim * 0.7f);
        const float sheen = std::exp (-((nx + 0.3f) * (nx + 0.3f) + (ny + 0.35f) * (ny + 0.35f)) / 0.06f);
        ice = mixc (ice, { 1.0f, 1.0f, 1.0f }, sheen * 0.8f);
        col = mixc (col, ice, 0.86f);
    }
    return col;
}

inline uint32_t packRgb (Rgb c) noexcept
{
    const auto r = (uint32_t) (clamp01 (c.r) * 255.0f + 0.5f);
    const auto g = (uint32_t) (clamp01 (c.g) * 255.0f + 0.5f);
    const auto b = (uint32_t) (clamp01 (c.b) * 255.0f + 0.5f);
    return (r << 16) | (g << 8) | b;
}

inline uint32_t lerpRgb (uint32_t a, uint32_t b, uint32_t f) noexcept   // f: 0..256
{
    const uint32_t rb = (((a & 0xff00ffu) * (256u - f) + (b & 0xff00ffu) * f) >> 8) & 0xff00ffu;
    const uint32_t g = (((a & 0x00ff00u) * (256u - f) + (b & 0x00ff00u) * f) >> 8) & 0x00ff00u;
    return rb | g;
}
} // namespace

BlobRenderer::BlobRenderer()
{
    buildEnvironment();

}

void BlobRenderer::buildEnvironment()
{
    const size_t n = (size_t) kEnvSize * (size_t) kEnvSize;
    envChrome.resize (n);
    envFrost.resize (n);
    env.resize (n);
    const int ss = 3;
    for (int j = 0; j < kEnvSize; ++j)
        for (int i = 0; i < kEnvSize; ++i)
        {
            Rgb a { 0, 0, 0 }, b { 0, 0, 0 };
            for (int sj = 0; sj < ss; ++sj)
                for (int si = 0; si < ss; ++si)
                {
                    const float nx = (((float) i + ((float) si + 0.5f) / (float) ss - 0.5f) / (float) (kEnvSize - 1)) * 2.0f - 1.0f;
                    const float ny = (((float) j + ((float) sj + 0.5f) / (float) ss - 0.5f) / (float) (kEnvSize - 1)) * 2.0f - 1.0f;
                    const Rgb c = environment (nx, ny, false), fz = environment (nx, ny, true);
                    a.r += c.r; a.g += c.g; a.b += c.b;
                    b.r += fz.r; b.g += fz.g; b.b += fz.b;
                }
            const float k = 1.0f / (float) (ss * ss);
            envChrome[(size_t) (j * kEnvSize + i)] = packRgb ({ a.r * k, a.g * k, a.b * k });
            envFrost[(size_t) (j * kEnvSize + i)] = packRgb ({ b.r * k, b.g * k, b.b * k });
        }
    currentFrost = -1.0f;
}

void BlobRenderer::blendEnvironment (float frost)
{
    frost = clamp01 (frost);
    if (std::abs (frost - currentFrost) < 0.004f) return;
    currentFrost = frost;
    if (frost <= 0.0f) { env = envChrome; return; }
    if (frost >= 1.0f) { env = envFrost; return; }
    const auto f = (uint32_t) (frost * 256.0f);
    for (size_t i = 0; i < env.size(); ++i)
        env[i] = lerpRgb (envChrome[i], envFrost[i], f);
}

void BlobRenderer::setSize (int w, int h, int cellPx)
{
    w = juce::jmax (8, w); h = juce::jmax (8, h);
    cellPx = juce::jlimit (1, 8, cellPx);
    if (w == width && h == height && cellPx == cell && image.isValid()) return;
    width = w; height = h; cell = cellPx;
    gw = (w + cell - 1) / cell + 2;
    gh = (h + cell - 1) / cell + 2;
    grid.assign ((size_t) gw * (size_t) gh, Node {});
    rowBuf.assign ((size_t) gw, Node {});
    spanMin.assign ((size_t) gh, gw);
    spanMax.assign ((size_t) gh, -1);
    rowDirty.assign ((size_t) h, 1);
    image = juce::Image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
}

void BlobRenderer::addField (float cx, float cy, float a, float b, float c, float ext, float amp, float rMin,
                             float tintR, float tintG, float tintB, float tint)
{
    const float invCell = 1.0f / (float) cell;
    const int i0 = std::max (0, (int) std::floor ((cx - ext) * invCell));
    const int i1 = std::min (gw - 1, (int) std::ceil ((cx + ext) * invCell));
    const int j0 = std::max (0, (int) std::floor ((cy - ext) * invCell));
    const int j1 = std::min (gh - 1, (int) std::ceil ((cy + ext) * invCell));
    if (i0 > i1) return;
    const float tw = tint * amp;
    for (int j = j0; j <= j1; ++j)
    {
        const float dy = (float) (j * cell) - cy;
        Node* row = grid.data() + (size_t) j * (size_t) gw;
        for (int i = i0; i <= i1; ++i)
        {
            const float dx = (float) (i * cell) - cx;
            const float gxv = a * dx + b * dy, gyv = b * dx + c * dy;
            const float q = 1.0f - (gxv * dx + gyv * dy);
            if (q <= 0.0f) continue;
            const float q2 = q * q;
            const float k = q2 * q;
            const float dk = -6.0f * amp * q2;
            Node& n = row[i];
            n.f += amp * k;
            n.fx += dk * gxv;
            n.fy += dk * gyv;
            n.tr += tw * k * tintR;
            n.tg += tw * k * tintG;
            n.tb += tw * k * tintB;
            n.tw += tw * k;
            n.hr += amp * k * rMin;
        }
        spanMin[(size_t) j] = std::min (spanMin[(size_t) j], i0);
        spanMax[(size_t) j] = std::max (spanMax[(size_t) j], i1);
    }
}

void BlobRenderer::addShadow (float cx, float cy, float a, float b, float c, float ext, float amp)
{
    const float invCell = 1.0f / (float) cell;
    const int i0 = std::max (0, (int) std::floor ((cx - ext) * invCell));
    const int i1 = std::min (gw - 1, (int) std::ceil ((cx + ext) * invCell));
    const int j0 = std::max (0, (int) std::floor ((cy - ext) * invCell));
    const int j1 = std::min (gh - 1, (int) std::ceil ((cy + ext) * invCell));
    if (i0 > i1) return;
    for (int j = j0; j <= j1; ++j)
    {
        const float dy = (float) (j * cell) - cy;
        Node* row = grid.data() + (size_t) j * (size_t) gw;
        for (int i = i0; i <= i1; ++i)
        {
            const float dx = (float) (i * cell) - cx;
            const float q = 1.0f - (a * dx * dx + 2.0f * b * dx * dy + c * dy * dy);
            if (q > 0.0f) row[i].s += amp * q * q * q;
        }
        spanMin[(size_t) j] = std::min (spanMin[(size_t) j], i0);
        spanMax[(size_t) j] = std::max (spanMax[(size_t) j], i1);
    }
}

void BlobRenderer::splat (const BlobBall& ball, bool mirror)
{
    const float rx = std::max (0.75f, ball.rx) * kSupport, ry = std::max (0.75f, ball.ry) * kSupport;
    const float cs = std::cos (ball.angle), sn = std::sin (ball.angle);
    const float ix2 = 1.0f / (rx * rx), iy2 = 1.0f / (ry * ry);
    const float a = cs * cs * ix2 + sn * sn * iy2;
    const float b = cs * sn * (ix2 - iy2);
    const float c = sn * sn * ix2 + cs * cs * iy2;
    const float ext = std::max (rx, ry);
    const float rMin = std::min (ball.rx, ball.ry);

    if (mirror)
    {
        // The glossy floor: each drop mirrored about its contact line and foreshortened.
        const float s = kMirrorSquash;
        const float halfH = std::sqrt (ball.rx * ball.rx * sn * sn + ball.ry * ball.ry * cs * cs);
        const float cy = ball.contactY - 0.14f * halfH + s * (ball.contactY - (ball.y - ball.lift));
        addField (ball.x, cy, a, -b / s, c / (s * s), ext, ball.amp, rMin * std::sqrt (s),
                  ball.tintR, ball.tintG, ball.tintB, ball.tint);
        return;
    }

    addField (ball.x, ball.y - ball.lift, a, b, c, ext, ball.amp, rMin, ball.tintR, ball.tintG, ball.tintB, ball.tint);

    if (! ball.castsShadow) return;

    // contact shadow: stays on the floor under the drop, spreads and fades as the drop lifts
    const float grow = 1.0f / (1.06f + 0.012f * ball.lift);
    const float g2 = grow * grow;
    addShadow (ball.x + 0.04f * rMin, ball.y + 0.16f * rMin + 0.25f * ball.lift, a * g2, b * g2, c * g2, ext / grow,
               ball.amp / (1.0f + 1.4f * ball.lift / (rMin + 1.0f)));
}

void BlobRenderer::resetGrid()
{
    for (int j = 0; j < gh; ++j)
    {
        const int a = spanMin[(size_t) j], b = spanMax[(size_t) j];
        if (a <= b)
            std::memset ((void*) (grid.data() + (size_t) j * (size_t) gw + (size_t) a), 0, sizeof (Node) * (size_t) (b - a + 1));
        spanMin[(size_t) j] = gw;
        spanMax[(size_t) j] = -1;
    }
}

void BlobRenderer::render (const BlobScene& scene)
{
    if (! image.isValid()) return;
    blendEnvironment (scene.frost);

    juce::Image::BitmapData bits (image, juce::Image::BitmapData::readWrite);
    const size_t rowBytes = (size_t) width * 4;
    for (int y = 0; y < height; ++y)
        if (rowDirty[(size_t) y] != 0)
        {
            std::memset (bits.getLinePointer (y), 0, rowBytes);
            rowDirty[(size_t) y] = 0;
        }

    if (scene.reflection > 0.01f)
    {
        for (int i = 0; i < scene.numBalls; ++i)
            splat (scene.balls[(size_t) i], true);
        shade (bits, scene, true);
        resetGrid();
    }

    for (int i = 0; i < scene.numBalls; ++i)
        splat (scene.balls[(size_t) i], false);
    shade (bits, scene, false);
    resetGrid();
}

void BlobRenderer::shade (juce::Image::BitmapData& bits, const BlobScene& scene, bool mirror)
{
    const float invCell = 1.0f / (float) cell;
    const float envScale = 0.5f * (float) (kEnvSize - 1);
    const float envMax = (float) (kEnvSize - 1) - 0.01f;
    const float lx = scene.lightX * 0.30f, ly = scene.lightY * 0.30f;
    const float shadowGain = 0.44f * scene.shadow;
    const float mirrorGain = scene.reflection;
    const float ySign = mirror ? -1.0f : 1.0f;
    // surface: ~1.4 px anti-aliased edge; mirror image: a soft, satin edge
    const float edgeGain = mirror ? 0.70f / std::max (1.0f, 2.2f * (float) cell) : 0.70f;
    const float edgeGain2x4 = 4.0f * edgeGain * edgeGain;
    const uint32_t* envData = env.data();

    for (int y = 0; y < height; ++y)
    {
        const int gy = y / cell;
        const float fy = (float) (y - gy * cell) * invCell;
        const int lo = std::max (0, std::min (spanMin[(size_t) gy], spanMin[(size_t) gy + 1]) - 1);
        const int hi = std::min (gw - 2, std::max (spanMax[(size_t) gy], spanMax[(size_t) gy + 1]));
        if (lo > hi) continue;

        auto* line = (juce::PixelARGB*) bits.getLinePointer (y);
        rowDirty[(size_t) y] = 1;

        const Node* r0 = grid.data() + (size_t) gy * (size_t) gw;
        const Node* r1 = r0 + gw;
        for (int i = lo; i <= hi + 1; ++i)
        {
            const Node& a = r0[i];
            const Node& b = r1[i];
            Node& o = rowBuf[(size_t) i];
            if (a.f == 0.0f && b.f == 0.0f && a.s == 0.0f && b.s == 0.0f)
            {
                o = Node {};
                continue;
            }
            o.f = a.f + (b.f - a.f) * fy;    o.fx = a.fx + (b.fx - a.fx) * fy;
            o.fy = a.fy + (b.fy - a.fy) * fy; o.s = a.s + (b.s - a.s) * fy;
            o.tr = a.tr + (b.tr - a.tr) * fy; o.tg = a.tg + (b.tg - a.tg) * fy;
            o.tb = a.tb + (b.tb - a.tb) * fy; o.tw = a.tw + (b.tw - a.tw) * fy;
            o.hr = a.hr + (b.hr - a.hr) * fy;
        }

        for (int i = lo; i <= hi; ++i)
        {
            const Node& a = rowBuf[(size_t) i];
            const Node& b = rowBuf[(size_t) i + 1];
            if (std::max (a.f, b.f) < kEdge && std::max (a.s, b.s) < 0.02f) continue;

            const int x0 = i * cell;
            const int x1 = std::min (width, x0 + cell);

            if (std::max (a.f, b.f) < kEdge)
            {
                // no surface in this cell: floor shadow only
                if (mirror) continue;
                float s = a.s;
                const float ds = (b.s - a.s) * invCell;
                for (int x = x0; x < x1; ++x, s += ds)
                {
                    if (s <= 0.02f) continue;
                    const float t = clamp01 ((s - 0.02f) * 1.45f);
                    const float sa = shadowGain * t * t;
                    float alpha = sa, pr = 22.0f * sa, pg = 30.0f * sa, pb = 48.0f * sa;
                    const auto under = line[x];
                    if (under.getAlpha() != 0)
                    {
                        const float k = 1.0f - alpha;
                        pr += (float) under.getRed() * k;
                        pg += (float) under.getGreen() * k;
                        pb += (float) under.getBlue() * k;
                        alpha += (float) under.getAlpha() * (1.0f / 255.0f) * k;
                    }
                    line[x].setARGB ((uint8_t) (alpha * 255.0f + 0.5f), (uint8_t) (pr + 0.5f), (uint8_t) (pg + 0.5f), (uint8_t) (pb + 0.5f));
                }
                continue;
            }

            Node v = a;
            const Node dv { (b.f - a.f) * invCell, (b.fx - a.fx) * invCell, (b.fy - a.fy) * invCell, (b.s - a.s) * invCell,
                            (b.tr - a.tr) * invCell, (b.tg - a.tg) * invCell, (b.tb - a.tb) * invCell, (b.tw - a.tw) * invCell,
                            (b.hr - a.hr) * invCell };

            for (int x = x0; x < x1; ++x)
            {
                float cover = 0.0f, cr = 0.0f, cg = 0.0f, cb = 0.0f;
                if (v.f > kEdge)
                {
                    // coverage = signed distance to the outline in pixels, (f - iso) / |grad f|;
                    // the square root is only taken inside the anti-aliasing band
                    const float d = v.f - kIso;
                    const float g2 = v.fx * v.fx + v.fy * v.fy;
                    const float d2 = d * d * edgeGain2x4;
                    if (d2 >= g2) cover = d > 0.0f ? 1.0f : 0.0f;
                    else          cover = clamp01 (d * edgeGain * rsqrtFast (g2 + 1.0e-12f) + 0.5f);

                    if (cover > 0.0f)
                    {
                        // Height field h = H * sqrt (f - iso), with H proportional to the local drop
                        // radius: a dome whose normal is vertical on top and horizontal at the outline,
                        // the same shape for a bead and for the big body.
                        const float invF = 1.0f / v.f;
                        const float hs = kDome * v.hr * invF * rsqrtFast (std::max (d, 1.0e-4f));
                        const float tx = -v.fx * hs, ty = -v.fy * hs;
                        const float nz = rsqrtFast (1.0f + tx * tx + ty * ty);
                        const float nx = tx * nz, ny = ty * nz * ySign;
                        const float m2 = 1.0f - nz * nz;
                        float eu = (nx + lx * nz + 1.0f) * envScale;
                        float ev = (ny + ly * nz + 1.0f) * envScale;
                        eu = eu < 0.0f ? 0.0f : (eu > envMax ? envMax : eu);
                        ev = ev < 0.0f ? 0.0f : (ev > envMax ? envMax : ev);
                        const int iu = (int) eu, iv = (int) ev;
                        const auto fu = (uint32_t) ((eu - (float) iu) * 256.0f);
                        const auto fv = (uint32_t) ((ev - (float) iv) * 256.0f);
                        const uint32_t* e0 = envData + iv * kEnvSize + iu;
                        const uint32_t c = lerpRgb (lerpRgb (e0[0], e0[1], fu), lerpRgb (e0[kEnvSize], e0[kEnvSize + 1], fu), fv);
                        cr = (float) ((c >> 16) & 0xffu);
                        cg = (float) ((c >> 8) & 0xffu);
                        cb = (float) (c & 0xffu);

                        if (v.tw > 1.0e-4f)
                        {
                            // coloured chrome: the accent multiplies the reflection, strongest at the rim
                            const float itw = 1.0f / v.tw;
                            const float w = clamp01 (v.tw * invF) * (0.42f + 0.58f * m2);
                            const float tr = 0.30f + 0.95f * v.tr * itw, tg = 0.30f + 0.95f * v.tg * itw, tb = 0.30f + 0.95f * v.tb * itw;
                            cr += (std::min (255.0f, cr * tr) - cr) * w;
                            cg += (std::min (255.0f, cg * tg) - cg) * w;
                            cb += (std::min (255.0f, cb * tb) - cb) * w;
                        }

                        if (mirror)   // fades with distance from the contact line (the top of the mirrored drop)
                            cover *= mirrorGain * clamp01 (0.60f + 0.62f * ny);
                    }
                }

                if (mirror)
                {
                    if (cover > 0.003f)
                        line[x].setARGB ((uint8_t) (cover * 255.0f + 0.5f), (uint8_t) (cr * cover + 0.5f),
                                         (uint8_t) (cg * cover + 0.5f), (uint8_t) (cb * cover + 0.5f));
                }
                else
                {
                    float sa = 0.0f;
                    if (v.s > 0.02f && cover < 1.0f)
                    {
                        const float t = clamp01 ((v.s - 0.02f) * 1.45f);
                        sa = shadowGain * t * t * (1.0f - cover);
                    }

                    if (cover > 0.0f || sa > 0.0f)
                    {
                        // premultiplied "blob over shadow" (a deep blue-grey), over whatever the mirror pass left
                        float alpha = cover + sa;
                        float pr = cr * cover + 22.0f * sa, pg = cg * cover + 30.0f * sa, pb = cb * cover + 48.0f * sa;
                        const auto under = line[x];
                        if (under.getAlpha() != 0 && alpha < 0.999f)
                        {
                            const float k = 1.0f - alpha;
                            pr += (float) under.getRed() * k;
                            pg += (float) under.getGreen() * k;
                            pb += (float) under.getBlue() * k;
                            alpha += (float) under.getAlpha() * (1.0f / 255.0f) * k;
                        }
                        line[x].setARGB ((uint8_t) (alpha * 255.0f + 0.5f), (uint8_t) (pr + 0.5f), (uint8_t) (pg + 0.5f), (uint8_t) (pb + 0.5f));
                    }
                }

                v.f += dv.f; v.fx += dv.fx; v.fy += dv.fy; v.s += dv.s;
                v.tr += dv.tr; v.tg += dv.tg; v.tb += dv.tb; v.tw += dv.tw; v.hr += dv.hr;
            }
        }
    }
}

} // namespace qs::ui
