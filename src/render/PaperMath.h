#pragma once

// Sheets of paper in the world, drawn by the mod: Gofu's talismans (game/jutsu/Gofu.h Papers;
// docs/JUTSU-TREE.md 2.3: "cream quads with a brush-drawn 護 ... a burned one flares and curls to
// ash"). Each sheet is a curved rectangle: a point (u, v) of it, both -1 to 1, is
//   centre + u right + v up + bow(v) out
// so in an image its clip place is four vectors (Item::at), worked out here once an image and held
// over made frames as four vectors too (render/FgOverlayHold.h HoldPaper); the GPU does the
// perspective. shaders/paper.hlsl draws it: the paper, the 護 (the caller's letter, made from the
// system's fonts), the red seal, and the burn from its foot up.
//
// Pure: no Windows or D3D12 code. tests/paper_selftest.cpp.

#include <cmath>
#include <cstdint>

namespace tsv::paper {

inline constexpr int kSheets = 5;
inline constexpr float kWidthCm = 7.5f, kHeightCm = 19.0f;
inline constexpr float kNearCm = 5.0f;  // nothing of a sheet nearer to the eye is drawn

// In the world (cm, Z up). `right`, `up`, `out` are units at right angles; `out` is its face.
struct Sheet {
    float center[3] = {};
    float right[3] = {1, 0, 0}, up[3] = {0, 0, 1}, out[3] = {0, 1, 0};
    float halfWidth = kWidthCm * 0.5f, halfHeight = kHeightCm * 0.5f;
    float bend = 1.0f;   // how far its ends come out from its middle, cm
    float alpha = 1.0f;  // 0 not there .. 1
    float burn = 0.0f;   // 0 whole .. 1 burned away
    float seed = 0.0f;   // 0..1: its own flutter and edges, and who it is (HoldPaper)
};

struct Scene {
    int count = 0;
    Sheet sheet[kSheets];
    float bright = 1.0f;
};

// One sheet in one image: clip x, y, w of its centre, and what u, v and the bow each add. The 4th of
// each is 0.
struct Item {
    float at[4][4] = {};
    float look[4] = {};  // alpha, burn, seed, its width over its height
};

struct Shown {
    float strength = 0.0f;  // 0: nothing to draw
    float bright = 1.0f;
    float time = 0.0f;      // s, the same in both images of a pair
    int count = 0;
    Item item[kSheets];     // far to near
    float tanH = 1.0f, tanV = 1.0f;  // the image's: paper.hlsl turns the sheet's clip vectors into cm with them
};

// `face` (any length) as the sheet's `out`, its `up` as near the world's up as it can be, its
// `right` the reader's right when they look at the face. A face straight up or down: left as it is.
inline void Frame(const float face[3], Sheet* s) {
    const float n = std::sqrt(face[0] * face[0] + face[1] * face[1] + face[2] * face[2]);
    if (!(n > 1.0e-4f)) return;
    const float f[3] = {face[0] / n, face[1] / n, face[2] / n};
    const float flat = std::sqrt(f[0] * f[0] + f[1] * f[1]);
    if (!(flat > 1.0e-3f)) return;
    // Looking along -f with Z up, the reader's right is up x f, level.
    const float right[3] = {-f[1] / flat, f[0] / flat, 0.0f};
    const float up[3] = {f[1] * right[2] - f[2] * right[1], f[2] * right[0] - f[0] * right[2],
                         f[0] * right[1] - f[1] * right[0]};
    for (int k = 0; k < 3; ++k) {
        s->out[k] = f[k];
        s->right[k] = right[k];
        s->up[k] = up[k];
    }
}

// `scene` under `camera` (rows forward, left, up, position), an image of half-angles' tangents
// tanH, tanV, into `out`, the farthest first. False: nothing to draw.
inline bool Project(const Scene& scene, float time, const float camera[16], float tanH, float tanV, Shown* out) {
    *out = Shown();
    if (!(tanH > 0.01f) || !(tanV > 0.01f) || !std::isfinite(time) || !(scene.bright > 0.0f)) return false;
    const auto turn = [&](const float v[3], float scale, float to[4]) {
        const float ahead = (v[0] * camera[0] + v[1] * camera[1] + v[2] * camera[2]) * scale;
        const float left = (v[0] * camera[4] + v[1] * camera[5] + v[2] * camera[6]) * scale;
        const float above = (v[0] * camera[8] + v[1] * camera[9] + v[2] * camera[10]) * scale;
        to[0] = -left / tanH;
        to[1] = above / tanV;
        to[2] = ahead;
        to[3] = 0.0f;
    };
    const int count = scene.count < 0 ? 0 : scene.count > kSheets ? kSheets : scene.count;
    for (int i = 0; i < count; ++i) {
        const Sheet& s = scene.sheet[i];
        if (!(s.alpha > 0.0f) || !(s.burn < 1.0f) || !(s.halfWidth > 0.0f) || !(s.halfHeight > 0.0f)) continue;
        Item m;
        const float from[3] = {s.center[0] - camera[12], s.center[1] - camera[13], s.center[2] - camera[14]};
        turn(from, 1.0f, m.at[0]);
        turn(s.right, s.halfWidth, m.at[1]);
        turn(s.up, s.halfHeight, m.at[2]);
        turn(s.out, s.bend, m.at[3]);
        // All of it behind the eye: left out.
        const float reach = std::fabs(m.at[1][2]) + std::fabs(m.at[2][2]) + std::fabs(m.at[3][2]);
        if (!(m.at[0][2] + reach > kNearCm) || !std::isfinite(m.at[0][0] + m.at[0][1] + m.at[0][2] + reach)) continue;
        m.look[0] = s.alpha;
        m.look[1] = s.burn;
        m.look[2] = s.seed;
        m.look[3] = s.halfWidth / s.halfHeight;
        // Far to near.
        int at = out->count;
        while (at > 0 && out->item[at - 1].at[0][2] < m.at[0][2]) {
            out->item[at] = out->item[at - 1];
            --at;
        }
        out->item[at] = m;
        ++out->count;
    }
    out->bright = scene.bright;
    out->time = time;
    out->tanH = tanH;
    out->tanV = tanV;
    out->strength = out->count > 0 ? 1.0f : 0.0f;
    return out->count > 0;
}

// One scene and one time for both images of a pair (FlameMath.h ForPair).
class ForPair {
public:
    void Update(uint64_t pair, const Scene& scene, float time) {
        if (pair == 0 || pair != pair_) {
            scene_ = scene;
            time_ = time;
        }
        pair_ = pair;
    }
    const Scene& scene() const { return scene_; }
    float time() const { return time_; }

private:
    uint64_t pair_ = 0;
    Scene scene_;
    float time_ = 0.0f;
};

// --- The letter on it ----------------------------------------------------------------------------

inline constexpr int kMark = 128;  // the letter's square, a byte a texel (0 paper .. 255 ink)

// `alpha` (w x h, coverage) in the middle of a kMark square, as large as it fits with a margin of
// 4, into `out` (kMark * kMark). False when there is no letter.
inline bool FitMark(const uint8_t* alpha, int w, int h, uint8_t* out) {
    for (int i = 0; i < kMark * kMark; ++i) out[i] = 0;
    if (!alpha || w <= 0 || h <= 0) return false;
    const float room = static_cast<float>(kMark - 8);
    const float scale = room / static_cast<float>(w > h ? w : h);
    const float left = 0.5f * (static_cast<float>(kMark) - scale * static_cast<float>(w));
    const float top = 0.5f * (static_cast<float>(kMark) - scale * static_cast<float>(h));
    const auto texel = [&](int x, int y) {
        return x < 0 || y < 0 || x >= w || y >= h ? 0.0f : static_cast<float>(alpha[y * w + x]);
    };
    for (int y = 0; y < kMark; ++y) {
        for (int x = 0; x < kMark; ++x) {
            const float sx = (static_cast<float>(x) + 0.5f - left) / scale - 0.5f;
            const float sy = (static_cast<float>(y) + 0.5f - top) / scale - 0.5f;
            const int x0 = static_cast<int>(std::floor(sx)), y0 = static_cast<int>(std::floor(sy));
            const float fx = sx - static_cast<float>(x0), fy = sy - static_cast<float>(y0);
            const float a = texel(x0, y0) * (1.0f - fx) + texel(x0 + 1, y0) * fx;
            const float b = texel(x0, y0 + 1) * (1.0f - fx) + texel(x0 + 1, y0 + 1) * fx;
            out[y * kMark + x] = static_cast<uint8_t>(a * (1.0f - fy) + b * fy + 0.5f);
        }
    }
    return true;
}

}  // namespace tsv::paper
