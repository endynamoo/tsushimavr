#pragma once

// Where the scabbard's highlight goes in an image. No game or Windows code here, so it can
// be tested on its own.
//
// It is worked out in the camera update, with the camera and frustum that the game draws
// that image with, and is kept with the image. So it stays on the scabbard in both eyes,
// however late the image is shown.

#include <cmath>
#include <cstdint>

namespace tsv::glow {

inline constexpr int kPoints = 9;
inline constexpr float kRadius = 2.1f;     // cm: about the scabbard's own thickness
inline constexpr float kBrightLength = 4.0f;  // points from the mouth, where it fades
inline constexpr float kLeast = 0.25f;     // of the mouth's brightness, after that
inline constexpr float kNearest = 5.0f;    // cm in front of the eye
inline constexpr float kFadeSeconds = 0.15f;

// Along the scabbard, in the world (cm).
struct Line {
    float strength = 0.0f;  // 0 is off
    float point[kPoints][3] = {};
    float hue = 0.0f;       // as Glow's
};

// In one image. X and Y are 0 in the middle and up is +1 at the top, with X in the same
// units as Y, so that a circle is round. `aspect` is X at the right edge.
struct Glow {
    float strength = 0.0f;
    float aspect = 1.0f;
    // 0 the highlight's light on something round; 1 a filled glowing dot (game/WeaponFinder.h).
    float fill = 0.0f;
    // Its colour (shaders/highlight.hlsl): 0 the highlight's own orange; 1 to 5 a gear pickup's
    // rarity, Common to Legendary (game/GearLook.h RarityHue).
    float hue = 0.0f;
    // X, Y, radius and brightness: 1 at the mouth, and 0 for a point that is behind
    // the eye or cannot be read.
    float point[kPoints][4] = {};
};

// `camera` has the rows forward, left, up and position (game world, cm). False when there
// is nothing to show.
inline bool Project(const Line& line, const float camera[16], float tanH, float tanV,
                    Glow* out) {
    *out = Glow();
    if (!(line.strength > 0.0f) || !(tanH > 0.01f) || !(tanV > 0.01f)) {
        return false;
    }
    int seen = 0;
    for (int i = 0; i < kPoints; ++i) {
        float along[3] = {};
        for (int row = 0; row < 3; ++row) {
            for (int k = 0; k < 3; ++k) {
                along[row] += (line.point[i][k] - camera[12 + k]) * camera[row * 4 + k];
            }
        }
        // Written so that a place that cannot be read is not shown.
        if (!(along[0] >= kNearest) || !std::isfinite(along[0]) || !std::isfinite(along[1]) ||
            !std::isfinite(along[2])) {
            continue;
        }
        const float scale = 1.0f / (along[0] * tanV);
        out->point[i][0] = -along[1] * scale;
        out->point[i][1] = along[2] * scale;
        out->point[i][2] = kRadius * scale;
        const float fade = std::fmin(1.0f, static_cast<float>(i) / kBrightLength);
        out->point[i][3] = kLeast + (1.0f - kLeast) * (1.0f - fade) * (1.0f - fade);
        ++seen;
    }
    out->aspect = tanH / tanV;
    out->hue = line.hue;
    out->strength = seen >= 2 ? std::fmin(line.strength, 1.0f) : 0.0f;
    return out->strength > 0.0f;
}

// Comes and goes gently.
class Fade {
public:
    float Update(bool on, float dt) {
        if (!(dt >= 0.0f && dt <= 0.5f)) {
            value_ = 0.0f;  // a menu or a load
        } else {
            const float step = dt / kFadeSeconds;
            value_ = on ? std::fmin(1.0f, value_ + step) : std::fmax(0.0f, value_ - step);
        }
        return value_ * value_ * (3.0f - 2.0f * value_);
    }

private:
    float value_ = 0.0f;
};

// Where a glow can light any pixel of a `width` x `height` image (the viewport): shaders/highlight.hlsl
// lights a pixel only within 1.5 radii of a part whose two points are both shown (the soft edge's end),
// so the box of those parts, each grown by 1.5 of its larger radius, holds every pixel it changes.
// render/Highlight.cpp DrawBoxed cuts its scissor to it: a mark or a marker costs its own few thousand
// pixels instead of a pass over the whole eye (fix/ki-marks, 2026-12-18: eight Ki marks were eight
// passes over 2688 x 2880 in each eye, every headset frame). False when it lights nothing in the image.
struct PixelBox {
    int left = 0, top = 0, right = 0, bottom = 0;  // right and bottom one past the last pixel
    uint32_t Pixels() const {
        return right > left && bottom > top ? static_cast<uint32_t>(right - left) * static_cast<uint32_t>(bottom - top) : 0u;
    }
};

inline bool BoxOf(const Glow& g, float width, float height, PixelBox* out) {
    *out = PixelBox();
    if (!(g.strength > 0.0f) || !(width >= 1.0f) || !(height >= 1.0f) || !(g.aspect > 0.0f) ||
        !std::isfinite(g.aspect)) {
        return false;
    }
    constexpr float kSoftEnd = 1.5f;  // highlight.hlsl: smoothstep(0.85, 1.5, best)
    constexpr float kMarginPx = 2.0f;
    float x0 = 1.0e30f, y0 = 1.0e30f, x1 = -1.0e30f, y1 = -1.0e30f;
    bool any = false;
    for (int k = 0; k + 1 < kPoints; ++k) {
        const float* a = g.point[k];
        const float* b = g.point[k + 1];
        if (!(a[3] > 0.0f) || !(b[3] > 0.0f)) continue;
        if (!std::isfinite(a[0] + a[1] + a[2] + b[0] + b[1] + b[2])) return false;
        const float grow = kSoftEnd * std::fmax(std::fmax(a[2], b[2]), 1.0e-5f);
        x0 = std::fmin(x0, std::fmin(a[0], b[0]) - grow);
        x1 = std::fmax(x1, std::fmax(a[0], b[0]) + grow);
        y0 = std::fmin(y0, std::fmin(a[1], b[1]) - grow);
        y1 = std::fmax(y1, std::fmax(a[1], b[1]) + grow);
        any = true;
    }
    if (!any) return false;
    // X is in Y's units (X at the right edge is the aspect); Y is up. Pixels: x right, y down.
    const float pl = (x0 / g.aspect + 1.0f) * 0.5f * width - kMarginPx;
    const float pr = (x1 / g.aspect + 1.0f) * 0.5f * width + kMarginPx;
    const float pt = (1.0f - y1) * 0.5f * height - kMarginPx;
    const float pb = (1.0f - y0) * 0.5f * height + kMarginPx;
    const float l = std::fmax(0.0f, std::floor(pl)), r = std::fmin(width, std::ceil(pr));
    const float t = std::fmax(0.0f, std::floor(pt)), b = std::fmin(height, std::ceil(pb));
    if (!(r > l) || !(b > t)) return false;
    out->left = static_cast<int>(l);
    out->right = static_cast<int>(r);
    out->top = static_cast<int>(t);
    out->bottom = static_cast<int>(b);
    return true;
}

}  // namespace tsv::glow
