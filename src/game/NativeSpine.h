#pragma once

#include <cmath>
#include <cstdint>

#include "game/NativeArms.h"

// Upper-body follow on Jin's model-space skeleton. Pure math, tested offline in
// tests/native_spine_selftest.cpp. Legs, hips and root are never touched.
//
// The bend and twist are shared by four spine joints. Each turns with everything
// below it (one contiguous block, measured 2026-11-29), so no bone changes length.
// Model space is Jin's root frame: row vectors, centimetres.
namespace tsv::nativespine {

struct SpineBlock {
    uint32_t joint, last;
};
inline constexpr SpineBlock kSpine[4] = {{4, 594}, {5, 594}, {7, 590}, {10, 590}};
inline constexpr uint32_t kNeckBase = 12;

inline constexpr float kPi = 3.14159265f;
inline constexpr float kMaxLean = 0.785398163f;   // 45 degrees in total
inline constexpr float kTwistStart = 0.610865238f;  // 35 degrees: glance freely
inline constexpr float kMaxTwist = 1.04719755f;     // 60 degrees
inline constexpr float kFadeStart = 2.0943951f;     // 120 degrees
inline constexpr float kFadeEnd = 2.96705973f;      // 170 degrees

// How far the chest should turn when the gaze is `gaze` radians away from where
// Jin's body faces. Zero within 35 degrees, then follows, up to 60 degrees. Between
// 120 and 170 degrees it eases back to zero, so crossing straight behind Jin cannot
// flip the chest from one side to the other.
inline float TwistGoal(float gaze) {
    if (!std::isfinite(gaze)) {
        return 0.0f;
    }
    const float angle = std::remainder(gaze, 2.0f * kPi);
    const float size = std::fabs(angle);
    if (size <= kTwistStart) {
        return 0.0f;
    }
    float twist = std::fmin(size - kTwistStart, kMaxTwist);
    if (size > kFadeStart) {
        const float t = std::fmin((size - kFadeStart) / (kFadeEnd - kFadeStart), 1.0f);
        twist *= 1.0f - t * t * (3.0f - 2.0f * t);
    }
    return angle < 0.0f ? -twist : twist;
}

// Eyes to the base of the neck, in the head's own frame (cm). Fitted to one player's
// nods (2026-11-29), so it is a starting point rather than a precise measurement:
// the recording also contains Jin's idle sway. The first guess, 8 and 18, tipped him
// back by about 10 cm when looking down. neck_offset.txt changes it live.
inline constexpr float kNeckBack = 10.5f;
inline constexpr float kNeckDown = 14.7f;
inline constexpr float kMaxReach = 100.0f;  // longest lean passed on, cm

// Movement of the base of the player's neck since recentering. Looking
// down or around moves the eyes but not the neck, so it must not bend Jin's spine.
// `view` is the composed centre view (rows forward, left, up, position) and `rest`
// is the recentering head pose composed the same way. Using its full pose means the
// head does not have to be level when recentering. A step looks the same as a lean.
// PoseSpine ignores the height; the legs use it.
inline void NeckLean(const float view[16], const float rest[16], float out[3],
                     float back = kNeckBack, float down = kNeckDown) {
    for (int i = 0; i < 3; ++i) {
        out[i] = (view[12 + i] - view[i] * back - view[8 + i] * down) -
                 (rest[12 + i] - rest[i] * back - rest[8 + i] * down);
    }
    out[2] = std::fmax(-kMaxReach, std::fmin(kMaxReach, out[2]));
    const float length = std::hypot(out[0], out[1]);
    if (length > kMaxReach) {
        out[0] *= kMaxReach / length;
        out[1] *= kMaxReach / length;
    }
}

// Heading of a view. It uses the left axis, so it holds when looking straight down.
inline float GazeHeading(const float view[16]) {
    return std::atan2(-view[4], view[5]);
}

// Rotates v by `angle` around the unit vector `axis` (counter-clockwise positive).
inline void RotateAround(const float axis[3], float angle, const float v[3], float out[3]) {
    const float c = std::cos(angle), s = std::sin(angle);
    const float along = nativearms::Dot(axis, v) * (1.0f - c);
    float cross[3];
    nativearms::Cross(axis, v, cross);
    for (int i = 0; i < 3; ++i) {
        out[i] = v[i] * c + cross[i] * s + axis[i] * along;
    }
}

// Shares one rotation between the spine joints, from the hips up.
inline void BendSpine(float* joints, const float axis[3], float angle) {
    for (const SpineBlock& block : kSpine) {
        const float* base = joints + block.joint * 16;
        const float pivot[3] = {base[12], base[13], base[14]};
        for (uint32_t joint = block.joint; joint <= block.last; ++joint) {
            float* m = joints + joint * 16;
            float turned[3];
            for (int row = 0; row < 3; ++row) {
                RotateAround(axis, angle * 0.25f, m + row * 4, turned);
                for (int i = 0; i < 3; ++i) {
                    m[row * 4 + i] = turned[i];
                }
            }
            const float offset[3] = {m[12] - pivot[0], m[13] - pivot[1], m[14] - pivot[2]};
            RotateAround(axis, angle * 0.25f, offset, turned);
            for (int i = 0; i < 3; ++i) {
                m[12 + i] = pivot[i] + turned[i];
            }
        }
    }
}

// Turns the chest by `twist` around `up`, then bends the spine so the base of the
// neck moves by the horizontal part of `lean`. Height is left to the legs. Returns
// false, changing nothing, when the input is not usable.
inline bool PoseSpine(float* joints, uint32_t count, const float lean[3], float twist,
                      const float up[3]) {
    if (count <= kSpine[0].last || !std::isfinite(twist) ||
        !(std::fabs(nativearms::Dot(up, up) - 1.0f) < 0.02f)) {
        return false;
    }
    const float* hips = joints + kSpine[0].joint * 16;
    const float* neck = joints + kNeckBase * 16;
    float flat[3], goal[3];
    const float rise = nativearms::Dot(lean, up);
    for (int i = 0; i < 3; ++i) {
        flat[i] = lean[i] - up[i] * rise;
        goal[i] = neck[12 + i] + flat[i];
        const float span = neck[12 + i] - hips[12 + i];
        if (!std::isfinite(flat[i]) || !std::isfinite(span) || std::fabs(flat[i]) > 200.0f ||
            std::fabs(span) > 100.0f) {
            return false;
        }
    }

    const float limited = std::fmax(-kMaxTwist, std::fmin(kMaxTwist, twist));
    if (std::fabs(limited) > 1.0e-5f) {
        BendSpine(joints, up, limited);
    }

    // The bend is spread over several joints, so one step undershoots. Repeat toward
    // the goal, with one limit on the whole bend.
    float used = 0.0f;
    if (nativearms::Dot(flat, flat) > 0.01f) {
        for (int pass = 0; pass < 6 && used < kMaxLean; ++pass) {
            float from[3], to[3], axis[3];
            for (int i = 0; i < 3; ++i) {
                from[i] = neck[12 + i] - hips[12 + i];
                to[i] = goal[i] - hips[12 + i];
            }
            // Aim only sideways: keep the current height, the spine cannot stretch.
            const float height = nativearms::Dot(from, up) - nativearms::Dot(to, up);
            for (int i = 0; i < 3; ++i) {
                to[i] += up[i] * height;
            }
            nativearms::Cross(from, to, axis);
            float angle = nativearms::AngleBetween(from, to);
            if (!(angle > 1.0e-3f) || !nativearms::Normalize(axis)) {
                break;
            }
            angle = std::fmin(angle, kMaxLean - used);
            used += angle;
            BendSpine(joints, axis, angle);
        }
    }
    return true;
}

// The drawn chest's axes. Joint 10 has +X up the spine, +Y to Jin's right and +Z
// forward (live, 2026-11-29: the line between the shoulder joints 498 and 545
// matches -Y). Read it after PoseSpine, so it includes the lean, the twist and the
// turn his own animation gives the chest.
struct Torso {
    float forward[3], left[3], up[3];
};
inline constexpr uint32_t kChest = 10;

inline bool ReadTorso(const float* joints, uint32_t count, Torso* out) {
    if (count <= kChest) {
        return false;
    }
    const float* chest = joints + kChest * 16;
    for (int i = 0; i < 3; ++i) {
        out->up[i] = chest[i];
        out->left[i] = -chest[4 + i];
        out->forward[i] = chest[8 + i];
    }
    float cross[3];
    nativearms::Cross(out->forward, out->left, cross);
    return std::fabs(nativearms::Dot(out->up, out->up) - 1.0f) < 0.02f &&
           std::fabs(nativearms::Dot(out->left, out->left) - 1.0f) < 0.02f &&
           std::fabs(nativearms::Dot(cross, out->up) - 1.0f) < 0.02f;
}

// Elbow directions fixed to the chest. Relaxed elbows point down and outward, and a
// little back. Raised elbows point out and up; the solver stops them at shoulder
// height, measured along the chest. side 0 is left, 1 is right.
inline void TorsoElbows(const Torso& torso, int side, nativearms::ElbowGuide* guide) {
    const float out = side == 0 ? 1.0f : -1.0f;
    for (int i = 0; i < 3; ++i) {
        guide->natural[i] = -0.30f * torso.forward[i] + 0.70f * out * torso.left[i] -
                            0.65f * torso.up[i];
        guide->raised[i] = out * torso.left[i] + torso.up[i];
        guide->up[i] = torso.up[i];
    }
}

}  // namespace tsv::nativespine
