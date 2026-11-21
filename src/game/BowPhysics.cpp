// Bow physics scaffolding: draw fraction to launch speed, nock threshold and a
// ballistic drop check. This is the math layer for the tracked bow.

#include "game/BowPhysics.h"

#include <cmath>

#include "common/Log.h"

namespace tsv::bow {
namespace {

constexpr float kMinSpeed = 15.0f;
constexpr float kSpeedRange = 55.0f;
constexpr float kMinDraw = 0.15f;
constexpr float kFullDraw = 0.85f;
constexpr float kGravity = 9.81f;

float ComputeLaunchSpeed(float draw) {
    const float clamped = draw < 0.0f ? 0.0f : (draw > 1.0f ? 1.0f : draw);
    return kMinSpeed + kSpeedRange * std::pow(clamped, 1.2f);
}

}  // namespace

float LaunchSpeed(float draw) {
    return ComputeLaunchSpeed(draw);
}

bool SelfTest() {
    const float full = ComputeLaunchSpeed(1.0f);
    const float half = ComputeLaunchSpeed(0.5f);
    const float floor = ComputeLaunchSpeed(kMinDraw);
    const bool speedOk = full > 60.0f && full < 75.0f && half > 30.0f && half < 50.0f;
    const bool floorOk = floor < kMinSpeed + 12.0f;

    // 70 m/s at 30 m is ~0.43 s flight; drop is 0.5*g*t^2.
    const float speed = ComputeLaunchSpeed(0.9f);
    const float time = 30.0f / speed;
    const float drop = 0.5f * kGravity * time * time;
    const bool dropOk = drop > 0.7f && drop < 1.1f;
    Log("bow: selftest speeds full=%.2f half=%.2f floor=%.2f drop30m=%.3f hit=%d", full, half,
        floor, drop, (speedOk && floorOk && dropOk) ? 1 : 0);
    Log("bow: selftest nock_min=%.2f full_draw=%.2f", kMinDraw, kFullDraw);
    return speedOk && floorOk && dropOk;
}

}  // namespace tsv::bow

