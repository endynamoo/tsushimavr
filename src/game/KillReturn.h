#pragma once

// How a kill move gives the body and the view back (2026-12-22, docs/CAMERA-ANCHOR.md "A kill
// move's phases"). Pure logic, tested in tests/move_follow_selftest.cpp.
//
// The known issue: "Some kill animations turn the samurai a long way, so the view can feel off as
// it comes back." The logs (bouts 375 to 409, 85 kills; bout 405 18:13:55 is typical): the kill
// turned the samurai 120 degrees (175 at most) while the view stood still, and then
//   - the VIEW was turned onto the body by the hand-back ("SNAP 162.0 deg (the hand-back ...)"), in
//     11 of the 85, by 102 to 173 degrees: the player ended up looking another way;
//   - under 90 degrees apart the view was kept, but the drawn body came round to it with the
//     1.3 s ease that gives the hands back (NativeFinisher.h kTakeBackTime). The eye hangs on the
//     body's neck and its heading, so it was carried round with it while the head was still.
//
// The rule: the view's heading is the player's, before, during and after. The body is turned to the
// view, at once, inside the black of the blink that brings the view back (no fade is added).

#include <cmath>
#include <cstdint>

namespace tsv::killreturn {

inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kDeg = 57.2957795f;

// -pi to pi; 0 for what is not a number.
inline float Wrap(float radians) {
    return std::isfinite(radians) ? std::remainder(radians, 2.0f * kPi) : 0.0f;
}

// --- The player's own turn, in a kill --------------------------------------------------------------
//
// Smooth turn follows the game camera's turn while the right stick is pushed. In a kill the game
// turns its camera by itself (bout 405: from -131 to -40 degrees in one second), and all of that
// was taken for the player's as soon as the stick moved. So there only the part the stick asks for
// counts: its way, and no faster than a stick turns.
inline constexpr float kStickLeast = 0.15f;                  // as HeadTracking.cpp's turn tick
inline constexpr float kMostTurnPerS = 360.0f / kDeg;        // radians a second
inline constexpr uint64_t kGuardAfterMs = 1000;              // the game's camera swings back after it

// `turn`: the game camera's since the last image (counter-clockwise from above); `stickX`: the
// right stick, right positive (it turns clockwise).
inline float PlayerPart(float turn, float stickX, float dt) {
    if (!std::isfinite(turn) || !std::isfinite(stickX) || std::fabs(stickX) <= kStickLeast) return 0.0f;
    if (!(dt > 0.0f)) return 0.0f;
    if ((turn > 0.0f) == (stickX > 0.0f)) return 0.0f;  // the other way: the game's own
    const float most = kMostTurnPerS * std::fmin(dt, 0.1f);
    return std::fmax(-most, std::fmin(most, turn));
}

// --- The body's turn ------------------------------------------------------------------------------

// Comfort.h SnapFade is black from 40 to 120 ms; an image reaches the headset a few frames later.
inline constexpr uint64_t kStepMs = 50;
inline constexpr uint64_t kStepBy = 110;     // later than this it would be seen: the old ease then
inline constexpr float kLeaveTime = 0.15f;   // s: a next move takes the body from there

// The player's share of the body's turn and posture through a hand-back. `control` is the eased
// share of FinisherGate, which the arms keep. The turn does not wait for it: it is whole at once in
// the black.
class BodyReturn {
public:
    struct Out {
        float own = 1.0f;   // the share now
        bool step = false;  // turn the body onto the view now
        bool late = false;  // the black was missed: it comes round by the ease
    };

    // `finishing`: one of the game's moves has the body. `at`: when the view was handed back (ms;
    // 0 while a kill's view holds, or none was). Each drawn image.
    Out Update(bool finishing, float control, uint64_t at, uint64_t now, float dt) {
        Out out;
        if (at != at_) {
            at_ = at;
            waiting_ = at != 0;
        }
        if (finishing || at == 0) {
            if (full_) {  // taken again while the body was wholly the player's: no jump
                full_ = false;
                leaving_ = true;
                own_ = 1.0f;
            }
        } else if (waiting_ && now >= at && now - at >= kStepMs) {
            waiting_ = false;
            if (now - at <= kStepBy) {
                full_ = true;
                leaving_ = false;
                out.step = true;
            } else {
                out.late = true;
            }
        }
        if (full_ && control >= 1.0f) full_ = false;  // the ease is over: the usual rules
        if (full_ || out.step) {
            out.own = 1.0f;
        } else if (leaving_) {
            if (dt > 0.0f && dt < 0.5f) own_ -= dt / kLeaveTime;
            if (own_ <= control) leaving_ = false;
            out.own = leaving_ ? own_ : control;
        } else {
            out.own = control;
        }
        return out;
    }

private:
    uint64_t at_ = 0;
    bool waiting_ = false;
    bool full_ = false;
    bool leaving_ = false;
    float own_ = 1.0f;
};

// The part `own` (0 to 1) of the body's turn from its root. The turn is known only to a whole
// circle: near half a circle it flips from +180 to -180 as the game turns the root, and a part of
// it would jump right across (half: from +90 to -90). While shared it is followed the short way,
// past 180 if need be; whole, or none of it, the number means the same either way.
class SharedTurn {
public:
    float Update(float turn, float own) {
        if (!std::isfinite(turn)) return 0.0f;
        if (!(own > 0.0f) || own >= 1.0f) {
            last_ = Wrap(turn);
            return own >= 1.0f ? last_ : 0.0f;
        }
        last_ += Wrap(turn - last_);
        return last_ * own;
    }

private:
    float last_ = 0.0f;
};

// --- What came of it, for the log -------------------------------------------------------------------

inline constexpr uint64_t kSeenFromMs = 220;    // the blink is over (Comfort.h kFadeEndMs)
inline constexpr uint64_t kWatchMs = 2000;
inline constexpr float kAgreeDeg = 15.0f;
inline constexpr float kWalkCm = 40.0f;         // this far says which way the samurai went

class ReturnWatch {
public:
    void Start(uint64_t now) {
        *this = ReturnWatch();
        on_ = true;
        at_ = now;
    }
    void Stop() { on_ = false; }
    bool on() const { return on_; }

    // Each image after the hand-back: the player's gaze and the drawn body's heading (world,
    // radians), the left stick (`push` from the view's forward, counter-clockwise) and the place
    // on the ground. True once, when the watch is over.
    bool Update(uint64_t now, float gaze, float body, bool pushing, float push, const float root[2]) {
        if (!on_) return false;
        const uint64_t in = now >= at_ ? now - at_ : 0;
        if (std::isfinite(gaze) && std::isfinite(body)) {
            const float apart = std::fabs(Wrap(gaze - body)) * kDeg;
            if (agreedMs < 0 && apart <= kAgreeDeg) agreedMs = static_cast<int>(in);
            if (in >= kSeenFromMs && agreedMs < 0) mostSeenDeg = std::fmax(mostSeenDeg, apart);
        }
        if (!pushing || !std::isfinite(gaze)) {
            walking_ = false;
        } else if (walkMs < 0) {
            const float asked = Wrap(gaze + push);
            if (firstPushMs < 0) firstPushMs = static_cast<int>(in);
            if (!walking_ || std::fabs(Wrap(asked - asked_)) * kDeg > 20.0f) {
                walking_ = true;  // from here, for this push
                asked_ = asked;
                from_[0] = root[0];
                from_[1] = root[1];
            }
            const float d[2] = {root[0] - from_[0], root[1] - from_[1]};
            if (std::hypot(d[0], d[1]) >= kWalkCm) {
                walkMs = static_cast<int>(in);
                walkOffDeg = Wrap(std::atan2(d[1], d[0]) - asked_) * kDeg;
            }
        }
        if (in < kWatchMs) return false;
        on_ = false;
        return true;
    }

    int agreedMs = -1;          // the body within kAgreeDeg of the gaze (-1: never)
    float mostSeenDeg = 0.0f;   // the most apart after the blink, before they agreed
    int firstPushMs = -1;       // the stick first pushed
    int walkMs = -1;            // and kWalkCm gone
    float walkOffDeg = 0.0f;    // the way gone less the way asked (0: the stick was right)

private:
    bool on_ = false;
    uint64_t at_ = 0;
    bool walking_ = false;
    float asked_ = 0.0f;
    float from_[2] = {};
};

}  // namespace tsv::killreturn
