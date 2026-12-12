#pragma once

#include <cstdint>

#include "game/ThumbSense.h"

// The thumb-rest gesture (moved here from the retired StandoffInput.h on 2026-12-08): the left
// grip on the scabbard with the katana in it, and the left thumb on the thumb rest for a beat
// (on a controller without one: resting on the left stick, ThumbSense.h, 2026-12-12). It starts a challenge (Challenge.h). Pure logic, tested in tests/challenge_selftest.cpp.
namespace tsv::challenge {

// The thumb's beat. Each image, from the pose job: whether the left grip holds the scabbard,
// the sword is in it, and the left thumb's sensors. Fires once when the thumb has rested for
// kRestBeatMs, then again every kRestRetryMs while it stays (the player may turn to face the
// enemies with the thumb already down), until Spend: the challenge began, and the thumb must be
// lifted (or the scabbard let go) before the next.
inline constexpr uint64_t kRestBeatMs = 400;
inline constexpr uint64_t kRestRetryMs = 1000;
inline constexpr uint64_t kClickBlockMs = 1000;
// The stick pushed further than this is walking, not resting (ThumbSense.h's dead zone).
inline constexpr float kRestingStick = thumbsense::kDeadZone;

enum class ThumbBy : uint8_t { Rest, Stick };

inline const char* ThumbByName(ThumbBy by) {
    return by == ThumbBy::Rest ? "the thumb rest" : "the thumb resting on the left stick (no thumb rest)";
}

struct RestInput {
    uint64_t now = 0;
    bool scabbard = false;   // the left grip holds the scabbard
    bool stored = false;     // the katana is in it
    // The left thumb by ThumbSense.h (xr::LeftThumbSense): DownOf, -1 not known, 0 or 1, and
    // whether it was read on the stick (no thumb rest). -2: not given, the sensors below decide.
    int thumb = -2;
    bool onStick = false;
    int rest = -1;           // the left thumb rest's touch: -1 no such sensor, 0 or 1
    int stickTouch = -1;     // the left stick's touch: -1 no such sensor, 0 or 1
    float stick = 0.0f;      // how far the left stick is pushed, 0 to 1
    bool click = false;      // the left stick click (L3) is down
    bool stickOnly = false;  // challenge.txt "stick": always the stick, as if there were no thumb rest
};

struct RestOutput {
    bool fire = false;       // the beat is complete: a start gesture now
    bool retry = false;      // ... and it is a repeat within this hold
    bool resting = false;    // the thumb rests on the held scabbard now (counting or fired)
    bool clicked = false;    // L3 went down while it rested: blocked
    ThumbBy by = ThumbBy::Rest;
};

class RestBeat {
public:
    RestOutput Update(const RestInput& in) {
        RestOutput out;
        bool thumb = false;
        if (in.stickOnly) {
            out.by = ThumbBy::Stick;
            thumb = thumbsense::StickNow(in.stickTouch, in.stick, in.click) == thumbsense::State::Down;
        } else if (in.thumb >= -1) {
            out.by = in.onStick ? ThumbBy::Stick : ThumbBy::Rest;
            thumb = in.thumb == 1 && !in.click;
        } else {
            out.by = in.rest >= 0 ? ThumbBy::Rest : ThumbBy::Stick;
            thumb = out.by == ThumbBy::Rest
                        ? in.rest == 1
                        : thumbsense::StickNow(in.stickTouch, in.stick, in.click) == thumbsense::State::Down;
        }
        if (in.click) {
            out.clicked = down_;
            blockedUntil_ = in.now + kClickBlockMs;
        }
        const bool down = in.scabbard && in.stored && thumb && in.now >= blockedUntil_;
        if (!down) {
            down_ = spent_ = false;
            fired_ = 0;
            return out;
        }
        if (!down_) {
            down_ = true;
            since_ = in.now;
            fired_ = 0;
        }
        out.resting = true;
        if (!spent_ && in.now - since_ >= kRestBeatMs &&
            (fired_ == 0 || in.now - fired_ >= kRestRetryMs)) {
            out.fire = true;
            out.retry = fired_ != 0;
            fired_ = in.now;
        }
        return out;
    }

    // The challenge began from this hold: no more until the thumb is lifted.
    void Spend() { spent_ = true; }

private:
    bool down_ = false;
    bool spent_ = false;
    uint64_t since_ = 0;
    uint64_t fired_ = 0;
    uint64_t blockedUntil_ = 0;
};

}  // namespace tsv::challenge
