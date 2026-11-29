#pragma once

#include <cmath>
#include <cstdint>

#include "game/NativeArms.h"
#include "game/NativeSpine.h"

// Crouching on Jin's model-space skeleton: the body goes down, the feet stay where
// the game put them, and the knees bend. Pure math, tested offline in
// tests/native_legs_selftest.cpp. Row vectors, centimetres, Jin's root frame.
namespace tsv::nativelegs {

// Measured live on 2026-11-29. The knee's block also holds joints that sit at the
// ankle. Four of them are oriented like the foot (footHelper..footHelperLast), so
// they are treated as part of the foot. That grouping is inferred from their pose.
struct LegJoints {
    uint32_t hip, knee, ankle, toe;
    uint32_t ankleLast;                   // ankle..ankleLast is the foot
    uint32_t footHelper, footHelperLast;  // stay with the foot
    uint32_t kneeLast;                    // end of the knee's block
    uint32_t last;                        // kneeLast + 1..last turn with the thigh
};
inline constexpr LegJoints kLegs[2] = {{595, 596, 597, 598, 600, 601, 604, 611, 615},
                                       {616, 617, 618, 619, 621, 622, 625, 632, 636}};
inline constexpr uint32_t kHips = 3;
inline constexpr uint32_t kBodyLast = 636;  // hips and everything below them

inline constexpr float kThighCm = 40.1f;
inline constexpr float kShinCm = 41.0f;
inline constexpr float kMaxDrop = 50.0f;

// The game stretches a whole leg when its foot cannot quite reach: a refused pose on
// 2026-11-29 had 42.13 and 43.07 cm, both 5% long, in a dead straight leg. So the
// bones are recognised by their proportions, and the leg may be a little long.
inline bool LegLengthsOk(float thigh, float shin) {
    const float a = thigh / kThighCm, b = shin / kShinCm;
    return a > 0.95f && a < 1.10f && b > 0.95f && b < 1.10f && std::fabs(a - b) < 0.03f;
}
inline constexpr float kShortestLeg = 22.0f;  // hip to ankle, fully crouched
inline constexpr float kDropStart = 3.0f;     // ignores small height changes

// Height the legs should take up: what the player's neck lost, minus what the spine
// bend already accounts for.
inline float DropGoal(float neckDrop, float spineDrop) {
    const float drop = neckDrop - spineDrop - kDropStart;
    return drop > 0.0f ? std::fmin(drop, kMaxDrop) : 0.0f;  // also false for NaN
}

inline bool IsFoot(const LegJoints& leg, uint32_t joint) {
    return (joint >= leg.ankle && joint <= leg.ankleLast) ||
           (joint >= leg.footHelper && joint <= leg.footHelperLast);
}

// True when both feet are near the ground under an upright body. Being still is not
// enough: he can also be still on a ledge. This cannot detect riding: his measured
// riding pose passes it, so the caller must check for a mount separately.
inline bool FeetUnderBody(const float* joints, uint32_t count, const float up[3]) {
    if (count <= kBodyLast || !(up[2] > 0.95f)) {
        return false;
    }
    for (const LegJoints& leg : kLegs) {
        const float* hip = joints + leg.hip * 16 + 12;
        const float* ankle = joints + leg.ankle * 16 + 12;
        const float height = nativearms::Dot(ankle, up);
        const float rise = nativearms::Dot(hip, up) - height;
        const float side = std::hypot(hip[0] - ankle[0], hip[1] - ankle[1]);
        if (!(height > 0.0f && height < 22.0f && rise > 45.0f && side < 40.0f)) {
            return false;
        }
    }
    return true;
}

// The largest drop both legs can fold into without moving the feet.
inline float LimitDrop(const float* joints, const float up[3], float drop) {
    for (const LegJoints& leg : kLegs) {
        const float* hip = joints + leg.hip * 16 + 12;
        const float* ankle = joints + leg.ankle * 16 + 12;
        const float d[3] = {hip[0] - ankle[0], hip[1] - ankle[1], hip[2] - ankle[2]};
        const float rise = nativearms::Dot(d, up);
        const float side2 = std::fmax(0.0f, nativearms::Dot(d, d) - rise * rise);
        const float lowest = std::sqrt(std::fmax(100.0f, kShortestLeg * kShortestLeg - side2));
        drop = std::fmin(drop, rise - lowest);
    }
    return drop > 0.0f ? std::fmin(drop, kMaxDrop) : 0.0f;
}

// Turns one joint by the smallest rotation that takes `from` to `to` (unit vectors),
// and moves the pivot.
inline void Swing(float* m, const float axis[3], float angle, const float oldPivot[3],
                  const float newPivot[3]) {
    float turned[3];
    for (int row = 0; row < 3; ++row) {
        nativespine::RotateAround(axis, angle, m + row * 4, turned);
        for (int i = 0; i < 3; ++i) {
            m[row * 4 + i] = turned[i];
        }
    }
    const float offset[3] = {m[12] - oldPivot[0], m[13] - oldPivot[1], m[14] - oldPivot[2]};
    nativespine::RotateAround(axis, angle, offset, turned);
    for (int i = 0; i < 3; ++i) {
        m[12 + i] = newPivot[i] + turned[i];
    }
}

struct LegPose {
    float hip[3], knee[3];        // before
    float newHip[3], newKnee[3];  // after
    float thighAxis[3], thighAngle;
    float shinAxis[3], shinAngle;
};

inline float SwingBetween(const float from[3], const float to[3], float axis[3]) {
    nativearms::Cross(from, to, axis);
    if (!nativearms::Normalize(axis)) {
        axis[0] = axis[1] = 0.0f;
        axis[2] = 1.0f;
        return 0.0f;
    }
    return nativearms::AngleBetween(from, to);
}

inline bool SolveLeg(const float* joints, const LegJoints& leg, const float up[3], float drop,
                     LegPose* out) {
    const float* hip = joints + leg.hip * 16 + 12;
    const float* knee = joints + leg.knee * 16 + 12;
    const float* ankle = joints + leg.ankle * 16 + 12;
    const float* toe = joints + leg.toe * 16 + 12;
    float thigh[3], shin[3], line[3], reach[3], foot[3];
    for (int i = 0; i < 3; ++i) {
        out->hip[i] = hip[i];
        out->knee[i] = knee[i];
        out->newHip[i] = hip[i] - up[i] * drop;
        thigh[i] = knee[i] - hip[i];
        shin[i] = ankle[i] - knee[i];
        line[i] = ankle[i] - hip[i];
        reach[i] = ankle[i] - out->newHip[i];
        foot[i] = toe[i] - ankle[i];
    }
    const float l1 = std::sqrt(nativearms::Dot(thigh, thigh));
    const float l2 = std::sqrt(nativearms::Dot(shin, shin));
    float distance = std::sqrt(nativearms::Dot(reach, reach));
    if (!LegLengthsOk(l1, l2) || !(distance > 5.0f && distance < l1 + l2 + 0.1f) ||
        !nativearms::Normalize(line) ||
        !nativearms::Normalize(reach) || !nativearms::Normalize(foot)) {
        return false;
    }
    distance = std::fmin(distance, l1 + l2);  // a straight leg, give or take rounding
    // Bend the knee the way the game already does. A straight leg has no such
    // direction, so the foot's takes over as the drop grows; at zero drop it has no
    // say, so nothing moves.
    const float bent = nativearms::Dot(thigh, line);
    const float share = std::fmin(drop * 0.5f, 5.0f);
    float pole[3];
    for (int i = 0; i < 3; ++i) {
        pole[i] = thigh[i] - line[i] * bent + foot[i] * share;
    }
    const float along = nativearms::Dot(pole, reach);
    for (int i = 0; i < 3; ++i) {
        pole[i] -= reach[i] * along;
    }
    if (!nativearms::Normalize(pole)) {
        return false;
    }
    const float down = (l1 * l1 - l2 * l2 + distance * distance) / (2.0f * distance);
    const float forward = std::sqrt(std::fmax(0.0f, l1 * l1 - down * down));
    float newThigh[3], newShin[3];
    for (int i = 0; i < 3; ++i) {
        newThigh[i] = reach[i] * down + pole[i] * forward;
        out->newKnee[i] = out->newHip[i] + newThigh[i];
        newShin[i] = ankle[i] - out->newKnee[i];
    }
    out->thighAngle = SwingBetween(thigh, newThigh, out->thighAxis);
    out->shinAngle = SwingBetween(shin, newShin, out->shinAxis);
    return std::isfinite(out->thighAngle) && std::isfinite(out->shinAngle);
}

// Lowers the body by `drop` (limited to what the legs can do) and bends the knees.
// Returns false, changing nothing, when the pose is not usable. `used` is the drop
// that was applied.
inline bool PoseLegs(float* joints, uint32_t count, float drop, const float up[3],
                     float* used = nullptr) {
    if (used) {
        *used = 0.0f;
    }
    if (count <= kBodyLast || !std::isfinite(drop) ||
        !(std::fabs(nativearms::Dot(up, up) - 1.0f) < 0.02f)) {
        return false;
    }
    drop = LimitDrop(joints, up, drop);
    if (!(drop > 0.0f)) {
        return true;
    }
    LegPose pose[2];
    if (!SolveLeg(joints, kLegs[0], up, drop, &pose[0]) ||
        !SolveLeg(joints, kLegs[1], up, drop, &pose[1])) {
        return false;  // both legs or neither
    }
    for (uint32_t joint = kHips; joint < kLegs[0].hip; ++joint) {
        for (int i = 0; i < 3; ++i) {
            joints[joint * 16 + 12 + i] -= up[i] * drop;
        }
    }
    for (int side = 0; side < 2; ++side) {
        const LegJoints& leg = kLegs[side];
        const LegPose& p = pose[side];
        for (uint32_t joint = leg.hip; joint <= leg.last; ++joint) {
            float* m = joints + joint * 16;
            if (IsFoot(leg, joint)) {
                continue;
            }
            if (joint >= leg.knee && joint <= leg.kneeLast) {
                Swing(m, p.shinAxis, p.shinAngle, p.knee, p.newKnee);
            } else {
                Swing(m, p.thighAxis, p.thighAngle, p.hip, p.newHip);
            }
        }
    }
    if (used) {
        *used = drop;
    }
    return true;
}

// Moves each foot to `target` (its ankle) and bends the knee to reach. `flatten` (0 to
// 1) levels each foot, which is otherwise not turned. `ahead` is the way the knees
// should point. Targets out of reach are pulled in
// toward the hip. Returns false, changing nothing, when a leg is not usable.
inline bool MoveFeet(float* joints, uint32_t count, const float target[2][3],
                     const float ahead[3], const float flatten[2], const float up[3]) {
    if (count <= kBodyLast) {
        return false;
    }
    LegPose pose[2];
    float shift[2][3];
    float footAxis[2][3] = {}, footAngle[2] = {};
    for (int side = 0; side < 2; ++side) {
        const LegJoints& leg = kLegs[side];
        const float* hip = joints + leg.hip * 16 + 12;
        const float* knee = joints + leg.knee * 16 + 12;
        const float* ankle = joints + leg.ankle * 16 + 12;
        LegPose& p = pose[side];
        float thigh[3], shin[3], line[3], reach[3];
        for (int i = 0; i < 3; ++i) {
            p.hip[i] = p.newHip[i] = hip[i];
            p.knee[i] = knee[i];
            thigh[i] = knee[i] - hip[i];
            shin[i] = ankle[i] - knee[i];
            line[i] = ankle[i] - hip[i];
            reach[i] = target[side][i] - hip[i];
        }
        const float l1 = std::sqrt(nativearms::Dot(thigh, thigh));
        const float l2 = std::sqrt(nativearms::Dot(shin, shin));
        float distance = std::sqrt(nativearms::Dot(reach, reach));
        if (!LegLengthsOk(l1, l2) ||
            !(distance > 1.0f && distance < 300.0f) || !nativearms::Normalize(line) ||
            !nativearms::Normalize(reach)) {
            return false;
        }
        distance = std::fmax(kShortestLeg, std::fmin(0.995f * (l1 + l2), distance));
        // Keep the game's knee direction, steered toward `ahead` so that a foot moved
        // from behind the body to in front of it cannot bend the knee backward.
        const float bent = nativearms::Dot(thigh, line);
        float pole[3], newThigh[3], newShin[3];
        for (int i = 0; i < 3; ++i) {
            pole[i] = (thigh[i] - line[i] * bent) * 0.5f + ahead[i] * 20.0f;
        }
        const float along = nativearms::Dot(pole, reach);
        for (int i = 0; i < 3; ++i) {
            pole[i] -= reach[i] * along;
        }
        if (!nativearms::Normalize(pole)) {
            return false;
        }
        const float down = (l1 * l1 - l2 * l2 + distance * distance) / (2.0f * distance);
        const float out = std::sqrt(std::fmax(0.0f, l1 * l1 - down * down));
        for (int i = 0; i < 3; ++i) {
            const float newAnkle = hip[i] + reach[i] * distance;
            newThigh[i] = reach[i] * down + pole[i] * out;
            p.newKnee[i] = hip[i] + newThigh[i];
            newShin[i] = newAnkle - p.newKnee[i];
            shift[side][i] = newAnkle - ankle[i];
        }
        p.thighAngle = SwingBetween(thigh, newThigh, p.thighAxis);
        p.shinAngle = SwingBetween(shin, newShin, p.shinAxis);
        if (flatten[side] > 0.0f) {
            // Standing, the toe joint is below the ankle: about 23 degrees down.
            const float* toe = joints + leg.toe * 16 + 12;
            float foot[3], level[3];
            for (int i = 0; i < 3; ++i) {
                foot[i] = toe[i] - ankle[i];
            }
            const float rise = nativearms::Dot(foot, up);
            for (int i = 0; i < 3; ++i) {
                level[i] = foot[i] - up[i] * rise;
            }
            if (nativearms::Dot(level, level) < 4.0f) {  // pointing straight down
                for (int i = 0; i < 3; ++i) {
                    level[i] = ahead[i];
                }
            }
            if (nativearms::Normalize(foot) && nativearms::Normalize(level)) {
                for (int i = 0; i < 3; ++i) {
                    level[i] = level[i] * 0.92f - up[i] * 0.39f;
                }
                footAngle[side] = SwingBetween(foot, level, footAxis[side]) *
                                  std::fmin(flatten[side], 1.0f);
            }
        }
        if (!std::isfinite(p.thighAngle) || !std::isfinite(p.shinAngle) ||
            !std::isfinite(footAngle[side])) {
            return false;
        }
    }
    for (int side = 0; side < 2; ++side) {
        const LegJoints& leg = kLegs[side];
        const LegPose& p = pose[side];
        const float* at = joints + leg.ankle * 16 + 12;
        const float oldAnkle[3] = {at[0], at[1], at[2]};
        const float newAnkle[3] = {at[0] + shift[side][0], at[1] + shift[side][1],
                                   at[2] + shift[side][2]};
        for (uint32_t joint = leg.hip; joint <= leg.last; ++joint) {
            float* m = joints + joint * 16;
            if (IsFoot(leg, joint)) {
                if (footAngle[side] != 0.0f) {
                    Swing(m, footAxis[side], footAngle[side], oldAnkle, newAnkle);
                } else {
                    for (int i = 0; i < 3; ++i) {
                        m[12 + i] += shift[side][i];
                    }
                }
            } else if (joint >= leg.knee && joint <= leg.kneeLast) {
                Swing(m, p.shinAxis, p.shinAngle, p.knee, p.newKnee);
            } else {
                Swing(m, p.thighAxis, p.thighAngle, p.hip, p.newHip);
            }
        }
    }
    return true;
}

// How strongly the legs follow, 0 to 1: full when standing still, none when moving.
// It lets go quickly and comes back more slowly.
class StillWeight {
public:
    void Reset() { valid_ = false; weight_ = 0.0f; }

    float Update(const float root[3], bool feetUnderBody, float dt) {
        if (!valid_ || !(dt > 0.0f) || dt > 0.5f) {
            for (int i = 0; i < 3; ++i) {
                last_[i] = root[i];
            }
            if (!valid_ || dt > 0.5f) {
                weight_ = 0.0f;
            }
            valid_ = true;
            return weight_;
        }
        const float d[3] = {root[0] - last_[0], root[1] - last_[1], root[2] - last_[2]};
        for (int i = 0; i < 3; ++i) {
            last_[i] = root[i];
        }
        const float speed = std::sqrt(nativearms::Dot(d, d)) / dt;  // cm per second
        float goal = 0.0f;
        if (feetUnderBody && speed < kMoving) {
            goal = speed <= kStill ? 1.0f : (kMoving - speed) / (kMoving - kStill);
        }
        const float time = goal < weight_ ? 0.08f : 0.30f;
        weight_ += (goal - weight_) * (1.0f - std::exp(-dt / time));
        if (weight_ < 0.001f) {
            weight_ = 0.0f;
        }
        return weight_;
    }

private:
    static constexpr float kStill = 15.0f;
    static constexpr float kMoving = 60.0f;
    bool valid_ = false;
    float weight_ = 0.0f;
    float last_[3] = {0.0f, 0.0f, 0.0f};
};

}  // namespace tsv::nativelegs
