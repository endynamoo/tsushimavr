#pragma once

#include <cstdint>

// The thumb-rest gesture (moved here from the retired StandoffInput.h on 2026-12-08, unchanged):
// the left grip on the scabbard with the katana in it, and the left thumb on the thumb rest for
// a beat. It starts a challenge (Challenge.h). Pure logic, tested in tests/challenge_selftest.cpp.
namespace tsv::challenge {

// The thumb's beat. Each image, from the pose job: whether the left grip holds the scabbard,
// the sword is in it, and the left thumb's sensors. Fires once when the thumb has rested for
// kRestBeatMs, then again every kRestRetryMs while it stays (the player may turn to face the
// enemies with the thumb already down), until Spend: the challenge began, and the thumb must be
// lifted (or the scabbard let go) before the next.
inline constexpr uint64_t kRestBeatMs = 400;
inline constexpr uint64_t kRestRetryMs = 1000;
inline constexpr uint64_t kClickBlockMs = 1000;
// The fallback on the stick: the stick pushed further than this is walking, not resting.
inline constexpr float kRestingStick = 0.25f;

enum class ThumbBy : uint8_t { Rest, Stick };

inline const char* ThumbByName(ThumbBy by) {
    return by == ThumbBy::Rest ? "the thumb rest" : "the left stick touched (no thumb-rest sensor)";
}

struct RestInput {
    uint64_t now = 0;
    bool scabbard = false;   // the left grip holds the scabbard
    bool stored = false;     // the katana is in it
    int rest = -1;           // the left thumb rest's touch: -1 no such sensor, 0 or 1
    int stickTouch = -1;     // the left stick's touch: -1 no such sensor, 0 or 1
    float stick = 0.0f;      // how far the left stick is pushed, 0 to 1
    bool click = false;      // the left stick click (L3) is down
    bool stickOnly = false;  // challenge.txt "stick": the left stick's touch, not the thumb rest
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
        out.by = in.rest >= 0 && !in.stickOnly ? ThumbBy::Rest : ThumbBy::Stick;
        const bool thumb = out.by == ThumbBy::Rest
                               ? in.rest == 1
                               : in.stickTouch == 1 && !in.click && in.stick < kRestingStick;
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
