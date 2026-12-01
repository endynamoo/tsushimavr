#pragma once

// The push that the drawn blade gets when it meets an attack. No game code here, so it can
// be tested on its own (block_selftest). Only what is shown: the player's hand stays where it
// is, and the blade turns round the middle of the grip and comes back.

#include <cmath>
#include <cstring>

#include "game/BladeBlock.h"
#include "game/NativeWeight.h"

namespace tsv::recoil {

inline constexpr float kSpring = 16.0f;      // rad/s: how fast it comes back
inline constexpr float kDamping = 0.8f;      // it passes the middle by 1.5%
inline constexpr float kPeak = 0.4240f;      // how far a push of 1 rad/s gets, times kSpring
inline constexpr float kMost = 0.4363323f;   // rad (25 degrees), also for several pushes
inline constexpr float kStep = 0.001f;       // s, so that the frame rate does not matter
inline constexpr float kBothHands = 0.6f;    // of the push

// How far a push turns the blade (rad). A perfect parry is nearly solid.
inline float AngleFor(blade::Guard guard, bool twoHands) {
    const float degrees = guard == blade::Guard::Block     ? 18.0f
                          : guard == blade::Guard::Soft    ? 12.0f
                          : guard == blade::Guard::Perfect ? 5.0f
                                                           : 0.0f;
    return degrees * 0.01745329f * (twoHands ? kBothHands : 1.0f);
}

class Recoil {
public:
    // `way` is where the blade points, and `move` is how the enemy's moves, both in the
    // world. Pushes it that way by `angle` at the most. False if it cannot be pushed so.
    bool Push(const float way[3], const float move[3], float angle) {
        float axis[3];
        nativeweight::Cross(way, move, axis);
        const float size = std::sqrt(nativeweight::Dot(axis, axis));
        const float all =
            std::sqrt(nativeweight::Dot(way, way) * nativeweight::Dot(move, move));
        // Along the blade there is no way for it to turn.
        if (!(angle > 0.0f && angle <= kMost) || !std::isfinite(size + all) ||
            !(size > 0.05f * all) || !(size > 1.0e-6f)) {
            return false;
        }
        for (int k = 0; k < 3; ++k) {
            spin_[k] += axis[k] / size * angle * kSpring / kPeak;
        }
        return true;
    }

    // How it is turned now (an axis times an angle, in the world). False if it is not.
    bool Update(float dt, float out[3]) {
        out[0] = out[1] = out[2] = 0.0f;
        if (!(dt >= 0.0f && dt <= 0.1f)) {
            *this = Recoil();  // a gap: a menu or a load
            return false;
        }
        const int steps = static_cast<int>(std::ceil(dt / kStep));
        const float h = steps > 0 ? dt / static_cast<float>(steps) : 0.0f;
        for (int n = 0; n < steps; ++n) {
            for (int k = 0; k < 3; ++k) {
                spin_[k] +=
                    (-kSpring * kSpring * turn_[k] - 2.0f * kDamping * kSpring * spin_[k]) * h;
                turn_[k] += spin_[k] * h;
            }
            const float angle = std::sqrt(nativeweight::Dot(turn_, turn_));
            if (angle > kMost) {
                float outward = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    turn_[k] *= kMost / angle;
                    outward += spin_[k] * turn_[k] / kMost;
                }
                for (int k = 0; k < 3 && outward > 0.0f; ++k) {
                    spin_[k] -= outward * turn_[k] / kMost;
                }
            }
        }
        if (nativeweight::Dot(turn_, turn_) < 1.0e-7f &&
            nativeweight::Dot(spin_, spin_) < 1.0e-4f) {
            *this = Recoil();
            return false;
        }
        std::memcpy(out, turn_, sizeof(turn_));
        return true;
    }

private:
    float turn_[3] = {};
    float spin_[3] = {};  // rad/s
};

// Turns a sword (rows X, Y, Z along the blade, place) round where the hand holds it.
inline void Apply(const float turn[3], float pivotZ, float sword[16]) {
    const float hold[3] = {0.0f, 0.0f, pivotZ};
    float pivot[3];
    nativedraw::ToModel(hold, sword, pivot);
    for (int row = 0; row < 3; ++row) {
        nativeweight::Turn(turn, sword + row * 4);
    }
    for (int k = 0; k < 3; ++k) {
        sword[12 + k] = pivot[k] - pivotZ * sword[8 + k];
    }
}

}  // namespace tsv::recoil
