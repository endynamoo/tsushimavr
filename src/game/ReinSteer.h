#pragma once

// Loose steering by the reins (the owner, bout 131, 2026-12-04: "it needs to be looser
// controls. It's kind of difficult right now to really dictate which way the horse moves
// through motion. So we need to simplify that and make it as easy as possible.").
//
// Reins.h uses these. Only how far the held hands are moved from their neutral counts:
//   - to a side: the turn. The middle of the held hands, `dead` cm of it steers nothing, and
//     past that it grows on a smooth curve to a full turn at `side` cm (15 by default).
//   - back: slow, then stop (both hands, the lesser of the two).
//   - forward: past `push` cm, the gallop (both hands, the lesser of the two).
// No steering by one hand pulled more than the other, and none by how a hand is turned.
// The neutral is where the hands took the reins. While a hand is within the dead zone it
// follows the hand slowly (`recentre` s), so posture drift never becomes a turn. Pure logic,
// tested in tests/rein_hands_selftest.cpp.

#include <cmath>

namespace tsv::reinsteer {

// `v` (cm) to -1..1: 0 within `dead`, then a smooth step up to 1 (with the sign of `v`) at
// `full` and past it. Gentle at first, so a small move is a small turn, and saturating, so a
// hand need not go far.
inline float Curve(float v, float dead, float full) {
    if (!std::isfinite(v)) {
        return 0.0f;
    }
    const float size = std::fabs(v);
    if (!(size > dead)) {
        return 0.0f;
    }
    const float span = full - dead;
    const float t = span > 0.0f ? std::fmin(1.0f, (size - dead) / span) : 1.0f;
    return std::copysign(t * t * (3.0f - 2.0f * t), v);
}

// The share of the way an exponential follow over `seconds` goes in `dt`. 0 for a time that is
// not usable (none, a stall, or no time constant).
inline float Follow(float dt, float seconds) {
    if (!(seconds > 0.0f) || !(dt > 0.0f) || dt > 0.5f) {
        return 0.0f;
    }
    return 1.0f - std::exp(-dt / seconds);
}

// A neutral that follows the hand slowly while the hand is within its dead zone. `offset` is
// the hand from the neutral; both are moved, so the hand stays where it is. True if it moved.
inline bool Recentre(float* neutral, float* offset, bool inDeadZone, float dt, float seconds) {
    if (!inDeadZone || !std::isfinite(*offset)) {
        return false;
    }
    const float k = Follow(dt, seconds);
    if (!(k > 0.0f)) {
        return false;
    }
    *neutral += *offset * k;
    *offset *= 1.0f - k;
    return true;
}

// The gallop from the hands pushed forward (`forward` cm, the lesser of the held hands), with
// a little hysteresis so that it does not flicker at the line. `push` 0 turns it off.
inline bool Spur(bool was, float forward, float push) {
    if (!(push > 0.0f) || !std::isfinite(forward)) {
        return false;
    }
    return was ? forward > push * 0.6f : forward >= push;
}

// The flick of the reins (bout 134, the owner: "when I do this mushing with my hands it should
// sprint"): the held hands' middle snapping forward and down quickly. Fed its place each
// update (horse frame: x forward, z up, cm); true once for each flick: at least `distance` cm
// forward (and down, which counts half) within kWindow seconds, and not within kRest seconds
// of the last one.
class Flick {
public:
    static constexpr float kWindow = 0.15f;
    static constexpr float kRest = 0.4f;
    static constexpr int kSamples = 32;

    void Reset() {
        count_ = 0;
        since_ = kRest;
    }

    bool Update(float x, float z, float dt, float distance) {
        if (!(distance > 0.0f) || !std::isfinite(x) || !std::isfinite(z) || !(dt >= 0.0f) ||
            dt > 0.25f) {
            Reset();
            return false;
        }
        if (dt == 0.0f) {
            return false;  // no time has passed: no speed to measure
        }
        since_ += dt;
        // Age the samples, drop the ones past the window, and add this one.
        int kept = 0;
        for (int i = 0; i < count_; ++i) {
            Sample s = samples_[i];
            s.age += dt;
            if (s.age <= kWindow) {
                samples_[kept++] = s;
            }
        }
        count_ = kept;
        if (count_ == kSamples) {
            for (int i = 1; i < count_; ++i) {
                samples_[i - 1] = samples_[i];
            }
            --count_;
        }
        samples_[count_++] = {x, z, 0.0f};
        if (since_ < kRest) {
            return false;
        }
        for (int i = 0; i + 1 < count_; ++i) {
            const float forward = x - samples_[i].x;
            const float down = samples_[i].z - z;
            if (forward > 0.0f && forward + 0.5f * std::fmax(0.0f, down) >= distance) {
                since_ = 0.0f;
                count_ = 0;
                return true;
            }
        }
        return false;
    }

private:
    struct Sample {
        float x, z, age;
    };
    Sample samples_[kSamples] = {};
    int count_ = 0;
    float since_ = kRest;
};

// The grip on the reins, from the controller's analog grip (0 to 1). Pressed at kPress, as the
// game's grips; let go below kPress, or as soon as the squeeze falls kLoosen below the
// strongest it was while held (bout 134, the owner: "If I let go, it should let go": a
// controller's grip can read above half while the hand has opened). After such a let-go,
// squeezing kLoosen harder again (or a new press from below kPress) takes it again.
class GripLatch {
public:
    static constexpr float kPress = 0.5f;
    static constexpr float kLoosen = 0.3f;

    bool Update(float value) {
        if (!std::isfinite(value)) {
            value = 0.0f;
        }
        if (held_) {
            peak_ = std::fmax(peak_, value);
            if (value < kPress || value < peak_ - kLoosen) {
                held_ = false;
                low_ = value;
            }
        } else {
            low_ = std::fmin(low_, value);
            if (value >= kPress && value >= low_ + kLoosen * 0.67f) {
                held_ = true;
                peak_ = value;
            }
        }
        return held_;
    }

    bool held() const { return held_; }

private:
    bool held_ = false;
    float peak_ = 0.0f;
    float low_ = 0.0f;
};

}  // namespace tsv::reinsteer
