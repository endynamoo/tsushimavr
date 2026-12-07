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
// axis as the sheath is thinner. Weapon.h ScabbardInHand gives either hand the same grip,
// through that hand's calibration.

#include <cmath>
#include <cstdint>

namespace tsv::weapon {

struct ScabbardGrip {
    float wrist[3] = {};  // the hand's joint (cm), before `deeper`
    float x[3] = {};      // its X: along the fingers
    float z[3] = {};      // its Z
    float deeper = 0.0f;  // cm deeper in the palm: the wrist moved along its X
};

struct ScabbardDef {
    const char* name = "";
    float length = 0.0f;   // cm from its mouth to its end
    float radius = 0.0f;   // cm
    ScabbardGrip grip;
    float gripAt = 0.0f;   // cm from the mouth to the middle of the fingers
    uint32_t holster = 0;  // the joint it hangs on, on the belt
    bool curved = false;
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

inline ScabbardDef TantoSheathDef(float tantoLength) {
    const float l = std::isfinite(tantoLength) && tantoLength > 8.0f && tantoLength < 60.0f
                        ? tantoLength
                        : 26.0f;
    ScabbardDef d = ScaledFrom(KatanaScabbardDef(), "the tanto's sheath", l + kTantoSheathMore,
                               kTantoSheathRadius);
    d.holster = kTantoHolster;
    return d;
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
