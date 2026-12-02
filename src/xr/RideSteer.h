#pragma once

#include <cmath>

// Steering the horse with the left stick alone. The game reads the stick against the
// main view, which faces where the player looks, so looking around steered the horse.
// While riding, the stick is turned by the gap between the horse and the view before the
// game gets it, so forward is the horse's own forward and a push to the side turns it,
// whichever way the player looks. Reins are planned for the beta; horse_gaze_steer.txt
// brings back steering by the view. Pure logic, tested in tests/stick_shift_selftest.cpp.
//
// Holding a heading (RideAim). Turning the stick by the horse's own heading made the
// stick's angle a goal that moved with the horse: a push 15 degrees off straight was
// always 15 degrees ahead of it, so the horse turned on and on. Logged on 2026-12-02: a
// thumb that meant straight ahead held 10 to 19 degrees to the left for ten seconds,
// and the horse went round at about 80 degrees a second. Now the horse is sent toward
// a heading kept in the world. It is where the horse faced when the push began; within
// the straight band it stays there (and drift is steered back), and past it the heading
// turns, as fast as the push is far to the side.
namespace tsv::xr {

inline constexpr bool kHorseByStickOnly = true;  // the default; the file turns it off

// Turns a stick push (x right, y forward) counter-clockwise by `angle` radians, seen
// from above. `angle` is the horse's heading minus the view's (the game's +Z up, headings
// counter-clockwise), so the game's goal, view + stick angle, becomes horse + stick angle.
inline void TurnStick(float x, float y, float angle, float* outX, float* outY) {
    if (!std::isfinite(angle) || !std::isfinite(x) || !std::isfinite(y)) {
        *outX = x;
        *outY = y;
        return;
    }
    const float c = std::cos(angle), s = std::sin(angle);
    const float forward = y, left = -x;
    const float turnedForward = forward * c - left * s;
    const float turnedLeft = forward * s + left * c;
    *outX = -turnedLeft;
    *outY = turnedForward;
}

inline constexpr float kSteerDegree = 0.0174532925f;

inline float WrapSteer(float a) {
    return std::remainder(a, 6.28318531f);
}

// The push's angle, counter-clockwise from straight ahead (radians).
inline float StickAngle(float x, float y) {
    return std::atan2(-x, y);
}

// The stick of the same size pointing to the world heading `aim`, for a game that reads
// it against the view heading `view`. With no aim it is left as it is.
inline void AimStick(float x, float y, float aim, float view, float* outX, float* outY) {
    const float size = std::hypot(x, y);
    if (!std::isfinite(aim) || !std::isfinite(view) || !std::isfinite(size)) {
        *outX = x;
        *outY = y;
        return;
    }
    const float angle = WrapSteer(aim - view);
    *outX = -std::sin(angle) * size;
    *outY = std::cos(angle) * size;
}

// ride_steer.txt: <straight band deg> <turn rate deg/s> <lead deg>.
struct SteerTuning {
    // Bout 26: "a bit too sensitive" at 10 and 120 deg/s, a linear curve; bout 27: "much
    // stickier" at 15 and 80, the square. Between: 10, 100, and the power 1.5.
    float band = 10.0f * kSteerDegree;  // a push this close to straight ahead holds it (was 20: veering was hard)
    float rate = 100.0f * kSteerDegree;  // radians a second, at a push fully to the side
    float lead = 30.0f * kSteerDegree;  // how far the heading may run ahead of the horse
};
inline bool ValidBand(float degrees) {
    return degrees >= 0.0f && degrees <= 45.0f;
}
inline bool ValidRate(float degreesPerSecond) {  // 0 steers from the horse, as before
    return degreesPerSecond == 0.0f ||
           (degreesPerSecond >= 10.0f && degreesPerSecond <= 360.0f);
}
inline bool ValidLead(float degrees) {
    return degrees >= 5.0f && degrees <= 90.0f;
}

// How fast the held heading turns (radians a second, counter-clockwise) for a push at
// `angle` from straight ahead: none within the band, then growing with the power 1.25 of
// the push past it (small pushes turn gently), up to the full rate with the stick fully to
// the side. Bout 26 linear: too sensitive; bout 27 power 2: much stickier; bout 28 power
// 1.5: "turning good" but "too sticky"; so 1.25.
inline float TurnRate(float angle, const SteerTuning& tuning) {
    const float size = std::fabs(angle);
    if (!std::isfinite(size) || size <= tuning.band) {
        return 0.0f;
    }
    const float quarter = 1.57079633f;
    const float span = quarter - tuning.band;
    const float share = span > 0.0f ? std::fmin(1.0f, (size - tuning.band) / span) : 1.0f;
    return std::copysign(tuning.rate * share * std::sqrt(std::sqrt(share)), angle);
}

class RideAim {
public:
    enum class State { Off, Straight, Turning };
    static constexpr float kPushed = 0.2f;  // a smaller push leaves the stick as it is
    static constexpr float kBack = 1.91986218f;  // 110 degrees: past it, turning round
    static constexpr float kGrace = 0.3f;   // seconds let go before the heading is new
    static constexpr float kSettle = 5.0f * kSteerDegree;

    State state() const { return state_; }
    float aim() const { return aim_; }  // world heading, while not Off

    void Reset() {
        state_ = State::Off;
        released_ = 0.0f;
    }

    // `horse` is its world heading (radians). Returns the world heading the push should
    // point to, or NAN to leave the stick to the old steering: off, not riding, a small
    // push, or a pull back past 110 degrees (HorseBack, turning round).
    float Update(float x, float y, float horse, float dt, const SteerTuning& tuning) {
        if (!(tuning.rate > 0.0f) || !std::isfinite(horse) || !std::isfinite(x) ||
            !std::isfinite(y) || !(dt >= 0.0f) || dt > 0.5f) {
            Reset();
            return NAN;
        }
        if (std::hypot(x, y) < kPushed) {
            released_ += dt;
            if (released_ > kGrace) {
                Reset();
            }
            return NAN;
        }
        const float angle = StickAngle(x, y);
        if (std::fabs(angle) > kBack) {
            Reset();
            return NAN;
        }
        released_ = 0.0f;
        if (state_ == State::Off) {
            aim_ = horse;
            state_ = State::Straight;
        }
        const float rate = TurnRate(angle, tuning);
        if (rate != 0.0f) {
            aim_ = WrapSteer(aim_ + rate * dt);
            state_ = State::Turning;
        } else {
            if (state_ == State::Turning) {
                // Straight again: hold about where the horse is now, not where the turn
                // had run ahead to.
                Limit(horse, kSettle);
            }
            state_ = State::Straight;
        }
        Limit(horse, tuning.lead);
        return aim_;
    }

private:
    void Limit(float horse, float most) {
        const float lead = WrapSteer(aim_ - horse);
        if (std::fabs(lead) > most) {
            aim_ = WrapSteer(horse + std::copysign(most, lead));
        }
    }

    State state_ = State::Off;
    float aim_ = 0.0f;
    float released_ = 0.0f;
};

}  // namespace tsv::xr
