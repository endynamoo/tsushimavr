#pragma once

// Mushin's grip (the owner, 2026-12-07; docs/MUSHIN.md "Footing and the hilt"). No game or
// Windows code here, so it can be tested on its own (tests/mushin_grip_selftest.cpp).
//
// Footing: "it makes the movement very ice skatey when it should be better than the default
// movement. You should have more friction and be able to move easier and have more control. If
// it means ramping the momentum and clamping it so it doesn't break the physics in the game,
// let's do that." In the focus, on foot: the walk/run's acceleration limit times `grip`, its turn
// times `turn`, a quick stop when the stick is let go (`stop`), and every step held to `top`.
// The stop and the top only ever shorten the game's step, so they never push Jin anywhere the
// game's own capsule sweep did not.

#include <cmath>
#include <cstdint>

namespace tsv::mushingrip {

// --- The tunables (mushin.txt "grip", "turn", "stop", "top") ----------------------------------

inline constexpr float kGripDefault = 3.0f;  // x the walk/run's acceleration limit
inline constexpr float kGripLeast = 1.0f;    // 1: the game's own
inline constexpr float kGripMost = 8.0f;
inline constexpr float kTurnDefault = 2.0f;  // x his turn (on top of his clock)
inline constexpr float kTurnLeast = 1.0f;
inline constexpr float kTurnMost = 4.0f;
inline constexpr float kStopDefault = 0.08f;  // s, the stop's time constant (0: off)
inline constexpr float kStopMost = 1.0f;
inline constexpr float kTopDefault = 900.0f;  // cm/s in real time, his fastest step
inline constexpr float kTopLeast = 300.0f;
inline constexpr float kTopMost = 3000.0f;  // MushinLayers.h kTravelMost

struct Tuning {
    float grip = kGripDefault;
    float turn = kTurnDefault;
    float stop = kStopDefault;
    float top = kTopDefault;
};

// The game's walk/run acceleration limit is 2250 cm/s^2 (the move request's +0x08; research
// MOVEMENT-CONTROL-RESEARCH-2026-12-06.md). Never more than this, whatever `grip`.
inline constexpr float kAccelMost = 30000.0f;

// The acceleration limit `accel` (cm/s^2, the request's) made `grip` times firmer. Anything not
// sane is left as the game's.
inline float GripAccel(float accel, float grip) {
    if (!std::isfinite(accel) || !(accel > 0.0f) || accel > kAccelMost || !std::isfinite(grip) ||
        !(grip > 1.0f)) {
        return accel;
    }
    const float out = accel * (grip > kGripMost ? kGripMost : grip);
    return out > kAccelMost ? kAccelMost : out;
}

// The walk skill's turn spring is given at most this dt (s): a spring stepped much further at
// once may overshoot.
inline constexpr float kTurnDtMost = 0.05f;

// The turn's dt `clockDt` (already his clock's: MoveSolve.h TurnDt) made `turn` times longer,
// held to kTurnDtMost (never shorter than `clockDt`). Only when the clock made it his (`clockDt`
// over the game's `gameDt`): outside the focus the game's turn is left.
inline float TurnDt(float clockDt, float gameDt, float turn) {
    if (!std::isfinite(clockDt) || !std::isfinite(gameDt) || !(clockDt > gameDt) ||
        !std::isfinite(turn) || !(turn > 1.0f)) {
        return clockDt;
    }
    const float out = clockDt * (turn > kTurnMost ? kTurnMost : turn);
    if (out > kTurnDtMost) return clockDt > kTurnDtMost ? clockDt : kTurnDtMost;
    return out;
}

// --- The stop -----------------------------------------------------------------------------------

inline constexpr float kStickPushed = 0.3f;    // pushed this far, a stop may follow
inline constexpr float kStickLetGo = 0.15f;    // under this, the stick is let go
inline constexpr float kStoppedUnder = 50.0f;  // cm/s of the game's step: he has stopped
inline constexpr float kBrakeMost = 1.5f;      // s: never braked longer than this

// When the stick is let go after it was pushed, his step is shortened by exp(-t/stop): from a
// 600 cm/s run he stops within about 50 cm (0.08 s), not the game's slide. It lasts until the
// game's own step is under kStoppedUnder, the stick is pushed again, or kBrakeMost.
class Brake {
public:
    // `stick` 0 to 1 (negative: not known, nothing is done); `speed` the game's step (cm/s, real);
    // `dt` real s; `stop` s (0: off); `footing`: this step is his walk/run's (a dodge, a jump or
    // a vault is never braked, but the stop's time goes on). Returns the step's weight, 0 to 1.
    float Update(float stick, float speed, float dt, float stop, bool footing) {
        if (!(stop > 0.0f) || !std::isfinite(stop) || !std::isfinite(stick) || stick < 0.0f ||
            !(dt > 0.0f) || dt > 0.25f) {
            braking_ = false;
            weight_ = 1.0f;
            return 1.0f;
        }
        if (stick >= kStickLetGo) {
            armed_ = armed_ || stick >= kStickPushed;
            braking_ = false;
            weight_ = 1.0f;
            return 1.0f;
        }
        if (armed_) {
            armed_ = false;
            braking_ = true;
            t_ = 0.0f;
            ++stops_;
        }
        if (!braking_) {
            weight_ = 1.0f;
            return 1.0f;
        }
        t_ += dt;
        if (t_ > kBrakeMost || !(speed >= kStoppedUnder)) {
            braking_ = false;
            weight_ = 1.0f;
            return 1.0f;
        }
        weight_ = std::exp(-t_ / (stop > kStopMost ? kStopMost : stop));
        if (!footing) return 1.0f;
        ++braked_;
        return weight_;
    }

    void Reset() {
        armed_ = braking_ = false;
        t_ = 0.0f;
        weight_ = 1.0f;
    }

    bool braking() const { return braking_; }
    uint32_t stops() const { return stops_; }    // stops begun, in all
    uint32_t braked() const { return braked_; }  // steps shortened, in all

private:
    bool armed_ = false;
    bool braking_ = false;
    float t_ = 0.0f;
    float weight_ = 1.0f;
    uint32_t stops_ = 0;
    uint32_t braked_ = 0;
};

// The step `length` cm in `dt` real s, held to `top` cm/s: the factor (0 to 1) that does it.
inline float TopScale(float length, float dt, float top) {
    if (!(dt > 0.0f) || !std::isfinite(length) || !(length > 0.0f) || !std::isfinite(top) ||
        !(top > 0.0f)) {
        return 1.0f;
    }
    const float most = top * dt;
    return length > most ? most / length : 1.0f;
}

// One of Jin's steps in the focus (RoomMove.cpp's move hook): `step` (cm, X and Y, the game's as
// made, stretched or not) is shortened in place by the stop and held to `top`. `stick` 0 to 1
// (negative: not known). Returns what was done, for the log.
struct StepDone {
    float weight = 1.0f;  // the stop's
    float top = 1.0f;     // the top speed's
    float speed = 0.0f;   // cm/s, as made
};

inline StepDone Step(Brake* brake, float step[2], float dt, float stick, bool footing,
                     const Tuning& t) {
    StepDone d;
    if (!std::isfinite(step[0]) || !std::isfinite(step[1]) || !(dt > 0.0f)) return d;
    const float length = std::sqrt(step[0] * step[0] + step[1] * step[1]);
    d.weight = brake->Update(stick, length / dt, dt, t.stop, footing);
    const float braked = length * d.weight;
    d.top = TopScale(braked, dt, t.top);
    const float k = d.weight * d.top;
    if (k < 1.0f) {
        step[0] *= k;
        step[1] *= k;
    }
    d.speed = length * k / dt;
    return d;
}

}  // namespace tsv::mushingrip
