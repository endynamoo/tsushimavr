#pragma once

// Ikazuchi's lightning, the mod's own look (game/Ikazuchi.h, docs/JUTSU-TREE.md 2.3): jagged bolts
// of light drawn in the headset with shaders/bolt.hlsl (render/Bolt.cpp), over the world and under
// the HUD, after frame generation in each eye (as the sparks and Chi-Homura's fire).
//
// - One scene a stereo pair (ForPair): the bolts' jagged points are made once in the world (cm, Z
//   up) and each eye projects the same points with its own camera, so both eyes see one bolt.
// - The jag is a random walk pinned to both ends (a Brownian bridge), from the bolt's seed and the
//   jitter's step: a new shape every kJitterMs, the same in both eyes of a pair.
// - Its light: a flash of kFlashS with one return stroke's flicker, then an afterglow of kGlowS.
//   The flash is in the bolt alone (its white core and its halo): nothing lights the whole view
//   (comfort: no full-screen or sky flash).
// - Kinds: the main bolt (from the sky or the hand to the struck), the forks (from the struck to
//   each stunned near him), the jumps (Ikazuchi II: from one struck to the next) and the aim's line
//   (a thin, steady line from the pointing hand to the enemy chosen).
//
// Pure: no game or Windows code (tests/ikazuchi_selftest.cpp).

#include <cmath>
#include <cstdint>
#include <cstring>

namespace tsv::bolt {

inline constexpr int kSegments = 60;  // all of them, every bolt of a scene
inline constexpr int kEach = 6;       // in one draw (the root constants' room)
static_assert(kSegments % kEach == 0, "whole draws");
inline constexpr int kMostBolts = 12;
inline constexpr int kMostPoints = 16;     // a bolt's points (its segments + 1), at most
inline constexpr float kNearest = 5.0f;    // cm in front of the eye (SparkMath.h's)
inline constexpr float kThinnest = 0.0012f;
inline constexpr uint64_t kJitterMs = 40;  // a new jag this often
inline constexpr float kFlashS = 0.15f;    // the bright stroke
inline constexpr float kGlowS = 0.30f;     // then the afterglow
inline constexpr float kReach = 12.0f;     // the halo's reach, in radiuses (bolt.hlsl: under 1% there)
// The box's reach, in radiuses: the halo's, and the bolt's light on the game's surfaces round it
// (bolt.hlsl kReach: its 3D falloff is 0 at this many core radiuses; docs/JUTSU-FX.md).
inline constexpr float kLightReach = 14.0f;
inline constexpr float kAimFadeS = 0.15f;  // the aim's line fades in

enum class Kind : uint8_t { Main, Fork, Jump, Aim };

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::Fork: return "fork";
        case Kind::Jump: return "jump";
        case Kind::Aim: return "aim";
        default: return "main";
    }
}

// Each kind's shape: segments, the jag (of its length), its core's radius (cm).
inline int SegmentsOf(Kind k) { return k == Kind::Main ? 14 : k == Kind::Fork ? 5 : k == Kind::Jump ? 8 : 6; }
inline float JagOf(Kind k) { return k == Kind::Main ? 0.06f : k == Kind::Fork ? 0.18f : k == Kind::Jump ? 0.12f : 0.025f; }
inline float RadiusOf(Kind k) { return k == Kind::Main ? 5.0f : k == Kind::Fork ? 2.5f : k == Kind::Jump ? 3.5f : 0.9f; }

// One bolt in the world, as the game side hands it over.
struct Bolt {
    Kind kind = Kind::Main;
    float from[3] = {};
    float to[3] = {};
    float age = -1.0f;    // s since it struck (the aim: since the aim began); below 0 not yet
    uint32_t seed = 1;
    float power = 1.0f;   // its light times (an empowered bolt is brighter)
};

// The same number for the same three, 0 up to 1 (SparkMath.h's Random).
inline float Random(uint32_t seed, int i, int use) {
    uint32_t x = seed * 2654435761u + static_cast<uint32_t>(i) * 40503u + static_cast<uint32_t>(use) * 9176411u + 1u;
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return static_cast<float>(x >> 8) / 16777216.0f;
}

// The seed of a bolt's shape at the jitter's step `step` (the same for both eyes of a pair).
inline uint32_t ShapeSeed(uint32_t seed, uint64_t step) {
    return seed * 747796405u + static_cast<uint32_t>(step) * 2891336453u + 0x9E3779B9u;
}

// --- Light --------------------------------------------------------------------------------------

// A strike's light at `age` s: the flash (one return stroke: bright, a dip at 50 to 80 ms, bright
// again), then the afterglow fading to nothing at kFlashS + kGlowS. 0 before it and after.
inline float StrikeLight(float age) {
    if (!(age >= 0.0f) || !std::isfinite(age)) return 0.0f;
    if (age < kFlashS) return age >= 0.05f && age < 0.08f ? 0.35f : 1.0f;
    const float u = (age - kFlashS) / kGlowS;
    if (u >= 1.0f) return 0.0f;
    return 0.5f * (1.0f - u) * (1.0f - u);
}

// The white-hot core's share (the shader's `flash`): 1 for the first 60 ms, gone by kFlashS.
inline float CoreFlash(float age) {
    if (!(age >= 0.0f) || age >= kFlashS) return 0.0f;
    if (age < 0.06f) return 1.0f;
    return 1.0f - (age - 0.06f) / (kFlashS - 0.06f);
}

// The aim's line: fades in over kAimFadeS and flickers a little with the jitter (`flicker` 0..1).
inline float AimLight(float age, float flicker) {
    if (!(age >= 0.0f) || !std::isfinite(age)) return 0.0f;
    const float in = age < kAimFadeS ? age / kAimFadeS : 1.0f;
    return in * (0.45f + 0.2f * flicker);
}

// Whether a bolt of `kind` still shows at `age`.
inline bool Showing(Kind kind, float age) {
    if (!(age >= 0.0f)) return false;
    return kind == Kind::Aim || age < kFlashS + kGlowS;
}

// --- Shape --------------------------------------------------------------------------------------

inline float Len3(const float a[3]) { return std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }

// `n` segments (n + 1 points into `out`, at most kMostPoints) from `from` to `to`: a random walk
// across the line pinned to both ends, its spread `jag` of the bolt's length. Both ends are exact.
// Returns the points made (0 for a bolt with no length or a place that cannot be read).
inline int Jag(const float from[3], const float to[3], int n, float jag, uint32_t seed, float out[][3]) {
    if (n < 1) n = 1;
    if (n > kMostPoints - 1) n = kMostPoints - 1;
    float d[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
    const float length = Len3(d);
    if (!(length > 1.0f) || !std::isfinite(length) || !std::isfinite(from[0] + from[1] + from[2])) return 0;
    for (float& v : d) v /= length;
    // Two axes across the line.
    float a[3];
    if (std::fabs(d[2]) < 0.9f) {
        a[0] = -d[1], a[1] = d[0], a[2] = 0.0f;  // +Z x d
    } else {
        a[0] = 0.0f, a[1] = -d[2], a[2] = d[1];  // +X x d
    }
    const float la = Len3(a);
    for (float& v : a) v /= la;
    const float b[3] = {d[1] * a[2] - d[2] * a[1], d[2] * a[0] - d[0] * a[2], d[0] * a[1] - d[1] * a[0]};
    // The walk, then pinned: its end brought back to 0 along the way (a bridge).
    float walk[kMostPoints][2] = {};
    const float step = jag * length / std::sqrt(static_cast<float>(n));
    for (int i = 1; i <= n; ++i) {
        walk[i][0] = walk[i - 1][0] + step * (2.0f * Random(seed, i, 0) - 1.0f);
        walk[i][1] = walk[i - 1][1] + step * (2.0f * Random(seed, i, 1) - 1.0f);
    }
    for (int i = 0; i <= n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(n);
        // Points a little uneven along the way (as a real stroke's).
        const float along = i == 0 || i == n ? t : t + (Random(seed, i, 2) - 0.5f) * 0.6f / static_cast<float>(n);
        const float u = walk[i][0] - t * walk[n][0];
        const float v = walk[i][1] - t * walk[n][1];
        for (int k = 0; k < 3; ++k) out[i][k] = from[k] + d[k] * along * length + a[k] * u + b[k] * v;
    }
    return n + 1;
}

// --- The scene (the world, both eyes of a pair) -------------------------------------------------

struct Scene {
    int count = 0;                       // segments
    float seg[kSegments][2][3] = {};     // each from, to (cm)
    float look[kSegments][4] = {};       // core radius (cm), brightness (0: none), colour (0 bolt, 1 aim), core flash
    uint32_t key[kSegments] = {};        // which piece of which bolt's jag (KeyOf): the same in both eyes
};

// A segment's own number: its bolt's shape (seed and jitter step) and its place along it, never 0.
// Two images show the same piece of light when their keys are the same (FgOverlayHold.h HoldBolt);
// made from the scene alone, so both eyes of a pair always say the same.
inline uint32_t KeyOf(uint32_t shape, Kind kind, int segment) {
    const uint32_t k = (shape ^ (static_cast<uint32_t>(kind) << 8) ^ static_cast<uint32_t>(segment)) * 2654435761u;
    return k ? k : 1u;
}

// The bolts at the jitter's step `step` (nowMs / kJitterMs) into `out`, in order, while there is
// room. Returns whether anything shows.
inline bool Build(const Bolt* bolts, int n, uint64_t step, Scene* out) {
    *out = Scene();
    if (!bolts) return false;
    if (n > kMostBolts) n = kMostBolts;
    for (int i = 0; i < n; ++i) {
        const Bolt& b = bolts[i];
        if (!Showing(b.kind, b.age)) continue;
        const int segs = SegmentsOf(b.kind);
        if (out->count + segs > kSegments) continue;
        const uint32_t shape = ShapeSeed(b.seed, step);
        float points[kMostPoints][3];
        const int made = Jag(b.from, b.to, segs, JagOf(b.kind), shape, points);
        if (made < 2) continue;
        const bool aim = b.kind == Kind::Aim;
        const float light = (aim ? AimLight(b.age, Random(shape, 0, 7)) : StrikeLight(b.age)) *
                            (b.power > 0.0f && std::isfinite(b.power) ? b.power : 1.0f);
        if (!(light > 0.0f)) continue;
        // The core thickens in the flash, and thins as it fades.
        const float radius = RadiusOf(b.kind) * (aim ? 1.0f : 0.6f + 0.6f * CoreFlash(b.age) + 0.4f * (light > 1.0f ? 1.0f : light));
        for (int s = 0; s + 1 < made; ++s) {
            const int at = out->count++;
            std::memcpy(out->seg[at][0], points[s], sizeof(points[s]));
            std::memcpy(out->seg[at][1], points[s + 1], sizeof(points[s + 1]));
            out->look[at][0] = radius;
            out->look[at][1] = light;
            out->look[at][2] = aim ? 1.0f : 0.0f;
            out->look[at][3] = aim ? 0.0f : CoreFlash(b.age);
            out->key[at] = KeyOf(shape, b.kind, s);
        }
    }
    return out->count > 0;
}

// --- One image ----------------------------------------------------------------------------------

// As SparkMath.h's Shown: X and Y are 0 in the middle, up is +1 at the top, X in Y's units.
struct Shown {
    float strength = 0.0f;  // 0: nothing to draw
    float aspect = 1.0f;
    float seg[kSegments][4] = {};   // from X, Y, to X, Y
    float look[kSegments][4] = {};  // radius, brightness (0: not shown), colour, core flash
    // In the world (render/FxDepth.h): cm ahead of the eye at from and at to (the same axis as the
    // game's depth), the crackle's seed (0..1, from its key: the same in both eyes), the core's
    // radius in cm.
    float ends[kSegments][4] = {};
    uint32_t key[kSegments] = {};   // the scene's (KeyOf)
    float tanV = 1.0f;              // the image's, for the shader's cm across
};

// A key's crackle seed (bolt.hlsl's `ends.z`): 0 up to 1.
inline float CrackleSeed(uint32_t key) { return static_cast<float>((key * 2654435761u) >> 16) / 65536.0f; }

// A world point in the camera's axes (forward, left, up; cm). `camera` as SparkMath.h's ToImage:
// rows forward, left, up, then the position.
inline void ToCamera(const float world[3], const float camera[16], float out[3]) {
    for (int row = 0; row < 3; ++row) {
        out[row] = 0.0f;
        for (int k = 0; k < 3; ++k) out[row] += (world[k] - camera[12 + k]) * camera[row * 4 + k];
    }
}

// A segment in one image: each end cut to kNearest in front of the eye. False when it is behind
// the eye or cannot be read.
inline bool ProjectSegment(const float a[3], const float b[3], const float camera[16], float tanV, float out[4],
                           float* scale, float* fromCm = nullptr, float* toCm = nullptr) {
    float p[3], q[3];
    ToCamera(a, camera, p);
    ToCamera(b, camera, q);
    if (!std::isfinite(p[0] + p[1] + p[2] + q[0] + q[1] + q[2])) return false;
    if (p[0] < kNearest && q[0] < kNearest) return false;
    if (p[0] < kNearest || q[0] < kNearest) {
        float* behind = p[0] < kNearest ? p : q;
        const float* front = p[0] < kNearest ? q : p;
        const float t = (kNearest - front[0]) / (behind[0] - front[0]);
        for (int k = 0; k < 3; ++k) behind[k] = front[k] + (behind[k] - front[k]) * t;
        behind[0] = kNearest;
    }
    const float sp = 1.0f / (p[0] * tanV), sq = 1.0f / (q[0] * tanV);
    out[0] = -p[1] * sp;
    out[1] = p[2] * sp;
    out[2] = -q[1] * sq;
    out[3] = q[2] * sq;
    *scale = 0.5f * (sp + sq);
    if (fromCm) *fromCm = p[0];
    if (toCm) *toCm = q[0];
    return std::isfinite(out[0] + out[1] + out[2] + out[3] + *scale);
}

// False when there is nothing to show.
inline bool Project(const Scene& scene, const float camera[16], float tanH, float tanV, Shown* out) {
    *out = Shown();
    if (!(tanH > 0.01f) || !(tanV > 0.01f) || scene.count <= 0) return false;
    bool any = false;
    const int count = scene.count > kSegments ? kSegments : scene.count;
    for (int i = 0; i < count; ++i) {
        if (!(scene.look[i][1] > 0.0f) || !(scene.look[i][0] > 0.0f)) continue;
        float scale = 0.0f, fromCm = 0.0f, toCm = 0.0f;
        if (!ProjectSegment(scene.seg[i][0], scene.seg[i][1], camera, tanV, out->seg[i], &scale, &fromCm, &toCm)) {
            out->seg[i][0] = out->seg[i][1] = out->seg[i][2] = out->seg[i][3] = 0.0f;
            continue;
        }
        out->look[i][0] = std::fmax(scene.look[i][0] * scale, kThinnest);
        out->look[i][1] = scene.look[i][1];
        out->look[i][2] = scene.look[i][2];
        out->look[i][3] = scene.look[i][3];
        out->key[i] = scene.key[i];
        out->ends[i][0] = fromCm;
        out->ends[i][1] = toCm;
        out->ends[i][2] = CrackleSeed(scene.key[i]);
        out->ends[i][3] = scene.look[i][0];
        any = true;
    }
    out->aspect = tanH / tanV;
    out->tanV = tanV;
    out->strength = any ? 1.0f : 0.0f;
    return any;
}

// The part of the image that segments first..first+count light up: left, bottom, right, top.
// False if none of it.
inline bool Box(const Shown& shown, int first, int count, float out[4]) {
    out[0] = shown.aspect;
    out[1] = 1.0f;
    out[2] = -shown.aspect;
    out[3] = -1.0f;
    bool any = false;
    for (int i = first; i < first + count && i < kSegments; ++i) {
        if (!(shown.look[i][1] > 0.0f)) continue;
        const float* s = shown.seg[i];
        const float reach = kLightReach * std::fmax(shown.look[i][0], kThinnest);
        if (!std::isfinite(s[0] + s[1] + s[2] + s[3] + reach)) continue;
        out[0] = std::fmin(out[0], std::fmin(s[0], s[2]) - reach);
        out[1] = std::fmin(out[1], std::fmin(s[1], s[3]) - reach);
        out[2] = std::fmax(out[2], std::fmax(s[0], s[2]) + reach);
        out[3] = std::fmax(out[3], std::fmax(s[1], s[3]) + reach);
        any = true;
    }
    out[0] = std::fmax(out[0], -shown.aspect);
    out[1] = std::fmax(out[1], -1.0f);
    out[2] = std::fmin(out[2], shown.aspect);
    out[3] = std::fmin(out[3], 1.0f);
    return any && out[0] < out[2] && out[1] < out[3];
}

// Keeps one scene for both images of a stereo pair (`pair` 0: none).
class ForPair {
public:
    bool Need(uint64_t pair) const { return pair == 0 || pair != pair_; }
    Scene& Fill(uint64_t pair) {
        pair_ = pair;
        return scene_;
    }
    const Scene& scene() const { return scene_; }

private:
    uint64_t pair_ = 0;
    Scene scene_;
};

}  // namespace tsv::bolt
