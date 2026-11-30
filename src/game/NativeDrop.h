#pragma once

// A katana or scabbard that has been let go: it falls, lies where it landed, and can be
// picked up again. No game or Windows code here, so it can be tested on its own.
//
// Everything is in the game's world (cm, z up). His carried objects follow his joints, so
// the caller turns the place into his space again for every image: then it stays where it
// is when he walks away. While it falls it asks for three rays straight down: under its
// bottom, middle and top, where it would lie. Without an answer, the floor is the height of
// his feet when it was let go.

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
inline constexpr float kPullSpeed = 290.0f;    // cm/s (twice 145, as the player asked)
inline constexpr float kRealisticSpeed = 500.0f;  // nearly in the hand already

// A nearer or further pull takes as long as one from here: 0.23 to 0.59 s at 290 cm/s.
inline constexpr float kPullNear = 68.0f;
inline constexpr float kPullFar = 170.0f;

// The default unless it is from 20 to 1000. Written so that NAN is the default too.
inline float ValidPullSpeed(float speed) {
    return speed >= 20.0f && speed <= 1000.0f ? speed : kPullSpeed;
}

// How near a hand has to be to pick something up: the same for everything.
inline float PickUpReach(bool realistic) { return realistic ? kReach : kPullReach; }

// The part of an object that can be taken hold of, along its own Z (cm, RE-NOTES.md).
struct Part {
    float from;
    float to;
};
inline constexpr Part kHandle{-23.7f, 0.0f};
inline constexpr Part kScabbardBody{-15.4f, 88.5f};

// All of an object along its Z, and about where it balances.
struct Body {
    Part all;
    float balance;
};
inline constexpr Body kKatana{{-23.7f, 85.6f}, 12.0f};
inline constexpr Body kScabbard{{-15.4f, 88.5f}, 36.5f};

inline constexpr float kEndGap = 3.0f;       // cm from each end to its ray
inline constexpr float kRayUp = 20.0f;       // a ray starts this far above, and 1 cm more
                                             // for each cm along (a 45 degree slope)
inline constexpr float kRayDown = 2000.0f;   // cm down from there
inline constexpr float kAnswerWait = 0.15f;  // s without an answer, then his feet's height
inline constexpr float kMostRise = 1.19f;    // it lies at 50 degrees at most

// Where three rays straight down start, and the object's height then.
struct GroundAsk {
    float from[3][3];
    float z;
};

struct GroundAnswer {
    bool hit[3];
    float height[3];
    float normal[3][3];
};

// A line along the ground: its height at the object's origin, and how much it rises for
// each cm. It rests on the two points that would hold it up, and goes under none.
struct RestLine {
    float height = 0.0f;
    float rise = 0.0f;
};
inline bool FindRest(const float at[3], const GroundAnswer& ground, float balance,
                     RestLine* out) {
    int known[3];
    int count = 0;
    for (int i = 0; i < 3; ++i) {
        if (ground.hit[i] && std::isfinite(ground.height[i])) {
            known[count++] = i;
        }
    }
    if (count == 0) {
        return false;
    }
    const float* h = ground.height;
    int a = known[0];
    int b = known[count - 1];
    if (count == 3) {
        const float straight = h[0] + (h[2] - h[0]) * (at[1] - at[0]) / (at[2] - at[0]);
        if (h[1] > straight) {  // a hump: it tips over the middle, to its heavier side
            a = balance < at[1] ? 0 : 1;
            b = a + 1;
        }
    }
    float rise = a == b ? 0.0f : (h[b] - h[a]) / (at[b] - at[a]);
    rise = std::fmax(-kMostRise, std::fmin(kMostRise, rise));
    float height = -1.0e30f;
    for (int i = 0; i < count; ++i) {
        height = std::fmax(height, h[known[i]] - rise * at[known[i]]);
    }
    *out = {height, rise};
    return true;
}

class Fallen {
public:
    bool active() const { return active_; }
    bool resting() const { return active_ && resting_; }
    const float* place() const { return place_; }
    bool answered() const { return answered_; }  // by the rays
    const RestLine& line() const { return line_; }

    // False, and nothing changes, unless everything can be read. The speed is limited.
    bool Drop(const float place[16], const float velocity[3], float floor,
              const Body& body = kKatana) {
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
        body_ = body;
        line_ = {floor, 0.0f};
        up_[0] = up_[1] = 0.0f;
        up_[2] = 1.0f;
        answered_ = false;
        seen_ = place_[14];
        age_ = 0.0f;
        active_ = true;
        resting_ = false;
        lying_ = 0.0f;
        return true;
    }

    // Which rays it needs now. False once it has landed.
    bool Ask(GroundAsk* ask) const {
        if (!active_ || lying_ > 0.0f) {
            return false;
        }
        float along[2], at[3];
        Heading(place_, along);
        Points(at);
        for (int i = 0; i < 3; ++i) {
            ask->from[i][0] = place_[12] + along[0] * at[i];
            ask->from[i][1] = place_[13] + along[1] * at[i];
            // From its height at the last answer, if that is higher. Then it cannot get
            // under the ground while it waits for the next one.
            ask->from[i][2] = std::fmax(seen_, place_[14]) + kRayUp + std::fabs(at[i]);
        }
        ask->z = place_[14];
        return true;
    }

    // The answer to one of its own questions. Without a hit, what it knew stays.
    void Answer(const GroundAsk& ask, const GroundAnswer& ground) {
        float at[3];
        Points(at);
        RestLine line;
        if (!active_ || lying_ > 0.0f || !FindRest(at, ground, body_.balance, &line)) {
            return;
        }
        line_ = line;
        answered_ = true;
        seen_ = ask.z;
        float up[3] = {0.0f, 0.0f, 0.0f};
        for (int i = 0; i < 3; ++i) {
            const float* n = ground.normal[i];
            if (ground.hit[i] && std::isfinite(n[0]) && std::isfinite(n[1]) && n[2] > 0.5f &&
                n[2] < 1.01f) {  // not a wall
                for (int k = 0; k < 3; ++k) {
                    up[k] += n[k];
                }
            }
        }
        const float size = std::hypot(up[0], up[1], up[2]);
        for (int k = 0; k < 3; ++k) {
            up_[k] = size > 0.5f ? up[k] / size : k == 2 ? 1.0f : 0.0f;
        }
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
        float flat[16];
        LieDown(flat);
        const float floor = flat[14];
        const bool ready = answered_ || age_ >= kAnswerWait || lying_ > 0.0f;
        age_ += dt;
        if (!ready || place_[14] > floor) {
            velocity_[2] -= kGravity * dt;
            for (int i = 0; i < 3; ++i) {
                place_[12 + i] += velocity_[i] * dt;
            }
        }
        if (lying_ > 0.0f || (ready && place_[14] <= floor)) {  // landed, and lies down
            if (lying_ == 0.0f) {
                place_[14] = floor;
                velocity_[0] = velocity_[1] = velocity_[2] = 0.0f;
                std::memcpy(landed_, place_, sizeof(landed_));
                LieDown(flat_);
            }
            lying_ = std::fmin(1.0f, lying_ + dt / 0.25f);
            nativedraw::Blend(landed_, flat_, lying_, place_);
            resting_ = lying_ >= 1.0f;
        }
    }

    // Where its three rays are along it.
    void Points(float at[3]) const {
        at[0] = body_.all.from + kEndGap;
        at[2] = body_.all.to - kEndGap;
        at[1] = 0.5f * (at[0] + at[2]);
    }

    // Which way it would lie, seen from above.
    static void Heading(const float from[16], float out[2]) {
        float size = std::hypot(from[8], from[9]);
        if (size > 0.1f) {
            out[0] = from[8] / size;
            out[1] = from[9] / size;
            return;
        }
        // Standing on its tip or handle: falls the way it faces.
        size = std::hypot(from[0], from[1]);
        out[0] = from[0] / size;
        out[1] = from[1] / size;
    }

    // The same place and direction, with the blade along the ground.
    void LieDown(float out[16]) const {
        std::memcpy(out, place_, 16 * sizeof(float));
        float along[2];
        Heading(place_, along);
        const float size = std::hypot(1.0f, line_.rise);
        const float z[3] = {along[0] / size, along[1] / size, line_.rise / size};
        // X is the widest side: out of the ground or into it, whichever is nearer, so it
        // lies on its side.
        const float dot = up_[0] * z[0] + up_[1] * z[1] + up_[2] * z[2];
        float x[3] = {up_[0] - dot * z[0], up_[1] - dot * z[1], up_[2] - dot * z[2]};
        const float length = std::hypot(x[0], x[1], x[2]);
        const float side = place_[2] < 0.0f ? -1.0f : 1.0f;
        const float lift = kThickness / std::fmax(0.5f, x[2] / length);
        for (float& v : x) {
            v *= side / length;
        }
        const float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2],
                            z[0] * x[1] - z[1] * x[0]};
        for (int i = 0; i < 3; ++i) {
            out[i] = x[i];
            out[4 + i] = y[i];
            out[8 + i] = z[i];
        }
        out[14] = line_.height + lift;
    }

    bool active_ = false;
    bool resting_ = false;
    float place_[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float landed_[16] = {};
    float flat_[16] = {};
    float velocity_[3] = {};
    float floor_ = 0.0f;
    float lying_ = 0.0f;
    Body body_ = kKatana;
    RestLine line_;
    float up_[3] = {0.0f, 0.0f, 1.0f};  // out of the ground
    bool answered_ = false;
    float seen_ = 0.0f;  // its height when it asked what was last answered
    float age_ = 0.0f;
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
