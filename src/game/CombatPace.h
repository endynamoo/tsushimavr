#pragma once

#include <algorithm>
#include <cmath>

// Two small moves the mod adds to the game's own, in the hook that moves Jin (RoomMove.h).
// Pure logic, tested in tests/swing_selftest.cpp.
//
// Pace (combat_pace.txt): near enemies the game puts Jin in its combat stance and walks him
// at about 1.5 m/s (2026-12-02: 130 to 210 cm/s with the stick pushed all the way). In VR
// the player wants his own pace there. While the game's combat flag is set, a slow step
// of the game's own is made longer, up to kPace times how far the stick is pushed. Its
// direction is the game's, so walls, slopes and the strafe stay his. Faster steps (a run,
// a dodge, a lunge) are left alone.
//
// Pull (finishers.txt): in a finisher the two float toward each other until they meet.
namespace tsv::combatpace {

inline constexpr float kPace = 450.0f;      // cm/s, with the stick all the way
inline constexpr float kSlowest = 20.0f;    // cm/s: slower is standing, not a direction
inline constexpr float kFastest = 300.0f;   // cm/s: faster is the game's own move
inline constexpr float kMostScale = 3.0f;
inline constexpr float kEase = 0.15f;       // s, both ways
inline constexpr float kLeastStick = 0.2f;

class Pace {
public:
    // `step`: the game's own move this frame, cm (X and Y); changed in place. `combat`:
    // the game's flag. `free`: on foot, not in a finisher or another scripted move.
    // Returns the scale it used.
    float Update(float step[2], float dt, float stick, bool combat, bool free) {
        if (!(dt > 0.0f) || dt > 0.25f) {
            scale_ = 1.0f;
            return 1.0f;
        }
        const float length = std::sqrt(step[0] * step[0] + step[1] * step[1]);
        const float speed = length / dt;
        const bool slow = std::isfinite(speed) && speed >= kSlowest && speed < kFastest;
        float want = 1.0f;
        if (combat && free && slow && std::isfinite(stick) && stick >= kLeastStick) {
            want = std::clamp(kPace * std::min(stick, 1.0f) / speed, 1.0f, kMostScale);
        }
        scale_ += (want - scale_) * (1.0f - std::exp(-dt / kEase));
        if (!slow) {
            scale_ = 1.0f;  // never stretch the game's own fast moves, even while easing
        }
        step[0] *= scale_;
        step[1] *= scale_;
        return scale_;
    }

    float scale() const { return scale_; }

private:
    float scale_ = 1.0f;
};

inline constexpr float kContact = 110.0f;   // cm between them: they meet there
inline constexpr float kPullTime = 0.12f;   // s, how fast the gap closes
inline constexpr float kPullFastest = 600.0f;  // cm/s

// How far each one moves this frame, toward the other (X and Y, cm). `both`: the other one
// can be moved too, so each goes half the way; otherwise Jin goes all of it.
inline void Pull(const float jin[2], const float foe[2], float dt, bool both, float jinOut[2],
                 float foeOut[2]) {
    jinOut[0] = jinOut[1] = foeOut[0] = foeOut[1] = 0.0f;
    const float dx = foe[0] - jin[0];
    const float dy = foe[1] - jin[1];
    const float apart = std::sqrt(dx * dx + dy * dy);
    if (!(dt > 0.0f) || dt > 0.25f || !std::isfinite(apart) || apart <= kContact) {
        return;
    }
    const float gap = apart - kContact;
    const float move = std::min(gap * (1.0f - std::exp(-dt / kPullTime)), kPullFastest * dt);
    const float ux = dx / apart, uy = dy / apart;
    const float jinShare = both ? 0.5f : 1.0f;
    jinOut[0] = ux * move * jinShare;
    jinOut[1] = uy * move * jinShare;
    if (both) {
        foeOut[0] = -ux * move * 0.5f;
        foeOut[1] = -uy * move * 0.5f;
    }
}

}  // namespace tsv::combatpace
