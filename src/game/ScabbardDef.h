#pragma once

// The weapon system's scabbards (docs/WEAPON-SYSTEM.md): a scabbard or sheath is DATA, next to
// the weapon's WeaponDef (Weapon.h): its mouth (at 0 on its own Z, +Z in toward its end), its
// length and thickness, its holster (the joint it hangs on, on the belt) and the hand's GRIP on
// it. No game code and no other header here (NativeDraw.h takes the katana's grip from here),
// so it can be tested on its own (weapon_selftest).
//
// The owner, 2026-12-07: "The tanto scabbard needs the same grip pose that the katana scabbard
// has, and we can make that a part of the weapon system as we start to pull in kinds of
// scabbards... The tanto scabbard should be gripped up close to the guard the same way the
// katana is."
//
// The grip is the hand's joint in the scabbard's space (as the left hand's joint 513 in joint
// 592's, the game's own grip on the katana's scabbard, measured 2026-12-01 and verified in the
// headset): its wrist, the way of its fingers (X) and its Z, and how much deeper in the palm.
// The katana's is that measurement, unchanged. The tanto's sheath is held the same way, scaled
// to its size: the middle of the fingers as far down its length as on the katana's (and never
// so near the mouth that the fist would sit on the tanto's guard), the wrist as much nearer its
// axis as the sheath is thinner. Weapon.h ScabbardInHand gives the right hand the same grip,
// mirrored (MirrorHold, below).

#include <cmath>
#include <cstdint>

namespace tsv::weapon {

struct ScabbardGrip {
    float wrist[3] = {};  // the hand's joint (cm), before `deeper`
    float x[3] = {};      // its X: along the fingers
    float z[3] = {};      // its Z
    float deeper = 0.0f;  // cm deeper in the palm: the wrist moved along its X
};

// Which one a grip near both takes: the weapon in it or the scabbard (Grab.h Handle::prefer). The
// owner, 2026-12-08: "Tweak it so it's harder to grab the scabbard and easier to grab the tanto"
// (a grip near the hip often took the tanto's sheath). `weapon` is a standing bonus to the
// weapon's handle, `holder` a penalty to the scabbard's body, which starts `holderFrom` cm below
// its mouth: so the scabbard wins only with the fist clearly down on its grip spot, below the
// weapon's handle (weapon_kit_selftest walks a fist down the tanto and its sheath). The katana's
// are 0: its hilt and its scabbard's mouth are its verified choice, left as they were.
struct GrabBias {
    float weapon = 0.0f;
    float holder = 0.0f;
    float holderFrom = 0.0f;  // cm below the mouth
};
inline constexpr float kTantoGrabPrefer = 0.2f;
inline constexpr float kTantoSheathGrabPenalty = 0.1f;
inline constexpr float kTantoSheathGrabFrom = 1.5f;

struct ScabbardDef {
    const char* name = "";
    float length = 0.0f;   // cm from its mouth to its end
    float radius = 0.0f;   // cm
    ScabbardGrip grip;
    float gripAt = 0.0f;   // cm from the mouth to the middle of the fingers
    uint32_t holster = 0;  // the joint it hangs on, on the belt
    bool curved = false;
    GrabBias grab;  // its weapon's handle over it (Grab.h); the katana's 0
};

// The katana's scabbard (NativeDraw.h, joint 592; Scabbard.h kKatanaTo, kKatanaRadius). Its
// grip: 113 samples with the sword put away, before any edit, 95% of them within 0.9 cm and
// 1.8 degrees (2026-12-01); its fingers hold it from Z 15.5 to 20.9; 2.4 cm deeper in the palm
// (in the headset it was too near the fingertips: it now crosses the hand 9.0 cm along them,
// like the sword in the same hand).
inline constexpr float kKatanaHoldWrist[3] = {7.66f, -6.43f, 20.86f};
inline constexpr float kKatanaHoldX[3] = {-0.42f, 0.67f, -0.61f};
inline constexpr float kKatanaHoldZ[3] = {-0.11f, 0.63f, 0.77f};
inline constexpr float kKatanaHoldDeeper = 2.4f;
inline constexpr float kKatanaHoldMiddle = 18.2f + kKatanaHoldX[2] * kKatanaHoldDeeper;
inline constexpr float kFingerHalf = 0.5f * (20.9f - 15.5f);  // cm each way of their middle
inline constexpr float kKatanaScabbardLength = 88.5f;  // Scabbard.h kKatanaTo
inline constexpr float kKatanaScabbardRadius = 2.6f;   // Scabbard.h kKatanaRadius
inline constexpr uint32_t kKatanaHolster = 592;        // NativeDraw.h kScabbard

inline ScabbardDef KatanaScabbardDef() {
    ScabbardDef d;
    d.name = "the katana's scabbard";
    d.length = kKatanaScabbardLength;
    d.radius = kKatanaScabbardRadius;
    for (int k = 0; k < 3; ++k) {
        d.grip.wrist[k] = kKatanaHoldWrist[k];
        d.grip.x[k] = kKatanaHoldX[k];
        d.grip.z[k] = kKatanaHoldZ[k];
    }
    d.grip.deeper = kKatanaHoldDeeper;
    d.gripAt = kKatanaHoldMiddle;
    d.holster = kKatanaHolster;
    d.curved = true;
    return d;
}

// The tanto's sheath (Tanto.h: its mouth at the tanto's guard, 0, the tanto along +Z to its tip
// `tantoLength`; Scabbard.h: to 2 cm past the tip, kTantoMore, and 2 cm thick, kTantoRadius;
// on joint 594, tanto::kJoint), held as the katana's scabbard is, scaled to it.
inline constexpr float kTantoSheathMore = 2.0f;    // Scabbard.h kTantoMore
inline constexpr float kTantoSheathRadius = 2.0f;  // Scabbard.h kTantoRadius
inline constexpr uint32_t kTantoHolster = 594;     // Tanto.h kJoint
inline constexpr float kGuardRoom = 0.5f;          // cm between the fist and the tanto's guard

inline ScabbardDef ScaledFrom(const ScabbardDef& from, const char* name, float length,
                              float radius) {
    ScabbardDef d = from;
    d.name = name;
    d.length = length;
    d.radius = radius;
    d.curved = false;
    d.gripAt = std::fmax(from.gripAt * length / from.length, kFingerHalf + kGuardRoom);
    // Its wrist where it is with `deeper` in, moved down the axis with the fingers and nearer
    // the axis by how much thinner it is.
    float w[3];
    for (int k = 0; k < 3; ++k) {
        w[k] = from.grip.wrist[k] + from.grip.x[k] * from.grip.deeper;
    }
    const float out = std::hypot(w[0], w[1]);
    const float nearer = out > 1.0e-3f ? std::fmax(0.0f, out - (from.radius - radius)) / out : 1.0f;
    d.grip.wrist[0] = w[0] * nearer;
    d.grip.wrist[1] = w[1] * nearer;
    d.grip.wrist[2] = w[2] + (d.gripAt - from.gripAt);
    d.grip.deeper = 0.0f;
    return d;
}

// The tanto sheath's OWN grip (the owner, bout 230: the scaled katana grip held it 7.2 cm down
// its length, the hand tilted with its fingers leaning back to the mouth, as on the long
// scabbard, so the fist never wrapped up under the tanto's grip). From the same measured hand,
// moved as one rigid thing:
//   - turned about the middle of its fingers until they wrap square round the sheath (its X,
//     along the fingers, across the sheath: no part along it), which leaves the hand's Z, away
//     from the thumb, along the sheath: the thumb points up it to the mouth and the handle;
//   - the fist right up under the guard (the middle of the fingers kFingerHalf + kGuardRoom
//     from the mouth: its top finger kGuardRoom below the guard);
//   - the wrist nearer the axis by how much thinner the sheath is.
// Its fingers close tighter round it than round the katana's (FingerPose.h kLeftSheath).
inline void SquareGrip(const ScabbardGrip& from, float middle, ScabbardGrip* to,
                       float* wristRel) {
    float x[3] = {from.x[0], from.x[1], from.x[2]};
    float size = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
    for (float& v : x) {
        v /= size;
    }
    float flat[3] = {x[0], x[1], 0.0f};
    size = std::sqrt(flat[0] * flat[0] + flat[1] * flat[1]);
    for (float& v : flat) {
        v /= size;
    }
    // The turn from x to flat (Rodrigues), about their cross.
    float axis[3] = {x[1] * flat[2] - x[2] * flat[1], x[2] * flat[0] - x[0] * flat[2],
                     x[0] * flat[1] - x[1] * flat[0]};
    const float s = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    const float c = x[0] * flat[0] + x[1] * flat[1] + x[2] * flat[2];
    const auto turn = [&](const float v[3], float out[3]) {
        if (!(s > 1.0e-6f)) {
            out[0] = v[0], out[1] = v[1], out[2] = v[2];
            return;
        }
        const float a[3] = {axis[0] / s, axis[1] / s, axis[2] / s};
        const float d = a[0] * v[0] + a[1] * v[1] + a[2] * v[2];
        const float cr[3] = {a[1] * v[2] - a[2] * v[1], a[2] * v[0] - a[0] * v[2],
                             a[0] * v[1] - a[1] * v[0]};
        for (int k = 0; k < 3; ++k) {
            out[k] = v[k] * c + cr[k] * s + a[k] * d * (1.0f - c);
        }
    };
    // The wrist with `deeper` in, from the middle of the fingers on the axis.
    const float rel[3] = {from.wrist[0] + from.x[0] * from.deeper,
                          from.wrist[1] + from.x[1] * from.deeper,
                          from.wrist[2] + from.x[2] * from.deeper - middle};
    turn(rel, wristRel);
    turn(from.x, to->x);
    turn(from.z, to->z);
    to->deeper = 0.0f;
}

inline ScabbardDef TantoSheathDef(float tantoLength) {
    const float l = std::isfinite(tantoLength) && tantoLength > 8.0f && tantoLength < 60.0f
                        ? tantoLength
                        : 26.0f;
    const ScabbardDef katana = KatanaScabbardDef();
    ScabbardDef d = katana;
    d.name = "the tanto's sheath";
    d.length = l + kTantoSheathMore;
    d.radius = kTantoSheathRadius;
    d.curved = false;
    d.gripAt = kFingerHalf + kGuardRoom;
    float rel[3];
    SquareGrip(katana.grip, katana.gripAt, &d.grip, rel);
    const float out = std::hypot(rel[0], rel[1]);
    const float nearer =
        out > 1.0e-3f ? std::fmax(0.0f, out - (katana.radius - d.radius)) / out : 1.0f;
    d.grip.wrist[0] = rel[0] * nearer;
    d.grip.wrist[1] = rel[1] * nearer;
    d.grip.wrist[2] = rel[2] + d.gripAt;
    d.holster = kTantoHolster;
    d.grab.weapon = kTantoGrabPrefer;
    d.grab.holder = kTantoSheathGrabPenalty;
    d.grab.holderFrom = kTantoSheathGrabFrom;
    return d;
}

// The same hold in the OTHER hand (bout 234, 2026-12-08). The two hands are mirror images, and
// their joints' axes are set so that the mirror takes every point and way of one joint's space
// to its negative in the other's: the left's X along the fingers, Z away from the thumb; the
// right's X back along the fingers, Z the thumb (DualWield.h and HiltAnchor.h HandJoint); both Y
// their Z cross X. A held thing that is symmetric through its own YZ plane (a scabbard, and a
// blade in it, whose edge is along its Y: Tanto.h ReverseInGrip) is then held by the other hand
// at X, -Y, -Z, and the negative of its place: a proper turn again.
// Checked on the game's own grips (weapon_kit_selftest): the mirror of the left hand's two-hand
// grip on the hilt is the right hand's own grip on it within 1.3 cm and 10 degrees of its axis
// (turned about a quarter round it: dualwield.txt's left_roll). Before this, the right hand
// held the tanto's sheath through the two hands' blade frames, which left_roll turns: in bout
// 234 (left_roll -90) its sheath lay 43 degrees off the left hand's grip, mirrored ("the hand
// anchor is wrong", marks 29 to 33), and 94 degrees off at left_roll 0.
inline void MirrorHold(const float from[16], float out[16]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = from[k];
        out[4 + k] = -from[4 + k];
        out[8 + k] = -from[8 + k];
        out[12 + k] = -from[12 + k];
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}

// The hand's joint in the scabbard's space (16 floats, rows X, Y, Z, place), its joint turned
// by `turn` round the scabbard's Z (the katana's 592 turned half way: pi). There is only this
// one place, so that the scabbard is always in the middle of the hand.
inline void GripHand(const ScabbardDef& d, float turn, float out[16]) {
    const float c = std::cos(turn), s = std::sin(turn);
    const auto around = [c, s](const float v[3], float to[3]) {
        to[0] = v[0] * c - v[1] * s;
        to[1] = v[0] * s + v[1] * c;
        to[2] = v[2];
    };
    float x[3], z[3], y[3];
    around(d.grip.x, x);
    around(d.grip.z, z);
    const float wrist[3] = {d.grip.wrist[0] + d.grip.x[0] * d.grip.deeper,
                            d.grip.wrist[1] + d.grip.x[1] * d.grip.deeper,
                            d.grip.wrist[2] + d.grip.x[2] * d.grip.deeper};
    around(wrist, out + 12);
    const float size = std::hypot(x[0], x[1], x[2]);
    for (float& v : x) {
        v /= size;
    }
    const float along = x[0] * z[0] + x[1] * z[1] + x[2] * z[2];
    for (int i = 0; i < 3; ++i) {
        z[i] -= x[i] * along;
    }
    const float length = std::hypot(z[0], z[1], z[2]);
    for (float& v : z) {
        v /= length;
    }
    y[0] = z[1] * x[2] - z[2] * x[1];
    y[1] = z[2] * x[0] - z[0] * x[2];
    y[2] = z[0] * x[1] - z[1] * x[0];
    for (int i = 0; i < 3; ++i) {
        out[i] = x[i];
        out[4 + i] = y[i];
        out[8 + i] = z[i];
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}

}  // namespace tsv::weapon
