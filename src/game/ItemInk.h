#pragma once

// Inventory v2 (docs/INVENTORY-3D.md): an item's game model (game/ItemModel.h) drawn on the CPU into
// a small picture in the menu's ink look (game/MenuInk.h: light ink on the dark panel, the rarity's
// colour as the accent), so the model sits in the panel the way the menu art's pictures do, the same
// in both eyes (the panel is one quad). Each picture is drawn once per turn step on a worker thread
// (ItemModelGame.cpp) and only blitted by the menu (a few cells of ~110 px).
//
// The look: an orthographic view (no perspective: a small thing at arm's length), soft light from the
// upper left and the front, the shading mapped from the panel's dark ink to its paper (a wash), a rim
// in the accent where the surface turns away, a paper line along the silhouette, 2 x 2 samples a
// pixel for clean edges. Both sides of every face are drawn (a mask's inside, an open shell).
//
// Pure: item_model_selftest (coverage, the pose, the turn, the time a dense model takes).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "debug/DebugPanel.h"
#include "game/ItemModel.h"

namespace tsv::iteminkdraw {

namespace dp = tsv::debugpanel;
namespace im = tsv::itemmodel;

struct Look {
    dp::Rgba dark{58, 44, 38, 255};      // the shadowed side (a warm ink, lighter than the panel)
    dp::Rgba paper{244, 236, 220, 255};  // the lit side (MenuInk.h kPaper)
    dp::Rgba accent{206, 52, 36, 255};   // the rim (the rarity's colour)
    float rim = 0.55f;                   // how much of the accent the rim takes
    float alpha = 1.0f;
};

inline constexpr int kSamples = 2;           // per pixel, each way
inline constexpr float kFill = 0.84f;        // of the picture's smaller side the model spans
inline constexpr float kLyingDeg = 52.0f;    // a long thing along the picture's diagonal (lower left to upper right), rising at most this
inline constexpr float kRockDeg = 32.0f;     // a long thing rocks about its length this far each way
inline constexpr float kRockMargin = 0.92f;  // a long thing's room for its rock

// The model's turn at `phase` (0..1, one round): a full turn about its up, or a long thing's rock.
inline float TurnAt(const im::Pose& pose, float phase) {
    const float tau = 6.28318531f;
    return pose.lying ? kRockDeg * 0.0174532925f * std::sin(tau * phase) : tau * phase;
}

namespace detail {
inline void Cross(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}
inline float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline void Unit(float v[3]) {
    const float l = std::sqrt(Dot(v, v));
    if (l > 1e-8f) {
        v[0] /= l;
        v[1] /= l;
        v[2] /= l;
    }
}
// v turned by `angle` about the unit axis `k` (Rodrigues).
inline void Turn(const float v[3], const float k[3], float angle, float out[3]) {
    const float c = std::cos(angle), s = std::sin(angle);
    float kv[3];
    Cross(k, v, kv);
    const float d = Dot(k, v) * (1.0f - c);
    for (int i = 0; i < 3; ++i) out[i] = v[i] * c + kv[i] * s + k[i] * d;
}
}  // namespace detail

struct Stats {
    int drawn = 0;    // triangles rasterised (some samples)
    int covered = 0;  // pixels with any of the model
};

// Draws `m` posed by `pose`, turned by `turn` (radians: TurnAt), into `out` (w x h, premultiplied,
// `bgra` as the panel's canvas). Returns what it drew.
inline Stats Draw(const im::Model& m, const im::Pose& pose, float turn, int w, int h, bool bgra, const Look& look,
                  dp::Canvas* out) {
    Stats st;
    *out = dp::Canvas(w, h, bgra);
    if (m.Empty() || w <= 0 || h <= 0) return st;
    // The view's axes in the model's space: `f` toward the eye, `u` up, `r` right.
    float f[3] = {pose.toward[0], pose.toward[1], pose.toward[2]};
    float u[3] = {pose.up[0], pose.up[1], pose.up[2]};
    // The turn: the model turns about its up (a full turn), or a long thing about its length (a rock);
    // the same as the view turning the other way about that axis.
    float ft[3];
    detail::Turn(f, u, -turn, ft);
    for (int i = 0; i < 3; ++i) f[i] = ft[i];
    const float uf = detail::Dot(u, f);
    for (int i = 0; i < 3; ++i) u[i] -= uf * f[i];
    detail::Unit(u);
    detail::Unit(f);
    float r[3];
    detail::Cross(u, f, r);  // right-handed: r x u = f toward the eye
    // A long thing along the diagonal: the picture's x, y turned by kLyingDeg.
    // A long thing (its length is the view's up) lies along the picture's diagonal, lower left to upper
    // right, rising at most kLyingDeg (a wide picture lays it flatter): turned from upright by the rest.
    const float rise = std::clamp(std::atan2(static_cast<float>(h), static_cast<float>(std::max(w, 1))) * 0.95f, 0.21f,
                                  kLyingDeg * 0.0174532925f);
    const float lay = pose.lying ? -(1.57079633f - rise) : 0.0f;
    const float lc = std::cos(lay), ls = std::sin(lay);
    const int sw = w * kSamples, sh = h * kSamples;
    // The scale and the middle: the model fills the picture (kFill of it) whatever the picture's
    // shape, the same at every step of its turn. A round thing: by its widest reach from the axis it
    // turns about (across) and its height along it (up). A long thing: by its outline at rest (its
    // rock is small: kRockMargin room).
    float scale = 1.0f, midX = 0.0f, midY = 0.0f;
    {
        const int nv0 = m.Vertices();
        if (pose.lying) {
            float r0[3];
            detail::Cross(pose.up, pose.toward, r0);
            float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
            for (int v = 0; v < nv0; ++v) {
                const float d[3] = {m.p[3 * v] - pose.centre[0], m.p[3 * v + 1] - pose.centre[1], m.p[3 * v + 2] - pose.centre[2]};
                const float x = detail::Dot(d, r0), y = detail::Dot(d, pose.up);
                const float q[2] = {x * lc - y * ls, x * ls + y * lc};
                for (int k = 0; k < 2; ++k) {
                    lo[k] = std::min(lo[k], q[k]);
                    hi[k] = std::max(hi[k], q[k]);
                }
            }
            const float bw = std::max(hi[0] - lo[0], 1e-3f), bh = std::max(hi[1] - lo[1], 1e-3f);
            scale = kRockMargin * std::min(static_cast<float>(sw) * kFill / bw, static_cast<float>(sh) * kFill / bh);
            midX = 0.5f * (lo[0] + hi[0]);
            midY = 0.5f * (lo[1] + hi[1]);
        } else {
            float reach = 1e-3f, lo = 1e30f, hi = -1e30f;
            for (int v = 0; v < nv0; ++v) {
                const float d[3] = {m.p[3 * v] - pose.centre[0], m.p[3 * v + 1] - pose.centre[1], m.p[3 * v + 2] - pose.centre[2]};
                const float along = detail::Dot(d, pose.up);
                const float across2 = std::max(0.0f, detail::Dot(d, d) - along * along);
                reach = std::max(reach, std::sqrt(across2));
                lo = std::min(lo, along);
                hi = std::max(hi, along);
            }
            const float tall = std::max(hi - lo, 1e-3f);
            scale = std::min(static_cast<float>(sw) * kFill / (2.0f * reach), static_cast<float>(sh) * kFill / tall);
            midY = 0.5f * (lo + hi);
        }
        if (!(scale > 0.0f) || !std::isfinite(scale)) scale = static_cast<float>(std::min(sw, sh)) * kFill / (2.0f * pose.radius);
    }
    const float cx = 0.5f * static_cast<float>(sw) - midX * scale, cy = 0.5f * static_cast<float>(sh) + midY * scale;
    // The light (view space: x right, y up, z toward the eye): from the upper left, in front.
    float light[3] = {-0.45f, 0.62f, 0.64f};
    detail::Unit(light);
    const int nv = m.Vertices();
    std::vector<float> sx(nv), sy(nv), sz(nv);
    std::vector<float> shade(nv), rimv(nv);
    for (int v = 0; v < nv; ++v) {
        const float d[3] = {m.p[3 * v] - pose.centre[0], m.p[3 * v + 1] - pose.centre[1], m.p[3 * v + 2] - pose.centre[2]};
        const float x = detail::Dot(d, r), y = detail::Dot(d, u), z = detail::Dot(d, f);
        const float xr = x * lc - y * ls, yr = x * ls + y * lc;
        sx[v] = cx + xr * scale;
        sy[v] = cy - yr * scale;
        sz[v] = z;
        const float* nn = &m.n[3 * v];
        float vn[3] = {detail::Dot(nn, r), detail::Dot(nn, u), detail::Dot(nn, f)};
        const float vnx = vn[0] * lc - vn[1] * ls, vny = vn[0] * ls + vn[1] * lc;
        vn[0] = vnx;
        vn[1] = vny;
        if (vn[2] < 0.0f) {  // seen from behind (both sides drawn): its other side's normal
            vn[0] = -vn[0];
            vn[1] = -vn[1];
            vn[2] = -vn[2];
        }
        const float lambert = std::max(0.0f, detail::Dot(vn, light));
        shade[v] = 0.22f + 0.78f * lambert;
        const float edge = 1.0f - std::min(1.0f, std::fabs(vn[2]));
        rimv[v] = edge * edge;
    }
    std::vector<float> depth(static_cast<size_t>(sw) * sh, -1e30f);
    std::vector<float> tone(static_cast<size_t>(sw) * sh, 0.0f);
    std::vector<float> rimTone(static_cast<size_t>(sw) * sh, 0.0f);
    for (size_t i = 0; i + 2 < m.index.size(); i += 3) {
        const uint32_t a = m.index[i], b = m.index[i + 1], c = m.index[i + 2];
        const float ax = sx[a], ay = sy[a], bx = sx[b], by = sy[b], qx = sx[c], qy = sy[c];
        const float area = (bx - ax) * (qy - ay) - (by - ay) * (qx - ax);
        if (std::fabs(area) < 1e-6f) continue;
        const int x0 = std::max(0, static_cast<int>(std::floor(std::min({ax, bx, qx}))));
        const int x1 = std::min(sw - 1, static_cast<int>(std::ceil(std::max({ax, bx, qx}))));
        const int y0 = std::max(0, static_cast<int>(std::floor(std::min({ay, by, qy}))));
        const int y1 = std::min(sh - 1, static_cast<int>(std::ceil(std::max({ay, by, qy}))));
        if (x0 > x1 || y0 > y1) continue;
        const float inv = 1.0f / area;
        bool any = false;
        for (int y = y0; y <= y1; ++y) {
            const float py = static_cast<float>(y) + 0.5f;
            for (int x = x0; x <= x1; ++x) {
                const float px = static_cast<float>(x) + 0.5f;
                const float w0 = ((bx - px) * (qy - py) - (by - py) * (qx - px)) * inv;
                const float w1 = ((qx - px) * (ay - py) - (qy - py) * (ax - px)) * inv;
                const float w2 = 1.0f - w0 - w1;
                if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
                const float z = w0 * sz[a] + w1 * sz[b] + w2 * sz[c];
                const size_t k = static_cast<size_t>(y) * sw + x;
                if (z <= depth[k]) continue;
                depth[k] = z;
                tone[k] = w0 * shade[a] + w1 * shade[b] + w2 * shade[c];
                rimTone[k] = w0 * rimv[a] + w1 * rimv[b] + w2 * rimv[c];
                any = true;
            }
        }
        if (any) ++st.drawn;
    }
    // The silhouette: a sample of the model next to an empty one (the paper line).
    const auto empty = [&](int x, int y) {
        return x < 0 || y < 0 || x >= sw || y >= sh || depth[static_cast<size_t>(y) * sw + x] <= -1e29f;
    };
    const float lineDepth = pose.radius * 0.18f;  // a jump this deep between neighbours is a crease line
    for (int py = 0; py < h; ++py) {
        for (int px = 0; px < w; ++px) {
            float cover = 0.0f, t = 0.0f, rimSum = 0.0f, line = 0.0f;
            for (int j = 0; j < kSamples; ++j) {
                for (int i = 0; i < kSamples; ++i) {
                    const int x = px * kSamples + i, y = py * kSamples + j;
                    const size_t k = static_cast<size_t>(y) * sw + x;
                    if (depth[k] <= -1e29f) continue;
                    cover += 1.0f;
                    t += tone[k];
                    rimSum += rimTone[k];
                    const bool edge = empty(x - 1, y) || empty(x + 1, y) || empty(x, y - 1) || empty(x, y + 1);
                    bool crease = false;
                    if (!edge) {
                        const float d0 = depth[k];
                        crease = std::fabs(depth[k - 1] - d0) > lineDepth || std::fabs(depth[k + 1] - d0) > lineDepth ||
                                 std::fabs(depth[k - sw] - d0) > lineDepth || std::fabs(depth[k + sw] - d0) > lineDepth;
                    }
                    line += edge ? 1.0f : crease ? 0.6f : 0.0f;
                }
            }
            if (cover <= 0.0f) continue;
            ++st.covered;
            const float n = cover;
            const float a = std::min(1.0f, cover / static_cast<float>(kSamples * kSamples)) * look.alpha;
            float s = t / n;
            s = std::pow(std::clamp(s, 0.0f, 1.0f), 0.85f);
            const float rimShare = std::clamp(rimSum / n, 0.0f, 1.0f) * look.rim;
            const float lineShare = std::clamp(line / n, 0.0f, 1.0f) * 0.55f;
            float rgb[3];
            const dp::Rgba& d = look.dark;
            const dp::Rgba& p = look.paper;
            const dp::Rgba& c = look.accent;
            const float dv[3] = {static_cast<float>(d.r), static_cast<float>(d.g), static_cast<float>(d.b)};
            const float pv[3] = {static_cast<float>(p.r), static_cast<float>(p.g), static_cast<float>(p.b)};
            const float cv[3] = {static_cast<float>(c.r), static_cast<float>(c.g), static_cast<float>(c.b)};
            for (int k = 0; k < 3; ++k) {
                float v = dv[k] + (pv[k] - dv[k]) * s;
                v = v + (cv[k] - v) * rimShare;
                v = v + (pv[k] - v) * lineShare;
                rgb[k] = std::clamp(v, 0.0f, 255.0f);
            }
            const dp::Rgba col{static_cast<uint8_t>(rgb[0]), static_cast<uint8_t>(rgb[1]), static_cast<uint8_t>(rgb[2]), 255};
            out->pixels[static_cast<size_t>(py) * w + px] = out->Pack(col, a);
        }
    }
    return st;
}

}  // namespace tsv::iteminkdraw
