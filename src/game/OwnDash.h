#pragma once

#include <cstdint>

// The mod's own dash strike, shared by Mushin's draw-cut (Mushin.h StrikeRoute::OwnDash) and the
// standoff's draw-cut and chain (StandoffDash.h): pure, tested in tests/mushin_selftest.cpp and
// tests/standoff_input_selftest.cpp. RealHit.cpp's TryOwnDash runs it for both.
//
// > The owner (2026-12-06): "The standoff can be fixed if we follow the same rules as Mushin where
// > we don't use animations, we just dash at and slice, but without Mushin."
//
// Jin alone is pulled to the enemy (roommove::SetDash; StandoffDash.h DashPull: most of 8 m in
// about 0.35 s, real time), and the mod's own hit is made as they are kArrive apart on the
// ground, or at kHitMs at the latest (a ray from Jin's chest to his, from wherever he is); the
// pull lets go as the hit is made, and the strike is missed if no hit could be made by kMissMs
// (something stayed in between). No game move: Jin's body stays the player's.
namespace tsv::owndash {

inline constexpr float kArrive = 160.0f;  // cm on the ground
inline constexpr uint64_t kHitMs = 450;
inline constexpr uint64_t kMissMs = 650;

enum class Step : uint8_t { Pull, HitArrived, HitInTime, Missed };

// `apart`: cm on the ground between them (negative: not known); `sinceMs` since the dash began.
inline Step StepAt(float apart, uint64_t sinceMs) {
    if (sinceMs >= kMissMs) {
        return Step::Missed;
    }
    if (apart >= 0.0f && apart <= kArrive) {
        return Step::HitArrived;
    }
    return sinceMs >= kHitMs ? Step::HitInTime : Step::Pull;
}

inline bool HitDue(Step s) { return s == Step::HitArrived || s == Step::HitInTime; }

}  // namespace tsv::owndash
