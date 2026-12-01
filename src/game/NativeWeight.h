#pragma once

// The weight of the blade. The handle stays in the hand, and only the blade's direction
// trails behind and settles. The hand and arm never lag: the player does not want that.
// No game or Windows code here, so it can be tested on its own.
//
// The blade's direction is on a damped spring. It is only for what is shown: drawing,
// putting away and dropping use where the sword really is.

#include <cmath>
#include <cstring>

#include "game/NativeDraw.h"
#include "game/NativeSword.h"

namespace tsv::nativeweight {

inline constexpr float kSpring = 24.0f;       // rad/s: how fast it comes back
inline constexpr float kDamping = 0.7f;       // below 1, it passes the middle a little
inline constexpr float kMost = 0.2617994f;    // rad (15 degrees)
inline constexpr float kPivot[3] = {0.0f, 0.0f, -12.0f};  // the middle of the grip (cm)
inline constexpr float kStep = 0.001f;        // s, so that the frame rate does not matter
inline constexpr float kEase = 0.2f;          // s to come and go

// 0 is off, 1 is normal and 2 is twice as heavy. Anything else is normal. NAN is too.
inline float ValidWeight(float weight) {
    return weight >= 0.0f && weight <= 2.0f ? weight : 1.0f;
}

// The player wanted 30% less than at first, and less again with both hands on the hilt.
inline constexpr float kNormal = 0.7f;
inline constexpr float kBothHands = 0.6f;  // of that

// The weight for Blade: `setting` is the player's (1 is normal), and `both` is how far
// the left hand is on the hilt as well, 0 to 1.
inline float WeightFor(float setting, float both) {
    const float share = both > 0.0f ? std::fmin(1.0f, both) : 0.0f;  // not NAN
    return ValidWeight(setting) * kNormal * (1.0f + (kBothHands - 1.0f) * share);
}

// A held scabbard only has a little: less than the sword, and more with the sword in it.
inline constexpr float kEmptyScabbard = 0.35f;
inline constexpr float kFullScabbard = 0.5f;

inline float ScabbardWeight(float setting, bool full) {
    return ValidWeight(setting) * (full ? kFullScabbard : kEmptyScabbard);
}

inline float Dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline void Cross(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

// Turns `v` by `turn`: its direction is the axis and its length is the angle.
inline void Turn(const float turn[3], float v[3]) {
    const float angle = std::sqrt(Dot(turn, turn));
    if (!(angle > 1.0e-7f)) {
        return;
    }
    const float axis[3] = {turn[0] / angle, turn[1] / angle, turn[2] / angle};
    const float c = std::cos(angle), s = std::sin(angle), along = Dot(axis, v) * (1.0f - c);
    float side[3];
    Cross(axis, v, side);
    for (int i = 0; i < 3; ++i) {
        v[i] = v[i] * c + side[i] * s + axis[i] * along;
    }
}

// The turn from one unit direction to another, the short way. Zero when they are opposite,
// which has no short way.
inline void Between(const float from[3], const float to[3], float out[3]) {
    Cross(from, to, out);
    const float sine = std::sqrt(Dot(out, out));
    const float scale = sine > 1.0e-6f ? std::atan2(sine, Dot(from, to)) / sine : 0.0f;
    for (int i = 0; i < 3; ++i) {
        out[i] *= scale;
    }
}

class Blade {
public:
    // `sword` is where it really is, in the world (rows X, Y, Z along the blade, place).
    // `heading` is how the player's room is turned in the world, about +Z: turning with
    // the stick changes it, and must not swing the blade. `on` is false near the
    // scabbard, or when it is not in his hand. Returns false, and leaves `out` alone, when
    // the sword is shown where it is. `pivotZ` is where the hand holds it, along it.
    // Without `swings`, it trails as far at a steady turn, but never passes the middle.
    bool Update(const float sword[16], float heading, float weight, bool on, float dt,
                float out[16], float pivotZ = kPivot[2], bool swings = true) {
        weight = ValidWeight(weight);
        if (!nativesword::Rigid(sword) || !std::isfinite(heading) ||
            !(dt >= 0.0f && dt <= 0.1f) || weight == 0.0f) {
            *this = Blade();  // a gap: what it did before says nothing about now
            return false;
        }
        // In the player's room.
        const float c = std::cos(heading), s = std::sin(heading);
        const float* z = sword + 8;
        const float goal[3] = {c * z[0] + s * z[1], -s * z[0] + c * z[1], z[2]};
        if (!known_) {
            known_ = true;
            std::memcpy(line_, goal, sizeof(line_));
            std::memcpy(goal_, goal, sizeof(goal_));
        }
        amount_ = on ? std::fmin(1.0f, amount_ + dt / kEase)
                     : std::fmax(0.0f, amount_ - dt / kEase);
        Swing(goal, weight, dt, swings);
        std::memcpy(goal_, goal, sizeof(goal_));
        if (!(amount_ > 0.0f)) {
            return false;
        }
        float turn[3];
        Between(goal, line_, turn);
        const float share = amount_ * amount_ * (3.0f - 2.0f * amount_);
        for (float& v : turn) {
            v *= share;
        }
        // Back to the world, and around the middle of the grip.
        const float world[3] = {c * turn[0] - s * turn[1], s * turn[0] + c * turn[1], turn[2]};
        const float hold[3] = {kPivot[0], kPivot[1],
                               std::isfinite(pivotZ) ? pivotZ : kPivot[2]};
        float pivot[3], moved[16];
        nativedraw::ToModel(hold, sword, pivot);
        std::memcpy(moved, sword, sizeof(moved));
        for (int row = 0; row < 3; ++row) {
            Turn(world, moved + row * 4);
        }
        for (int i = 0; i < 3; ++i) {
            moved[12 + i] = pivot[i] - hold[0] * moved[i] - hold[1] * moved[4 + i] -
                            hold[2] * moved[8 + i];
        }
        std::memcpy(out, moved, sizeof(moved));
        return true;
    }

    // How far it trails now (rad).
    float trail() const {
        float turn[3];
        Between(line_, goal_, turn);
        return std::sqrt(Dot(turn, turn));
    }

private:
    // The goal moves evenly from where it was to where it is. Moving it all at once would
    // make the swing depend on the frame rate.
    void Swing(const float goal[3], float weight, float dt, bool swings) {
        const int steps = static_cast<int>(std::ceil(dt / kStep));
        if (steps <= 0) {
            return;
        }
        const float h = dt / static_cast<float>(steps);
        const float spring = kSpring / weight;
        const float most = kMost * std::fmin(1.0f, weight);
        float whole[3];
        Between(goal_, goal, whole);
        for (float& v : whole) {
            v /= static_cast<float>(steps);
        }
        float target[3] = {goal_[0], goal_[1], goal_[2]};
        for (int n = 0; n < steps; ++n) {
            Turn(whole, target);
            const float before[3] = {line_[0], line_[1], line_[2]};
            float error[3], move[3];
            Between(line_, target, error);
            // A very light blade has a very stiff spring, which this step would overshoot.
            const float pull = std::fmin(spring, 400.0f);
            for (int i = 0; i < 3; ++i) {
                if (swings) {
                    spin_[i] +=
                        (pull * pull * error[i] - 2.0f * kDamping * pull * spin_[i]) * h;
                    move[i] = spin_[i] * h;
                } else {  // a share of the rest of the way: no speed that could pass it
                    spin_[i] = 0.0f;
                    move[i] = error[i] * (1.0f - std::exp(-h * pull / (2.0f * kDamping)));
                }
            }
            Turn(move, line_);
            Between(target, line_, error);
            const float angle = std::sqrt(Dot(error, error));
            if (angle > most || Dot(target, line_) < 0.0f) {
                // As far as it may trail: from there it goes with the hand, and keeps
                // only the speed that it really moved with.
                const float scale = angle > 1.0e-6f ? std::fmin(1.0f, most / angle) : 0.0f;
                for (float& v : error) {
                    v *= scale;
                }
                std::memcpy(line_, target, sizeof(line_));
                Turn(error, line_);
                Between(before, line_, spin_);
                for (float& v : spin_) {
                    v /= h;
                }
            }
            const float size = std::sqrt(Dot(line_, line_));
            for (float& v : line_) {
                v /= size;
            }
        }
    }

    bool known_ = false;
    float line_[3] = {0.0f, 0.0f, 1.0f};  // the blade that is shown, in the player's room
    float goal_[3] = {0.0f, 0.0f, 1.0f};  // where it really points
    float spin_[3] = {};                  // rad/s
    float amount_ = 0.0f;
};

}  // namespace tsv::nativeweight
