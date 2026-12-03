#pragma once

#include <algorithm>
#include <cmath>

// Two small moves the mod adds to the game's own, in the hook that moves Jin (RoomMove.h).
// Pure logic, tested in tests/swing_selftest.cpp.
//
// Pace (combat_pace.txt): near enemies the game puts Jin in its combat stance and walks him
// at about 1.5 m/s (2026-12-02: 130 to 210 cm/s with the stick pushed all the way). In VR
// the player wants his own pace there. While he is in a fight (FoeNear), a slow step
// of the game's own is made longer, up to kPace times how far the stick is pushed. Its
// direction is the game's, so walls, slopes and the strafe stay his. Faster moves (a run,
// a dodge, a lunge) are left alone.
//
// The game's speed is judged over about a tenth of a second, not from one frame: its
// steps jump from frame to frame (2026-12-02, walking at 150 cm/s: single frames of 0, 9
// and 16 cm/s, and of 305 to 471). Judged by the frame, each of those had set the stretch
// back to nothing, to ease in again, and a game that moves him only every other frame
// would never have been stretched at all. Now a single step that is far faster than his
// speed is only left as it is, and a second update in the same frame counts toward the
// speed by its move.
//
// The game's own moves are never stretched (bouts 95 and 96, 2026-12-03: "I can feel the
// magnetism fighting with my movement, we should surrender it to the animation more"). When
// the game took Jin's body (a block, a parry, a deflect, a finisher, a roll), `free` went
// false but the stretch only eased out over kEase, so it stayed above 1.05 for about half a
// second: in all 9 seconds with a hand-over, 281 more steps were stretched than the player
// walked him in, by up to 3 times, with the stick held at 0.9 to 1.0. The game's paired
// alignment and its bounce were made up to three times as long. Now a step that is not free
// is the game's at once, and the stretch eases in again from 1 when he is free.
//
// Pull (finishers.txt): in a finisher the two float toward each other until they meet.
namespace tsv::combatpace {

inline constexpr float kPace = 450.0f;      // cm/s, with the stick all the way
inline constexpr float kSlowest = 20.0f;    // cm/s: slower is standing, not a direction
inline constexpr float kFastest = 300.0f;   // cm/s: faster is the game's own move
inline constexpr float kMostScale = 3.0f;
inline constexpr float kEase = 0.15f;       // s, in only: out is at once when not free
inline constexpr float kLeastStick = 0.2f;
inline constexpr float kWindow = 0.1f;      // s, over which the game's speed is judged
inline constexpr float kShortest = 0.004f;  // s: a shorter gap is a second update in a frame
inline constexpr float kWarp = 100.0f;      // cm in one update: the game placed him
inline constexpr float kJump = 2.5f;        // a step this much faster than his speed: his own

class Pace {
public:
    // `step`: the game's own move this update, cm (X and Y); changed in place. `dt`: the
    // time since the last update. `combat`: in a fight. `free`: on foot, and his body is
    // his: not in a finisher, a pair (a block, a parry, a hit on him) or another scripted
    // move. Returns the scale it used for this step.
    float Update(float step[2], float dt, float stick, bool combat, bool free) {
        if (!(dt > 0.0f) || dt > 0.25f) {  // a new Jin, a pause or a load
            Reset();
            return 1.0f;
        }
        const float length = std::sqrt(step[0] * step[0] + step[1] * step[1]);
        if (!std::isfinite(length) || length > kWarp) {
            Reset();
            return 1.0f;
        }
        const float before = speed_;
        const float keep = std::exp(-dt / kWindow);
        moved_ = moved_ * keep + length;
        time_ = time_ * keep + dt;
        speed_ = time_ > 1e-4f ? moved_ / time_ : 0.0f;
        gap_ = gap_ > 0.0f ? gap_ + (dt - gap_) * 0.1f : dt;
        if (!free) {
            // The game has his body: its step as it is, from this update on. The speed and
            // the gap above go on, so the stretch eases in again from 1 once he is free.
            scale_ = want_ = 1.0f;
            return 1.0f;
        }
        const bool slow = speed_ >= kSlowest && speed_ < kFastest;
        want_ = 1.0f;
        if (combat && slow && std::isfinite(stick) && stick >= kLeastStick) {
            want_ = std::clamp(kPace * std::min(stick, 1.0f) / speed_, 1.0f, kMostScale);
        }
        if (speed_ >= kFastest) {
            scale_ = 1.0f;  // the game's own run, dodge or lunge: never stretched
        } else {
            scale_ += (want_ - scale_) * (1.0f - std::exp(-dt / kEase));
        }
        // A step that is long by itself and well above his speed so far (the start of a
        // dodge or a lunge, before the speed above has caught up) is the game's own too.
        // It is measured against the usual time between updates, so a short gap with an
        // ordinary step is not one, and neither are steps that only take turns with
        // smaller ones (0 and 300 cm/s at 150). The usual gap is kept above.
        const float own = length / std::max(gap_, kShortest);
        if (own >= kFastest && own > kJump * before) {
            return 1.0f;
        }
        step[0] *= scale_;
        step[1] *= scale_;
        return scale_;
    }

    float scale() const { return scale_; }
    float want() const { return want_; }
    float speed() const { return speed_; }  // the game's own, cm/s, over about kWindow

private:
    void Reset() {
        scale_ = want_ = 1.0f;
        moved_ = time_ = speed_ = gap_ = 0.0f;
    }

    float scale_ = 1.0f;
    float want_ = 1.0f;
    float moved_ = 0.0f;  // cm, fading over kWindow
    float time_ = 0.0f;   // s, the same
    float speed_ = 0.0f;
    float gap_ = 0.0f;    // s, the usual time between updates
};

// Who moves Jin's root in the hook (RoomMove.cpp): the game, while a pair holds him. That is a
// pair of ours or the game's own block or parry that the combat arbiter follows (`held`), or
// any pair of the game's he is in himself (`paired`: his melee component's pair state is not
// -1: his block or parry, a hit that staggers him, a paired move). Bout 96 had six such holds
// of 0.28 to 0.81 s, and his own pair state stayed set up to about 1 s after a hit. Then
// neither the pace nor room scale adds to the game's steps: its alignment and its bounce play
// as the animation has them, and room scale catches up after (RoomFollow.h). A pair state
// that stays set longer than kMostPairPause is taken as stale, so the mod's own moves never
// stop for good if the game leaves it set.
inline constexpr float kMostPairPause = 3.0f;  // s

class PairPause {
public:
    // `held`, `paired` as above, now; `dt` the time since the last update. Whether the game
    // moves him now.
    bool Update(bool held, bool paired, float dt) {
        if (!paired) {
            pairedTime_ = 0.0f;
        } else if (dt > 0.0f && dt <= 0.25f) {
            pairedTime_ += dt;
        }
        stale_ = paired && pairedTime_ > kMostPairPause;
        const bool game = held || (paired && !stale_);
        if (game) {
            gameTime_ = game_ && dt > 0.0f && dt <= 0.25f ? gameTime_ + dt : 0.0f;
        }
        game_ = game;
        return game;
    }

    bool game() const { return game_; }
    bool stale() const { return stale_; }
    float gameTime() const { return gameTime_; }  // s the game has moved him so far, or last

private:
    bool game_ = false;
    bool stale_ = false;
    float pairedTime_ = 0.0f;
    float gameTime_ = 0.0f;
};

// In a fight: the game's flag, or an enemy that attacked or was hit within kFightHold, no
// further than kFightReach (cm) away. The flag is the game's sign; the rest keeps the pace
// where the flag is not set, if it is not (the log tells which one it was).
inline constexpr float kFightHold = 8.0f;
inline constexpr float kFightReach = 1500.0f;

inline bool FoeNear(float since, const float jin[2], const float foe[2]) {
    if (!(since >= 0.0f && since <= kFightHold)) {
        return false;
    }
    const float dx = foe[0] - jin[0], dy = foe[1] - jin[1];
    const float apart = std::sqrt(dx * dx + dy * dy);
    return std::isfinite(apart) && apart <= kFightReach;
}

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
