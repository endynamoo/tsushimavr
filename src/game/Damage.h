#pragma once

#include <cmath>

// How much of a weapon's damage a real swing does (damage_by_hit.txt): by how hard it hits
// and where. Pure logic, tested in tests/swing_selftest.cpp.
//
// How hard: the blade's speed where it meets the target. In the headset (2026-12-02) real
// cuts met at 16 to 53 m/s: 10 m/s is a light one, 25 a firm one, 50 a hard one.
// Where: the height of the place above the target's feet. A person is about 170 cm tall;
// at 148 to 153 cm a blade meets the neck and shoulders, not yet the head.
// Jin does half the weapon's damage with real swings (the player asked for him "twice as
// weak": with full damage most enemies fell in one to three cuts).
namespace tsv::damage {

enum class Part { Legs, Body, Head };

inline constexpr float kLegsBelow = 85.0f;   // cm above the feet
inline constexpr float kHeadAbove = 160.0f;
inline constexpr float kWeakest = 0.6f;      // at the slowest hit
inline constexpr float kLight = 1000.0f;     // cm/s: that, or slower
inline constexpr float kFirm = 2500.0f;      // cm/s: the weapon's own damage
inline constexpr float kHard = 5000.0f;      // cm/s: the most
inline constexpr float kStrongest = 1.5f;
inline constexpr float kStrength = 0.5f;     // of the weapon's damage, for every real hit

inline Part PartAt(float height) {
    if (!std::isfinite(height)) {
        return Part::Body;
    }
    return height >= kHeadAbove ? Part::Head : height < kLegsBelow ? Part::Legs : Part::Body;
}

inline float PartScale(Part part) {
    return part == Part::Head ? 2.0f : part == Part::Legs ? 0.75f : 1.0f;
}

// 0.6 at 10 m/s and slower, rising to 1 at 25 m/s and 1.5 at 50 m/s and more.
inline float SpeedScale(float speed) {
    if (!std::isfinite(speed) || speed <= kLight) {
        return kWeakest;
    }
    if (speed <= kFirm) {
        return kWeakest + (1.0f - kWeakest) * (speed - kLight) / (kFirm - kLight);
    }
    if (speed >= kHard) {
        return kStrongest;
    }
    return 1.0f + (kStrongest - 1.0f) * (speed - kFirm) / (kHard - kFirm);
}

// One real hit, as it landed: for what comes after it (a later dismemberment system reads
// these through realhit::LastHits). Positions in the world, cm; the move in cm/s.
struct Landed {
    unsigned long long tick = 0;  // GetTickCount64
    unsigned long long target = 0;
    Part part = Part::Body;
    float height = 0.0f;  // above the target's feet, cm
    float speed = 0.0f;   // of the blade where it met
    float amount = 0.0f;  // the damage that was asked for
    float at[3] = {};
    float move[3] = {};
    bool thrust = false;
    bool killed = false;  // the target had no more health than this
};

inline const char* Name(Part part) {
    return part == Part::Head ? "head" : part == Part::Legs ? "legs" : "body";
}

// The damage of a hit: Jin's share of the weapon's own, scaled. At least 1, so that a hit
// always counts.
inline float Amount(float weapon, float speed, float height) {
    const float out = weapon * kStrength * SpeedScale(speed) * PartScale(PartAt(height));
    return std::isfinite(out) && out >= 1.0f ? out : 1.0f;
}

}  // namespace tsv::damage
