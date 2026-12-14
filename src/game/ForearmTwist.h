#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/NativeArms.h"

// forearm-twist (2026-12-14, the owner: "The VRIK wrists need math to rotate the forearms
// passively so the wrist doesn't get twisted. Right now it twists like a lollipop at 180-ish
// degrees"). Pure math, tested offline in tests/forearm_twist_selftest.cpp.
//
// PoseArm (NativeArms.h) moves the forearm block (505..512 left, 553..560 right) rigidly with
// the forearm bone and the hand block with the controller, so all of the hand's roll about the
// forearm landed at the wrist: the skin between the last forearm joint and the hand wrapped
// like a sweet wrapper. This spreads that roll along the arm, as the radius rolls over the ulna.
//
// The rig (hero_runtime.glb, skin 0, the live 655-joint palette order; names are anonymous):
// - skinned on the upper arm: 500 (at the shoulder), 501, 502, 503 (a chain at 25/50/75% of
//   the upper arm); on the forearm: 505 (the elbow), 508, 509, 510 (a chain at 25/50/75% of the
//   forearm); the hand: 513. 499, 504, 506, 507, 511, 512 carry no skin. Right side: +47/+48.
// - in the bind pose every one of these has the same orientation as its bone (identity local
//   rotations), and the live skeleton agrees: an animated hand's axes lie within a few degrees
//   of its forearm's (tests/native_arms_selftest.cpp kSamples). So "no twist" is the hand's
//   frame equal to the forearm's, and the twist is measured absolutely each frame, never as a
//   change from the animation (PoseArm can run twice on one skeleton; this stays the same).
//
// The twist profile is linear along the whole arm, from 0 at the shoulder to the hand's full
// twist: the upper-arm chain takes a small share (`upperShare`, the elbow bone rolls by it so
// there is no step at the elbow), the forearm chain the rest at its 25/50/75% places, and the
// wrist the last quarter of the forearm's share, clamped to `wristMax`: the usual way rigs drive
// skinned twist bones. The twist itself comes from the swing-twist decomposition of a
// quaternion (public source: P. Dobrowolski, "Swing-twist decomposition in Clifford algebra",
// 2015, arXiv:1506.05481).
namespace tsv::forearmtwist {

inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kDeg = kPi / 180.0f;

struct TwistJoints {
    uint32_t upperChain[3];  // along the upper arm, shoulder to elbow
    uint32_t foreChain[3];   // along the forearm, elbow to wrist
    uint32_t foreRigid[5];   // the rest of the forearm block: the bone and unskinned helpers
};
inline constexpr TwistJoints kTwist[2] = {
    {{501, 502, 503}, {508, 509, 510}, {505, 506, 507, 511, 512}},
    {{548, 549, 550}, {556, 557, 558}, {553, 554, 555, 559, 560}},
};
// Where each chain joint sits along its bone (GLB rest offsets: 7.3/14.5/21.8 of 29.2 cm and
// 6.0/12.0/18.0 of 24.1 cm).
inline constexpr float kAlong[3] = {0.25f, 0.5f, 0.75f};

struct Settings {
    float upperShare = 0.10f;          // of the hand's twist, rolled into the upper arm
    float forearmMax = 160.0f * kDeg;  // most the forearm takes; past it the upper arm does
    float wristMax = 85.0f * kDeg;     // most twist left at the wrist itself
    float totalMax = 200.0f * kDeg;    // unwrapped beyond this, it takes the other way round
};

// Radians, signed about the elbow-to-wrist axis.
struct Split {
    float total = 0.0f;    // the hand's twist relative to the forearm bone, unwrapped
    float upper = 0.0f;    // at the elbow: the upper arm's share (and the elbow bone's roll)
    float forearm = 0.0f;  // from the elbow to the last forearm joint
    float wrist = 0.0f;    // from the last forearm joint to the hand
    float chain[3]{};      // each forearm chain joint's roll from the solved forearm bone
};

// The twist last used, per arm, for unwrapping across +-180 degrees.
struct Memory {
    bool valid = false;
    float twist = 0.0f;
    uint64_t tick = 0;
};
inline constexpr uint64_t kStaleMs = 500;  // older than this, the hand starts afresh

// Unit rows (local X, Y, Z in world) of a joint's 4x4. False if degenerate.
inline bool Rows(const float* m, float rows[3][3]) {
    for (int r = 0; r < 3; ++r) {
        for (int i = 0; i < 3; ++i) {
            rows[r][i] = m[r * 4 + i];
        }
        if (!nativearms::Normalize(rows[r])) {
            return false;
        }
    }
    return true;
}

// Twist about `axis` (unit) of the rotation that carries frame `from` onto frame `to` (rows are
// the frames' axes in world), by swing-twist decomposition. In [-pi, pi].
inline float TwistAbout(const float from[3][3], const float to[3][3], const float axis[3]) {
    // R v = sum_k to_k (from_k . v), as a column-vector matrix.
    float r[3][3];
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            r[i][j] = to[0][i] * from[0][j] + to[1][i] * from[1][j] + to[2][i] * from[2][j];
        }
    }
    // Quaternion (x, y, z, w) of R; only its direction matters below.
    float q[4];
    const float trace = r[0][0] + r[1][1] + r[2][2];
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        q[3] = 0.25f * s;
        q[0] = (r[2][1] - r[1][2]) / s;
        q[1] = (r[0][2] - r[2][0]) / s;
        q[2] = (r[1][0] - r[0][1]) / s;
    } else if (r[0][0] > r[1][1] && r[0][0] > r[2][2]) {
        const float s = std::sqrt(std::fmax(1.0f + r[0][0] - r[1][1] - r[2][2], 1.0e-12f)) * 2.0f;
        q[3] = (r[2][1] - r[1][2]) / s;
        q[0] = 0.25f * s;
        q[1] = (r[0][1] + r[1][0]) / s;
        q[2] = (r[0][2] + r[2][0]) / s;
    } else if (r[1][1] > r[2][2]) {
        const float s = std::sqrt(std::fmax(1.0f + r[1][1] - r[0][0] - r[2][2], 1.0e-12f)) * 2.0f;
        q[3] = (r[0][2] - r[2][0]) / s;
        q[0] = (r[0][1] + r[1][0]) / s;
        q[1] = 0.25f * s;
        q[2] = (r[1][2] + r[2][1]) / s;
    } else {
        const float s = std::sqrt(std::fmax(1.0f + r[2][2] - r[0][0] - r[1][1], 1.0e-12f)) * 2.0f;
        q[3] = (r[1][0] - r[0][1]) / s;
        q[0] = (r[0][2] + r[2][0]) / s;
        q[1] = (r[1][2] + r[2][1]) / s;
        q[2] = 0.25f * s;
    }
    // Twist: the part of q about the axis. q and -q are one rotation; w >= 0 keeps the angle in
    // [-pi, pi].
    float along = q[0] * axis[0] + q[1] * axis[1] + q[2] * axis[2];
    float w = q[3];
    if (w < 0.0f) {
        along = -along;
        w = -w;
    }
    if (!(std::fabs(along) + w > 1.0e-6f)) {
        return 0.0f;  // a swing of exactly 180 degrees: no twist can be told
    }
    return 2.0f * std::atan2(along, w);
}

// Continues the last twist through +-180 degrees (no flip as the hand passes palm-up to
// palm-down), never past `totalMax`; afresh after `kStaleMs` without a pose.
inline float Unwrap(float raw, uint64_t now, Memory* memory, float totalMax) {
    if (!std::isfinite(raw)) {
        return memory && memory->valid ? memory->twist : 0.0f;
    }
    float twist = raw;
    if (memory && memory->valid && now - memory->tick <= kStaleMs) {
        twist = memory->twist + std::remainder(raw - memory->twist, 2.0f * kPi);
        if (twist > totalMax) {
            twist -= 2.0f * kPi;
        } else if (twist < -totalMax) {
            twist += 2.0f * kPi;
        }
    }
    if (memory) {
        memory->valid = true;
        memory->twist = twist;
        memory->tick = now;
    }
    return twist;
}

// Spreads `total` along the arm (see the top of this file).
inline Split Distribute(float total, const Settings& s) {
    Split out;
    out.total = std::isfinite(total) ? total : 0.0f;
    float upper = out.total * s.upperShare;
    float fore = out.total - upper;  // from the elbow to the hand
    if (std::fabs(fore) > s.forearmMax) {
        const float kept = std::copysign(s.forearmMax, fore);
        upper += fore - kept;
        fore = kept;
    }
    for (int k = 0; k < 3; ++k) {
        out.chain[k] = upper + kAlong[k] * fore;
    }
    float wrist = out.total - out.chain[2];
    if (std::fabs(wrist) > s.wristMax) {
        // Move the excess onto the chain, in proportion to each joint's place.
        const float excess = wrist - std::copysign(s.wristMax, wrist);
        for (int k = 0; k < 3; ++k) {
            out.chain[k] += excess * kAlong[k] / kAlong[2];
        }
        wrist = out.total - out.chain[2];
    }
    out.upper = upper;
    out.forearm = out.chain[2] - upper;
    out.wrist = wrist;
    return out;
}

// Rodrigues: v turned by `angle` about the unit `axis`.
inline void RollVector(const float v[3], const float axis[3], float c, float s, float out[3]) {
    float across[3];
    nativearms::Cross(axis, v, across);
    const float along = nativearms::Dot(axis, v) * (1.0f - c);
    for (int i = 0; i < 3; ++i) {
        out[i] = v[i] * c + across[i] * s + axis[i] * along;
    }
}

// Sets the rotation rows of `dst` to those of `src` rolled by `angle` about `axis`; the
// position of `dst` stays (each chain joint lies on its bone's axis).
inline void SetRolled(float* dst, const float* src, const float axis[3], float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    float rows[3][3];
    for (int r = 0; r < 3; ++r) {
        RollVector(src + r * 4, axis, c, s, rows[r]);
    }
    for (int r = 0; r < 3; ++r) {
        for (int i = 0; i < 3; ++i) {
            dst[r * 4 + i] = rows[r][i];
        }
    }
}

// Rolls a joint's rows and its position about the line through `pivot` along `axis`.
inline void RollJoint(float* m, const float axis[3], const float pivot[3], float angle) {
    SetRolled(m, m, axis, angle);
    const float c = std::cos(angle), s = std::sin(angle);
    const float offset[3] = {m[12] - pivot[0], m[13] - pivot[1], m[14] - pivot[2]};
    float moved[3];
    RollVector(offset, axis, c, s, moved);
    for (int i = 0; i < 3; ++i) {
        m[12 + i] = pivot[i] + moved[i];
    }
}

// Run right after PoseArm on the same arm: measures the hand's twist against the solved
// forearm and spreads it. The hand block is never touched, so the hand stays exactly on the
// controller. `memory` may be null (no unwrapping). False, changing nothing, when the
// skeleton is not usable.
inline bool Apply(float* joints, uint32_t count, int side, const Settings& settings,
                  Memory* memory, uint64_t now, Split* out) {
    if (side < 0 || side > 1) {
        return false;
    }
    const nativearms::ArmJoints& arm = nativearms::kArms[side];
    const TwistJoints& tj = kTwist[side];
    if (count <= arm.last) {
        return false;
    }
    float* upper = joints + arm.upper * 16;
    float* fore = joints + arm.forearm * 16;
    const float* hand = joints + arm.hand * 16;
    float foreRows[3][3], handRows[3][3];
    float axisF[3], axisU[3];
    for (int i = 0; i < 3; ++i) {
        axisF[i] = hand[12 + i] - fore[12 + i];
        axisU[i] = fore[12 + i] - upper[12 + i];
    }
    if (!nativearms::Normalize(axisF) || !nativearms::Normalize(axisU) ||
        !Rows(fore, foreRows) || !Rows(hand, handRows)) {
        return false;
    }
    const float raw = TwistAbout(foreRows, handRows, axisF);
    if (!std::isfinite(raw)) {
        return false;
    }
    const Split split = Distribute(Unwrap(raw, now, memory, settings.totalMax), settings);

    // The solved bones, before anything rolls.
    float upperM[16], foreM[16];
    std::memcpy(upperM, upper, sizeof(upperM));
    std::memcpy(foreM, fore, sizeof(foreM));

    for (int k = 0; k < 3; ++k) {
        SetRolled(joints + tj.upperChain[k] * 16, upperM, axisU, kAlong[k] * split.upper);
        SetRolled(joints + tj.foreChain[k] * 16, foreM, axisF, split.chain[k]);
    }
    const float pivot[3] = {foreM[12], foreM[13], foreM[14]};
    for (uint32_t joint : tj.foreRigid) {
        RollJoint(joints + joint * 16, axisF, pivot, split.upper);
    }
    if (out) {
        *out = split;
    }
    return true;
}

}  // namespace tsv::forearmtwist
