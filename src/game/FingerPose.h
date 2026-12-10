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
#include <initializer_list>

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
// How far each joint bends back past straight (rad), as it does in a hand that presses on
// something. An open hand is nearly straight: without this, it had nowhere to go.
inline constexpr float kMostBack[2][3] = {{1.05f, 0.0f, 0.21f},  // a finger: 60, 0 and 12 deg
                                          {0.17f, 0.10f, 0.17f}};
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

// `share` from -1 (bent back) through 0 (as it is) to 1 (closed).
inline void TurnsFor(const Finger& finger, int index, float share, float out[3]) {
    for (int i = 0; i < 3; ++i) {
        const float most = kMostBend[index == kThumb ? 1 : 0][i];
        const float back = kMostBack[index == kThumb ? 1 : 0][i];
        out[i] = share < 0.0f ? share * std::fmax(0.0f, finger.bend[i] + back)
                              : share * std::fmax(0.0f, most - finger.bend[i]);
    }
}

// The same, with a share of its own for the last joint.
inline void TurnsFor(const Finger& finger, int index, float share, float tip, float out[3]) {
    float last[3];
    TurnsFor(finger, index, share, out);
    TurnsFor(finger, index, tip, last);
    out[2] = last[2];
}

// How far the nearest point is from anything. `distance(point)` is below 0 inside it.
template <typename Distance>
float GapOf(const Finger& finger, const float turn[3], Distance distance) {
    float points[kPoints][3];
    Points(finger, turn, points);
    float least = 1.0e9f;
    for (const float* point : points) {
        least = std::fmin(least, distance(point) - kRadius);
    }
    return least;
}

template <typename Distance>
float Gap(const Finger& finger, int index, float share, Distance distance) {
    float turn[3];
    TurnsFor(finger, index, share, turn);
    return GapOf(finger, turn, distance);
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

// Fingers react from this far away (cm). They used to move only once they were in
// something, which the player found too late.
inline constexpr float kSoon = 2.0f;

// How far a finger should be from what it would be `gap` from: the same from kSoon on, and
// then smoothly less, down to touching it.
inline float WantedGap(float gap) {
    if (!(gap < kSoon)) {
        return gap;
    }
    return gap > -kSoon ? (gap + kSoon) * (gap + kSoon) / (4.0f * kSoon) : 0.0f;
}

// The smallest change that keeps a finger `want` from things: 0 if it already is. If
// nothing does, the one that comes nearest. `last` is what it gave before: it changes
// between bending and straightening only when the other is clearly better, so that it
// does not flicker.
template <typename Distance>
float Solve(const Finger& finger, int index, float last, float want, Distance distance) {
    const float now = Gap(finger, index, 0.0f, distance);
    if (!(now < want)) {  // not a number, too
        return 0.0f;
    }
    float best = 0.0f, bestCost = 1.0e9f, most = 0.0f, mostGap = now;
    for (const float way : {-1.0f, 1.0f}) {
        const bool same = last * way > 0.0f;
        float far_ = 0.0f, farGap = now;  // the best that this way can do
        for (int i = 1; i <= kSteps; ++i) {
            const float share = way * static_cast<float>(i) / kSteps;
            const float gap = Gap(finger, index, share, distance);
            if (gap >= want) {
                float in = way * static_cast<float>(i - 1) / kSteps, out = share;
                for (int k = 0; k < 8; ++k) {
                    const float middle = 0.5f * (in + out);
                    (Gap(finger, index, middle, distance) >= want ? out : in) = middle;
                }
                const float cost = std::fabs(out) - (same ? 0.25f : 0.0f);
                if (cost < bestCost) {
                    bestCost = cost;
                    best = out;
                }
                break;
            }
            if (gap > farGap + 0.001f) {
                farGap = gap;
                far_ = share;
            }
        }
        const float worth = farGap + (same ? 0.3f : 0.0f);
        if (far_ != 0.0f && worth > mostGap) {
            mostGap = worth;
            most = far_;
        }
    }
    return bestCost < 1.0e8f ? best : most;
}

// Like Avoid, but it starts at kSoon.
template <typename Distance>
float React(const Finger& finger, int index, float last, Distance distance) {
    const float now = Gap(finger, index, 0.0f, distance);
    return now < kSoon ? Solve(finger, index, last, WantedGap(now), distance) : 0.0f;
}

// A finger gets ready for a surface from this far away (cm, for the hand and not the
// finger). 2 cm for the finger was too late: at 1 m/s, that is 0.02 s.
inline constexpr float kReady = 20.0f;
// The last joint has its own. The player wanted 20 for it first, and then for all of them.
inline constexpr float kReadyTip = 20.0f;

// How far it has got ready: 0 from `range` on, and 1 once the hand is there.
inline float Readiness(float clear, float range) {
    const float u = std::fmax(0.0f, std::fmin(1.0f, clear / range));
    return 1.0f - u * u * (3.0f - 2.0f * u);
}

// The change for surfaces. `clear` is how much closer the hand can still get to them before
// it stops. `there(point)` is the distance to them once it has, and `now(point)` is the
// distance now. The finger is already as it has to be when the hand gets there, so it does
// not snap, and does not stay away from what it touches either. `tip` gets the share for
// its last joint, which is ahead of the rest, unless that would put it in something.
template <typename There, typename Now>
float Prepare(const Finger& finger, int index, float last, float clear, There there, Now now,
              float* tip) {
    float share = 0.0f;
    *tip = 0.0f;
    if (clear < kReadyTip) {  // not NAN
        const float touching = Solve(finger, index, last, 0.0f, there);
        share = touching * Readiness(clear, kReady);
        *tip = touching * Readiness(clear, kReadyTip);
    }
    // Whatever the hand does, it is not in them now, if it can be helped.
    if (Gap(finger, index, share, now) < 0.0f) {
        const float out = Solve(finger, index, share != 0.0f ? share : last, 0.0f, now);
        share = out * share >= 0.0f && std::fabs(out) < std::fabs(share) ? share : out;
        *tip = share;
    }
    float turn[3];
    TurnsFor(finger, index, share, *tip, turn);
    if (GapOf(finger, turn, now) < std::fmin(0.0f, Gap(finger, index, share, now))) {
        *tip = share;
    }
    return share;
}

// How far a point is from the part of a surface round `at`. `out` points out of it. Beyond
// kPatch to the side, it is as if the surface bent away: a post is not an endless wall.
inline constexpr float kPatch = 3.0f;  // cm

inline float ToPatch(const float p[3], const float at[3], const float out[3]) {
    const float to[3] = {p[0] - at[0], p[1] - at[1], p[2] - at[2]};
    const float high = nativearms::Dot(to, out);
    const float flat = std::sqrt(std::fmax(0.0f, nativearms::Dot(to, to) - high * high));
    return high + std::fmax(0.0f, flat - kPatch);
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

// A closed fist (the owner, 2026-12-06: "close your hands if you grip and hold the trigger
// with no weapons in either hand"): each finger near its most bend (kMostBend), the little
// finger the most; the thumb folded over the index and middle.
inline constexpr float kFist[kFingers][3] = {
    {76.0f * kDegree, 92.0f * kDegree, 58.0f * kDegree},
    {78.0f * kDegree, 94.0f * kDegree, 60.0f * kDegree},
    {80.0f * kDegree, 95.0f * kDegree, 61.0f * kDegree},
    {80.0f * kDegree, 96.0f * kDegree, 62.0f * kDegree},
    {26.0f * kDegree, 32.0f * kDegree, 38.0f * kDegree}};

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

// The game's own fingers in each grip of the anchors, from the same recording as those
// (2026-12-01): how far each joint is bent, in degrees.
// kLeftBlade: the left hand pinching the blade's back to wipe it (BladeWipe.h). Not measured:
// the game has no such grip. The fingers curl over a blade about 0.8 cm thick, and the thumb
// lies on the far flat; its base is the game's own.
// kRightArrow and kRightDraw: the right hand with an arrow (ArrowHand.h; the owner after bout
// 200: "the hand pose for the grabbed arrow could be much better"). Not measured: the game's
// own arrow hand had the index straight along the shaft and the arrow through the glove.
//   kRightArrow  a free arrow, from the quiver to the nock: the shaft pinched near its nock
//                between the thumb and the side of the index's middle bone, the other
//                fingers loosely curled, more toward the little finger
//   kRightDraw   nocked and drawing: the index and middle fingers hooked on the string round
//                the nock (their first joints nearly straight, so the back of the hand is
//                flat and the knuckles lie along the arrow; the middle joints bent, the last
//                ones holding the string), the ring and little fingers curled out of the way,
//                the thumb relaxed. A Japanese draw (the thumb under the string, the index and
//                middle fingers over it) would need the right thumb's base, which was closer
//                to the game's without a swing of its own (kRightHilt)
enum Grips {
    kRightHilt,
    kLeftHilt,
    kLeftScabbard,
    kLeftBlade,
    kRightArrow,
    kRightDraw,
    kLeftSheath,
    kRightSheath,
    kGripCount
};
struct GripPose {
    int side;
    float bend[kFingers][3];
    // A thumb also swings at its base, which a bend cannot do. This is the way that its
    // first bone points, and its hinge, in the hand's space. With bends alone, the tip was
    // 3.5 cm off on the hilt and 1.5 on the scabbard, and now 0.7 and 0.3. The right one
    // was closer without this (0.5 cm, and 0.9 with it).
    bool base;
    float along[3];
    float hinge[3];
};
inline constexpr GripPose kGripPoses[kGripCount] = {
    {1, {{41, 46, 86}, {63, 81, 40}, {70, 71, 35}, {80, 57, 33}, {18, 34, 37}},
     false, {0, 0, 0}, {0, 0, 0}},
    {0, {{61, 61, 50}, {74, 51, 51}, {82, 40, 51}, {79, 17, 59}, {16, 52, 60}},
     true, {0.789f, 0.570f, -0.230f}, {0.614f, -0.721f, 0.322f}},
    // The scabbard is 2.4 cm deeper in the palm than in the recording, which puts the four
    // fingers within 0.5 cm of it. The thumb is in kThumbPoses.
    {0, {{23, 50, 55}, {31, 69, 33}, {34, 59, 33}, {42, 31, 24}, {0, 0, 0}},
     true, {0, 0, 0}, {0, 0, 0}},
    {0, {{30, 45, 30}, {35, 50, 30}, {40, 55, 35}, {45, 55, 40}, {10, 25, 30}},
     false, {0, 0, 0}, {0, 0, 0}},
    {1, {{35, 65, 30}, {45, 70, 35}, {55, 75, 35}, {65, 75, 35}, {25, 20, 15}},
     false, {0, 0, 0}, {0, 0, 0}},
    {1, {{15, 85, 55}, {15, 90, 55}, {45, 85, 45}, {60, 85, 45}, {10, 10, 10}},
     false, {0, 0, 0}, {0, 0, 0}},
    // kLeftSheath and kRightSheath: either hand round the tanto's sheath, up under its guard.
    // It is held where that hand holds the katana's hilt (ScabbardDef.h GripKind::LikeHilt,
    // bout 240), so its fingers close as on the hilt: kLeftHilt's and kRightHilt's, measured.
    // (Bout 230's guess, a scabbard grip closed further, wrapped nothing on the squared grip.)
    {0, {{61, 61, 50}, {74, 51, 51}, {82, 40, 51}, {79, 17, 59}, {16, 52, 60}},
     true, {0.789f, 0.570f, -0.230f}, {0.614f, -0.721f, 0.322f}},
    {1, {{41, 46, 86}, {63, 81, 40}, {70, 71, 35}, {80, 57, 33}, {18, 34, 37}},
     false, {0, 0, 0}, {0, 0, 0}}};

// The thumb on the scabbard: wrapped round it (73 degrees), ready to push, and flat with
// its tip beside the guard, as it pushes that up. The recorded thumb is near the flat one.
// They were searched for (2026-12-01): none is in the scabbard, 5 cm thick. It
// goes from one to the next, as straight from wrapped to flat it would be 0.7 cm in it.
struct ThumbPose {
    float bend[2];  // degrees, its last two joints. The base has its whole direction.
    float along[3];
    float hinge[3];
};
inline constexpr ThumbPose kThumbPoses[3] = {
    {{20, 40}, {0.731f, 0.564f, -0.385f}, {0.628f, -0.776f, 0.055f}},
    {{40, 50}, {0.425f, 0.043f, -0.904f}, {0.418f, -0.896f, 0.153f}},
    {{-10, -10}, {0.827f, 0.104f, -0.553f}, {0.261f, -0.942f, 0.213f}}};

// `level` is 0 (wrapped), 1 (ready) to 2 (flat).
inline void ScabbardThumb(float level, GripPose* pose) {
    const float at = level > 0.0f ? std::fmin(2.0f, level) : 0.0f;  // not NAN
    const int from = at >= 1.0f ? 1 : 0;
    const float u = at - static_cast<float>(from);
    const ThumbPose& a = kThumbPoses[from];
    const ThumbPose& b = kThumbPoses[from + 1];
    for (int k = 0; k < 3; ++k) {  // these are turned square again when they are used
        pose->along[k] = a.along[k] * (1.0f - u) + b.along[k] * u;
        pose->hinge[k] = a.hinge[k] * (1.0f - u) + b.hinge[k] * u;
    }
    nativearms::Normalize(pose->along);
    nativearms::Normalize(pose->hinge);
    for (int k = 0; k < 2; ++k) {
        pose->bend[kThumb][k + 1] = a.bend[k] * (1.0f - u) + b.bend[k] * u;
    }
}

// Where the thumb should be. A guard that it holds up (`up`, 0 to 1) has it at least
// ready, and as flat as that is up. Otherwise a click (`clicked`) is flat, and only
// resting on the stick (`touched`) is ready.
inline float ThumbGoal(bool sliding, float up, bool clicked, bool touched) {
    if (up > 0.0f) {  // not NAN
        return 1.0f + std::fmin(1.0f, up);
    }
    return clicked && !sliding ? 2.0f : clicked || touched ? 1.0f : 0.0f;
}

// Quick enough for a kick, and it never skips the ready pose.
class ThumbEase {
public:
    static constexpr float kTime = 0.04f;  // s
    static constexpr float kMost = 25.0f;  // poses a second

    float Update(float goal, float dt) {
        if (std::isfinite(goal) && dt >= 0.0f && dt <= 0.5f) {
            const float by = (goal - value_) * (1.0f - std::exp(-dt / kTime));
            const float most = kMost * dt;
            value_ += std::fmax(-most, std::fmin(most, by));
        }
        return value_;
    }

private:
    float value_ = 0.0f;
};

// Poses a hand's fingers: the game's pose, the open hand (`open`, 0 to 1), and each grip
// (`grip`, 0 to 1). The grips come before the open hand. Those of the other hand are
// left out. Changes nothing with all of them at 0, and returns whether it changed any.
// `thumb` is for the scabbard (see ScabbardThumb). `fist` (0 to 1) closes the hand into a
// fist (kFist), under the grips and over the open hand. `pointing`: the index finger and the
// thumb stay as they were, open (the grip alone, the owner, 2026-12-06: "the index finger is
// pointed out and the thumb pointed up ... in their previous state").
inline constexpr bool kPointing[kFingers] = {true, false, false, false, true};

// Interlocked fingers (TwoHand.h Interlocks: both hands on the tanto's short handle, the owner,
// bout 230: "One hand's fingers sit on a sine phase and the other's on a cosine phase"): each of
// the four fingers' first joint bends kInterlockDeg times sin (the real hand) or cos (the second
// hand) of a quarter turn a finger, so that where one hand's finger tucks in or lifts out the
// other's lies as it was, and the two slot between each other instead of overlapping.
inline constexpr float kInterlockDeg = 12.0f;
inline float InterlockBend(bool second, int finger) {
    if (finger < 0 || finger >= kThumb) {
        return 0.0f;
    }
    const float a = 1.5707963f * static_cast<float>(finger);
    const float wave = second ? std::cos(a) : std::sin(a);
    return kInterlockDeg * (std::fabs(wave) < 1.0e-6f ? 0.0f : wave);
}

// The pinch (DualWield.h: the tanto snatched into the fist that holds the katana, one blade up
// and one down). The owner, 2026-12-10: "pinch the tanto with the trigger needs help with the
// hand pose when the blade floats in. The blade should be held by the index and second finger, or
// the ring and pinky finger, depending on which way it's grabbed." By the tanto's grip as the
// weapon system decided it (Weapon.h DecideGrip; the pinch takes the other grip from the
// katana's): FORWARD, its blade up out of the top of the fist, between the index and the middle
// finger; REVERSE, its blade down out of the bottom, between the ring and the little finger. The
// pair's outer finger lifts over the blade (its first joint kPinchLiftDeg less bent) and the inner
// one tucks under it (kPinchTuckDeg more), the others as on the hilt; eased in with the blade's
// turn into the hand (0 on its way, 1 in the fist). Added where the interlock is (PoseHand).
enum class PinchPair : uint8_t { IndexMiddle, RingLittle };
inline PinchPair PinchPairFor(bool tantoReverse) {
    return tantoReverse ? PinchPair::RingLittle : PinchPair::IndexMiddle;
}
inline const char* PinchPairName(PinchPair p) {
    return p == PinchPair::RingLittle ? "the ring and little fingers" : "the index and middle fingers";
}
inline constexpr float kPinchLiftDeg = 22.0f;
inline constexpr float kPinchTuckDeg = 10.0f;
inline constexpr int kIndex = 0, kMiddle = 1, kRing = 2, kLittle = 3;
// Degrees on `finger`'s first joint (+ closes), at `share` of the way in.
inline float PinchBend(PinchPair pair, int finger, float share) {
    const float s = share > 0.0f ? std::fmin(1.0f, share) : 0.0f;  // not NAN
    const int lifts = pair == PinchPair::IndexMiddle ? kIndex : kLittle;
    const int tucks = pair == PinchPair::IndexMiddle ? kMiddle : kRing;
    return finger == lifts ? -kPinchLiftDeg * s : finger == tucks ? kPinchTuckDeg * s : 0.0f;
}

// `interlock` (degrees a finger, its first joint; null: none) is added under the grips.
inline bool PoseHand(float* joints, int side, float open, const float grip[kGripCount],
                     float thumb = 0.0f, float fist = 0.0f, bool pointing = false,
                     const float* interlock = nullptr) {
    GripPose poses[kGripCount];
    std::memcpy(poses, kGripPoses, sizeof(poses));
    ScabbardThumb(thumb, &poses[kLeftScabbard]);
    float share[kGripCount] = {}, all = 0.0f, based = 0.0f;
    for (int g = 0; g < kGripCount; ++g) {
        if (poses[g].side == side && grip[g] > 0.0f) {  // not NAN
            share[g] = std::fmin(1.0f, grip[g]);
            all += share[g];
        }
    }
    for (float& one : share) {
        one /= std::fmax(1.0f, all);
    }
    all = std::fmin(1.0f, all);
    const float fisted = (fist > 0.0f ? std::fmin(1.0f, fist) : 0.0f) * (1.0f - all);
    const float opened =
        (open > 0.0f ? std::fmin(1.0f, open) : 0.0f) * (1.0f - all) * (1.0f - fisted);
    if (!(all > 0.0f) && !(opened > 0.0f) && !(fisted > 0.0f)) {
        return false;
    }
    bool changed = false;
    for (int i = 0; i < kFingers; ++i) {
        Finger finger;
        if (!Read(joints, side, i, &finger)) {
            continue;
        }
        float turn[3];
        for (int k = 0; k < 3; ++k) {
            const bool stays = pointing && kPointing[i];
            turn[k] = (kOpen[i][k] - finger.bend[k]) * (opened + (stays ? fisted : 0.0f)) +
                      (kFist[i][k] - finger.bend[k]) * (stays ? 0.0f : fisted);
            for (int g = 0; g < kGripCount; ++g) {
                if (i != kThumb || k > 0 || !poses[g].base) {
                    turn[k] += (poses[g].bend[i][k] * kDegree - finger.bend[k]) * share[g];
                }
            }
            if (interlock && k == 0 && i != kThumb && std::isfinite(interlock[i])) {
                turn[k] += interlock[i] * kDegree * all;
            }
        }
        ApplyTurns(joints, side, i, finger, turn);
        changed = true;
    }
    // The base of the thumb, with the rest of it.
    for (int g = 0; g < kGripCount; ++g) {
        based += poses[g].base ? share[g] : 0.0f;
    }
    if (!(based > 0.0f)) {
        return changed;
    }
    const float* hand = joints + kHands[side] * 16;
    float* first = joints + (kHands[side] + kChain[kThumb][1]) * 16;
    const float* second = joints + (kHands[side] + kChain[kThumb][2]) * 16;
    float along[3], hinge[3], toAlong[3], toHinge[3];
    for (int k = 0; k < 3; ++k) {
        along[k] = second[12 + k] - first[12 + k];
        hinge[k] = first[4 + k];
    }
    if (!nativearms::Normalize(along)) {
        return changed;
    }
    for (int k = 0; k < 3; ++k) {
        toAlong[k] = along[k] * (1.0f - based);
        toHinge[k] = hinge[k] * (1.0f - based);
        for (int g = 0; g < kGripCount; ++g) {
            for (int row = 0; row < 3 && poses[g].base; ++row) {
                toAlong[k] += poses[g].along[row] * hand[row * 4 + k] * share[g];
                toHinge[k] += poses[g].hinge[row] * hand[row * 4 + k] * share[g];
            }
        }
    }
    nativearms::Basis from, to;
    if (!nativearms::MakeBasis(along, hinge, &from) ||
        !nativearms::MakeBasis(toAlong, toHinge, &to)) {
        return changed;  // opposite ways meet at nothing: the bends alone, for an image
    }
    const float pivot[3] = {first[12], first[13], first[14]};
    for (int i = 1; i < 4; ++i) {
        float* m = joints + (kHands[side] + kChain[kThumb][i]) * 16;
        const float offset[3] = {m[12] - pivot[0], m[13] - pivot[1], m[14] - pivot[2]};
        float turned[4][3];
        for (int row = 0; row < 3; ++row) {
            nativearms::Turn(from, to, m + row * 4, turned[row]);
        }
        nativearms::Turn(from, to, offset, turned[3]);
        for (int k = 0; k < 3; ++k) {
            for (int row = 0; row < 3; ++row) {
                m[row * 4 + k] = turned[row][k];
            }
            m[12 + k] = pivot[k] + turned[3][k];
        }
    }
    return changed;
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
        const float time = std::fabs(goal) > std::fabs(value_) ? 0.03f : 0.18f;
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
