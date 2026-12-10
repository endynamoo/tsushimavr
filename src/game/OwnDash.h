#pragma once

#include <cmath>
#include <cstdint>

// The mod's own dash strike, Mushin's draw-cut's (Mushin.h StrikeRoute::OwnDash); the scripted
// standoff's draw-cut and chain used it too until they were retired (2026-12-08, the challenge:
// docs/CHALLENGE.md). Pure, tested in tests/mushin_selftest.cpp. RealHit.cpp's TryOwnDash runs it.
//
// > The owner (2026-12-06): "The standoff can be fixed if we follow the same rules as Mushin where
// > we don't use animations, we just dash at and slice, but without Mushin."
//
// Jin alone is pulled to the enemy (roommove::SetDash; DashPull below: most of 8 m in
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

// A dash longer than kNear (the first dash of a focus closes up to 20 m, Mushin.h PlanDash) is
// given the pull's time for the rest of the way (kDashFastest, 2200 cm/s) before
// kHitMs and kMissMs count, so the hit is never made from far away at 0.45 s.
inline constexpr float kNear = 800.0f;     // cm
inline constexpr float kPullSpeed = 2200.0f;  // cm/s
inline uint64_t SlackMs(float apart) {
    if (!(apart > kNear) || !(apart < 1.0e5f)) return 0;
    return static_cast<uint64_t>((apart - kNear) / kPullSpeed * 1000.0f + 0.5f);
}

// The dash's time with the slack taken off (never under 0).
inline uint64_t SinceLessSlack(uint64_t sinceMs, uint64_t slackMs) {
    return sinceMs > slackMs ? sinceMs - slackMs : 0;
}

// --- The pull: Jin to him, fast, in real time (RoomMove.cpp, roommove::SetDash) ------------
// The finishers' pull (CombatPace.h) goes at most 6 m/s, so an 8 m dash took 1.3 s. The dash's
// closes most of the gap in about 0.35 s: 7 m at kDashFastest, then the last of it eased.
inline constexpr float kDashContact = 110.0f;   // cm between them: he arrived (CombatPace's)
inline constexpr float kDashPullTime = 0.05f;   // s
inline constexpr float kDashFastest = kPullSpeed;  // cm/s

// How far Jin moves this frame toward `foe` (X and Y, cm); he alone moves. `fastest` (cm/s) and
// `pullTime` (s) are the dash's by default; Kage-Kubi's blink is faster (KageKubi.h kBlinkSpeed).
inline void DashPull(const float jin[2], const float foe[2], float dt, float out[2],
                     float fastest = kDashFastest, float pullTime = kDashPullTime) {
    out[0] = out[1] = 0.0f;
    const float dx = foe[0] - jin[0];
    const float dy = foe[1] - jin[1];
    const float apart = std::sqrt(dx * dx + dy * dy);
    if (!(dt > 0.0f) || dt > 0.25f || !std::isfinite(apart) || apart <= kDashContact) {
        return;
    }
    const float gap = apart - kDashContact;
    if (!(fastest > 0.0f) || !std::isfinite(fastest)) fastest = kDashFastest;
    if (!(pullTime > 0.0f) || !std::isfinite(pullTime)) pullTime = kDashPullTime;
    float move = gap * (1.0f - std::exp(-dt / pullTime));
    if (move > fastest * dt) {
        move = fastest * dt;
    }
    out[0] = dx / apart * move;
    out[1] = dy / apart * move;
}

}  // namespace tsv::owndash
