#pragma once

// Bends Jin's fingers round things. No game code here, so it can be tested on its own
// (finger_pose_selftest). Model space, cm, row-vector joint matrices.
//
// Positive turns round a finger joint's own Y close it: toward the palm, or for the thumb,
// toward the fingers. This holds for both hands (measured for the index and thumb,
// 2026-11-30).

#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/NativeArms.h"
#include "game/NativeLegs.h"

namespace tsv::fingers {

inline constexpr uint32_t kHands[2] = {513, 561};
inline constexpr int kFingers = 5;  // index, middle, ring, little, thumb
inline constexpr int kThumb = 4;
// From the hand's joint: the bone before the finger, and the finger's three joints.
inline constexpr uint32_t kChain[kFingers][4] = {
    {3, 4, 5, 6}, {8, 9, 10, 11}, {17, 18, 19, 20}, {12, 13, 14, 15}, {0, 21, 22, 23}};
inline constexpr float kTip = 2.0f;      // cm from the last joint to the fingertip
inline constexpr float kRadius = 0.8f;   // cm: a finger's own thickness
inline constexpr float kMostBend[2][3] = {{1.40f, 1.70f, 1.10f},   // rad, a finger
                                          {0.50f, 0.60f, 0.70f}};  // and the thumb
inline constexpr int kSteps = 24;        // places tried each way
inline constexpr int kPoints = 5;        // checked along a finger

struct Finger {
    float joint[4][3];  // the bone before it, and its three joints
    float axis[3][3];   // each of its joints' own Y
    float tip[3];
    float bend[3];      // now, radians
};

inline float Angle(const float from[3], const float to[3], const float axis[3]) {
    float cross[3];
    nativearms::Cross(from, to, cross);
    return std::atan2(nativearms::Dot(cross, axis), nativearms::Dot(from, to));
}

inline bool Read(const float* joints, int side, int finger, Finger* out) {
    const uint32_t hand = kHands[side];
    for (int i = 0; i < 4; ++i) {
        const float* m = joints + (hand + kChain[finger][i]) * 16;
        for (int k = 0; k < 16; ++k) {
            if (!std::isfinite(m[k])) {
                return false;
            }
        }
        std::memcpy(out->joint[i], m + 12, sizeof(out->joint[i]));
        if (i > 0) {
            if (!(std::fabs(nativearms::Dot(m + 4, m + 4) - 1.0f) < 0.05f)) {
                return false;
            }
            std::memcpy(out->axis[i - 1], m + 4, sizeof(out->axis[i - 1]));
        }
    }
    // The last joint's own X is along it, away from the hand on the left one, and toward
    // it on the right one.
    const float* last = joints + (hand + kChain[finger][3]) * 16;
    float way[4][3];
    for (int k = 0; k < 3; ++k) {
        way[3][k] = side == 0 ? last[k] : -last[k];
        out->tip[k] = out->joint[3][k] + way[3][k] * kTip;
        for (int i = 0; i < 3; ++i) {
            way[i][k] = out->joint[i + 1][k] - out->joint[i][k];
        }
    }
    for (int i = 0; i < 3; ++i) {
        const float length = std::sqrt(nativearms::Dot(way[i], way[i]));
        if (!(length > 0.5f && length < 15.0f)) {
            return false;
        }
        out->bend[i] = Angle(way[i], way[i + 1], out->axis[i]);
    }
    return true;
}

// The points along a finger, after turning its joints by `turn` more.
inline void Points(const Finger& finger, const float turn[3], float out[kPoints][3]) {
    float at[4][3], axis[3][3];
    for (int i = 0; i < 3; ++i) {
        std::memcpy(at[i], finger.joint[i + 1], sizeof(at[i]));
        std::memcpy(axis[i], finger.axis[i], sizeof(axis[i]));
    }
    std::memcpy(at[3], finger.tip, sizeof(at[3]));
    for (int i = 0; i < 3; ++i) {
        for (int j = i + 1; j < 4; ++j) {
            float offset[3], turned[3];
            for (int k = 0; k < 3; ++k) {
                offset[k] = at[j][k] - at[i][k];
            }
            nativespine::RotateAround(axis[i], turn[i], offset, turned);
            for (int k = 0; k < 3; ++k) {
                at[j][k] = at[i][k] + turned[k];
            }
            if (j < 3) {
                float a[3];
                nativespine::RotateAround(axis[i], turn[i], axis[j], a);
                std::memcpy(axis[j], a, sizeof(a));
            }
        }
    }
    for (int k = 0; k < 3; ++k) {
        out[0][k] = 0.5f * (at[0][k] + at[1][k]);
        out[1][k] = at[1][k];
        out[2][k] = 0.5f * (at[1][k] + at[2][k]);
        out[3][k] = at[2][k];
        out[4][k] = at[3][k];
    }
}

// `share` from -1 (straight) through 0 (as it is) to 1 (closed).
inline void TurnsFor(const Finger& finger, int index, float share, float out[3]) {
    for (int i = 0; i < 3; ++i) {
        const float most = kMostBend[index == kThumb ? 1 : 0][i];
        out[i] = share < 0.0f ? share * std::fmax(0.0f, finger.bend[i])
                              : share * std::fmax(0.0f, most - finger.bend[i]);
    }
}

// How far the nearest point is from anything. `distance(point)` is below 0 inside it.
template <typename Distance>
float Gap(const Finger& finger, int index, float share, Distance distance) {
    float turn[3], points[kPoints][3];
    TurnsFor(finger, index, share, turn);
    Points(finger, turn, points);
    float least = 1.0e9f;
    for (const float* point : points) {
        least = std::fmin(least, distance(point) - kRadius);
    }
    return least;
}

// The smallest change that keeps a finger out of things: 0 if it is already out. If
// nothing does, the one that goes in least.
template <typename Distance>
float Avoid(const Finger& finger, int index, Distance distance) {
    float best = 0.0f;
    float bestGap = Gap(finger, index, 0.0f, distance);
    if (!(bestGap < 0.0f)) {  // not a number, too
        return 0.0f;
    }
    for (int i = 1; i <= kSteps; ++i) {
        for (const float way : {-1.0f, 1.0f}) {
            const float share = way * static_cast<float>(i) / kSteps;
            const float gap = Gap(finger, index, share, distance);
            if (gap >= 0.0f) {
                // Between this step and the one before it.
                float in = way * static_cast<float>(i - 1) / kSteps, out = share;
                for (int k = 0; k < 8; ++k) {
                    const float middle = 0.5f * (in + out);
                    (Gap(finger, index, middle, distance) >= 0.0f ? out : in) = middle;
                }
                return out;
            }
            if (gap > bestGap + 0.01f) {
                bestGap = gap;
                best = share;
            }
        }
    }
    return best;
}

// Closes a finger from straight until it touches something. False, and `out` is 0, if
// it does not reach it.
template <typename Distance>
bool Grip(const Finger& finger, int index, Distance distance, float* out) {
    *out = 0.0f;
    float free = -1.0f;
    if (!(Gap(finger, index, -1.0f, distance) >= 0.0f)) {
        return false;  // in it even when it is straight
    }
    for (int i = -kSteps + 1; i <= kSteps; ++i) {
        const float share = static_cast<float>(i) / kSteps;
        if (Gap(finger, index, share, distance) < 0.0f) {
            float in = share;
            for (int k = 0; k < 8; ++k) {
                const float middle = 0.5f * (free + in);
                (Gap(finger, index, middle, distance) >= 0.0f ? free : in) = middle;
            }
            *out = free;
            return true;
        }
        free = share;
    }
    return false;
}

// A relaxed, open hand: how far each joint is bent (rad). The game's most open hands (5% of
// 2,666 samples, 2026-12-01) bend more toward the little finger, and these follow that,
// but are more open. Its straightest ones are 0 almost everywhere: the skeleton's stiff
// default pose, and not a hand at rest. How far the fingers are spread stays the game's.
inline constexpr float kDegree = 0.0174532925f;
inline constexpr float kOpen[kFingers][3] = {
    {9.0f * kDegree, 14.0f * kDegree, 8.0f * kDegree},
    {11.0f * kDegree, 18.0f * kDegree, 9.0f * kDegree},
    {13.0f * kDegree, 22.0f * kDegree, 10.0f * kDegree},
    {15.0f * kDegree, 26.0f * kDegree, 11.0f * kDegree},
    {14.0f * kDegree, 5.0f * kDegree, 12.0f * kDegree}};

// From as it is (amount 0) to open (1).
inline void OpenTurns(const Finger& finger, int index, float amount, float out[3]) {
    const float share = amount > 0.0f ? std::fmin(1.0f, amount) : 0.0f;  // not NAN
    for (int i = 0; i < 3; ++i) {
        out[i] = (kOpen[index][i] - finger.bend[i]) * share;
    }
}

// How far a hand is open, changing smoothly.
class OpenEase {
public:
    static constexpr float kTime = 0.15f;  // s to open, and to go back

    float Update(bool open, float dt) {
        if (dt >= 0.0f && dt <= 0.5f) {  // not NAN
            time_ = open ? std::fmin(1.0f, time_ + dt / kTime)
                         : std::fmax(0.0f, time_ - dt / kTime);
        }
        return time_ * time_ * (3.0f - 2.0f * time_);
    }

private:
    float time_ = 0.0f;
};

// Turns a finger's joints by `turn`. Read it again afterwards.
inline void ApplyTurns(float* joints, int side, int index, const Finger& finger,
                       const float turn[3]) {
    const uint32_t hand = kHands[side];
    // From the fingertip back, so that each axis is still where it was read.
    for (int i = 2; i >= 0; --i) {
        for (int j = i; j < 3; ++j) {
            nativelegs::Swing(joints + (hand + kChain[index][j + 1]) * 16, finger.axis[i],
                              turn[i], finger.joint[i + 1], finger.joint[i + 1]);
        }
    }
}

inline void Apply(float* joints, int side, int index, const Finger& finger, float share) {
    float turn[3];
    TurnsFor(finger, index, share, turn);
    ApplyTurns(joints, side, index, finger, turn);
}

// How far a point is from a line between two others.
inline float ToSegment(const float p[3], const float a[3], const float b[3]) {
    float ab[3], ap[3];
    for (int k = 0; k < 3; ++k) {
        ab[k] = b[k] - a[k];
        ap[k] = p[k] - a[k];
    }
    const float length = nativearms::Dot(ab, ab);
    const float t = length > 1.0e-6f
                        ? std::fmax(0.0f, std::fmin(1.0f, nativearms::Dot(ap, ab) / length))
                        : 0.0f;
    float d[3];
    for (int k = 0; k < 3; ++k) {
        d[k] = ap[k] - ab[k] * t;
    }
    return std::sqrt(nativearms::Dot(d, d));
}

// Smooths a finger's share. It gets out of things quickly, and goes back slowly.
class Ease {
public:
    float Update(float goal, float dt) {
        if (!std::isfinite(goal)) {
            goal = 0.0f;
        }
        if (!(dt > 0.0f) || dt > 0.5f) {
            return value_ = goal;
        }
        const float time = std::fabs(goal) > std::fabs(value_) ? 0.02f : 0.10f;
        value_ += (goal - value_) * (1.0f - std::exp(-dt / time));
        if (std::fabs(value_) < 0.001f && goal == 0.0f) {
            value_ = 0.0f;
        }
        return value_;
    }

private:
    float value_ = 0.0f;
};

}  // namespace tsv::fingers
