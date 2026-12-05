#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Procedural artwork for the AUTO AIUTO editor: a hammertone relic-paint panel,
// fluted bakelite knobs, LED bar meters and fader caps. Everything is drawn with
// juce::Graphics or written into a juce::Image, so there are no image assets.
#ifndef HT_CELL
#define HT_CELL 36.0f
#define HT_K 6.0f
#define HT_AMP 8.0f
#define HT_FINE 0.0f
#define HT_RELIEF 0.30f
#define HT_POW 22.0f
#define HT_SPEC 0.30f
#endif

namespace vintage
{
constexpr float kPi = 3.14159265358979f;

// ---------------------------------------------------------------- noise helpers

inline uint32_t hash32(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

inline float hash01(int x, int y, uint32_t seed)
{
    const uint32_t h = hash32((uint32_t) x * 0x9E3779B1u
                              + hash32((uint32_t) y * 0x85EBCA6Bu + seed * 0xC2B2AE35u + 0x165667B1u));
    return (float) (h & 0xFFFFFFu) / 16777216.0f;
}

inline float clamp01(float x) { return std::min(std::max(x, 0.0f), 1.0f); }

inline float smoothstep(float a, float b, float x)
{
    const float t = clamp01((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}

// Smooth value noise on a coarse lattice, sampled with bilinear interpolation.
struct Lattice
{
    Lattice(int width, int height, float cellPixels, uint32_t seed) : cell(cellPixels)
    {
        gw = (int) std::ceil((float) width / cell) + 2;
        gh = (int) std::ceil((float) height / cell) + 2;
        v.resize((size_t) (gw * gh));
        for (int j = 0; j < gh; ++j)
            for (int i = 0; i < gw; ++i)
                v[(size_t) (j * gw + i)] = hash01(i, j, seed);
    }

    float at(float x, float y) const
    {
        const float gx = x / cell, gy = y / cell;
        const int ix = (int) gx, iy = (int) gy;
        const float fx = smoothstep(0.0f, 1.0f, gx - (float) ix);
        const float fy = smoothstep(0.0f, 1.0f, gy - (float) iy);
        const float a = v[(size_t) (iy * gw + ix)],       b = v[(size_t) (iy * gw + ix + 1)];
        const float c = v[(size_t) ((iy + 1) * gw + ix)], d = v[(size_t) ((iy + 1) * gw + ix + 1)];
        return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
    }

    float cell;
    int gw = 0, gh = 0;
    std::vector<float> v;
};

// Jittered feature points, one per cell. Looking up the nearest and second
// nearest point gives the faceted "hammer strike" structure of hammertone paint.
struct WorleyLayer
{
    WorleyLayer(int width, int height, float cellPixels, uint32_t seed) : cs(cellPixels)
    {
        gw = (int) std::ceil((float) width / cs) + 3;
        gh = (int) std::ceil((float) height / cs) + 3;
        fx.resize((size_t) (gw * gh));
        fy.resize(fx.size());
        fid.resize(fx.size());
        for (int j = 0; j < gh; ++j)
            for (int i = 0; i < gw; ++i)
            {
                const int cx = i - 1, cy = j - 1;
                const auto k = (size_t) (j * gw + i);
                fx[k] = ((float) cx + 0.15f + 0.7f * hash01(cx, cy, seed)) * cs;
                fy[k] = ((float) cy + 0.15f + 0.7f * hash01(cx, cy, seed + 101u)) * cs;
                fid[k] = hash01(cx, cy, seed + 202u);
            }
    }

    // f1 / f2: distance to the nearest / second nearest point, in cell units.
    void eval(float x, float y, float& f1, float& f2, float& id) const
    {
        const int ix = (int) (x / cs), iy = (int) (y / cs);
        float d1 = 1.0e30f, d2 = 1.0e30f, nearestId = 0.0f;
        for (int dj = 0; dj <= 2; ++dj)
            for (int di = 0; di <= 2; ++di)
            {
                const auto k = (size_t) ((iy + dj) * gw + (ix + di));
                const float dx = fx[k] - x, dy = fy[k] - y;
                const float d = dx * dx + dy * dy;
                if (d < d1) { d2 = d1; d1 = d; nearestId = fid[k]; }
                else if (d < d2) d2 = d;
            }
        f1 = std::sqrt(d1) / cs;
        f2 = std::sqrt(d2) / cs;
        id = nearestId;
    }

    float cs;
    int gw = 0, gh = 0;
    std::vector<float> fx, fy, fid;
};

// ------------------------------------------------------------ hammertone panel

// Renders the whole editor background: olive hammertone paint, lit from the upper
// left, aged with chipped edges, bare-steel and primer showing through, grime and
// hairline scratches. logicalW/H are the editor size; scale is the pixel density.
inline juce::Image makeHammertonePanel(int logicalW, int logicalH, float scale)
{
    const int W = juce::jmax(1, juce::roundToInt((float) logicalW * scale));
    const int H = juce::jmax(1, juce::roundToInt((float) logicalH * scale));
    const float invS = 1.0f / scale;
    juce::Image img(juce::Image::ARGB, W, H, false);

    // 1. Height field: overlapping round hammer dimples (spherical bowls, soft
    //    crease where two strikes meet) plus a very fine orange-peel ripple.
    WorleyLayer strikes(W, H, HT_CELL * scale, 11u);
    WorleyLayer strikes2(W, H, 0.45f * HT_CELL * scale, 23u);
    auto dimple = [](const WorleyLayer& layer, float x, float y)
    {
        const int ix = (int) (x / layer.cs), iy = (int) (y / layer.cs);
        float acc = 0.0f;
        for (int dj = 0; dj <= 2; ++dj)
            for (int di = 0; di <= 2; ++di)
            {
                const auto k = (size_t) ((iy + dj) * layer.gw + (ix + di));
                const float dx = layer.fx[k] - x, dy = layer.fy[k] - y;
                const float r = (0.62f + 0.38f * layer.fid[k]) * layer.cs;
                const float q = (dx * dx + dy * dy) / (r * r);
                if (q < 1.0f) { const float d = std::sqrt(1.0f - q); acc += std::exp(HT_K * d) - 1.0f; }
            }
        return std::log(1.0f + acc) / HT_K;
    };

    std::vector<float> height((size_t) W * (size_t) H);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
        {
            const float px = (float) x + 0.5f, py = (float) y + 0.5f;
            height[(size_t) y * (size_t) W + (size_t) x] = HT_AMP * dimple(strikes, px, py) + HT_FINE * dimple(strikes2, px, py);
        }
    {   // light blur removes pixel-level aliasing at dimple rims
        std::vector<float> tmp(height.size());
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                float acc = 0.0f;
                for (int dx = -1; dx <= 1; ++dx)
                    acc += height[(size_t) y * (size_t) W + (size_t) std::min(std::max(x + dx, 0), W - 1)];
                tmp[(size_t) y * (size_t) W + (size_t) x] = acc / 3.0f;
            }
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                float acc = 0.0f;
                for (int dy = -1; dy <= 1; ++dy)
                    acc += tmp[(size_t) std::min(std::max(y + dy, 0), H - 1) * (size_t) W + (size_t) x];
                height[(size_t) y * (size_t) W + (size_t) x] = acc / 3.0f;
            }
    }

    // 2. Wear and tone fields.
    Lattice tonLow(W, H, 70.0f * scale, 31u), tonMid(W, H, 26.0f * scale, 37u);
    Lattice wearFine(W, H, 4.0f * scale, 41u), wearMed(W, H, 20.0f * scale, 43u), wearZone(W, H, 140.0f * scale, 47u);
    Lattice rustField(W, H, 14.0f * scale, 53u), steelField(W, H, 3.0f * scale, 59u);
    WorleyLayer chips(W, H, 34.0f * scale, 61u);

    // 3. Shade every pixel.
    constexpr float inset = 7.0f, cornerRadius = 12.0f, wearWidth = 15.0f;
    const float lightLen = std::sqrt(0.52f * 0.52f + 0.62f * 0.62f + 0.59f * 0.59f);
    const float Lx = -0.52f / lightLen, Ly = -0.62f / lightLen, Lz = 0.59f / lightLen;
    const float hLen = std::sqrt(Lx * Lx + Ly * Ly + (Lz + 1.0f) * (Lz + 1.0f));
    const float Hx = Lx / hLen, Hy = Ly / hLen, Hz = (Lz + 1.0f) / hLen;
    const float relief = HT_RELIEF * scale;   // height is in logical px; gradient is per physical px   // slope gain, kept constant in logical units

    juce::Image::BitmapData bits(img, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < H; ++y)
    {
        const int y0 = std::max(y - 1, 0), y1 = std::min(y + 1, H - 1);
        for (int x = 0; x < W; ++x)
        {
            const int x0 = std::max(x - 1, 0), x1 = std::min(x + 1, W - 1);
            const float px = (float) x + 0.5f, py = (float) y + 0.5f;

            // Distance to the painted panel edge, in logical pixels (negative inside).
            const float lx = px * invS, ly = py * invS;
            const float qx = std::abs(lx - (float) logicalW * 0.5f) - ((float) logicalW * 0.5f - inset - cornerRadius);
            const float qy = std::abs(ly - (float) logicalH * 0.5f) - ((float) logicalH * 0.5f - inset - cornerRadius);
            const float sd = std::sqrt(std::max(qx, 0.0f) * std::max(qx, 0.0f) + std::max(qy, 0.0f) * std::max(qy, 0.0f))
                             + std::min(std::max(qx, qy), 0.0f) - cornerRadius;
            const float paintMix = clamp01(0.5f - sd * scale);

            const float grain = (hash01(x, y, 7u) - 0.5f);
            if (paintMix <= 0.0f)
            {
                const float chassis = 30.0f + grain * 9.0f;
                bits.setPixelColour(x, y, juce::Colour::fromRGB((juce::uint8) chassis, (juce::uint8) (chassis + 1.0f), (juce::uint8) (chassis - 6.0f)));
                continue;
            }

            // Hammered relief lighting.
            const float gx = (height[(size_t) y * (size_t) W + (size_t) x1] - height[(size_t) y * (size_t) W + (size_t) x0]) * 0.5f * relief;
            const float gy = (height[(size_t) y1 * (size_t) W + (size_t) x] - height[(size_t) y0 * (size_t) W + (size_t) x]) * 0.5f * relief;
            const float nl = 1.0f / std::sqrt(gx * gx + gy * gy + 1.0f);
            const float nx = -gx * nl, ny = -gy * nl, nz = nl;
            const float diffuse = nx * Lx + ny * Ly + nz * Lz;
            const float shade = std::min(std::max(1.0f + 1.5f * (diffuse - Lz), 0.5f), 1.65f);
            const float spec = std::pow(std::max(0.0f, nx * Hx + ny * Hy + nz * Hz), HT_POW) * HT_SPEC;

            // Olive paint with slow tonal drift.
            const float low = tonLow.at(px, py), mid = tonMid.at(px, py);
            const float tone = 1.0f + (low - 0.5f) * 0.16f + (mid - 0.5f) * 0.08f;
            float r = (84.0f * tone + (mid - 0.5f) * 10.0f) * shade;
            float g = (90.0f * tone + (mid - 0.5f) * 6.0f) * shade;
            float b = (58.0f * tone - (mid - 0.5f) * 8.0f) * shade;
            r += spec * 255.0f; g += spec * 255.0f; b += spec * 235.0f;
            if (hash01(x, y, 13u) > 0.9965f) { r += 34.0f; g += 34.0f; b += 28.0f; }   // metallic flake
            r += grain * 7.0f; g += grain * 7.0f; b += grain * 6.0f;

            // Chipped paint: heavy at the edges, a few stray chips elsewhere.
            const float edgeProx = clamp01(1.0f + sd / wearWidth);
            const float v = edgeProx * 0.92f + (wearFine.at(px, py) - 0.5f) * 0.60f
                            + (wearMed.at(px, py) - 0.5f) * 0.75f + (wearZone.at(px, py) - 0.5f) * 0.28f - 0.02f;
            float metal = smoothstep(0.66f, 0.72f, v);
            const float ring = smoothstep(0.58f, 0.66f, v) * (1.0f - metal);   // paint lifting at a chip

            float cf1, cf2, cid;
            chips.eval(px, py, cf1, cf2, cid);
            if (cid > 0.55f - 0.30f * edgeProx)
            {
                const float rad = (0.035f + 0.07f * (cid - 0.45f)) * (0.6f + 0.8f * wearFine.at(px, py));
                metal = std::max(metal, smoothstep(rad, rad * 0.7f, cf1));
            }

            // Grime gathers near edges and toward the bottom of the panel.
            const float grime = 1.0f - 0.22f * edgeProx * edgeProx - 0.10f * std::pow(ly / (float) logicalH, 2.0f);
            r *= grime * (1.0f - 0.35f * ring); g *= grime * (1.0f - 0.35f * ring); b *= grime * (1.0f - 0.35f * ring);

            if (metal > 0.0f)
            {
                const float rust = smoothstep(0.45f, 0.70f, rustField.at(px, py));
                const float sv = 0.82f + 0.30f * steelField.at(px, py);
                const float mr = (128.0f * sv) * (1.0f - rust) + 112.0f * rust;
                const float mg = (121.0f * sv) * (1.0f - rust) + 70.0f * rust;
                const float mb = (104.0f * sv) * (1.0f - rust) + 45.0f * rust;
                const float ms = std::sqrt(shade);
                r = r * (1.0f - metal) + mr * ms * metal;
                g = g * (1.0f - metal) + mg * ms * metal;
                b = b * (1.0f - metal) + mb * ms * metal;
            }

            // Blend the soft edge into the chassis.
            r = r * paintMix + 30.0f * (1.0f - paintMix);
            g = g * paintMix + 31.0f * (1.0f - paintMix);
            b = b * paintMix + 24.0f * (1.0f - paintMix);
            bits.setPixelColour(x, y, juce::Colour::fromRGB((juce::uint8) juce::jlimit(0.0f, 255.0f, r),
                                                            (juce::uint8) juce::jlimit(0.0f, 255.0f, g),
                                                            (juce::uint8) juce::jlimit(0.0f, 255.0f, b)));
        }
    }

    // 4. Hairline scratches and rust streaks, drawn in logical coordinates.
    juce::Graphics g(img);
    g.addTransform(juce::AffineTransform::scale(scale));
    juce::Random rng(0x5EED1234);
    for (int i = 0; i < 120; ++i)
    {
        const float x = 18.0f + rng.nextFloat() * ((float) logicalW - 36.0f);
        const float y = 18.0f + rng.nextFloat() * ((float) logicalH - 36.0f);
        const bool nearHorizontal = rng.nextFloat() < 0.7f;
        const float angle = nearHorizontal ? (rng.nextFloat() - 0.5f) * 0.5f : kPi * 0.5f + (rng.nextFloat() - 0.5f) * 0.6f;
        const float len = 10.0f + std::pow(rng.nextFloat(), 2.0f) * 110.0f;
        const juce::Line<float> line(x, y, x + std::cos(angle) * len, y + std::sin(angle) * len);
        g.setColour(juce::Colour(0xff1a1a14).withAlpha(0.16f));
        g.drawLine(juce::Line<float>(line.getStart().translated(0.7f, 0.8f), line.getEnd().translated(0.7f, 0.8f)), 0.5f);
        g.setColour(juce::Colour(0xffd9d2b4).withAlpha(0.06f + 0.20f * rng.nextFloat()));
        g.drawLine(line, 0.6f);
    }
    for (auto screw : { juce::Point<float>(31.0f, 31.0f), juce::Point<float>((float) logicalW - 31.0f, 31.0f) })
        for (int s = 0; s < 2; ++s)
        {
            const float sx = screw.x + (s == 0 ? -1.5f : 2.5f);
            const float length = 70.0f + 40.0f * rng.nextFloat();
            juce::ColourGradient streak(juce::Colour(0xff6b4126).withAlpha(0.26f), sx, screw.y + 8.0f,
                                        juce::Colour(0xff6b4126).withAlpha(0.0f), sx, screw.y + 8.0f + length, false);
            g.setGradientFill(streak);
            g.fillRect(sx - (s == 0 ? 1.6f : 1.0f), screw.y + 8.0f, s == 0 ? 3.2f : 2.0f, length);
        }

    return img;
}

// ------------------------------------------------------------------- hardware

// Slotted brass screw head with a rust halo.
inline void drawScrew(juce::Graphics& g, juce::Point<float> c, float radius, float slotAngle)
{
    juce::ColourGradient halo(juce::Colour(0xff6b4126).withAlpha(0.35f), c.x, c.y,
                              juce::Colour(0xff6b4126).withAlpha(0.0f), c.x + radius * 2.0f, c.y, true);
    g.setGradientFill(halo);
    g.fillEllipse(juce::Rectangle<float>(radius * 4.0f, radius * 4.0f).withCentre(c));

    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillEllipse(juce::Rectangle<float>(radius * 2.5f, radius * 2.5f).withCentre(c));
    juce::ColourGradient head(juce::Colour(0xffe2c98f), c.x - radius * 0.5f, c.y - radius * 0.6f,
                              juce::Colour(0xff5e4721), c.x + radius * 0.8f, c.y + radius * 0.9f, true);
    g.setGradientFill(head);
    g.fillEllipse(juce::Rectangle<float>(radius * 2.0f, radius * 2.0f).withCentre(c));
    g.setColour(juce::Colour(0xff2d2312));
    g.drawEllipse(juce::Rectangle<float>(radius * 2.0f, radius * 2.0f).withCentre(c), 1.0f);

    const float dx = std::cos(slotAngle) * radius * 0.78f, dy = std::sin(slotAngle) * radius * 0.78f;
    g.setColour(juce::Colour(0xff22190c));
    g.drawLine(c.x - dx, c.y - dy, c.x + dx, c.y + dy, 2.4f);
    g.setColour(juce::Colours::white.withAlpha(0.22f));
    g.drawLine(c.x - dx + 0.9f, c.y - dy + 1.1f, c.x + dx + 0.9f, c.y + dy + 1.1f, 0.8f);
}

// Grooved, silk-screened recess with a printed border.
inline void drawRecessedBay(juce::Graphics& g, juce::Rectangle<float> bay)
{
    g.setColour(juce::Colours::black.withAlpha(0.10f));
    g.fillRoundedRectangle(bay, 8.0f);
    juce::ColourGradient inner(juce::Colours::black.withAlpha(0.30f), bay.getX(), bay.getY(),
                               juce::Colours::black.withAlpha(0.0f), bay.getX(), bay.getY() + 20.0f, false);
    g.setGradientFill(inner);
    g.fillRoundedRectangle(bay, 8.0f);

    g.setColour(juce::Colours::black.withAlpha(0.60f));
    g.drawRoundedRectangle(bay.translated(-0.6f, -0.6f), 8.0f, 1.4f);
    g.setColour(juce::Colour(0xffe9dcb4).withAlpha(0.30f));
    g.drawRoundedRectangle(bay.translated(0.9f, 0.9f), 8.0f, 1.0f);
    g.setColour(juce::Colour(0xffe9dcb4).withAlpha(0.45f));
    g.drawRoundedRectangle(bay.reduced(7.0f), 5.0f, 0.9f);
}

// Back-lit push button: brass bezel, smoked lens, lamp glowing behind it. Off shows a
// dim pilot glow; lit (or pressed) blooms into the surrounding paint.
inline void drawPlate(juce::Graphics& g, juce::Rectangle<float> r, bool lit, bool hovered, bool down,
                      juce::Colour lamp = juce::Colour(0xffffa83a))
{
    using juce::Colour;
    const bool on = lit || down;

    if (on)   // light spill onto the panel
    {
        for (int i = 3; i >= 1; --i)
        {
            g.setColour(lamp.withAlpha(0.06f * (float) (4 - i)));
            g.fillRoundedRectangle(r.expanded(2.5f * (float) i), 6.0f + 2.5f * (float) i);
        }
    }

    // Bezel
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillRoundedRectangle(r.translated(0.8f, 1.8f), 5.0f);
    g.setGradientFill(juce::ColourGradient(Colour(0xffd9bd83), r.getX(), r.getY(),
                                           Colour(0xff4f3d1e), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle(r, 5.0f);

    // Lens
    const auto lens = r.reduced(3.0f);
    g.setColour(Colour(0xff090806));
    g.fillRoundedRectangle(lens, 3.5f);
    const float level = on ? 1.0f : (hovered ? 0.20f : 0.12f);
    juce::ColourGradient glow(lamp.interpolatedWith(Colour(0xffffffff), on ? 0.12f : 0.0f).withAlpha(0.95f * level),
                              lens.getCentreX(), lens.getCentreY(),
                              lamp.darker(0.8f).withAlpha(on ? 0.75f : 0.10f),
                              lens.getX(), lens.getY(), true);
    g.setGradientFill(glow);
    g.fillRoundedRectangle(lens, 3.5f);

    // Glass highlight and inner shadow
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(on ? 0.22f : 0.14f), lens.getX(), lens.getY(),
                                           juce::Colours::white.withAlpha(0.0f), lens.getX(), lens.getCentreY(), false));
    { auto top = lens; g.fillRoundedRectangle(top.removeFromTop(lens.getHeight() * 0.5f).reduced(1.0f, 0.5f), 3.0f); }
    g.setColour(juce::Colours::black.withAlpha(0.65f));
    g.drawRoundedRectangle(r.reduced(3.0f), 3.5f, 1.2f);
    g.setColour(Colour(0xff1b150c));
    g.drawRoundedRectangle(r, 5.0f, 1.0f);
}

// Legend printed on the lens, lit by the lamp behind it.
inline void drawLegend(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text, bool on, juce::Colour lamp)
{
    g.setFont(juce::Font(11.0f, juce::Font::bold));
    if (on)
    {
        g.setColour(lamp.darker(1.4f));   // dark ink on a bright lens
        g.drawText(text, r, juce::Justification::centred);
    }
    else
    {
        g.setColour(lamp.withAlpha(0.18f));
        g.drawText(text, r.translated(0, 1), juce::Justification::centred);
        g.setColour(lamp.interpolatedWith(juce::Colour(0xfff3e6c0), 0.35f).withAlpha(0.62f));
        g.drawText(text, r, juce::Justification::centred);
    }
}

// ----------------------------------------------------------------------- knob

// Aged ivory bakelite knob with a fluted skirt and a spun-brass cap. Angles follow
// JUCE's rotary convention: radians measured clockwise from 12 o'clock.
inline void drawKnob(juce::Graphics& g, juce::Rectangle<float> area, float sliderPos,
                     float startAngle, float endAngle, uint32_t seed)
{
    using juce::Colour;
    using juce::Point;
    const auto c = area.getCentre();
    const float outer = std::min(area.getWidth(), area.getHeight()) * 0.5f - 1.0f;
    const float R = outer * 0.70f;
    auto onCircle = [&](float a, float r) { return Point<float>(c.x + std::sin(a) * r, c.y - std::cos(a) * r); };

    // Printed scale on the panel, slightly worn.
    for (int i = 0; i <= 20; ++i)
    {
        const float a = startAngle + (endAngle - startAngle) * (float) i / 20.0f;
        const bool major = (i % 5 == 0);
        const auto p0 = onCircle(a, R * (major ? 1.17f : 1.22f));
        const auto p1 = onCircle(a, R * 1.36f);
        g.setColour(juce::Colours::black.withAlpha(0.45f));
        g.drawLine(p0.x + 0.8f, p0.y + 0.9f, p1.x + 0.8f, p1.y + 0.9f, major ? 1.7f : 1.0f);
        g.setColour(Colour(0xffe9dcb4).withAlpha(0.72f + 0.22f * hash01(i, 3, seed)));
        g.drawLine(p0.x, p0.y, p1.x, p1.y, major ? 1.5f : 0.9f);
    }

    // Soft drop shadow.
    for (int i = 0; i < 6; ++i)
    {
        const float s = (float) i;
        g.setColour(juce::Colours::black.withAlpha(0.07f));
        g.fillEllipse(juce::Rectangle<float>(2.0f * (R + s * 0.9f), 2.0f * (R + s * 0.9f))
                          .withCentre(c.translated(2.4f + s * 0.35f, 3.4f + s * 0.5f)));
    }

    // Fluted skirt outline.
    constexpr int flutes = 36;
    juce::Path skirt;
    for (int i = 0; i <= 360; ++i)
    {
        const float t = (float) i * 2.0f * kPi / 360.0f;
        const float r = R * (1.0f + 0.016f * std::cos((float) flutes * t));
        const float x = c.x + std::cos(t) * r, y = c.y + std::sin(t) * r;
        if (i == 0) skirt.startNewSubPath(x, y); else skirt.lineTo(x, y);
    }
    skirt.closeSubPath();

    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(skirt, juce::AffineTransform());

        g.setGradientFill(juce::ColourGradient(Colour(0xffe6d6a8), c.x - R * 0.30f, c.y - R * 0.35f,
                                               Colour(0xff8d7647), c.x + R * 0.90f, c.y + R * 0.90f, true));
        g.fillRect(area);
        g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.28f), c.x - R * 0.7f, c.y - R * 0.7f,
                                               juce::Colours::black.withAlpha(0.40f), c.x + R * 0.8f, c.y + R * 0.8f, false));
        g.fillRect(area);

        // Flutes: ridge highlights toward the light, valley shadows away from it.
        const float lightAngle = -0.75f * kPi;
        for (int i = 0; i < flutes; ++i)
        {
            const float valley = (float) i * 2.0f * kPi / (float) flutes;
            const float ridge = ((float) i + 0.5f) * 2.0f * kPi / (float) flutes;
            const float facing = std::cos(ridge - lightAngle);
            g.setColour(juce::Colours::black.withAlpha(0.22f));
            g.drawLine(c.x + std::cos(valley) * R * 0.80f, c.y + std::sin(valley) * R * 0.80f,
                       c.x + std::cos(valley) * R * 0.99f, c.y + std::sin(valley) * R * 0.99f, 0.8f);
            g.setColour((facing > 0.0f ? juce::Colours::white : juce::Colours::black).withAlpha(std::abs(facing) * 0.30f));
            g.drawLine(c.x + std::cos(ridge) * R * 0.80f, c.y + std::sin(ridge) * R * 0.80f,
                       c.x + std::cos(ridge) * R * 0.98f, c.y + std::sin(ridge) * R * 0.98f, 1.1f);
        }

        // Aged grime toward the rim, plus a few scuffs.
        juce::ColourGradient grime(Colour(0xff4a3418).withAlpha(0.0f), c.x, c.y,
                                   Colour(0xff4a3418).withAlpha(0.38f), c.x + R, c.y, true);
        grime.addColour(0.72, Colour(0xff4a3418).withAlpha(0.0f));
        g.setGradientFill(grime);
        g.fillRect(area);
        juce::Random scuff((juce::int64) seed);
        for (int i = 0; i < 6; ++i)
        {
            const auto p = onCircle(scuff.nextFloat() * 2.0f * kPi, R * (0.7f + 0.28f * scuff.nextFloat()));
            g.setColour(Colour(0xff2a1c0b).withAlpha(0.18f + 0.15f * scuff.nextFloat()));
            g.fillEllipse(juce::Rectangle<float>(1.2f + scuff.nextFloat() * 1.6f, 1.0f + scuff.nextFloat() * 1.2f).withCentre(p));
        }
    }
    g.setColour(Colour(0xff3a2c14).withAlpha(0.85f));
    g.strokePath(skirt, juce::PathStrokeType(1.1f));

    // Step down to the cap.
    g.setColour(juce::Colours::black.withAlpha(0.50f));
    g.drawEllipse(juce::Rectangle<float>(R * 1.34f, R * 1.34f).withCentre(c), 1.6f);
    g.setColour(juce::Colours::white.withAlpha(0.18f));
    g.drawEllipse(juce::Rectangle<float>(R * 1.34f, R * 1.34f).withCentre(c.translated(0.7f, 0.9f)), 1.0f);

    // Spun-brass cap.
    const float capR = R * 0.60f;
    const auto capBox = juce::Rectangle<float>(capR * 2.0f, capR * 2.0f).withCentre(c);
    g.setGradientFill(juce::ColourGradient(Colour(0xfff0e0b0), c.x - capR * 0.8f, c.y - capR * 0.9f,
                                           Colour(0xff6e5126), c.x + capR * 0.9f, c.y + capR, false));
    g.fillEllipse(capBox);
    for (int k = 1; k <= 11; ++k)
    {
        const float rr = capR * (float) k / 11.0f;
        g.setColour((k % 2 ? juce::Colours::black : juce::Colours::white).withAlpha(0.07f));
        g.drawEllipse(juce::Rectangle<float>(rr * 2.0f, rr * 2.0f).withCentre(c), 0.6f);
    }
    juce::Path sheen;
    sheen.addCentredArc(c.x, c.y, capR * 0.78f, capR * 0.78f, 0.0f, -0.62f * kPi, -0.08f * kPi, true);
    g.setColour(juce::Colours::white.withAlpha(0.38f));
    g.strokePath(sheen, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path shadowArc;
    shadowArc.addCentredArc(c.x, c.y, capR * 0.78f, capR * 0.78f, 0.0f, 0.45f * kPi, 0.95f * kPi, true);
    g.setColour(juce::Colours::black.withAlpha(0.22f));
    g.strokePath(shadowArc, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(Colour(0xff2b1f0d).withAlpha(0.75f));
    g.drawEllipse(capBox, 1.1f);

    // Pointer: an inlaid dark line on the skirt, carried across the cap as an engraved mark.
    const float a = startAngle + sliderPos * (endAngle - startAngle);
    const auto s0 = onCircle(a, R * 0.66f), s1 = onCircle(a, R * 0.96f);
    g.setColour(juce::Colours::white.withAlpha(0.22f));
    g.drawLine(s0.x + 0.7f, s0.y + 0.9f, s1.x + 0.7f, s1.y + 0.9f, std::max(2.4f, R * 0.10f));
    g.setColour(Colour(0xff22160a));
    g.drawLine(s0.x, s0.y, s1.x, s1.y, std::max(2.4f, R * 0.10f));
    const auto m0 = onCircle(a, R * 0.10f), m1 = onCircle(a, R * 0.54f);
    g.setColour(Colour(0xff2b1f0d).withAlpha(0.55f));
    g.drawLine(m0.x, m0.y, m1.x, m1.y, 1.4f);
    g.setColour(juce::Colours::white.withAlpha(0.25f));
    g.drawLine(m0.x + 0.6f, m0.y + 0.8f, m1.x + 0.6f, m1.y + 0.8f, 0.7f);
    g.setColour(Colour(0xff2b1f0d).withAlpha(0.8f));
    g.fillEllipse(juce::Rectangle<float>(capR * 0.26f, capR * 0.26f).withCentre(c));
    g.setColour(juce::Colours::white.withAlpha(0.35f));
    g.drawEllipse(juce::Rectangle<float>(capR * 0.26f, capR * 0.26f).withCentre(c), 0.7f);
}

// ---------------------------------------------------------------- fader parts

inline void drawFaderSlot(juce::Graphics& g, juce::Rectangle<float> slot)
{
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillRoundedRectangle(slot.expanded(1.5f).translated(0.6f, 0.9f), 5.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff0b0c09), slot.getX(), slot.getY(),
                                           juce::Colour(0xff26281f), slot.getRight(), slot.getY(), false));
    g.fillRoundedRectangle(slot, 4.5f);
    g.setColour(juce::Colour(0xff8f7a52).withAlpha(0.8f));
    g.drawRoundedRectangle(slot.expanded(1.0f), 5.0f, 1.0f);
}

inline void drawFaderCap(juce::Graphics& g, juce::Rectangle<float> cap)
{
    for (int i = 0; i < 4; ++i)
    {
        g.setColour(juce::Colours::black.withAlpha(0.10f));
        g.fillRoundedRectangle(cap.expanded((float) i * 0.8f).translated(1.0f + (float) i * 0.3f, 2.0f + (float) i * 0.6f), 4.0f);
    }
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff0e2b8), cap.getX(), cap.getY(),
                                           juce::Colour(0xff7d5d2e), cap.getX(), cap.getBottom(), false));
    g.fillRoundedRectangle(cap, 4.0f);

    for (int i = 0; i < 5; ++i)   // grip grooves
    {
        const float y = cap.getY() + cap.getHeight() * (0.20f + 0.15f * (float) i);
        g.setColour(juce::Colour(0xff3a2a12).withAlpha(0.55f));
        g.drawLine(cap.getX() + 4.0f, y, cap.getRight() - 4.0f, y, 1.0f);
        g.setColour(juce::Colours::white.withAlpha(0.28f));
        g.drawLine(cap.getX() + 4.0f, y + 1.1f, cap.getRight() - 4.0f, y + 1.1f, 0.8f);
    }
    g.setColour(juce::Colour(0xff2b1f0d).withAlpha(0.7f));
    g.drawLine(cap.getX() + 3.0f, cap.getCentreY() - 0.9f, cap.getRight() - 3.0f, cap.getCentreY() - 0.9f, 1.0f);
    g.setColour(juce::Colour(0xfffff3d0));
    g.drawLine(cap.getX() + 3.0f, cap.getCentreY() + 0.4f, cap.getRight() - 3.0f, cap.getCentreY() + 0.4f, 1.7f);
    g.setColour(juce::Colours::white.withAlpha(0.35f));
    g.drawLine(cap.getX() + 1.2f, cap.getY() + 4.0f, cap.getX() + 1.2f, cap.getBottom() - 4.0f, 1.0f);
    g.setColour(juce::Colours::black.withAlpha(0.35f));
    g.drawLine(cap.getRight() - 1.2f, cap.getY() + 4.0f, cap.getRight() - 1.2f, cap.getBottom() - 4.0f, 1.0f);
    g.setColour(juce::Colour(0xff3b2c15).withAlpha(0.85f));
    g.drawRoundedRectangle(cap, 4.0f, 1.0f);
}

// ------------------------------------------------------------------- LED bar

// Vertical segmented meter: green, yellow, red over -60..0 dBFS in 2 dB steps,
// with a falling peak-hold segment.
inline void drawLedBar(juce::Graphics& g, juce::Rectangle<float> r, float levelDb, float peakDb)
{
    using juce::Colour;
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillRoundedRectangle(r.translated(0.8f, 1.4f), 3.5f);
    g.setColour(Colour(0xff0b0c09));
    g.fillRoundedRectangle(r, 3.5f);
    g.setColour(Colour(0xff8f7a52).withAlpha(0.7f));
    g.drawRoundedRectangle(r, 3.5f, 1.0f);

    const auto inner = r.reduced(3.5f);
    constexpr int segments = 30;
    const float pitch = inner.getHeight() / (float) segments;
    const float segH = pitch * 0.74f;
    for (int i = 0; i < segments; ++i)
    {
        const float lowDb = -60.0f + 2.0f * (float) i;
        const float y = inner.getBottom() - pitch * (float) (i + 1) + (pitch - segH) * 0.5f;
        const auto seg = juce::Rectangle<float>(inner.getX(), y, inner.getWidth(), segH);

        Colour on, off;
        if (lowDb < -24.0f)      { on = Colour(0xff4fe05a); off = Colour(0xff10250f); }
        else if (lowDb < -12.0f) { on = Colour(0xffffd23a); off = Colour(0xff2b2509); }
        else                     { on = Colour(0xffff4a30); off = Colour(0xff2c0d09); }

        const bool isPeak = peakDb > -60.0f && std::abs((lowDb + 1.0f) - peakDb) <= 1.0f;
        if (levelDb > lowDb || isPeak)
        {
            g.setColour(on.withAlpha(0.22f));
            g.fillRoundedRectangle(seg.expanded(1.6f), 2.0f);
            g.setGradientFill(juce::ColourGradient(on.brighter(0.25f), seg.getX(), seg.getY(),
                                                   on.darker(0.15f), seg.getX(), seg.getBottom(), false));
            g.fillRoundedRectangle(seg, 1.2f);
            g.setColour(juce::Colours::white.withAlpha(0.30f));
            g.drawLine(seg.getX() + 1.0f, seg.getY() + 0.7f, seg.getRight() - 1.0f, seg.getY() + 0.7f, 0.7f);
        }
        else
        {
            g.setColour(off);
            g.fillRoundedRectangle(seg, 1.2f);
        }
    }

    // Glass reflection.
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.10f), r.getX(), r.getY(),
                                           juce::Colours::white.withAlpha(0.0f), r.getX() + r.getWidth() * 0.55f, r.getY(), false));
    g.fillRoundedRectangle(r.reduced(1.0f), 3.0f);
}
} // namespace vintage
