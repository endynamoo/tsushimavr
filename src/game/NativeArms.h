#pragma once

#include <cmath>
#include <cstdint>

// Arm IK on Jin's finished world-space skeleton. Pure math, tested offline in
// tests/native_arms_selftest.cpp.
//
// Joints are row-vector 4x4 matrices in game centimetres. Upper arm, forearm and
// hand are each moved as one rigid piece with every joint below them, so twist
// helpers, sleeves and fingers come along and no bone changes length.
//
// Measured on the live skeleton, build v1053.9.0623.1807 (2026-11-29):
// - Bones run along local +X on the left arm and -X on the right. The elbow hinge,
//   cross(upper, forearm), is local +Y of the upper arm and forearm on both sides.
// - Hands, from the finger chains: left fingers +X, palm +Y, thumb side -Z;
//   right fingers -X, palm -Y, thumb side +Z.
// - Each subtree is one contiguous block of joints.
namespace tsv::nativearms {

struct ArmJoints {
    uint32_t upper, forearm, hand, last;  // `last` ends all three subtrees
};
inline constexpr ArmJoints kArms[2] = {{499, 505, 513, 537}, {546, 553, 561, 585}};
inline constexpr float kUpperCm = 29.18f;
inline constexpr float kForearmCm = 24.08f;

struct HandTarget {
    float wrist[3];    // game cm, same space as the joints
    float fingers[3];  // unit vectors
    float thumb[3];
};

struct Basis {
    float row[3][3];
};

inline float Dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline void Cross(const float a[3], const float b[3], float out[3]) {
    const float x = a[1] * b[2] - a[2] * b[1];
    const float y = a[2] * b[0] - a[0] * b[2];
    const float z = a[0] * b[1] - a[1] * b[0];
    out[0] = x;
    out[1] = y;
    out[2] = z;
}

inline bool Normalize(float v[3]) {
    const float length = std::sqrt(Dot(v, v));
    if (!(length > 1.0e-5f) || !std::isfinite(length)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        v[i] /= length;
    }
    return true;
}

// Right-handed frame: row 0 along `axis`, row 1 as close to `hint` as possible.
inline bool MakeBasis(const float axis[3], const float hint[3], Basis* out) {
    for (int i = 0; i < 3; ++i) {
        out->row[0][i] = axis[i];
    }
    if (!Normalize(out->row[0])) {
        return false;
    }
    const float along = Dot(hint, out->row[0]);
    for (int i = 0; i < 3; ++i) {
        out->row[1][i] = hint[i] - out->row[0][i] * along;
    }
    if (!Normalize(out->row[1])) {
        return false;
    }
    Cross(out->row[0], out->row[1], out->row[2]);
    return true;
}

// Rotates v by the rotation that carries frame `from` onto frame `to`.
inline void Turn(const Basis& from, const Basis& to, const float v[3], float out[3]) {
    const float c[3] = {Dot(v, from.row[0]), Dot(v, from.row[1]), Dot(v, from.row[2])};
    for (int i = 0; i < 3; ++i) {
        out[i] = c[0] * to.row[0][i] + c[1] * to.row[1][i] + c[2] * to.row[2][i];
    }
}

// Moves joints [first, end) rigidly: rotate about fromPivot, then carry it to toPivot.
inline void MoveJoints(float* joints, uint32_t first, uint32_t end, const Basis& from,
                       const Basis& to, const float fromPivot[3], const float toPivot[3]) {
    for (uint32_t joint = first; joint < end; ++joint) {
        float* m = joints + joint * 16;
        for (int row = 0; row < 3; ++row) {
            Turn(from, to, m + row * 4, m + row * 4);
        }
        const float offset[3] = {m[12] - fromPivot[0], m[13] - fromPivot[1],
                                 m[14] - fromPivot[2]};
        float moved[3];
        Turn(from, to, offset, moved);
        for (int i = 0; i < 3; ++i) {
            m[12 + i] = toPivot[i] + moved[i];
        }
    }
}

// Wrist and hand directions from an OpenXR grip pose whose axes are already in game
// space. By the OpenXR definition -Z points from the little finger to the thumb and
// +X is the palm normal (out of the left palm, into the right one), so on both
// hands the fingers point along -Y. The grip origin is the centre of the closed
// hand; the wrist is behind it and on the back-of-hand side.
inline HandTarget TargetFromGrip(int side, const float gripPosition[3], const float gripX[3],
                                 const float gripY[3], const float gripZ[3], float palmLengthCm,
                                 float palmDepthCm) {
    HandTarget target{};
    for (int i = 0; i < 3; ++i) {
        target.fingers[i] = -gripY[i];
        target.thumb[i] = -gripZ[i];
        const float palm = side == 0 ? gripX[i] : -gripX[i];
        target.wrist[i] =
            gripPosition[i] - target.fingers[i] * palmLengthCm - palm * palmDepthCm;
    }
    return target;
}

// Poses one arm (0 left, 1 right) so the hand meets `target`; out of reach, it
// stretches toward it. `pole` is roughly where the elbow should point. Returns
// false, changing nothing, when the skeleton or the target is not usable.
inline bool PoseArm(float* joints, uint32_t count, int side, const HandTarget& target,
                    const float pole[3]) {
    const ArmJoints& arm = kArms[side];
    if (count <= arm.last) {
        return false;
    }
    const float* upper = joints + arm.upper * 16;
    const float* forearm = joints + arm.forearm * 16;
    const float* hand = joints + arm.hand * 16;

    // Work relative to the shoulder: world coordinates are too large for floats.
    float shoulder[3], elbow[3], wrist[3], upperDir[3], foreDir[3], reach[3];
    for (int i = 0; i < 3; ++i) {
        shoulder[i] = upper[12 + i];
        elbow[i] = forearm[12 + i];
        wrist[i] = hand[12 + i];
        upperDir[i] = elbow[i] - shoulder[i];
        foreDir[i] = wrist[i] - elbow[i];
        reach[i] = target.wrist[i] - shoulder[i];
    }
    const float l1 = std::sqrt(Dot(upperDir, upperDir));
    const float l2 = std::sqrt(Dot(foreDir, foreDir));
    if (!(std::fabs(l1 - kUpperCm) < 1.5f) || !(std::fabs(l2 - kForearmCm) < 1.5f)) {
        return false;  // not Jin's arm, or a skeleton that is being replaced
    }
    float distance = std::sqrt(Dot(reach, reach));
    if (!std::isfinite(distance) || distance > 200.0f || !Normalize(reach)) {
        return false;
    }

    // Never fully straight or folded, so the elbow plane stays defined.
    const float longest = (l1 + l2) * 0.995f;
    const float shortest = std::fabs(l1 - l2) + 4.0f;
    distance = distance > longest ? longest : (distance < shortest ? shortest : distance);

    // Elbow direction: the pole, made perpendicular to the reach. If they line up,
    // keep the elbow on the side it is on now, then fall back to the hinge axis.
    float bend[3];
    bool haveBend = false;
    const float* hints[3] = {pole, upperDir, upper + 4};
    for (int h = 0; h < 3 && !haveBend; ++h) {
        const float along = Dot(hints[h], reach);
        for (int i = 0; i < 3; ++i) {
            bend[i] = hints[h][i] - reach[i] * along;
        }
        haveBend = Dot(bend, bend) > 1.0e-4f * Dot(hints[h], hints[h]) && Normalize(bend);
    }
    if (!haveBend) {
        return false;
    }

    const float alongReach = (l1 * l1 - l2 * l2 + distance * distance) / (2.0f * distance);
    const float outward = std::sqrt(std::fmax(0.0f, l1 * l1 - alongReach * alongReach));
    float newElbow[3], newWrist[3], newUpperDir[3], newForeDir[3], hinge[3];
    for (int i = 0; i < 3; ++i) {
        newUpperDir[i] = reach[i] * alongReach + bend[i] * outward;
        newForeDir[i] = reach[i] * distance - newUpperDir[i];
        newElbow[i] = shoulder[i] + newUpperDir[i];
        newWrist[i] = shoulder[i] + reach[i] * distance;
    }
    Cross(newUpperDir, newForeDir, hinge);

    // Old frames from the measured axes, new frames from the solve.
    const float sign = side == 0 ? 1.0f : -1.0f;  // fingers +X left, -X right
    float handFingers[3], handThumb[3];
    for (int i = 0; i < 3; ++i) {
        handFingers[i] = sign * hand[i];
        handThumb[i] = -sign * hand[8 + i];
    }
    Basis upperFrom, upperTo, foreFrom, foreTo, handFrom, handTo;
    if (!MakeBasis(upperDir, upper + 4, &upperFrom) || !MakeBasis(newUpperDir, hinge, &upperTo) ||
        !MakeBasis(foreDir, forearm + 4, &foreFrom) || !MakeBasis(newForeDir, hinge, &foreTo) ||
        !MakeBasis(handFingers, handThumb, &handFrom) ||
        !MakeBasis(target.fingers, target.thumb, &handTo)) {
        return false;
    }

    // The three blocks do not overlap, so each joint is moved exactly once.
    MoveJoints(joints, arm.upper, arm.forearm, upperFrom, upperTo, shoulder, shoulder);
    MoveJoints(joints, arm.forearm, arm.hand, foreFrom, foreTo, elbow, newElbow);
    MoveJoints(joints, arm.hand, arm.last + 1, handFrom, handTo, wrist, newWrist);
    return true;
}

}  // namespace tsv::nativearms
