#pragma once

#include <cmath>

// Pulling the stick back on the horse. Pure logic, tested offline in
// tests/stick_shift_selftest.cpp.
//
//   while it moves       no stick, until it has stopped
//   once it has stopped  a light push, raised slowly until it moves, then held
//
// The game has no backing up: a pull back makes the horse turn around and go. This is
// only the first part, the stop and the slow walk. It still turns around. Recorded on
// 2026-11-29: about 420-490 cm/s with a full stick and 770-930 at a gallop. The player
// judged that a third of a push walked and half trotted, but the game ignored 0.35 in
// all 18 tries. So the push it needs is found, and remembered for the next pull.
namespace tsv::xr {

class HorseBack {
public:
    enum class Mode { Off, Stopping, Walking };
    struct Output {
        float x = 0.0f, y = 0.0f;
        bool blockClick = false;  // the left stick click would start a gallop
    };

    Mode mode() const { return mode_; }
    float push() const { return push_; }    // what it is sending while walking
    bool moving() const { return moving_; }  // it has started to walk

    // `riding` must be false when the speed (cm/s) is not fresh. `galloping`: the stick is
    // clicked for the gallop, or was a moment ago. Clicking a Touch stick tilts it, and in
    // bout 28 a click 24 degrees off straight back was taken for a pull and stopped the
    // horse. Then it is never a pull, and the next one needs the stick let go first.
    Output Update(bool riding, float speed, float x, float y, float dt, bool galloping = false) {
        Output out{x, y, false};
        const float size = std::hypot(x, y);
        if (galloping && riding) {
            mode_ = Mode::Off;
            waitForRelease_ = size > kRelease;
            return out;
        }
        if (!riding || !(speed >= 0.0f) || !std::isfinite(size) || !(dt > 0.0f) || dt > 0.5f) {
            // Needs a new pull afterward: a menu or a mount must not start in the middle.
            mode_ = Mode::Off;
            waitForRelease_ = size > kRelease;
            return out;
        }
        // Straight back, within 35 degrees to start and 50 to go on.
        const float reach = mode_ == Mode::Off ? kStartTan : kKeepTan;
        const bool back = size > (mode_ == Mode::Off ? kPull : kRelease) && y < 0.0f &&
                          std::fabs(x) < -y * reach;
        if (size <= kRelease) {
            waitForRelease_ = false;
        }
        if (!back || waitForRelease_) {
            mode_ = Mode::Off;
            return out;
        }
        if (mode_ == Mode::Off) {
            mode_ = Mode::Stopping;
            stopping_ = 0.0f;
            still_ = 0.0f;
        }
        if (mode_ == Mode::Stopping) {
            stopping_ += dt;
            still_ = speed < kStopped ? still_ + dt : 0.0f;
            if (still_ >= kSure) {
                mode_ = Mode::Walking;
                push_ = learned_ > 0.0f ? std::fmax(kFirstPush, learned_ - kBackOff)
                                        : kFirstPush;
                moving_ = false;
            } else if (stopping_ >= kGiveUp) {
                // It is not stopping (the game may be moving it). Give the stick back.
                mode_ = Mode::Off;
                waitForRelease_ = true;
                return out;
            }
        }
        if (mode_ == Mode::Walking && !moving_) {
            if (speed > kMoving) {
                moving_ = true;  // and the push stays where it is
                learned_ = push_;
            } else {
                push_ = std::fmin(kMostPush, push_ + kRaise * dt);
            }
        }
        out.blockClick = true;
        const float push = mode_ == Mode::Walking ? push_ / size : 0.0f;
        out.x = x * push;
        out.y = y * push;
        return out;
    }

private:
    static constexpr float kPull = 0.5f;
    static constexpr float kRelease = 0.25f;
    static constexpr float kStartTan = 0.700207538f;  // 35 degrees
    static constexpr float kKeepTan = 1.19175359f;    // 50 degrees
    static constexpr float kStopped = 30.0f;          // cm per second
    static constexpr float kSure = 0.15f;             // seconds
    static constexpr float kGiveUp = 4.0f;
    static constexpr float kFirstPush = 0.35f;
    static constexpr float kMostPush = 0.70f;
    static constexpr float kRaise = 0.20f;    // per second
    static constexpr float kBackOff = 0.05f;  // the next pull starts this much lower
    static constexpr float kMoving = 50.0f;   // cm per second

    Mode mode_ = Mode::Off;
    bool waitForRelease_ = false;
    float stopping_ = 0.0f;
    float still_ = 0.0f;
    float push_ = 0.0f;
    float learned_ = 0.0f;  // the push that last made it move, or 0
    bool moving_ = false;
};

}  // namespace tsv::xr
