#pragma once

#include <cmath>
#include <cstdint>

#include "game/NativeArms.h"
#include "game/NativeLegs.h"
#include "game/NativeSpine.h"
#include "game/NativeTurn.h"

// Keeps Jin upright under the player's view on foot. The game leans him into a run, so
// his head is usually 28 cm ahead of his hips, against 7.5 cm standing (medians, live,
// 2026-11-29). The camera and shoulders went with it. The player's own lean is added
// later, by the spine. Pure math, tested in tests/native_posture_selftest.cpp.
namespace tsv::nativeposture {

inline constexpr uint32_t kHead = 18;        // the camera's head joint
inline constexpr float kHeadAhead = 7.5f;    // of the hips, standing, cm
inline constexpr float kMaxRise = 25.0f;     // cm
inline constexpr float kMaxCentre = 30.0f;   // cm

// Where the upright head is, for a head of the game's pose (z is up). `amount` blends
// from the game's pose (0) to upright (1). The distance from the hips is kept, so the
// head rises as the lean goes. The body turn is not included.
inline void UprightHead(const float hips[3], const float head[3], float amount,
                        float out[3]) {
    const float x = head[0] - hips[0], y = head[1] - hips[1], z = head[2] - hips[2];
    for (int i = 0; i < 3; ++i) {
        out[i] = head[i];
    }
    if (!(amount > 0.0f) || !(z > 0.0f) || !std::isfinite(x + y + z)) {
        return;  // not upright at all: a roll, or lying down
    }
    const float u = std::fmin(amount, 1.0f);
    const float nx = x + (kHeadAhead - x) * u, ny = y * (1.0f - u);
    const float length2 = x * x + y * y + z * z;
    const float height = std::sqrt(std::fmax(0.0f, length2 - nx * nx - ny * ny));
    out[0] = hips[0] + nx;
    out[1] = hips[1] + ny;
    out[2] = head[2] + std::fmax(-kMaxRise, std::fmin(kMaxRise, height - z));
}

// Bends the spine back to upright, after the body turn by `turn`. Only the part of the
// lean that is not there when he stands is removed.
inline bool Straighten(float* joints, uint32_t count, float turn, float amount,
                       const float up[3]) {
    if (count <= nativeturn::kLastJoint || !std::isfinite(turn) || !std::isfinite(amount)) {
        return false;
    }
    if (!(amount > 0.001f)) {
        return true;
    }
    const float* hips = joints + nativelegs::kHips * 16 + 12;
    const float* head = joints + kHead * 16 + 12;
    const float* neck = joints + nativespine::kNeckBase * 16 + 12;
    if (!(head[2] - hips[2] > 20.0f) || !(neck[2] - hips[2] > 10.0f)) {
        return false;  // bent too far over for this to be a lean
    }
    const float u = std::fmin(amount, 1.0f);
    const float goal[2] = {
        head[0] + (hips[0] + std::cos(turn) * kHeadAhead - head[0]) * u,
        head[1] + (hips[1] + std::sin(turn) * kHeadAhead - head[1]) * u};
    // The spine moves the neck, and the head further. It bends at several joints, so
    // that ratio is not exact: one pass was 3 cm out for a big lean. Repeat with what
    // is left.
    for (int pass = 0; pass < 3; ++pass) {
        const float headHeight = head[2] - hips[2], neckHeight = neck[2] - hips[2];
        const float x = goal[0] - head[0], y = goal[1] - head[1];
        if (!(headHeight > 20.0f) || !(neckHeight > 10.0f) || !(std::hypot(x, y) > 0.05f)) {
            break;
        }
        const float ratio = std::fmin(1.0f, neckHeight / headHeight);
        const float lean[3] = {x * ratio, y * ratio, 0.0f};
        if (!nativespine::PoseSpine(joints, count, lean, 0.0f, up)) {
            return pass > 0;  // a later pass can only refine what the first one did
        }
    }
    return true;
}

// Turns the chest back square with the drawn body, which faces `turn`. His stance and
// his run turn it (32 degrees in one idle pose), which pulls one shoulder back and that
// hand out of reach. The player's own twist is added later. `found`, if given, receives
// how far the chest was turned, in radians. Runs after Straighten.
inline constexpr float kMaxSquare = 1.04719755f;  // 60 degrees, as far as the spine goes

inline bool SquareChest(float* joints, uint32_t count, float turn, float amount,
                        const float up[3], float* found = nullptr) {
    if (found) {
        *found = 0.0f;
    }
    nativespine::Torso torso;
    if (count <= nativeturn::kLastJoint || !std::isfinite(turn) || !std::isfinite(amount) ||
        !nativespine::ReadTorso(joints, count, &torso)) {
        return false;
    }
    if (!(amount > 0.001f)) {
        return true;
    }
    // From the shoulder line, which holds up when he leans forward or back.
    if (!(std::hypot(torso.left[0], torso.left[1]) > 0.5f)) {
        return false;  // on his side: no sideways direction to square
    }
    const float off = std::remainder(std::atan2(-torso.left[0], torso.left[1]) - turn,
                                     2.0f * nativespine::kPi);
    if (found) {
        *found = off;
    }
    if (std::fabs(off) > 1.57079633f) {
        return false;  // more than a stance: leave it to the game
    }
    const float square = -std::fmax(-kMaxSquare, std::fmin(kMaxSquare, off)) *
                         std::fmin(amount, 1.0f);
    const float none[3] = {0.0f, 0.0f, 0.0f};
    return nativespine::PoseSpine(joints, count, none, square, up);
}

// Moves the body sideways by `shift` (x and y, limited). `planted` (1 standing still, 0
// moving) keeps the feet where they were. Returns what was moved, in cm.
inline float Centre(float* joints, uint32_t count, const float shift[2], float planted,
                    float turn, const float up[3]) {
    const float size = std::hypot(shift[0], shift[1]);
    if (count <= nativeturn::kLastJoint || !(size > 0.01f) || !(size < 200.0f) ||
        !std::isfinite(planted) || !std::isfinite(turn)) {
        return 0.0f;
    }
    const float scale = std::fmin(1.0f, kMaxCentre / size);
    const float x = shift[0] * scale, y = shift[1] * scale;
    const float keep = std::fmax(0.0f, std::fmin(1.0f, planted));
    float target[2][3];
    for (int side = 0; side < 2; ++side) {
        const float* ankle = joints + nativelegs::kLegs[side].ankle * 16 + 12;
        target[side][0] = ankle[0] + x * (1.0f - keep);
        target[side][1] = ankle[1] + y * (1.0f - keep);
        target[side][2] = ankle[2];
    }
    for (uint32_t joint = 0; joint <= nativeturn::kLastJoint; ++joint) {
        if (nativeturn::TurnsWithBody(joint)) {
            joints[joint * 16 + 12] += x;
            joints[joint * 16 + 13] += y;
        }
    }
    if (keep > 0.001f) {
        // If the legs cannot be used, the feet just move with the body.
        const float ahead[3] = {std::cos(turn), std::sin(turn), 0.0f};
        const float flatten[2] = {0.0f, 0.0f};
        nativelegs::MoveFeet(joints, count, target, ahead, flatten, up);
    }
    return size * scale;
}

// How upright he is kept: eases in and out, so rolls and the like do not snap.
class UprightWeight {
public:
    float Update(bool wanted, bool riding, float dt) {
        if (riding || !(dt > 0.0f) || dt > 0.5f) {
            // Riding ends it at once. After a gap there is nothing to ease from.
            weight_ = riding ? 0.0f : dt > 0.5f ? (wanted ? 1.0f : 0.0f) : weight_;
            return weight_;
        }
        weight_ += ((wanted ? 1.0f : 0.0f) - weight_) * (1.0f - std::exp(-dt / 0.15f));
        if (weight_ < 0.001f) {
            weight_ = 0.0f;
        }
        return weight_;
    }

private:
    float weight_ = 0.0f;
};

}  // namespace tsv::nativeposture
