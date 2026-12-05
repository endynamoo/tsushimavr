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
inline constexpr float kMaxSeatCentre = 15.0f;  // cm, in the saddle

// Everything here is level with the world, not with Jin's root. His root tilts on the
// horse (5.6 degrees in a typical moving sample and up to 33, against none on foot, on
// 2026-11-29). Taking its z as up put the head gap out by the tilt times the height:
// up to 55 cm for each metre. `up` is world up in his root frame.
inline void Level(float v[3], const float up[3]) {
    const float rise = nativearms::Dot(v, up);
    for (int i = 0; i < 3; ++i) {
        v[i] -= up[i] * rise;
    }
}

// The level direction the body faces, after a turn by `turn`.
inline bool Ahead(float turn, const float up[3], float out[3]) {
    out[0] = std::cos(turn);
    out[1] = std::sin(turn);
    out[2] = 0.0f;
    Level(out, up);
    return nativearms::Normalize(out);
}

// The level gap from the drawn head to the eye, in Jin's root frame. `eye` is from his
// root, in the world frame, and must keep its height until it is in his frame.
inline void HeadGap(const float eye[3], const float world[16], const float head[3],
                    float gap[3]) {
    for (int row = 0; row < 3; ++row) {
        gap[row] = nativearms::Dot(eye, world + row * 4) - head[row];
    }
    const float up[3] = {world[2], world[6], world[10]};
    Level(gap, up);
}

// Where the upright head is, for a head of the game's pose. `amount` blends from the
// game's pose (0) to upright (1). The distance from the hips is kept, so the head rises
// as the lean goes. The body turn is not included.
inline void UprightHead(const float hips[3], const float head[3], float amount,
                        const float up[3], float out[3]) {
    float flat[3], ahead[3];
    for (int i = 0; i < 3; ++i) {
        out[i] = head[i];
        flat[i] = head[i] - hips[i];
    }
    const float z = nativearms::Dot(flat, up);
    const float length2 = nativearms::Dot(flat, flat);
    if (!(amount > 0.0f) || !(z > 0.0f) || !std::isfinite(length2) || !Ahead(0.0f, up, ahead)) {
        return;  // not upright at all: a roll, or lying down
    }
    Level(flat, up);
    const float u = std::fmin(amount, 1.0f);
    for (int i = 0; i < 3; ++i) {
        flat[i] += (ahead[i] * kHeadAhead - flat[i]) * u;
    }
    const float height = std::sqrt(std::fmax(0.0f, length2 - nativearms::Dot(flat, flat)));
    const float rise = z + std::fmax(-kMaxRise, std::fmin(kMaxRise, height - z));
    for (int i = 0; i < 3; ++i) {
        out[i] = hips[i] + flat[i] + up[i] * rise;
    }
}

// Bends only the spine, until the head is level with `goal` (its height is ignored).
// The hips and legs do not move. The spine moves the neck, and the head further. It
// bends at several joints, so that ratio is not exact: one pass was 3 cm out for a big
// lean. Later passes take up what is left.
inline bool BendHeadTo(float* joints, uint32_t count, const float goal[3],
                       const float up[3]) {
    if (count <= nativeturn::kLastJoint || !std::isfinite(goal[0]) ||
        !std::isfinite(goal[1]) || !std::isfinite(goal[2])) {
        return false;
    }
    const float* hips = joints + nativelegs::kHips * 16 + 12;
    const float* head = joints + kHead * 16 + 12;
    const float* neck = joints + nativespine::kNeckBase * 16 + 12;
    const auto above = [&](const float* p) {
        return nativearms::Dot(p, up) - nativearms::Dot(hips, up);
    };
    if (!(above(head) > 20.0f) || !(above(neck) > 10.0f)) {
        return false;  // bent too far over for this to be a lean
    }
    for (int pass = 0; pass < 3; ++pass) {
        float lean[3] = {goal[0] - head[0], goal[1] - head[1], goal[2] - head[2]};
        Level(lean, up);
        if (!(above(head) > 20.0f) || !(above(neck) > 10.0f) ||
            !(nativearms::Dot(lean, lean) > 0.05f * 0.05f)) {
            break;
        }
        const float ratio = std::fmin(1.0f, above(neck) / above(head));
        for (float& value : lean) {
            value *= ratio;
        }
        if (!nativespine::PoseSpine(joints, count, lean, 0.0f, up)) {
            return pass > 0;  // a later pass can only refine what the first one did
        }
    }
    return true;
}

// Auto-centre in the saddle: closes the gap with the spine alone, because moving the
// whole body (Centre) would pull him off the horse. Limited to kMaxSeatCentre.
inline bool SeatCentre(float* joints, uint32_t count, const float shift[3],
                       const float up[3]) {
    const float size = std::sqrt(nativearms::Dot(shift, shift));
    if (count <= nativeturn::kLastJoint || !(size < 200.0f)) {
        return false;
    }
    if (!(size > 0.01f)) {
        return true;
    }
    const float scale = std::fmin(1.0f, kMaxSeatCentre / size);
    const float* head = joints + kHead * 16 + 12;
    const float goal[3] = {head[0] + shift[0] * scale, head[1] + shift[1] * scale,
                           head[2] + shift[2] * scale};
    return BendHeadTo(joints, count, goal, up);
}

// In the saddle the eye's height is smoothed (RideHeight), and the gait would bounce
// his collar and shoulders up into the view. So his upper body, joint 7 and everything
// below it (one block, 7-590), is lifted or lowered by the height that is left, at most
// kMaxSeatLift. The hips, legs and joints 591-594 stay on the horse.
inline constexpr uint32_t kUpperFirst = 7;
inline constexpr uint32_t kUpperLast = 590;
inline constexpr float kMaxSeatLift = 6.0f;  // cm

// Returns how far it moved him, cm (signed), or NaN if it could not.
inline float SeatLift(float* joints, uint32_t count, float rise, const float up[3]) {
    if (count <= kUpperLast || !std::isfinite(rise) ||
        !(std::fabs(nativearms::Dot(up, up) - 1.0f) < 0.02f)) {
        return NAN;
    }
    const float move = std::fmax(-kMaxSeatLift, std::fmin(kMaxSeatLift, rise));
    if (std::fabs(move) < 0.01f) {
        return 0.0f;
    }
    for (uint32_t joint = kUpperFirst; joint <= kUpperLast; ++joint) {
        for (int i = 0; i < 3; ++i) {
            joints[joint * 16 + 12 + i] += up[i] * move;
        }
    }
    return move;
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
    float ahead[3];
    if (!Ahead(turn, up, ahead)) {
        return false;
    }
    const float u = std::fmin(amount, 1.0f);
    float goal[3];  // BendHeadTo ignores its height
    for (int i = 0; i < 3; ++i) {
        goal[i] = head[i] + (hips[i] + ahead[i] * kHeadAhead - head[i]) * u;
    }
    return BendHeadTo(joints, count, goal, up);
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
    // There is one for on foot and one for the saddle. `reset` ends it at once: on foot
    // that is riding, and in the saddle it is anything else.
    float Update(bool wanted, bool reset, float dt) {
        if (reset || !(dt > 0.0f) || dt > 0.5f) {
            // After a gap there is nothing to ease from.
            weight_ = reset ? 0.0f : dt > 0.5f ? (wanted ? 1.0f : 0.0f) : weight_;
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

// --- The game's crouch (its button, not the player's own) -----------------------------------
// The owner, 2026-12-04: "When you press crouch (the button, not physically crouching), the
// camera ramps down way too much, and our auto-centering seems overridden by something else."
// Both came from his hips: standing they are about 95 cm over his root, and everything upright
// (and with it the auto-centre, CentreJin) needed more than 70 (HipsHighSafely), so the game's
// crouch turned it off, and the view followed his head down, leaned forward and all.
//   - Upright and the auto-centre now run with his hips over kHipsCrouched: the game's crouch.
//     Lower is a roll or a hard landing (24 to 34 cm in rolls, NativeClimb.h), and a roll is
//     the game's anyway (RollGate).
//   - The view's height: in the game's crouch the drawn head is kept at least as high as it
//     stands, less `maxDrop` (0: not at all). The player's own head (the headset) decides how
//     low the view goes; crouching for real still lowers it, and his legs (NativeLegs.h).
//   - Bout 174: the game's crouch holds his hips at 68 to 71 cm, so a line at 70 read the crouch
//     as starting and ending several times a second ("the game's crouch STARTS ... ends (hips
//     70 cm up)"), and his standing head was learnt from crouched frames (131 to 137 cm, not
//     about 160). Standing and walking are 90 to 98: the line is now 82, between the two.
inline constexpr float kHipsTall = 82.0f;      // cm over his root: standing (or walking)
inline constexpr float kHipsCrouched = 40.0f;  // the game's crouch is above this
inline constexpr float kGameCrouchDrop = 0.0f; // cm the view may follow the game's crouch

inline bool UprightAllowed(float hips, float upZ, bool rolling) {
    return std::isfinite(hips) && hips > kHipsCrouched && std::isfinite(upZ) && upZ > 0.95f &&
           !rolling;
}

// The drawn head's height over his root while he stands tall, learnt, and the height the view
// uses: the head's own, except in the game's crouch on foot.
class StandingHead {
public:
    static constexpr float kLearn = 1.0f;  // s: how quickly it follows a standing head

    // `hips`, `head`: heights over his root (cm); `onFoot`: not riding, climbing, rolling,
    // in the air, or in one of the game's moves. Returns the head height to use.
    float Update(float hips, float head, bool onFoot, float dt, float maxDrop = kGameCrouchDrop) {
        crouched_ = false;
        if (!std::isfinite(hips) || !std::isfinite(head) || !onFoot) {
            return head;
        }
        if (hips > kHipsTall) {
            const float share = known_ && dt > 0.0f && dt <= 0.5f
                                    ? 1.0f - std::exp(-dt / kLearn)
                                    : known_ ? 0.0f : 1.0f;
            standing_ += (head - standing_) * share;
            known_ = true;
            return head;
        }
        if (!known_ || !(hips > kHipsCrouched)) {
            return head;
        }
        const float floor = standing_ - std::fmax(0.0f, maxDrop);
        crouched_ = head < floor;
        return crouched_ ? floor : head;
    }

    bool known() const { return known_; }
    float standing() const { return standing_; }
    bool crouched() const { return crouched_; }  // the last Update raised it

private:
    bool known_ = false;
    float standing_ = 0.0f;
    bool crouched_ = false;
};

}  // namespace tsv::nativeposture
