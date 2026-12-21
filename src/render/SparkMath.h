#pragma once

// The sparks where two blades meet. No game or Windows code here, so it can be tested on
// its own (sparks_selftest).
//
// Where each spark is depends only on the burst and its age, so nothing has to be kept from
// image to image. Like the highlight, they are worked out with the very camera that an image
// is drawn with. Both images of a stereo pair have to show the same age: at 9 m/s, a spark
// moves 6 cm in 7 ms, and would be in two places.

#include <cmath>
#include <cstdint>

#include "render/SparkLook.h"

namespace tsv::sparks {

inline constexpr int kSparks = 48;
inline constexpr float kLongest = 0.6f;     // s that a spark lasts, at most
inline constexpr float kStreak = 0.04f;     // s of its way that is drawn behind it
inline constexpr float kSlowest = 250.0f;   // cm/s at first, for the strongest burst
inline constexpr float kFastest = 900.0f;
inline constexpr float kDrag = 4.0f;        // 1/s
inline constexpr float kGravity = 980.0f;   // cm/s^2
inline constexpr float kRadius = 0.575f;    // cm: the bright middle of a streak
inline constexpr float kFlash = 30.0f;      // cm: the flash of the strongest burst
inline constexpr float kFlashFade = 0.06f;  // s
inline constexpr float kFlashEnd = 0.25f;   // s
inline constexpr float kNearest = 5.0f;     // cm in front of the eye
// The pop: a white star where the blades met, for the first few ms (sparks.txt `flash`).
inline constexpr float kPopFade = 0.012f;   // s
inline constexpr float kPopEnd = 0.05f;     // s
// Embers (sparks.txt `embers`): every kEmberEvery-th spark. They keep more of their light
// (they linger), are thinner, and their streak is shorter: a glowing drop, not a line.
inline constexpr int kEmberEvery = 3;
inline constexpr float kEmberRadius = 0.7f;
inline constexpr float kEmberTrail = 0.5f;

struct Burst {
    float at[3] = {};    // in the world (cm)
    float away[3] = {};  // where most of them go: any length, and 0 is up
    float power = 0.0f;  // 0 (off) to 1
    uint32_t seed = 0;
    // How big: 1 for parries and clashes; less for the blade on the world (sparks.txt,
    // bout 23: "tiny", "resolution by a factor of 2"): thinner streaks that go less far,
    // and no flash below 1.
    float size = 1.0f;
};

// In one image, as in GlowMath.h: X and Y are 0 in the middle, up is +1 at the top, and X
// has the same units as Y.
struct Shown {
    float strength = 0.0f;  // 0: nothing to draw
    float aspect = 1.0f;
    float flash[4] = {};             // X, Y, radius and brightness
    float streak[kSparks][4] = {};   // its tail, and then its head
    // Radius and brightness (0 is not shown), heat (0 just made, 1 at the end of its life:
    // white-hot to gold to orange), and 1 for an ember (orange to red as it cools).
    float look[kSparks][4] = {};
    // sparks.txt: glow, bright, the pop (0: none), and nothing.
    float style[4] = {kGlowDefault, kBrightDefault, 0.0f, 0.0f};
    // In the world (render/FxDepth.h, docs/JUTSU-FX.md): cm ahead of the eye (the game's depth's
    // axis) at each streak's tail and head and at the flash; the image's tan of its half-height.
    float ends[kSparks][2] = {};
    float flashCm = 0.0f;
    float tanV = 1.0f;
};

// The same number for the same three, from 0 up to 1.
inline float Random(uint32_t seed, int spark, int use) {
    uint32_t x = seed * 2654435761u + static_cast<uint32_t>(spark) * 40503u +
                 static_cast<uint32_t>(use) * 9176411u + 1u;
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return static_cast<float>(x >> 8) / 16777216.0f;
}

inline float Life(const Burst& burst, int spark) {
    return kLongest * (0.4f + 0.6f * Random(burst.seed, spark, 4));
}

// Where a spark is in the world.
inline void Place(const Burst& burst, int spark, float age, float out[3]) {
    float way[3], size = 0.0f, away = 0.0f;
    for (float v : burst.away) {
        away += v * v;
    }
    away = std::sqrt(away);
    for (int k = 0; k < 3; ++k) {
        const float main = away > 1.0e-4f ? burst.away[k] / away : k == 2 ? 1.0f : 0.0f;
        way[k] = 0.5f * main + 2.0f * Random(burst.seed, spark, k) - 1.0f;
        size += way[k] * way[k];
    }
    size = std::fmax(0.05f, std::sqrt(size));
    const float speed = (kSlowest + (kFastest - kSlowest) * Random(burst.seed, spark, 3)) *
                        (0.5f + 0.5f * burst.power) * std::fmin(1.0f, std::fmax(0.1f, burst.size));
    const float gone = (1.0f - std::exp(-kDrag * age)) / kDrag;
    for (int k = 0; k < 3; ++k) {
        out[k] = burst.at[k] + way[k] / size * speed * gone;
    }
    out[2] -= 0.5f * kGravity * age * age;
}

// `camera` has the rows forward, left, up and position (game world, cm).
inline bool ToImage(const float world[3], const float camera[16], float tanV, float* x,
                    float* y, float* scale) {
    float along[3] = {};
    for (int row = 0; row < 3; ++row) {
        for (int k = 0; k < 3; ++k) {
            along[row] += (world[k] - camera[12 + k]) * camera[row * 4 + k];
        }
    }
    // Written so that a place that cannot be read is not shown.
    if (!(along[0] >= kNearest) || !std::isfinite(along[0] + along[1] + along[2])) {
        return false;
    }
    *scale = 1.0f / (along[0] * tanV);
    *x = -along[1] * *scale;
    *y = along[2] * *scale;
    return true;
}

// False when there is nothing to show.
inline bool Project(const Burst& burst, float age, const float camera[16], float tanH,
                    float tanV, Shown* out, const Look& look = Look()) {
    *out = Shown();
    out->style[0] = look.glow;
    out->style[1] = look.bright;
    if (!(burst.power > 0.0f && burst.power <= 1.0f) || !(age >= 0.0f && age < kLongest) ||
        !(tanH > 0.01f) || !(tanV > 0.01f)) {
        return false;
    }
    const float bright = 0.5f + 0.5f * burst.power;
    bool any = false;
    float scale = 0.0f;
    const float size = std::fmin(1.0f, std::fmax(0.1f, burst.size));
    if (look.flash && size >= 1.0f && age < kFlashEnd &&
        ToImage(burst.at, camera, tanV, &out->flash[0], &out->flash[1], &scale)) {
        out->flash[2] = kFlash * bright * scale * look.size;
        out->flashCm = 1.0f / (scale * tanV);  // ToImage's scale is 1 / (cm ahead * tanV)
        out->flash[3] = bright * std::exp(-age / kFlashFade);
        out->style[2] = age < kPopEnd ? bright * std::exp(-age / kPopFade) : 0.0f;
        any = true;
    }
    for (int i = 0; i < kSparks; ++i) {
        const float left = 1.0f - age / Life(burst, i);
        float head[3], tail[3], tailScale = 0.0f;
        Place(burst, i, age, head);
        Place(burst, i, std::fmax(0.0f, age - kStreak), tail);
        const bool ember = look.embers && i % kEmberEvery == kEmberEvery - 1;
        if (left > 0.0f &&
            ToImage(tail, camera, tanV, &out->streak[i][0], &out->streak[i][1], &tailScale) &&
            ToImage(head, camera, tanV, &out->streak[i][2], &out->streak[i][3], &scale)) {
            out->look[i][0] = kRadius * scale * size * look.size * (ember ? kEmberRadius : 1.0f);
            out->ends[i][0] = 1.0f / (tailScale * tanV);
            out->ends[i][1] = 1.0f / (scale * tanV);
            // An ember fades as `left`, not its square: it lingers, dimmer at first.
            out->look[i][1] = ember ? 0.9f * bright * left : bright * left * left;
            out->look[i][2] = 1.0f - left;
            out->look[i][3] = ember ? 1.0f : 0.0f;
            if (ember) {  // a short trail behind it
                for (int k = 0; k < 2; ++k) {
                    out->streak[i][k] = out->streak[i][k + 2] +
                                        kEmberTrail * (out->streak[i][k] - out->streak[i][k + 2]);
                }
            }
            any = true;
        }
    }
    out->aspect = tanH / tanV;
    out->tanV = tanV;
    out->strength = any ? 1.0f : 0.0f;
    return any;
}

// Two bursts at once, such as a stream of them where the blade scrapes along a wall: the
// newer one shows half of its sparks and its flash, and the older one the other half, so
// that the older one does not vanish when the newer one starts. `older` is left out when it
// cannot be shown.
inline bool Project(const Burst& burst, float age, const Burst& older, float olderAge,
                    const float camera[16], float tanH, float tanV, Shown* out,
                    const Look& look = Look()) {
    Shown other;
    if (!Project(older, olderAge, camera, tanH, tanV, &other, look)) {
        return Project(burst, age, camera, tanH, tanV, out, look);
    }
    if (!Project(burst, age, camera, tanH, tanV, out, look) &&
        !(burst.power > 0.0f && burst.power <= 1.0f && age >= 0.0f && age < kLongest)) {
        *out = other;  // only the older one can be shown
        return true;
    }
    for (int i = 1; i < kSparks; i += 2) {
        for (int k = 0; k < 4; ++k) {
            out->streak[i][k] = other.streak[i][k];
        }
        for (int k = 0; k < 4; ++k) {
            out->look[i][k] = other.look[i][k];
        }
        out->ends[i][0] = other.ends[i][0];
        out->ends[i][1] = other.ends[i][1];
    }
    if (!(out->flash[3] > 0.0f)) {
        for (int k = 0; k < 4; ++k) {
            out->flash[k] = other.flash[k];
        }
        out->style[2] = other.style[2];
        out->flashCm = other.flashCm;
    }
    bool any = out->flash[3] > 0.0f;
    for (int i = 0; i < kSparks; ++i) {
        any = any || out->look[i][1] > 0.0f;
    }
    out->aspect = tanH / tanV;
    out->tanV = tanV;
    out->strength = any ? 1.0f : 0.0f;
    return any;
}

// How far the light of a streak and of the flash can be seen, in their own radiuses: the
// streak's own glow, and with sparks.txt `glow` above 0 its halo (shaders/sparks.hlsl
// 0.3 * glow * exp(-d / 40): about 1/255 of the light by 15 radiuses at glow 4).
inline constexpr float kStreakReach = 8.5f;
inline constexpr float kHaloReach = 15.0f;
inline constexpr float kFlashReach = 1.7f;
inline constexpr float kThinnest = 0.0012f;  // about a pixel, so that far ones do not flicker

// The part of the image that some of the sparks light up (left, bottom, right, top), so that
// only that has to be drawn. False if it is none of it.
inline bool Box(const Shown& shown, int first, int count, bool flash, float out[4]) {
    out[0] = shown.aspect;
    out[1] = 1.0f;
    out[2] = -shown.aspect;
    out[3] = -1.0f;
    bool any = false;
    const auto add = [&](float x, float y, float reach) {
        if (!std::isfinite(x + y + reach)) {
            return;
        }
        out[0] = std::fmin(out[0], x - reach);
        out[1] = std::fmin(out[1], y - reach);
        out[2] = std::fmax(out[2], x + reach);
        out[3] = std::fmax(out[3], y + reach);
        any = true;
    };
    if (flash && shown.flash[3] > 0.0f) {
        add(shown.flash[0], shown.flash[1], kFlashReach * shown.flash[2]);
    }
    for (int i = first; i < first + count && i < kSparks; ++i) {
        if (shown.look[i][1] > 0.0f) {
            const float reach = (shown.style[0] > 0.0f ? kHaloReach : kStreakReach) *
                                std::fmax(shown.look[i][0], kThinnest);
            add(shown.streak[i][0], shown.streak[i][1], reach);
            add(shown.streak[i][2], shown.streak[i][3], reach);
        }
    }
    out[0] = std::fmax(out[0], -shown.aspect);
    out[1] = std::fmax(out[1], -1.0f);
    out[2] = std::fmin(out[2], shown.aspect);
    out[3] = std::fmin(out[3], 1.0f);
    return any && out[0] < out[2] && out[1] < out[3];
}

// Where the 3D view is in a window (left, top, width, height, in pixels): all of it, apart from
// bars at the sides or at the top. `image` is the whole window's frustum
// (cameramath::ImageTangents). False if any of it is unreadable.
inline bool Region(float viewTanH, float viewTanV, float imageTanH, float imageTanV, float width,
                   float height, float out[4]) {
    if (!(viewTanH > 0.01f && viewTanV > 0.01f && width >= 1.0f && height >= 1.0f) ||
        !(imageTanH >= viewTanH && imageTanV >= viewTanV) ||
        !std::isfinite(imageTanH + imageTanV + width + height)) {
        return false;
    }
    out[2] = width * viewTanH / imageTanH;
    out[3] = height * viewTanV / imageTanV;
    out[0] = 0.5f * (width - out[2]);
    out[1] = 0.5f * (height - out[3]);
    return true;
}

// Keeps the burst and its age for the second image of a stereo pair. `pair` is 0 without one.
class ForPair {
public:
    void Update(uint64_t pair, const Burst& burst, float age) {
        Update(pair, burst, age, Burst(), -1.0f);
    }
    // With an older burst too, shown at the same time.
    void Update(uint64_t pair, const Burst& burst, float age, const Burst& older,
                float olderAge) {
        if (pair == 0 || pair != pair_) {
            burst_ = burst;
            age_ = age;
            older_ = older;
            olderAge_ = olderAge;
        }
        pair_ = pair;
    }
    const Burst& burst() const { return burst_; }
    float age() const { return age_; }
    const Burst& older() const { return older_; }
    float olderAge() const { return olderAge_; }

private:
    uint64_t pair_ = 0;
    Burst burst_;
    float age_ = -1.0f;
    Burst older_;
    float olderAge_ = -1.0f;
};

// The newest two of some bursts, newest first. A burst that cannot be shown any more is
// left out. Returns how many (0 to 2); the ones not found are off, with age -1.
inline int Newest(const Burst* bursts, const float* ages, int count, Burst out[2],
                  float outAge[2]) {
    out[0] = out[1] = Burst();
    outAge[0] = outAge[1] = -1.0f;
    int found = 0;
    for (int i = 0; i < count; ++i) {
        const float age = ages[i];
        if (!(bursts[i].power > 0.0f && bursts[i].power <= 1.0f) ||
            !(age >= 0.0f && age < kLongest)) {
            continue;
        }
        if (found == 0 || age < outAge[0]) {
            out[1] = out[0];
            outAge[1] = outAge[0];
            out[0] = bursts[i];
            outAge[0] = age;
        } else if (found == 1 || age < outAge[1]) {
            out[1] = bursts[i];
            outAge[1] = age;
        }
        found = found < 2 ? found + 1 : 2;
    }
    return found;
}

}  // namespace tsv::sparks
