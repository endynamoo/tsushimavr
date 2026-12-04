#pragma once

#include <cmath>
#include <cstdint>

// Arm IK on Jin's finished world-space skeleton. Pure math, tested offline in
// tests/native_arms_selftest.cpp.
//
// Joints are row-vector 4x4 matrices in game centimetres. Upper arm, forearm and
// hand are each moved as one rigid piece with every joint below them, so twist
// helpers, sleeves and fingers come along. No bone changes length, except that a
// hand out of reach may stretch the arm a little (ElbowGuide::stretch).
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

// Where the elbow may go. Controllers cannot see elbows, so the bend between the
// forearm and the hand decides: below `start` the elbow stays natural, and from
// there to `full` it moves smoothly to `raised`. A natural elbow stays in the bottom half of
// its circle. A raised one may go up to shoulder height but never above it, or up
// to the shoulder-to-wrist line when reaching overhead, where that is higher.
// Headset history: 45-135 degrees and then 45-90 needed too much wrist bend, 25-60
// rose too fast, and 25-80 had the right speed but started abruptly (see EaseLift).
struct ElbowGuide {
    float natural[3];  // roughly where a relaxed elbow points
    float raised[3];   // where a fully raised elbow points, before the height limit
    float up[3];       // unit vector
    float start = 0.436332313f;  // wrist bend where the lift starts: 25 degrees
    float full = 1.39626340f;    // wrist bend for the full lift: 80 degrees
    float stretch = 0.0f;        // longest extra reach, as a share of the arm
};
// The buffer for a hand out of reach: about 16 cm. Both bones stretch alike, so the
// elbow stays in proportion. Headset history: 15% needed more reach. With it, a hand
// was still up to 9 cm short.
inline constexpr float kReachBuffer = 0.30f;
inline constexpr float kFlapBenefit = 0.35f;       // radians of relief for full effect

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

// Moves joints [first, end): rotate about fromPivot, then carry it to toPivot. Row 0
// of the frames is the bone. `along` stretches positions along it; 1 is rigid.
inline void MoveJoints(float* joints, uint32_t first, uint32_t end, const Basis& from,
                       const Basis& to, const float fromPivot[3], const float toPivot[3],
                       float along = 1.0f) {
    for (uint32_t joint = first; joint < end; ++joint) {
        float* m = joints + joint * 16;
        for (int row = 0; row < 3; ++row) {
            Turn(from, to, m + row * 4, m + row * 4);
        }
        const float offset[3] = {m[12] - fromPivot[0], m[13] - fromPivot[1],
                                 m[14] - fromPivot[2]};
        float moved[3];
        Turn(from, to, offset, moved);
        const float extra = along == 1.0f ? 0.0f : Dot(moved, to.row[0]) * (along - 1.0f);
        for (int i = 0; i < 3; ++i) {
            m[12 + i] = toPivot[i] + moved[i] + to.row[0][i] * extra;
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

// Moves `target` from the arm's current hand (amount 0) to itself (1), so that control
// of an arm can be handed over without a snap.
// `turn`: the player's share of the hand's turn, if not `amount` (in the game's finisher,
// the hand goes where the game's does, but keeps some of the player's wrist).
inline bool BlendFromHand(const float* joints, uint32_t count, int side, float amount,
                          HandTarget* target, float turn = -1.0f) {
    const ArmJoints& arm = kArms[side];
    if (count <= arm.last || !std::isfinite(amount)) {
        return false;
    }
    const float u = std::fmax(0.0f, std::fmin(1.0f, amount));
    const float r = std::isfinite(turn) && turn >= 0.0f ? std::fmax(u, std::fmin(1.0f, turn)) : u;
    if (u >= 1.0f) {
        return true;
    }
    const float* hand = joints + arm.hand * 16;
    const float sign = side == 0 ? 1.0f : -1.0f;  // fingers +X left, -X right
    HandTarget mixed{};
    for (int i = 0; i < 3; ++i) {
        mixed.wrist[i] = hand[12 + i] + (target->wrist[i] - hand[12 + i]) * u;
        mixed.fingers[i] = sign * hand[i] * (1.0f - r) + target->fingers[i] * r;
        mixed.thumb[i] = -sign * hand[8 + i] * (1.0f - r) + target->thumb[i] * r;
    }
    // Opposite directions meet in the middle at zero, or along each other. The nearer
    // end is used there.
    float side90[3];
    Cross(mixed.fingers, mixed.thumb, side90);
    if (!(Dot(side90, side90) > 1.0e-4f) || !Normalize(mixed.fingers) ||
        !Normalize(mixed.thumb)) {
        for (int i = 0; i < 3; ++i) {
            mixed.fingers[i] = r < 0.5f ? sign * hand[i] : target->fingers[i];
            mixed.thumb[i] = r < 0.5f ? -sign * hand[8 + i] : target->thumb[i];
        }
    }
    *target = mixed;
    return true;
}

// Unit elbow direction: `pole` made perpendicular to `reach`, with its upward part
// limited to `maxUp` (0 keeps it in the bottom half of the elbow's circle). False
// when pole and reach line up.
inline bool ElbowDirection(const float pole[3], const float reach[3], const float up[3],
                           float maxUp, float out[3]) {
    const float along = Dot(pole, reach);
    for (int i = 0; i < 3; ++i) {
        out[i] = pole[i] - reach[i] * along;
    }
    if (!(Dot(out, out) > 1.0e-4f * Dot(pole, pole)) || !Normalize(out)) {
        return false;
    }
    if (Dot(out, up) > maxUp) {
        // Slide down the circle, on the same side, to the limit. It meets the
        // unlimited direction exactly at the limit, so there is no jump.
        float level[3], rising[3];
        Cross(up, reach, level);
        if (Normalize(level)) {
            Cross(reach, level, rising);  // unit, and the steepest way up
            const float steepest = Dot(rising, up);
            const float rise = steepest > 1.0e-4f ? std::fmin(maxUp / steepest, 1.0f) : 0.0f;
            const float flat = std::sqrt(std::fmax(0.0f, 1.0f - rise * rise)) *
                               (Dot(out, level) >= 0.0f ? 1.0f : -1.0f);
            for (int i = 0; i < 3; ++i) {
                out[i] = level[i] * flat + rising[i] * rise;
            }
        }
    }
    return true;
}

// 0..1 to 0..1 with a soft start and stop: speed ramps up over the first 20%, stays
// constant, and ramps down over the last 20%. Its top speed is 1.25 times the
// average. Smoothstep's 1.5 would bring back the speed that felt too fast.
inline float EaseLift(float t) {
    constexpr float kRamp = 0.2f;
    constexpr float kSpeed = 1.0f / (1.0f - kRamp);
    if (!(t > 0.0f)) {
        return 0.0f;
    }
    if (t >= 1.0f) {
        return 1.0f;
    }
    if (t < kRamp) {
        return kSpeed * t * t / (2.0f * kRamp);
    }
    if (t <= 1.0f - kRamp) {
        return kSpeed * (t - kRamp * 0.5f);
    }
    return 1.0f - kSpeed * (1.0f - t) * (1.0f - t) / (2.0f * kRamp);
}

inline float AngleBetween(const float a[3], const float b[3]) {
    const float lengths = std::sqrt(Dot(a, a) * Dot(b, b));
    if (!(lengths > 1.0e-6f)) {
        return 0.0f;
    }
    const float c = Dot(a, b) / lengths;
    return std::acos(c > 1.0f ? 1.0f : (c < -1.0f ? -1.0f : c));
}

// Poses one arm (0 left, 1 right) so the hand meets `target`. Out of reach, it points
// at it, and lengthens by up to guide.stretch. `lift`, if given, receives how far the elbow was raised
// (0 natural, 1 fully). Returns false, changing nothing, when the skeleton or the
// target is not usable.
inline bool PoseArm(float* joints, uint32_t count, int side, const HandTarget& target,
                    const ElbowGuide& guide, float* lift = nullptr) {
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
    float l1 = std::sqrt(Dot(upperDir, upperDir));
    float l2 = std::sqrt(Dot(foreDir, foreDir));
    if (!(std::fabs(l1 - kUpperCm) < 1.5f) || !(std::fabs(l2 - kForearmCm) < 1.5f)) {
        return false;  // not Jin's arm, or a skeleton that is being replaced
    }
    float distance = std::sqrt(Dot(reach, reach));
    if (!std::isfinite(distance) || distance > 200.0f || !Normalize(reach)) {
        return false;
    }

    // Never fully straight or folded, so the elbow plane stays defined.
    float longest = (l1 + l2) * 0.995f;
    float stretch = 1.0f;
    if (distance > longest && guide.stretch > 0.0f) {  // no jump: it starts at 1
        stretch = std::fmin(distance / longest, 1.0f + guide.stretch);
        l1 *= stretch;
        l2 *= stretch;
        longest *= stretch;
    }
    const float shortest = std::fabs(l1 - l2) + 4.0f;
    distance = distance > longest ? longest : (distance < shortest ? shortest : distance);

    const float alongReach = (l1 * l1 - l2 * l2 + distance * distance) / (2.0f * distance);
    const float outward = std::sqrt(std::fmax(0.0f, l1 * l1 - alongReach * alongReach));

    // Natural elbow direction. If it lines up with the reach, keep the elbow on the
    // side it is on now, then fall back to the hinge axis.
    float natural[3];
    if (!ElbowDirection(guide.natural, reach, guide.up, 0.0f, natural) &&
        !ElbowDirection(upperDir, reach, guide.up, 0.0f, natural) &&
        !ElbowDirection(upper + 4, reach, guide.up, 0.0f, natural)) {
        return false;
    }
    const auto wristBend = [&](const float elbowDir[3]) {
        float fore[3];
        for (int i = 0; i < 3; ++i) {
            fore[i] = reach[i] * (distance - alongReach) - elbowDir[i] * outward;
        }
        return AngleBetween(fore, target.fingers);
    };

    // Raise the elbow for a bent wrist. The bend is always measured on the natural
    // pose, so raising the elbow cannot feed back and shake. It only counts when a
    // raised elbow would straighten the wrist (a "stop" gesture should not flap).
    float bend[3] = {natural[0], natural[1], natural[2]};
    float amount = 0.0f;
    float raised[3];
    // The elbow is at reach * alongReach + direction * outward from the shoulder, so
    // this much upward direction puts it level with the shoulder.
    const float maxUp =
        outward > 0.01f
            ? std::fmin(std::fmax(-Dot(reach, guide.up) * alongReach / outward, 0.0f), 1.0f)
            : 0.0f;
    if (ElbowDirection(guide.raised, reach, guide.up, maxUp, raised)) {
        const float before = wristBend(natural);
        const float relief = (before - wristBend(raised)) / kFlapBenefit;
        amount = (before - guide.start) / std::fmax(guide.full - guide.start, 0.01f);
        amount = EaseLift(amount);
        amount *= relief < 0.0f ? 0.0f : (relief > 1.0f ? 1.0f : relief);
        if (amount > 0.0f) {
            // Turn around the reach from natural to raised, the short way.
            float side90[3];
            Cross(reach, natural, side90);
            const float angle =
                std::atan2(Dot(raised, side90), Dot(raised, natural)) * amount;
            float turned[3];
            for (int i = 0; i < 3; ++i) {
                turned[i] = natural[i] * std::cos(angle) + side90[i] * std::sin(angle);
            }
            if (!ElbowDirection(turned, reach, guide.up, maxUp, bend)) {
                return false;
            }
        }
    }
    if (lift) {
        *lift = amount;
    }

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
    MoveJoints(joints, arm.upper, arm.forearm, upperFrom, upperTo, shoulder, shoulder,
               stretch);
    MoveJoints(joints, arm.forearm, arm.hand, foreFrom, foreTo, elbow, newElbow,
               stretch);
    MoveJoints(joints, arm.hand, arm.last + 1, handFrom, handTo, wrist, newWrist);
    return true;
}

// One-hand guard. While a pair holds Jin (the game's own block or parry of an attack, or a
// deflect of ours, CombatArbiter.h Owner::Pair), the game's animation has his body, and the
// arms went with it: its guard is two-handed, so the left hand went onto the hilt while the
// player held the sword in one (the owner, bout 133: "that animation should play with one
// hand, not try to give me two hands; it breaks immersion"; 26 such holds in that fight).
// Now the left arm stays the player's through it, unless his left hand held the hilt when
// the game took the body (hilt::LeftHold, read while the player still had his arms: it lets
// go as soon as he does not). The right arm, and the sword with it, is still the game's.
// Not the game's finishers and other moves: those are its own two-handed attacks.
class LeftArmKeep {
public:
    static constexpr float kLetGo = 0.15f;  // s for the left arm to go to the game's

    // `control`: how much of his arms the player has (1 his, 0 the game's); `pairHolds`: a
    // pair has his body; `leftOnHilt`: the left hand holds the hilt now. Returns how much of
    // the left arm the player has.
    float Update(float control, bool pairHolds, bool leftOnHilt, float dt) {
        if (control >= 1.0f || !pairHolds) {
            twoHands_ = leftOnHilt;  // as he held it while the arms were his
        }
        const bool keep = pairHolds && !twoHands_;
        if (keep) {
            // Never below what the player has now: while the arm was his, it stays his.
            const float step = dt > 0.0f ? dt / kLetGo : 0.0f;
            share_ = std::fmin(1.0f, std::fmax(share_ + step, std::isfinite(control) ? control : 0.0f));
        } else if (dt > 0.0f) {
            share_ = std::fmax(0.0f, share_ - dt / kLetGo);
        }
        if (!std::isfinite(control)) {
            return control;
        }
        return std::fmax(control, share_);
    }

    float share() const { return share_; }
    bool twoHands() const { return twoHands_; }

private:
    float share_ = 0.0f;
    bool twoHands_ = false;
};

}  // namespace tsv::nativearms
