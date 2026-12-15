#pragma once

// A body-locked follow, yaw only (the VR UI rework, xr/VrUi.h, docs/VR-UI-REWORK.md): shared by
// the game's HUD quads' settings and the mod's banners (debug/DebugPanel.h Follow). Pure: tested
// by vr_ui_selftest.

#include <cmath>

namespace tsv::bodyfollow {

inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kDeg = kPi / 180.0f;

// -pi to pi.
inline float Wrap(float a) {
    if (!std::isfinite(a)) return 0.0f;
    a = std::fmod(a + kPi, 2.0f * kPi);
    if (a < 0.0f) a += 2.0f * kPi;
    return a - kPi;
}

// A body-locked follow (yaw only): the thing stays where it is in the world while the head turns
// less than `turn` (radians) from it; past that it glides round (time constant `smooth` s) until
// it is within 1 degree again. With `settle` > 0, looking more than 8 degrees away for that long
// also brings it round. Pitch is not followed: the caller sets a fixed height under the horizon.
struct Follower {
    bool placed = false;
    bool gliding = false;
    float yaw = 0.0f;   // radians
    float away = 0.0f;  // s
    int glides = 0;

    // True when a glide has just started.
    bool Update(float wantYaw, float turn, float settle, float smooth, float dt) {
        if (!std::isfinite(dt) || dt < 0.0f) dt = 0.0f;
        if (dt > 0.5f) dt = 0.5f;
        if (!placed) {
            placed = true;
            yaw = Wrap(wantYaw);
            return false;
        }
        const float off = Wrap(wantYaw - yaw);
        const float size = std::fabs(off);
        bool started = false;
        if (!gliding) {
            away = size > 8.0f * kDeg ? away + dt : 0.0f;
            if (size > turn || (settle > 0.0f && away >= settle)) {
                gliding = true;
                started = true;
                ++glides;
            }
        }
        if (gliding) {
            const float k = smooth > 1.0e-3f ? 1.0f - std::exp(-dt / smooth) : 1.0f;
            yaw = Wrap(yaw + off * k);
            if (std::fabs(Wrap(wantYaw - yaw)) < 1.0f * kDeg) {
                gliding = false;
                away = 0.0f;
            }
        }
        return started;
    }
};

}  // namespace tsv::bodyfollow
