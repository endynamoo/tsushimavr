#pragma once

// Our own fire (Chi-Homura's blade and aura, docs/CHI-HOMURA.md): tongues of flame along the
// drawn katana and round Jin, drawn in the headset with shaders/flame.hlsl (render/Flame.cpp)
// whenever the game's own particle system cannot be spawned (or with it: `fx both`). No game or
// Windows code here, so it is tested on its own (flame_selftest).
//
// The owner, 2026-12-10: "There's no visual feedback right now ... We need some sort of crazy
// looking flame or something on it." The game's psys path found nothing to spawn (the rows that
// carry `fire_blade`/`arrow_fire` hold resources of kind 0x2D1, not psys 0x3C8: psys index lines of
// 2026-12-10 13:17), so this is the fire that is always there.
//
// As the sparks (SparkMath.h): placed in the world (cm, Z up) and projected with the very camera
// an image is drawn with; each tongue rises along the world's up whatever way the blade points,
// and its flicker is worked out in the shader from one time shared by both images of a pair.

#include <cmath>
#include <cstdint>
#include <cstring>

#include "render/SparkMath.h"

namespace tsv::flame {

inline constexpr int kTongues = 20;        // all of them, blade and aura
inline constexpr int kBladeMost = 14;      // along the blade
inline constexpr int kAuraMost = kTongues - kBladeMost;  // round Jin
inline constexpr int kEach = 4;            // in one draw (the root constants' room)
static_assert(kTongues % kEach == 0, "whole draws");

// The blade's tongues: cm, at size 1.
inline constexpr int kBladeDefault = 12;
inline constexpr float kBladeRadius = 4.0f;   // half the width of a tongue at its widest
inline constexpr float kBladeHeight = 24.0f;  // how high it rises from the blade
inline constexpr float kCoreRadius = 1.1f;    // the blade's own glow, round its line
// The aura: a ring of tall tongues round Jin's legs, seen when looking down.
inline constexpr int kAuraDefault = 6;
inline constexpr float kAuraRing = 42.0f;     // cm from his middle
inline constexpr float kAuraUp = 8.0f;        // cm above his feet
inline constexpr float kAuraRadius = 7.0f;
inline constexpr float kAuraHeight = 55.0f;
inline constexpr float kAuraTurn = 0.35f;     // rad/s, the ring turning slowly
// What a size or an intensity may be (chi_homura.txt `fx size`, `fx intensity`).
inline constexpr float kSizeLeast = 0.25f, kSizeMost = 4.0f;
inline constexpr float kIntensityLeast = 0.0f, kIntensityMost = 4.0f;
// It runs up the blade as it lights and dies down it as it ends (the owner, 2026-12-10: no
// all-at-once "woof"): a front from the guard (0) to the tip (1) in `ignite` s, each tongue
// starting as the front passes it with a brighter leading edge; at the end a front from the tip
// back to the guard in `die` s, each tongue shrinking and fading as it passes, its embers left
// for kEmbersS. The aura's ring takes the same timing round the ring.
inline constexpr float kIgniteDefault = 0.4f, kIgniteMost = 3.0f;  // s (0: at once)
inline constexpr float kDieDefault = 0.6f, kDieMost = 5.0f;        // s (0: at once)
inline constexpr float kFrontWidth = 0.15f;  // of the blade, over which a tongue comes and goes
inline constexpr float kLead = 1.2f;         // the leading edge's extra light, at its peak
inline constexpr float kEmbersS = 0.5f;      // s a dead tongue's embers stay
// The time handed to the shader wraps this often, so its sines keep their precision.
inline constexpr float kTimeWrap = 600.0f;

struct Tongue {
    float at[3] = {};     // its foot in the world (cm)
    float height = 0.0f;  // cm up from there
    float radius = 0.0f;  // cm
    float bright = 0.0f;  // 0: not shown
    float seed = 0.0f;    // its own flicker
    float along = 0.0f;   // 0 at the guard (or the ring's first), 1 at the tip: where the front is
    float ember = 0.0f;   // its embers' light (0: none); they stay a moment after it dies
};

// In the world, from the pose job: what burns now.
struct Scene {
    float strength = 0.0f;   // 0: nothing; the flare and the fade
    float intensity = 1.0f;  // chi_homura.txt `fx intensity`
    int count = 0;
    Tongue tongue[kTongues];
    // The colours (Ramp; here crimson's, plain added light: chi_homura sets the chosen one).
    float color[3][3] = {{0.45f, 0.55f, 0.60f}, {0.55f, 0.42f, 0.05f}, {1.0f, 0.10f, 0.04f}};
    float dark = 0.0f, rim = 0.0f;
    bool core = false;       // the blade's own glow along its line
    float coreFrom[3] = {}, coreTo[3] = {};
    float coreRadius = 0.0f;
};

// In one image, as SparkMath.h's Shown: X and Y are 0 in the middle, up is +1 at the top.
struct Shown {
    float strength = 0.0f;  // 0: nothing to draw
    float aspect = 1.0f;
    float time = 0.0f;       // s, the same in both images of a pair
    float intensity = 1.0f;
    float tongue[kTongues][4] = {};  // foot X, Y, top X, Y
    float look[kTongues][4] = {};    // radius, brightness (0: no body), seed, embers' light
    float core[4] = {};              // the blade's line: from X, Y, to X, Y
    float coreLook[4] = {};          // radius, brightness
    float color[3][3] = {};          // the ramp: the heart, the middle, the edge (Ramp)
    float dark = 0.0f, rim = 0.0f;   // Ramp's
    // In the world (render/FxDepth.h, docs/JUTSU-FX.md): cm ahead of the eye (the game's depth's
    // axis) at each tongue's foot and top, and at the core's ends; the image's tan of its half-height.
    float ends[kTongues][2] = {};
    float coreCm[2] = {};
    float tanV = 1.0f;
};

inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

// The blade's tongues from its guard (`first`, the blade's first point) to its tip (`last`),
// `n` of them (1 to kBladeMost), into `out`. The middle ones the biggest, the tip's thinner, so
// it reads as a sheet of fire along the steel. Returns how many.
inline int BladeTongues(const float first[3], const float last[3], int n, float size,
                        Tongue* out) {
    n = n < 1 ? 1 : n > kBladeMost ? kBladeMost : n;
    size = Clamp(size, kSizeLeast, kSizeMost);
    for (int k = 0; k < 3; ++k) {
        if (!std::isfinite(first[k]) || !std::isfinite(last[k])) return 0;
    }
    for (int i = 0; i < n; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(n);  // guard 0, tip 1
        Tongue& g = out[i];
        for (int k = 0; k < 3; ++k) g.at[k] = first[k] + (last[k] - first[k]) * t;
        const float middle = std::sin(3.14159265f * (0.15f + 0.7f * t));  // 0.45 .. 1
        g.radius = kBladeRadius * size * (0.75f + 0.35f * middle);
        g.height = kBladeHeight * size * (0.7f + 0.45f * middle);
        g.bright = 0.85f + 0.15f * middle;
        g.seed = 0.137f + 0.618034f * static_cast<float>(i);  // golden steps: no two alike
        g.seed -= std::floor(g.seed);
        g.along = t;
        g.ember = g.bright;
    }
    return n;
}

// The aura: `n` tongues (0 to kAuraMost) in a ring round `feet`, turned by `angle` (rad).
inline int AuraTongues(const float feet[3], int n, float size, float angle, Tongue* out) {
    n = n < 0 ? 0 : n > kAuraMost ? kAuraMost : n;
    size = Clamp(size, kSizeLeast, kSizeMost);
    for (int k = 0; k < 3; ++k) {
        if (!std::isfinite(feet[k])) return 0;
    }
    for (int i = 0; i < n; ++i) {
        const float a = angle + 6.2831853f * static_cast<float>(i) / static_cast<float>(n);
        Tongue& g = out[i];
        g.at[0] = feet[0] + kAuraRing * std::cos(a);
        g.at[1] = feet[1] + kAuraRing * std::sin(a);
        g.at[2] = feet[2] + kAuraUp;
        g.radius = kAuraRadius * size;
        g.height = kAuraHeight * size;
        g.bright = 0.8f;
        g.seed = 0.71f + 0.381966f * static_cast<float>(i);
        g.seed -= std::floor(g.seed);
        g.along = static_cast<float>(i) / static_cast<float>(n);
        g.ember = g.bright;
    }
    return n;
}

// One tongue at `along` (0 guard .. 1 tip), `since` s after its fire lit and `after` s after it
// went out (below 0: it burns still). `strength` scales its body (0 .. 1), `lead` its light (the
// leading edge, 1 .. 1 + kLead), `ember` its embers (they outlive it by kEmbersS).
struct Front {
    float strength = 0.0f;
    float lead = 1.0f;
    float ember = 0.0f;
};

inline Front FrontAt(float along, float since, float after, float ignite, float die) {
    Front f;
    if (!(since >= 0.0f) || !std::isfinite(since + along)) return f;
    along = Clamp(along, 0.0f, 1.0f);
    // Up the blade: the front at `up` (it starts below the guard, so the first tongue grows too).
    const float up = ignite > 0.0f ? since / ignite * (1.0f + kFrontWidth) : 2.0f;
    const float x = (up - along) / kFrontWidth;  // 0 the front reaches it, 1 it is fully lit
    f.strength = Clamp(x, 0.0f, 1.0f);
    if (x > 0.0f && x < 1.0f) f.lead = 1.0f + kLead * 4.0f * x * (1.0f - x);
    f.ember = f.strength;
    if (after >= 0.0f && std::isfinite(after)) {
        // Down the blade: the front from the tip back to the guard.
        const float down = die > 0.0f ? 1.0f + kFrontWidth - after / die * (1.0f + kFrontWidth)
                                      : -2.0f;
        const float y = Clamp((down - along) / kFrontWidth, 0.0f, 1.0f);  // 1 alive, 0 dead
        f.strength *= y;
        f.lead = 1.0f;
        // When it died (y reached 0: the front passed `along`); its embers fade from then.
        const float diedAt = die > 0.0f ? die * (1.0f - along / (1.0f + kFrontWidth)) : 0.0f;
        const float fade = y > 0.0f ? 1.0f : Clamp(1.0f - (after - diedAt) / kEmbersS, 0.0f, 1.0f);
        f.ember *= fade;
    }
    return f;
}

// How far along the blade the steel glows (0 .. 1), as the fronts go.
inline float CoreReach(float since, float after, float ignite, float die) {
    if (!(since >= 0.0f) || !std::isfinite(since)) return 0.0f;
    float reach = ignite > 0.0f ? Clamp(since / ignite, 0.0f, 1.0f) : 1.0f;
    if (after >= 0.0f) reach = std::fmin(reach, die > 0.0f ? Clamp(1.0f - after / die, 0.0f, 1.0f) : 0.0f);
    return reach;
}

// Whether anything is left to show `after` s after it went out (embers included).
inline bool Showing(float after, float die) { return !(after >= 0.0f) || after < die + kEmbersS; }

// The fronts on a scene's tongues: their light, height and embers. `since[i]` per tongue (the
// blade's fire may have lit later than the aura's: it lights as it is drawn).
inline void ApplyFronts(Scene* scene, const float* since, float after, float ignite, float die) {
    const int count = scene->count < 0 ? 0 : scene->count > kTongues ? kTongues : scene->count;
    for (int i = 0; i < count; ++i) {
        Tongue& g = scene->tongue[i];
        const Front f = FrontAt(g.along, since[i], after, ignite, die);
        g.ember = g.bright * f.ember;
        g.height *= 0.3f + 0.7f * f.strength;
        g.bright *= f.strength * f.lead;
    }
}

// --- The colours (chi_homura.txt `fx color`) --------------------------------------------------
// The ramp the shader adds up: edge * h + middle * h^2 + heart * h^4 for a heat h (0 .. 1), so the
// edge's colour is what the thin outside shows and the three together what the hot middle does.
// A heart below 0 takes the light out of the middle, and `dark` darkens the world behind it (the
// blend: colour + world * (1 - dark)), so black-red is a near-black core even against a bright
// sky; `rim` adds a ring of the edge's colour round the hot middle (its red rim glow).
struct Ramp {
    const char* name;
    float color[3][3];  // the heart, the middle, the edge
    float dark;         // 0 .. 1: how much of the world the core hides (0: light only added)
    float rim;          // the rim's extra light
};
inline constexpr Ramp kRamps[] = {
    {"crimson", {{0.45f, 0.55f, 0.60f}, {0.55f, 0.42f, 0.05f}, {1.0f, 0.10f, 0.04f}}, 0.0f, 0.0f},
    {"blue", {{0.60f, 0.50f, 0.30f}, {0.10f, 0.45f, 0.55f}, {0.05f, 0.25f, 1.0f}}, 0.0f, 0.0f},
    {"violet", {{0.50f, 0.60f, 0.40f}, {0.40f, 0.20f, 0.40f}, {0.60f, 0.05f, 1.0f}}, 0.0f, 0.0f},
    {"white-gold", {{0.40f, 0.45f, 0.60f}, {0.35f, 0.40f, 0.20f}, {1.0f, 0.55f, 0.10f}}, 0.0f, 0.0f},
    {"green", {{0.55f, 0.40f, 0.60f}, {0.35f, 0.45f, 0.10f}, {0.10f, 1.0f, 0.15f}}, 0.0f, 0.0f},
    // The owner's choice (2026-12-10): a near-black core, a deep red rim, red embers.
    {"black-red", {{-1.25f, -0.05f, -0.02f}, {0.30f, 0.0f, 0.0f}, {1.0f, 0.05f, 0.02f}}, 0.92f, 1.6f},
    {"spirit", {{0.45f, 0.45f, 0.45f}, {0.30f, 0.40f, 0.35f}, {0.25f, 0.75f, 0.90f}}, 0.0f, 0.0f},
};
inline constexpr int kRampCount = static_cast<int>(sizeof(kRamps) / sizeof(kRamps[0]));
inline constexpr int kRampCrimson = 0;    // the first seen, 2026-12-10
inline constexpr int kRampDefault = 5;    // black-red: the owner's pick, 2026-12-10

// A preset by name (also without its hyphen: "whitegold", "blackred"), or -1.
inline int RampIndex(const char* name) {
    if (!name) return -1;
    for (int i = 0; i < kRampCount; ++i) {
        const char* a = kRamps[i].name;
        const char* b = name;
        while (*a || *b) {
            if (*a == '-' && *b != '-') {
                ++a;
                continue;
            }
            if (*a != *b) break;
            ++a;
            ++b;
        }
        if (!*a && !*b) return i;
    }
    return -1;
}

// A ramp from one colour (`fx color r g b`, 0 .. 1 each): that colour at the edge, a lighter one in
// the middle, near white in the heart.
inline void RampFrom(const float rgb[3], float out[3][3]) {
    for (int k = 0; k < 3; ++k) {
        const float c = Clamp(rgb[k], 0.0f, 1.0f);
        out[2][k] = c;
        out[1][k] = 0.35f * c + 0.15f;
        out[0][k] = 0.45f;
    }
}

// The shader's time for `ms` (any clock): seconds, wrapped.
inline float ShaderTime(uint64_t ms) {
    return static_cast<float>(ms % static_cast<uint64_t>(kTimeWrap * 1000.0f)) / 1000.0f;
}

// False when there is nothing to show. `camera` as SparkMath.h's ToImage.
inline bool Project(const Scene& scene, float time, const float camera[16], float tanH, float tanV,
                    Shown* out) {
    *out = Shown();
    if (!(scene.strength > 0.0f) || !(scene.intensity > 0.0f) || !(tanH > 0.01f) ||
        !(tanV > 0.01f) || !std::isfinite(scene.strength + scene.intensity + time)) {
        return false;
    }
    bool any = false;
    const int count = scene.count < 0 ? 0 : scene.count > kTongues ? kTongues : scene.count;
    for (int i = 0; i < count; ++i) {
        const Tongue& g = scene.tongue[i];
        if (!(g.bright > 0.0f || g.ember > 0.0f) || !(g.radius > 0.0f) || !(g.height > 0.0f)) continue;
        const float top[3] = {g.at[0], g.at[1], g.at[2] + g.height};
        float scale = 0.0f, topScale = 0.0f;
        if (sparks::ToImage(g.at, camera, tanV, &out->tongue[i][0], &out->tongue[i][1], &scale) &&
            sparks::ToImage(top, camera, tanV, &out->tongue[i][2], &out->tongue[i][3], &topScale)) {
            out->ends[i][0] = 1.0f / (scale * tanV);  // ToImage's scale is 1 / (cm ahead * tanV)
            out->ends[i][1] = 1.0f / (topScale * tanV);
            out->look[i][0] = g.radius * scale;
            out->look[i][1] = g.bright * scene.strength;
            out->look[i][2] = g.seed;
            out->look[i][3] = g.ember * scene.strength;
            any = true;
        } else {
            out->tongue[i][0] = out->tongue[i][1] = out->tongue[i][2] = out->tongue[i][3] = 0.0f;
        }
    }
    float a = 0.0f, b = 0.0f;
    if (scene.core && scene.coreRadius > 0.0f &&
        sparks::ToImage(scene.coreFrom, camera, tanV, &out->core[0], &out->core[1], &a) &&
        sparks::ToImage(scene.coreTo, camera, tanV, &out->core[2], &out->core[3], &b)) {
        out->coreLook[0] = scene.coreRadius * 0.5f * (a + b);
        out->coreLook[1] = scene.strength;
        out->coreCm[0] = 1.0f / (a * tanV);
        out->coreCm[1] = 1.0f / (b * tanV);
        any = true;
    }
    std::memcpy(out->color, scene.color, sizeof(out->color));
    out->dark = Clamp(scene.dark, 0.0f, 1.0f);
    out->rim = scene.rim;
    out->aspect = tanH / tanV;
    out->tanV = tanV;
    out->time = time;
    out->intensity = scene.intensity;
    out->strength = any ? 1.0f : 0.0f;
    return any;
}

// How far a tongue's light reaches, in its radiuses, and its embers, in its heights.
inline constexpr float kTongueReach = 4.5f;  // the halo (flame.hlsl) is under 1% there
// Its light on the game's surfaces round it (flame.hlsl kLightReach): 0 this many radiuses from the
// tongue's heart, a third of the way up it (docs/JUTSU-FX.md).
inline constexpr float kLightReach = 6.0f;
inline constexpr float kEmberReach = 2.3f;
inline constexpr float kCoreReach = 7.0f;
inline constexpr float kThinnest = 0.0015f;

// The part of the image that tongues first..first+count (and the core, with `core`) light up:
// left, bottom, right, top. False if none of it.
inline bool Box(const Shown& shown, int first, int count, bool core, float out[4]) {
    out[0] = shown.aspect;
    out[1] = 1.0f;
    out[2] = -shown.aspect;
    out[3] = -1.0f;
    bool any = false;
    const auto add = [&](float x, float y, float reach) {
        if (!std::isfinite(x + y + reach)) return;
        out[0] = std::fmin(out[0], x - reach);
        out[1] = std::fmin(out[1], y - reach);
        out[2] = std::fmax(out[2], x + reach);
        out[3] = std::fmax(out[3], y + reach);
        any = true;
    };
    for (int i = first; i < first + count && i < kTongues; ++i) {
        if (!(shown.look[i][1] > 0.0f || shown.look[i][3] > 0.0f)) continue;
        const float* t = shown.tongue[i];
        const float reach = kTongueReach * std::fmax(shown.look[i][0], kThinnest);
        add(t[0], t[1], reach);
        add(t[2], t[3], reach);
        // Its light's pool round its heart (a third of the way up), when its body shows.
        if (shown.look[i][1] > 0.0f) {
            add(t[0] + 0.35f * (t[2] - t[0]), t[1] + 0.35f * (t[3] - t[1]),
                kLightReach * std::fmax(shown.look[i][0], kThinnest));
        }
        add(t[0] + kEmberReach * (t[2] - t[0]), t[1] + kEmberReach * (t[3] - t[1]), reach);
    }
    if (core && shown.coreLook[1] > 0.0f) {
        const float reach = kCoreReach * std::fmax(shown.coreLook[0], kThinnest);
        add(shown.core[0], shown.core[1], reach);
        add(shown.core[2], shown.core[3], reach);
    }
    out[0] = std::fmax(out[0], -shown.aspect);
    out[1] = std::fmax(out[1], -1.0f);
    out[2] = std::fmin(out[2], shown.aspect);
    out[3] = std::fmin(out[3], 1.0f);
    return any && out[0] < out[2] && out[1] < out[3];
}

// Keeps one scene and its time for both images of a stereo pair (`pair` 0: none).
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

}  // namespace tsv::flame
