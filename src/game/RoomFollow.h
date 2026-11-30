#pragma once

// Room scale: when the player steps, Jin is moved until he is under them again. No game or
// Windows code here, so it can be tested on its own (room_follow_selftest).
//
// Everything is in the game's world (cm, Z up), and only X and Y are moved.

#include <algorithm>
#include <cmath>

namespace tsv::roomfollow {

inline constexpr float kStart = 8.0f;        // cm: a step this far makes him follow
inline constexpr float kLeanStart = 35.0f;   // the same when it looks like a lean
inline constexpr float kLeanDrop = 3.0f;     // the neck goes down this far, or it is not one
inline constexpr float kStop = 0.5f;         // and he stops when he is this near
inline constexpr float kTorso = 55.0f;       // hips to neck: how far a lean lowers the neck
inline constexpr float kRate = 14.0f;        // of the distance left, each second
inline constexpr float kMostSpeed = 400.0f;  // cm/s
inline constexpr float kMostStep = 5.0f;     // cm for one of the game's updates
inline constexpr float kMostGap = 0.1f;      // s: longer is a pause or a load
inline constexpr float kJump = 50.0f;        // cm in one update: a teleport

// How far the neck goes down when it leans this far.
inline float LeanDrop(float distance) {
    const float d = std::fmin(distance, kTorso);
    return kTorso - std::sqrt(kTorso * kTorso - d * d);
}

// Decides when he follows. `offset` is where the player's neck is from where it is over
// Jin, with its height. Looking around does not move the neck.
class Follow {
public:
    bool following() const { return following_; }

    // Returns what is left to move, or zero.
    void Update(const float offset[3], bool allowed, float out[2]) {
        out[0] = out[1] = 0.0f;
        const float size = std::hypot(offset[0], offset[1]);
        if (!allowed || !std::isfinite(size) || !std::isfinite(offset[2])) {
            following_ = false;
            return;
        }
        // A small lean hardly lowers the neck, and neither does a step, so only a clear
        // drop is a lean.
        const bool lean = size < kLeanStart &&
                          -offset[2] > std::fmax(kLeanDrop, 0.5f * LeanDrop(size));
        if (following_) {
            following_ = size > kStop;
        } else {
            following_ = size > (lean ? kLeanStart : kStart);
        }
        if (following_) {
            out[0] = offset[0];
            out[1] = offset[1];
        }
    }

private:
    bool following_ = false;
};

// Moves him a little in each of the game's updates, and measures what the game undoes.
class Mover {
public:
    const double* total() const { return total_; }  // how far it has really moved him
    bool blocked() const { return blocked_; }
    float added() const { return addedAll_; }       // cm, ever
    float pushed() const { return pushedAll_; }     // cm of that the game took back

    // `now` is his position, and `next` where the game moves him to. `left` is what is
    // left to move, or zero. Returns what to add to `next`.
    void Update(const float now[2], const float next[2], const float left[2], float dt,
                float out[2]) {
        out[0] = out[1] = 0.0f;
        const float game[2] = {next[0] - now[0], next[1] - now[1]};
        const float size = std::hypot(left[0], left[1]);
        if (!(dt > 0.0f && dt <= kMostGap) || !std::isfinite(size) ||
            !(std::hypot(game[0], game[1]) < kJump)) {
            last_[0] = last_[1] = 0.0f;
            return;
        }
        // The game answers the last step in this update. Against it is a push back.
        const float step = std::hypot(last_[0], last_[1]);
        if (step > 0.0f) {
            const float way[2] = {last_[0] / step, last_[1] / step};
            const float back = std::fmax(
                0.0f, std::fmin(step, -(game[0] * way[0] + game[1] * way[1])));
            total_[0] -= way[0] * back;
            total_[1] -= way[1] * back;
            pushedAll_ += back;
            // Recent shares, over about a quarter of a second.
            const float keep = std::exp(-dt / 0.25f);
            recentAdded_ = recentAdded_ * keep + step;
            recentPushed_ = recentPushed_ * keep + back;
            if (recentAdded_ > 3.0f && recentPushed_ > 0.6f * recentAdded_ && !blocked_) {
                blocked_ = true;
                blockedWay_[0] = way[0];
                blockedWay_[1] = way[1];
            }
        }
        last_[0] = last_[1] = 0.0f;
        if (!(size > 0.01f)) {
            blocked_ = false;  // the player came back
            recentAdded_ = recentPushed_ = 0.0f;
            return;
        }
        if (blocked_) {
            if ((left[0] * blockedWay_[0] + left[1] * blockedWay_[1]) > 0.7f * size) {
                return;  // still toward the wall
            }
            blocked_ = false;
            recentAdded_ = recentPushed_ = 0.0f;
        }
        const float speed = std::fmin(kMostSpeed, size * kRate);
        const float move = std::min({speed * dt, kMostStep, size});
        for (int i = 0; i < 2; ++i) {
            out[i] = last_[i] = left[i] / size * move;
            total_[i] += last_[i];
        }
        addedAll_ += move;
    }

private:
    double total_[2] = {};
    float last_[2] = {};
    float recentAdded_ = 0.0f;
    float recentPushed_ = 0.0f;
    bool blocked_ = false;
    float blockedWay_[2] = {};
    float addedAll_ = 0.0f;
    float pushedAll_ = 0.0f;
};

// A move in the world as a move in the room: metres, with OpenXR's axes. `turn` is the
// world's heading of the room's straight ahead, as in ComposeView.
inline void WorldToRoom(const double move[2], float turn, float out[3]) {
    const double c = std::cos(turn), s = std::sin(turn);
    const double forward = c * move[0] + s * move[1];
    const double left = -s * move[0] + c * move[1];
    out[0] = static_cast<float>(-left / 100.0);
    out[1] = 0.0f;
    out[2] = static_cast<float>(-forward / 100.0);
}

}  // namespace tsv::roomfollow
