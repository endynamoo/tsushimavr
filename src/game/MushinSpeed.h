#pragma once

// Mushin's speed (mushin.txt "speed <x>", default 2; 1 is off). The owner, 2026-12-08: "In
// Mushin, give Jin twice the sprint speed he would have had if he was sprinting, then back to
// normal once it ends. Account for jumping, dodging, anything like that, so it doesn't break the
// Mushin flow."
//
// No game or Windows code here (tested in mushin_drain_selftest); RoomMove.cpp's move hook runs
// it on Jin's step, after the focus's own travel and footing, so the step it sees is his
// real-time step (native locomotion or the layered travel already made it so): what the player
// feels.
//
// How: his ground step (X and Y only, never the height) is made `speed` x `lift` longer, where
// the lift brings his gait up to the game's sprint: sprint / max(his speed now, the run speed),
// between 1 and sprint / run (the walk/run skill's own speeds, MushinLoco.h Snapshot: +0x8C run,
// +0x94 sprint). Running, he moves as if sprinting, times `speed`; sprinting, the sprint times
// `speed`; a walk is lifted as a run is (never more than sprint / run), so a gentle stick stays
// gentle. Without the skill's speeds the lift is 1 (just `speed`).
//
// Only his own ground locomotion: every move solve of his since the last update was the walk/run
// skill's and none fell (MoveSolve.h Caller::WalkRun, no air branch). A jump, a vault, a fall, a
// landing, a dodge or a roll (an animation skill), a climb, the horse, a pair, a finisher, the
// game's moves and the mod's strike dash (its own pull) are left as they are. A single step far
// faster than the sprint (the start of a game move before its solve is told apart) is his own too.
// Eased in over kEase; out at once, so nothing is left when the focus ends (whatever the reason):
// nothing of the game's is written, the step is only made longer as the hook passes it on.

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tsv::mushinspeed {

inline constexpr float kSpeedDefault = 2.0f;
inline constexpr float kSpeedLeast = 1.0f;  // off
inline constexpr float kSpeedMost = 4.0f;
inline constexpr float kEase = 0.15f;    // s, in only
inline constexpr float kWindow = 0.1f;   // s, over which his speed is judged
inline constexpr float kSlowest = 20.0f; // cm/s: slower is standing
inline constexpr float kWarp = 100.0f;   // cm in one update: the game placed him
// A step faster than this times the sprint is no run of his (a dodge's or a lunge's start).
inline constexpr float kRunOver = 1.3f;
// ... and without the skill's speeds, this (cm/s).
inline constexpr float kNoRunOver = 900.0f;

// The lift up to the sprint (see above): 1 when the speeds are not known.
inline float Lift(float speedNow, float run, float sprint) {
    if (!std::isfinite(run) || !std::isfinite(sprint) || !(run > 50.0f) || !(sprint >= run) ||
        sprint > 5000.0f) {
        return 1.0f;
    }
    const float base = std::isfinite(speedNow) && speedNow > run ? speedNow : run;
    return std::clamp(sprint / base, 1.0f, sprint / run);
}

// Why the step was or was not made longer (the log's columns).
enum class Gate : uint8_t {
    Off,       // no focus, or speed 1
    Scaled,    // his ground run, made longer
    Standing,  // too slow to be a direction
    NotFoot,   // riding or climbing
    NotWalk,   // a jump, a vault, a fall, a landing, a dodge, a roll, ... (not the walk/run's solve)
    Pair,      // a pair or a finisher has his body
    Dash,      // the mod's strike dash pulls him
    GameMove,  // a single step far faster than the sprint
    Reset,     // a pause, a load or a warp
};
inline constexpr int kGateCount = 9;

inline const char* GateName(Gate g) {
    switch (g) {
        case Gate::Off: return "off";
        case Gate::Scaled: return "scaled";
        case Gate::Standing: return "standing";
        case Gate::NotFoot: return "not on foot";
        case Gate::NotWalk: return "not his walk/run";
        case Gate::Pair: return "a pair";
        case Gate::Dash: return "the dash";
        case Gate::GameMove: return "a game move";
        case Gate::Reset: return "reset";
    }
    return "?";
}

struct In {
    bool focus = false;       // Mushin's focus runs (fresh)
    float speed = 1.0f;       // mushin.txt "speed"
    bool onFoot = false;      // not riding or climbing
    bool pair = false;        // a pair (block, parry, hit) or a finisher moves him
    bool dash = false;        // the mod's strike dash
    bool walkGround = false;  // every solve since the last update was the walk/run's, none fell
    float run = 0.0f;         // the walk/run skill's speeds, cm/s (0: not known)
    float sprint = 0.0f;
    float dt = 0.0f;          // s since the last update
};

class Stretch {
public:
    // `step` (cm, X and Y) is made longer in place when it is his ground run in the focus.
    // Returns the scale used (1: left as it is).
    float Update(float step[2], const In& in) {
        gate_ = Gate::Off;
        if (!(in.dt > 0.0f) || in.dt > 0.25f) {
            Reset();
            gate_ = Gate::Reset;
            return 1.0f;
        }
        const float length = std::sqrt(step[0] * step[0] + step[1] * step[1]);
        if (!std::isfinite(length) || length > kWarp) {
            Reset();
            gate_ = Gate::Reset;
            return 1.0f;
        }
        const float keep = std::exp(-in.dt / kWindow);
        moved_ = moved_ * keep + length;
        time_ = time_ * keep + in.dt;
        speed_ = time_ > 1e-4f ? moved_ / time_ : 0.0f;
        const bool on = in.focus && std::isfinite(in.speed) && in.speed > kSpeedLeast;
        Gate g = Gate::Scaled;
        if (!on) g = Gate::Off;
        else if (!in.onFoot) g = Gate::NotFoot;
        else if (in.pair) g = Gate::Pair;
        else if (in.dash) g = Gate::Dash;
        else if (!in.walkGround) g = Gate::NotWalk;
        else if (length / in.dt > (in.sprint > 0.0f && std::isfinite(in.sprint)
                                       ? kRunOver * in.sprint
                                       : kNoRunOver)) g = Gate::GameMove;
        if (g != Gate::Scaled) {
            scale_ = 1.0f;  // out at once
            gate_ = g;
            return 1.0f;
        }
        const float speed = std::min(in.speed, kSpeedMost);
        want_ = speed * Lift(speed_, in.run, in.sprint);
        scale_ += (want_ - scale_) * (1.0f - std::exp(-in.dt / kEase));
        if (speed_ < kSlowest) {
            gate_ = Gate::Standing;
            return 1.0f;
        }
        step[0] *= scale_;
        step[1] *= scale_;
        gate_ = Gate::Scaled;
        return scale_;
    }

    void Reset() {
        scale_ = want_ = 1.0f;
        moved_ = time_ = speed_ = 0.0f;
    }
    float scale() const { return scale_; }
    float want() const { return want_; }
    float speed() const { return speed_; }  // his step's speed before the stretch, cm/s
    Gate gate() const { return gate_; }

private:
    float scale_ = 1.0f;
    float want_ = 1.0f;
    float moved_ = 0.0f;
    float time_ = 0.0f;
    float speed_ = 0.0f;
    Gate gate_ = Gate::Off;
};

}  // namespace tsv::mushinspeed
