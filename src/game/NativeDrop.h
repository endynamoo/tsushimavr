#pragma once

// A katana or scabbard that has been let go: it falls, lies where it landed, and can be
// picked up again. No game or Windows code here, so it can be tested on its own.
//
// Everything is in the game's world (cm, z up). His carried objects follow his joints, so
// the caller turns the place into his space again for every image: then it stays where it
// is when he walks away. The game's collision code has not been found, so the floor is
// the height of his feet when it was let go. That is wrong on slopes and stairs.

#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/NativeDraw.h"
#include "game/NativeSword.h"

namespace tsv::nativedrop {

inline constexpr uintptr_t kClockOffset = 0x1489DF4;  // the game's clock, 1440 a second
inline constexpr float kGravity = 981.0f;      // cm/s^2
inline constexpr float kMostSpeed = 1200.0f;   // cm/s, so a bad sample cannot lose it
inline constexpr float kThickness = 3.0f;      // cm above the floor when it lies there
inline constexpr float kReach = 45.0f;         // cm from a hand to its line
inline constexpr float kPullReach = 200.0f;    // the same for a force pull
// The scabbard's while the katana is in the other hand, so that LG can still guard.
inline constexpr float kGuardReach = 60.0f;
inline constexpr float kPullSpeed = 120.0f;    // cm/s (170 was too fast, 85 too slow)
inline constexpr float kRealisticSpeed = 500.0f;  // nearly in the hand already

// A nearer or further pull takes as long as one from here: 0.57 to 1.4 s at 120 cm/s.
inline constexpr float kPullNear = 68.0f;
inline constexpr float kPullFar = 170.0f;

// The default unless it is from 20 to 1000. Written so that NAN is the default too.
inline float ValidPullSpeed(float speed) {
    return speed >= 20.0f && speed <= 1000.0f ? speed : kPullSpeed;
}

// How near the left hand has to be to a dropped scabbard.
inline float ScabbardReach(bool realistic, bool katanaInHand) {
    return realistic ? kReach : katanaInHand ? kGuardReach : kPullReach;
}

// The part of an object that can be taken hold of, along its own Z (cm, RE-NOTES.md).
struct Part {
    float from;
    float to;
};
inline constexpr Part kHandle{-23.7f, 0.0f};
inline constexpr Part kScabbardBody{-15.4f, 88.5f};

class Fallen {
public:
    bool active() const { return active_; }
    bool resting() const { return active_ && resting_; }
    const float* place() const { return place_; }

    // False, and nothing changes, unless everything can be read. The speed is limited.
    bool Drop(const float place[16], const float velocity[3], float floor) {
        if (!nativesword::Rigid(place) || !std::isfinite(floor) ||
            !std::isfinite(velocity[0]) || !std::isfinite(velocity[1]) ||
            !std::isfinite(velocity[2])) {
            return false;
        }
        std::memcpy(place_, place, sizeof(place_));
        const float speed = std::hypot(velocity[0], velocity[1], velocity[2]);
        for (int i = 0; i < 3; ++i) {
            velocity_[i] = velocity[i] * (speed > kMostSpeed ? kMostSpeed / speed : 1.0f);
        }
        floor_ = floor;
        active_ = true;
        resting_ = false;
        lying_ = 0.0f;
        return true;
    }

    void Clear() { *this = Fallen(); }

    void Update(float dt) {
        if (!active_ || resting_ || !(dt > 0.0f)) {
            return;
        }
        // In short steps, so that a long image cannot fall through the floor.
        for (float left = std::fmin(dt, 0.25f); left > 1.0e-5f && !resting_;) {
            const float step = std::fmin(left, 0.005f);
            left -= step;
            Step(step);
        }
    }

    // How far a point is from the part of it that can be held.
    float Distance(const float point[3], const Part& part) const {
        if (!active_ || !std::isfinite(point[0]) || !std::isfinite(point[1]) ||
            !std::isfinite(point[2])) {
            return 1.0e9f;
        }
        float local[3];
        if (!nativedraw::ToLocal(point, place_, local)) {
            return 1.0e9f;
        }
        const float z = std::fmax(part.from, std::fmin(part.to, local[2]));
        return std::hypot(local[0], local[1], local[2] - z);
    }

private:
    void Step(float dt) {
        const float floor = floor_ + kThickness;
        if (place_[14] > floor) {
            velocity_[2] -= kGravity * dt;
            for (int i = 0; i < 3; ++i) {
                place_[12 + i] += velocity_[i] * dt;
            }
        }
        if (place_[14] <= floor) {  // landed: stops there, and lies down
            place_[14] = floor;
            velocity_[0] = velocity_[1] = velocity_[2] = 0.0f;
            if (lying_ == 0.0f) {
                std::memcpy(landed_, place_, sizeof(landed_));
                LieDown(landed_, flat_);
            }
            lying_ = std::fmin(1.0f, lying_ + dt / 0.25f);
            nativedraw::Blend(landed_, flat_, lying_, place_);
            resting_ = lying_ >= 1.0f;
        }
    }

    // The same place and direction, with the blade level.
    static void LieDown(const float from[16], float out[16]) {
        std::memcpy(out, from, 16 * sizeof(float));
        float z[3] = {from[8], from[9], 0.0f};
        float size = std::hypot(z[0], z[1]);
        if (!(size > 0.1f)) {  // standing on its tip or handle: falls the way it faces
            z[0] = from[0];
            z[1] = from[1];
            size = std::hypot(z[0], z[1]);
        }
        z[0] /= size;
        z[1] /= size;
        // X is the widest side: up or down, whichever is nearer, so it lies on its side.
        const float up = from[2] < 0.0f ? -1.0f : 1.0f;
        const float x[3] = {0.0f, 0.0f, up};
        const float y[3] = {z[1] * x[2], -z[0] * x[2], 0.0f};
        for (int i = 0; i < 3; ++i) {
            out[i] = x[i];
            out[4 + i] = y[i];
            out[8 + i] = z[i];
        }
    }

    bool active_ = false;
    bool resting_ = false;
    float place_[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float landed_[16] = {};
    float flat_[16] = {};
    float velocity_[3] = {};
    float floor_ = 0.0f;
    float lying_ = 0.0f;
};

// How fast a hand has moved over its last 0.1 s, for a throw.
class HandSpeed {
public:
    void Add(const float point[3], float dt) {
        if (!(dt > 0.0f && dt <= 0.1f) || !std::isfinite(point[0]) ||
            !std::isfinite(point[1]) || !std::isfinite(point[2])) {
            *this = HandSpeed();  // a gap: the old places say nothing about its speed now
            return;
        }
        if (!known_) {
            std::memcpy(last_, point, sizeof(last_));
            known_ = true;
            return;
        }
        const float share = 1.0f - std::exp(-dt / 0.04f);
        for (int i = 0; i < 3; ++i) {
            velocity_[i] += ((point[i] - last_[i]) / dt - velocity_[i]) * share;
            last_[i] = point[i];
        }
    }
    const float* velocity() const { return velocity_; }

private:
    bool known_ = false;
    float last_[3] = {};
    float velocity_[3] = {};
};

// Brings it from where it was to the hand, smoothly. The hand can move meanwhile.
class ForcePull {
public:
    bool active() const { return active_; }

    bool Start(const float from[16], float distance, float speed) {
        if (!nativesword::Rigid(from) || !std::isfinite(distance)) {
            return false;
        }
        std::memcpy(from_, from, sizeof(from_));
        seconds_ = std::fmax(kPullNear, std::fmin(kPullFar, distance)) / ValidPullSpeed(speed);
        time_ = 0.0f;
        active_ = true;
        return true;
    }

    // Where it is now, on its way to `hand`. False, and `out` untouched, when it is there.
    bool Update(float dt, const float hand[16], float out[16]) {
        if (!active_) {
            return false;
        }
        time_ += dt > 0.0f ? dt : 0.0f;
        if (time_ >= seconds_ ||
            !nativedraw::Blend(from_, hand, nativedraw::SmoothStep(0.0f, seconds_, time_), out)) {
            active_ = false;
            return false;
        }
        return true;
    }

private:
    bool active_ = false;
    float from_[16] = {};
    float seconds_ = kPullNear / kPullSpeed;
    float time_ = 0.0f;
};

enum class Moved {
    No,
    Travelled,
    Loaded,
};

// Tells fast travel from dying and from loading a save. All of them restart the game's
// clock (headset, 2026-11-30: 121 after a fast travel and 82 after what was probably a
// death), so the player's own steps decide: START in play opens the map, and Y on it
// travels. This is from ONE real fast travel, so it is temporary. The game has a
// FastTravel restart flag (0x10, see 0x831C30), but where it is kept was not found.
class TravelWatch {
public:
    // Call it for every image in play. Times are in ms: `start` and `y` are the last
    // presses, or 0.
    Moved Update(int32_t clock, uint64_t now, uint64_t start, uint64_t y) {
        Moved moved = Moved::No;
        if (known_ && clock < clock_) {
            const bool map = start != 0 && start + kBefore >= last_ && start <= last_ + kAfter;
            moved = map && y > start && y <= now ? Moved::Travelled : Moved::Loaded;
        }
        known_ = true;
        clock_ = clock;
        last_ = now;
        return moved;
    }

private:
    static constexpr uint64_t kBefore = 1500;  // START to the last image in play
    static constexpr uint64_t kAfter = 1000;
    bool known_ = false;
    int32_t clock_ = 0;
    uint64_t last_ = 0;
};

}  // namespace tsv::nativedrop
