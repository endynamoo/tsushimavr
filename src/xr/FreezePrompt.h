#pragma once

#include <cmath>
#include <cstdint>

// The game stops its own time in play to wait for a button: a tutorial's prompt (docs/
// FLASHBACK.md). Pure logic, tested in tests/hero_rig_selftest.cpp.
//
// Bout 174, the first mission: on Komoda beach the game stopped its time (its time scale 0)
// with "Point L to target enemies with your sword attacks" and waited for an attack. The mod's
// sword is swung, not pressed, and a swing became the game's attack only through Jin's posed
// body, which stops with the game's time: nothing reached it, and the owner paused the game
// to get out ("it just hung"). The flashback's prompts (its health card, the parry, the dodge)
// stop the time the same way.
//
// While the time is stopped and the headset still shows play (the camera hook runs: not a
// menu, whose time also reads 0), so for at least kSettleMs:
//   - the sword's buttons are the game's (SwordButtons is skipped): X, Y, LB and LT reach
//     it as on a pad, whatever the mod thought of the sword, so a prompt that asks for Y
//     (the standoff's) or X gets it;
//   - a swing of the right hand (kSwingSpeed, then it must slow under kRearmSpeed before
//     the next) presses X for kPressMs: the game's attack, toward where the left stick
//     points, as the prompt asks.
namespace tsv::freeze {

inline constexpr float kStopped = 0.01f;     // a time scale at or under it is stopped
inline constexpr uint64_t kSettleMs = 500;   // stopped this long (a pause menu is seen by then)
inline constexpr float kSwingSpeed = 1.6f;   // m/s of the right controller: a swing
inline constexpr float kRearmSpeed = 0.5f;   // and under this again before the next one
inline constexpr uint64_t kPressMs = 150;    // X held for the game this long

struct Output {
    bool frozen = false;      // the game's time is stopped in play: its buttons are its own
    bool pressX = false;      // press X for the game now
    bool started = false;     // a freeze began in this update (for the log)
    bool swung = false;       // a swing pressed X in this update (for the log)
};

class Prompt {
public:
    // `scale`: the game's time scale (NAN if not known). `play`: the headset shows play (the
    // camera hook runs). `handSpeed`: the right controller's speed (m/s, NAN if not tracked).
    Output Update(float scale, bool play, float handSpeed, uint64_t now) {
        Output out;
        const bool stopped = std::isfinite(scale) && scale <= kStopped && play;
        if (!stopped) {
            since_ = 0;
            frozen_ = false;
            armed_ = false;
            pressUntil_ = 0;
            return out;
        }
        if (since_ == 0) {
            since_ = now;
        }
        if (!frozen_ && now - since_ >= kSettleMs) {
            frozen_ = true;
            out.started = true;
            // A swing already under way when it stopped does not count: slow down first.
            armed_ = std::isfinite(handSpeed) && handSpeed < kRearmSpeed;
        }
        out.frozen = frozen_;
        if (!frozen_) {
            return out;
        }
        if (std::isfinite(handSpeed)) {
            if (armed_ && handSpeed >= kSwingSpeed) {
                armed_ = false;
                pressUntil_ = now + kPressMs;
                out.swung = true;
            } else if (!armed_ && handSpeed < kRearmSpeed && now >= pressUntil_) {
                armed_ = true;
            }
        }
        out.pressX = now < pressUntil_;
        return out;
    }

    bool frozen() const { return frozen_; }

private:
    uint64_t since_ = 0;
    uint64_t pressUntil_ = 0;
    bool frozen_ = false;
    bool armed_ = false;
};

// The speed (m/s) between two positions (m) `dtMs` apart; NAN for no time.
inline float Speed(const float from[3], const float to[3], uint64_t dtMs) {
    if (dtMs == 0) {
        return NAN;
    }
    const float dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz) / (static_cast<float>(dtMs) * 0.001f);
}

}  // namespace tsv::freeze
