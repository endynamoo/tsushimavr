#pragma once

// Steps for room scale: a foot stays where it is on the ground until the body has moved
// too far from it, and then it steps. No game code here, so it can be tested on its own
// (native_step_selftest).
//
// Everything is in the game's world (cm, Z up). "Home" is where the game, and the mod's
// other edits, put each ankle. Only X and Y are planted: the height is always home's, so
// the game still finds the ground.

#include <algorithm>
#include <cmath>

namespace tsv::nativestep {

inline constexpr float kTrigger = 14.0f;    // cm from home: it steps
inline constexpr float kSettle = 4.0f;      // the same once he has stopped
inline constexpr float kSettleTime = 0.25f; // s after he stops
inline constexpr float kStopped = 8.0f;     // cm/s
inline constexpr float kMostApart = 45.0f;  // cm from home: further, it has to slide
inline constexpr float kSlow = 0.30f;       // s for a step
inline constexpr float kFast = 0.15f;
inline constexpr float kFastSpeed = 150.0f; // cm/s for the fastest steps
inline constexpr float kLead = 0.5f;        // of a step's time, ahead of the body
inline constexpr float kMostLead = 20.0f;   // cm
inline constexpr float kLift = 8.0f;        // cm at most
inline constexpr float kBeside = 10.0f;     // cm: a step lands this far beside the other
inline constexpr float kBesideShare = 0.6f; // foot, or this much of the usual distance
inline constexpr float kFade = 0.12f;       // s to take the feet over, or give them back
inline constexpr float kJump = 100.0f;      // cm in one image: a teleport

inline float Smooth(float t) {
    t = std::fmax(0.0f, std::fmin(1.0f, t));
    return t * t * (3.0f - 2.0f * t);
}

class Stepper {
public:
    int stepping() const { return foot_; }  // 0 left, 1 right, or -1
    unsigned steps() const { return steps_; }
    float weight() const { return weight_; }

    // Where each ankle should be drawn. Returns false when that is simply home.
    bool Update(const float home[2][3], bool active, float dt, float out[2][3]) {
        bool ok = dt > 0.0f && dt <= 0.5f;
        for (int side = 0; side < 2; ++side) {
            for (int i = 0; i < 3; ++i) {
                out[side][i] = home[side][i];
                ok = ok && std::isfinite(home[side][i]);
            }
        }
        const float middle[2] = {0.5f * (home[0][0] + home[1][0]),
                                 0.5f * (home[0][1] + home[1][1])};
        if (!ok || (valid_ && !(std::hypot(middle[0] - middle_[0],
                                           middle[1] - middle_[1]) < kJump))) {
            valid_ = false;
            weight_ = 0.0f;
            foot_ = -1;
            return false;
        }
        if (!valid_) {
            valid_ = true;
            weight_ = 0.0f;
            Reset(home, middle);
        }
        const float share = 1.0f - std::exp(-dt / 0.06f);
        for (int i = 0; i < 2; ++i) {
            velocity_[i] += ((middle[i] - middle_[i]) / dt - velocity_[i]) * share;
            middle_[i] = middle[i];
        }
        if (!active && weight_ <= 0.0f) {
            Reset(home, middle);
            return false;
        }
        weight_ = active ? std::fmin(1.0f, weight_ + dt / kFade)
                         : std::fmax(0.0f, weight_ - dt / kFade);

        const float speed = std::hypot(velocity_[0], velocity_[1]);
        stopped_ = speed < kStopped ? stopped_ + dt : 0.0f;
        if (foot_ < 0 && active) {
            Choose(home);
        }
        if (foot_ >= 0) {
            Step(home, speed, dt);
        }
        const float w = Smooth(weight_);
        for (int side = 0; side < 2; ++side) {
            float off[2] = {at_[side][0] - home[side][0], at_[side][1] - home[side][1]};
            const float size = std::hypot(off[0], off[1]);
            if (size > kMostApart) {  // out of reach
                for (int i = 0; i < 2; ++i) {
                    off[i] *= kMostApart / size;
                    at_[side][i] = home[side][i] + off[i];
                }
            }
            out[side][0] = home[side][0] + off[0] * w;
            out[side][1] = home[side][1] + off[1] * w;
        }
        if (foot_ >= 0) {
            out[foot_][2] += lift_ * w;
        }
        return weight_ > 0.0f;
    }

private:
    void Reset(const float home[2][3], const float middle[2]) {
        for (int side = 0; side < 2; ++side) {
            at_[side][0] = home[side][0];
            at_[side][1] = home[side][1];
        }
        for (int i = 0; i < 2; ++i) {
            middle_[i] = middle[i];
            velocity_[i] = 0.0f;
        }
        foot_ = -1;
        stopped_ = 0.0f;
        lift_ = 0.0f;
    }

    // Which foot steps next, if either. When both are as far off, it is the one on the
    // side he moves to, so that his legs do not cross. Straight ahead, they take turns.
    void Choose(const float home[2][3]) {
        const float limit = stopped_ >= kSettleTime ? kSettle : kTrigger;
        float best = -1.0e9f;
        int chosen = -1;
        for (int side = 0; side < 2; ++side) {
            const float off[2] = {home[side][0] - at_[side][0],
                                  home[side][1] - at_[side][1]};
            const float size = std::hypot(off[0], off[1]);
            if (size < limit) {
                continue;
            }
            const float outward = ((home[side][0] - middle_[0]) * off[0] +
                                   (home[side][1] - middle_[1]) * off[1]) / size;
            const float score = size + 0.5f * outward + (side == last_ ? -0.5f : 0.0f);
            if (score > best) {
                best = score;
                chosen = side;
            }
        }
        if (chosen >= 0) {
            foot_ = last_ = chosen;
            time_ = 0.0f;
            from_[0] = at_[chosen][0];
            from_[1] = at_[chosen][1];
            ++steps_;
        }
    }

    void Step(const float home[2][3], float speed, float dt) {
        const float quick = std::fmin(1.0f, speed / kFastSpeed);
        const float length = kSlow + (kFast - kSlow) * quick;
        time_ = std::fmin(1.0f, time_ + dt / length);
        float lead[2] = {velocity_[0] * length * kLead, velocity_[1] * length * kLead};
        const float size = std::hypot(lead[0], lead[1]);
        if (size > kMostLead) {
            lead[0] *= kMostLead / size;
            lead[1] *= kMostLead / size;
        }
        float to[2] = {home[foot_][0] + lead[0], home[foot_][1] + lead[1]};
        // It lands on its own side of the other foot, so that his legs do not cross.
        const int other = 1 - foot_;
        const float side[2] = {home[foot_][0] - home[other][0],
                               home[foot_][1] - home[other][1]};
        const float apart = std::hypot(side[0], side[1]);
        if (apart > 1.0f) {
            const float beside = ((to[0] - at_[other][0]) * side[0] +
                                  (to[1] - at_[other][1]) * side[1]) / apart;
            const float more = std::fmin(kBeside, kBesideShare * apart) - beside;
            if (more > 0.0f) {
                to[0] += side[0] / apart * more;
                to[1] += side[1] / apart * more;
            }
        }
        const float share = Smooth(time_);
        for (int i = 0; i < 2; ++i) {
            at_[foot_][i] = from_[i] + (to[i] - from_[i]) * share;
        }
        const float distance = std::hypot(to[0] - from_[0], to[1] - from_[1]);
        lift_ = std::fmin(kLift, 1.5f + 0.25f * distance) * std::sin(3.1415927f * time_);
        if (time_ >= 1.0f) {
            foot_ = -1;
            lift_ = 0.0f;
        }
    }

    bool valid_ = false;
    float at_[2][2] = {};  // where each foot is, X and Y
    float from_[2] = {};
    float middle_[2] = {};
    float velocity_[2] = {};
    float weight_ = 0.0f;
    float stopped_ = 0.0f;
    float time_ = 0.0f;
    float lift_ = 0.0f;
    int foot_ = -1;
    int last_ = 1;
    unsigned steps_ = 0;
};

}  // namespace tsv::nativestep
