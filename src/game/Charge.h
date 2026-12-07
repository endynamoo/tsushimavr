#pragma once

// The charged launch punch (hand-to-hand H4, docs/WEAPON-SYSTEM.md). No game or Windows code
// here, so it can be tested on its own (charge_selftest).
//
// The owner, 2026-12-07 (captures/HAND-TO-HAND-RESEARCH-2026-12-07.md, "OWNER DECISION"): "it's
// both triggers where the gourd is, around where the gourd is, not exactly ... as long as you
// start both triggers and then you move it to where the gourd is, that's when the effect starts
// to build, and you'll feel the controllers vibrate to let you know you're building power. And
// once it hits max vibration, that's max power, and then you need to punch with your right hand
// to any enemy ... it should one hit kill them ... but it should send them flying while it does
// it. And this should only one hit kill normal enemies, not elites or bosses."
//
// The gesture, in this order (Charge::Update):
//   1. both TRIGGERS down, anywhere, both hands empty: ARMED. No grips: nothing is rewired, no
//      grab or item rule changes. Pressed with both hands already in the zone, it waits until
//      one leaves it (the order is the rule: triggers first, then the zone).
//   2. both hands in a loose zone round the gourd on his right hip (InZone: `zone` cm round it,
//      from 0.6 of that below to 1.6 above, so it may sit higher; right of his middle): the
//      CHARGE builds over `charge_time` s, and the controllers buzz harder with it (Buzz).
//      Out of the zone before the top, it falls back over `decay` s.
//   3. at the top: MAX, the strongest buzz. Ready for `window` s, wherever the hands go; then it
//      falls over `decay` s (back in the zone it builds again), and at nothing it is gone.
//   4. a RIGHT-hand punch that lands at MAX (RealHit's punch): a normal enemy dies of it, an elite
//      or a boss (EliteBoss.h IsEliteOrBoss) takes a strong hit; both are launched (Launch.h).
//   Letting go of either trigger before the punch cancels it, as does a hand that takes
//   something, riding, a menu, a cutscene or death.

#include <cctype>
#include <cmath>
#include <cstdint>

#include "game/EliteBoss.h"

namespace tsv::charge {

// --- hand_to_hand.txt's words for it (Unarmed.h Parse) -----------------------------------------
//   nocharge             no charged punch
//   charge_time <s>      from nothing to MAX in the zone (0.2 to 10; 1.5)
//   zone <cm>            how far round the gourd the hands may be (5 to 80; 25)
//   window <s> [<s>]     how long MAX waits for the punch (0.3 to 30; 4), then how long it takes
//                        to fall to nothing (0.1 to 10; 1.5)
//   launch <m> [<s>]     how far the launch pushes him (0 to 30; 6: about double the game's own
//                        knock-back, not measured yet), and in how long (0.1 to 3; 0.6)
inline constexpr float kTimeDefault = 1.5f;
inline constexpr float kZoneDefault = 25.0f;
inline constexpr float kWindowDefault = 4.0f;
inline constexpr float kDecayDefault = 1.5f;
inline constexpr float kLaunchDefault = 6.0f;
inline constexpr float kLaunchTimeDefault = 0.6f;

struct Settings {
    bool on = true;
    float time = kTimeDefault;
    float zone = kZoneDefault;
    float window = kWindowDefault;
    float decay = kDecayDefault;
    float launch = kLaunchDefault;          // m
    float launchTime = kLaunchTimeDefault;  // s
};

// --- The zone ------------------------------------------------------------------------------------
// The gourd's place on his belt (TorsoGadgets.h kPlaces, bout 121: where the owner's grip took it),
// forward, left, up cm from his hips (joint 3) along the chest's heading made level.
inline constexpr float kGourd[3] = {3.7f, -23.3f, -5.7f};
inline constexpr float kBelow = 0.6f;    // of `zone`: how far below the gourd
inline constexpr float kAbove = 1.6f;    // and above it ("it could be a little bit higher")
inline constexpr float kRightOf = 5.0f;  // cm right of his middle at least: never the clap's

// `d`: a hand (its palm) in the belt's frame (forward, left, up cm from the hips).
inline bool InZone(const float d[3], float zone) {
    if (!std::isfinite(d[0] + d[1] + d[2]) || !(zone > 0.0f)) {
        return false;
    }
    const float f = d[0] - kGourd[0], l = d[1] - kGourd[1], u = d[2] - kGourd[2];
    return std::sqrt(f * f + l * l) <= zone && u >= -kBelow * zone && u <= kAbove * zone &&
           d[1] <= -kRightOf;
}

// --- The charge ----------------------------------------------------------------------------------
enum class State : uint8_t { Idle, Armed, Charging, Max };

inline const char* StateName(State s) {
    switch (s) {
        case State::Idle: return "idle";
        case State::Armed: return "armed";
        case State::Charging: return "charging";
        case State::Max: return "MAX";
    }
    return "?";
}

struct Input {
    bool on = false;            // hand_to_hand.txt on and not "nocharge"
    bool trigger[2] = {};       // each hand's trigger (0 the left)
    bool inZone[2] = {};        // each hand in the zone (InZone)
    bool free[2] = {};          // each hand empty (Unarmed.h Empty)
    const char* gate = nullptr; // why not now (riding, a menu, a cutscene, dead), or null
    float dt = 0.0f;            // s since the last
};

enum class Event : uint8_t { None, Armed, Charging, Max, Cancelled };

struct Said {
    Event event = Event::None;
    int percent = 0;            // Charging: 0, 25, 50 or 75
    const char* why = nullptr;  // Cancelled: why
};

inline constexpr float kBuzzLeast = 0.12f;  // the buzz as the charge begins; 1 at MAX
inline constexpr float kLongestStep = 0.25f;

class Charge {
public:
    Said Update(const Input& in, const Settings& s) {
        Said said;
        const float dt = std::isfinite(in.dt) && in.dt > 0.0f ? std::fmin(in.dt, kLongestStep) : 0.0f;
        const bool both = in.trigger[0] && in.trigger[1];
        if (spent_ && !both) {
            spent_ = false;  // after a charged punch, both triggers again for the next
        }
        const char* why = !in.on || !s.on               ? "off"
                          : in.gate                     ? in.gate
                          : !in.free[0] || !in.free[1]  ? "a hand holds something"
                          : !both                       ? "a trigger let go"
                                                        : nullptr;
        if (why) {
            if (state_ != State::Idle) {
                said = {Event::Cancelled, 0, why};
            }
            Reset();
            return said;
        }
        if (spent_) {
            return said;
        }
        const bool zone = in.inZone[0] && in.inZone[1];
        const float rise = s.time > 0.0f ? dt / s.time : 1.0f;
        const float fall = s.decay > 0.0f ? dt / s.decay : 1.0f;
        switch (state_) {
            case State::Idle:
                // Triggers first, then the zone: pressed in it, wait for a hand to leave it.
                if (!zone) {
                    state_ = State::Armed;
                    said = {Event::Armed, 0, nullptr};
                }
                break;
            case State::Armed:
                if (zone) {
                    state_ = State::Charging;
                    power_ = 0.0f;
                    step_ = 0;
                    peaked_ = false;
                    said = {Event::Charging, 0, nullptr};
                }
                break;
            case State::Charging:
                power_ += zone ? rise : -fall;
                if (power_ >= 1.0f) {
                    power_ = 1.0f;
                    state_ = State::Max;
                    held_ = 0.0f;
                    peaked_ = true;
                    said = {Event::Max, 100, nullptr};
                } else if (power_ <= 0.0f) {
                    said = {Event::Cancelled, 0,
                            peaked_ ? "the window ran out" : "the hands left the zone"};
                    power_ = 0.0f;
                    state_ = State::Armed;  // the triggers are still down: back in the zone again
                } else if (zone) {
                    const int step = static_cast<int>(power_ * 4.0f);
                    if (step > step_) {
                        step_ = step;
                        said = {Event::Charging, 25 * step, nullptr};
                    }
                } else {
                    step_ = static_cast<int>(power_ * 4.0f);
                }
                break;
            case State::Max:
                held_ += dt;
                if (held_ >= s.window) {
                    state_ = State::Charging;  // it falls, or builds again in the zone
                    power_ = 1.0f - 1.0e-4f;
                    step_ = 3;
                }
                break;
        }
        return said;
    }

    // The charged punch landed: all of it is spent; both triggers let go before the next.
    void Spend() {
        Reset();
        spent_ = true;
    }

    void Reset() {
        state_ = State::Idle;
        power_ = 0.0f;
        held_ = 0.0f;
        step_ = 0;
        peaked_ = false;
    }

    State state() const { return state_; }
    float power() const { return power_; }
    // MAX: the right fist's next punch is the charged one.
    bool Ready() const { return state_ == State::Max; }
    // Both hands close into fists while it builds (no grip needed: the triggers close them).
    bool Fists() const { return state_ == State::Charging || state_ == State::Max; }
    // How strongly both controllers buzz, 0 to 1: up with the power, the most at MAX.
    float Buzz() const {
        if (state_ == State::Max) {
            return 1.0f;
        }
        if (state_ != State::Charging) {
            return 0.0f;
        }
        const float p = std::fmax(0.0f, std::fmin(1.0f, power_));
        return kBuzzLeast + (1.0f - kBuzzLeast) * p * p;
    }
    bool spent() const { return spent_; }

private:
    State state_ = State::Idle;
    float power_ = 0.0f;
    float held_ = 0.0f;   // s at MAX
    int step_ = 0;        // the last quarter told
    bool peaked_ = false; // MAX was reached: its fall is the window running out
    bool spent_ = false;
};

// --- What the charged punch does -----------------------------------------------------------------
// A normal enemy: one hit kills (his health and one more). An elite or a boss (EliteBoss.h): a
// strong hit, kStrong times the katana's plain hit (never less than the punch itself), and no one
// hit kill. Both are launched.
inline constexpr float kStrong = 2.0f;
// And his guard broken: block damage over any guard's block points (Broken.h: 50 to 100 seen).
inline constexpr float kGuardBreak = 200.0f;

enum class Outcome : uint8_t { Kill, Strong };

inline Outcome OutcomeFor(uint32_t flags, int32_t archetype) {
    return eliteboss::IsEliteOrBoss(flags, archetype) ? Outcome::Strong : Outcome::Kill;
}

// `health` his now, `plain` the katana's plain hit, `punch` what the punch alone would do.
inline float Amount(Outcome o, float health, float plain, float punch) {
    const float p = std::isfinite(punch) && punch > 0.0f ? punch : 0.0f;
    if (o == Outcome::Kill) {
        return std::isfinite(health) && health > 0.0f ? std::fmax(health + 1.0f, p) : p;
    }
    const float strong = std::isfinite(plain) && plain > 0.0f ? plain * kStrong : 0.0f;
    return std::fmax(strong, p);
}

}  // namespace tsv::charge
