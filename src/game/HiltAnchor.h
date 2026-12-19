#pragma once

// Where Jin's right hand holds the katana: the game's own grip, anywhere along the hilt.
// No game code here, so it can be tested on its own (hilt_anchor_selftest).
//
// Measured on 2026-12-01 in the game's own pose, before any edit: 867 of 1,360 samples
// with the sword drawn had the wrist here, 95% of them within 0.44 cm and 3.8 degrees. It
// is in the space of joint 637, the sword: +Z goes to its tip, and its 0 is NOT the guard,
// which is probably 6 to 8 cm above it. The four fingers hold it from Z -1.8 to +5.3.

#include <cmath>
#include <cstring>
#include <initializer_list>

#include "game/NativeArms.h"
#include "game/NativeDraw.h"
#include "game/NativeSword.h"
#include "game/SecondGrip.h"

namespace tsv::hilt {

inline constexpr float kWrist[3] = {-3.13f, 6.89f, -2.98f};
inline constexpr float kFingers[3] = {0.01f, -0.64f, 0.77f};  // the right hand's -X
inline constexpr float kThumb[3] = {-0.01f, 0.77f, 0.64f};    // and its +Z

// The hand goes no higher than in the game, which keeps it below the guard. At its lowest,
// the little finger (0.8 cm thick) is still above the bottom of the hilt, which the
// player marked at about -20 cm.
inline constexpr float kBottom = -20.0f;
inline constexpr float kLittleFinger = -1.8f - 0.8f;
inline constexpr float kLowest = kBottom - kLittleFinger;  // cm, -17.4

// How far the hand is from the game's place along the hilt, for a wrist at this Z on the
// sword: 0 to kLowest.
inline float SlideFor(float wristZ) {
    if (!std::isfinite(wristZ)) {
        return 0.0f;
    }
    return std::fmax(kLowest, std::fmin(0.0f, wristZ - kWrist[2]));
}

// The hand in the same space as `sword`. False for a sword that is not rigid.
inline bool Grip(const float sword[16], float slide, nativearms::HandTarget* out) {
    if (!nativesword::Rigid(sword) || !std::isfinite(slide)) {
        return false;
    }
    const float wrist[3] = {kWrist[0], kWrist[1], kWrist[2] + slide};
    nativedraw::ToModel(wrist, sword, out->wrist);
    for (int k = 0; k < 3; ++k) {
        out->fingers[k] = kFingers[0] * sword[k] + kFingers[1] * sword[4 + k] +
                          kFingers[2] * sword[8 + k];
        out->thumb[k] = kThumb[0] * sword[k] + kThumb[1] * sword[4 + k] +
                        kThumb[2] * sword[8 + k];
    }
    return nativearms::Normalize(out->fingers) && nativearms::Normalize(out->thumb);
}

// The left hand on the hilt, for two hands: 208 of the same samples. Its four fingers
// hold it from Z -15.1 to -9.2.
inline constexpr float kLeftWrist[3] = {5.97f, -3.13f, -15.91f};
inline constexpr float kLeftFingers[3] = {-0.73f, 0.07f, 0.68f};  // the left hand's +X
inline constexpr float kLeftThumb[3] = {0.65f, -0.24f, 0.72f};    // and its -Z
inline constexpr float kLeftLow = -15.1f - 0.8f;  // with half a finger at each end
inline constexpr float kLeftHigh = -9.2f + 0.8f;
inline constexpr float kRightHigh = 5.3f + 0.8f;  // and as high as any hand may go

// Where along the hilt the left hand fits next to the right one (which is `right` along),
// nearest to a wrist at this Z: below it, or above it when it is far enough down. There
// is always room for one of them.
inline float LeftSlideFor(float wristZ, float right) {
    const float r = std::isfinite(right) ? std::fmax(kLowest, std::fmin(0.0f, right)) : 0.0f;
    const float want = std::isfinite(wristZ) ? wristZ - kLeftWrist[2] : 0.0f;
    const float below[2] = {kBottom - kLeftLow, kLittleFinger + r - kLeftHigh};
    const float above[2] = {kRightHigh + r - kLeftLow, kRightHigh - kLeftHigh};
    float best = 0.0f, nearest = 1.0e9f;
    for (const float* room : {below, above}) {
        if (room[0] > room[1]) {
            continue;
        }
        const float at = std::fmax(room[0], std::fmin(room[1], want));
        if (std::fabs(at - want) < nearest) {
            nearest = std::fabs(at - want);
            best = at;
        }
    }
    return best;
}

// Turns `v` by `turn` (rad) around the hilt, which is the sword's Z.
inline void AroundHilt(const float v[3], float turn, float out[3]) {
    const float c = std::cos(turn), s = std::sin(turn);
    const float x = v[0] * c - v[1] * s, y = v[0] * s + v[1] * c;
    out[0] = x;
    out[1] = y;
    out[2] = v[2];
}

// How far to turn the left grip around the hilt (rad), so that the hand is turned as much
// like the player's as it can be. From one side only, the wrist had to bend for it. Pointing
// along the hilt, a hand says nothing about that, and `last` is kept.
inline float LeftTurnFor(const float sword[16], const nativearms::HandTarget& hand,
                         float last) {
    const float keep = std::isfinite(last) ? last : 0.0f;
    if (!nativesword::Rigid(sword)) {
        return keep;
    }
    float c = 0.0f, s = 0.0f;
    const float* const own[2] = {kLeftFingers, kLeftThumb};
    const float* const real[2] = {hand.fingers, hand.thumb};
    for (int i = 0; i < 2; ++i) {
        const float x = nativearms::Dot(real[i], sword);
        const float y = nativearms::Dot(real[i], sword + 4);
        c += own[i][0] * x + own[i][1] * y;
        s += own[i][0] * y - own[i][1] * x;
    }
    return std::hypot(c, s) > 0.25f ? std::atan2(s, c) : keep;  // not NAN
}

// The left hand in the same space as `sword`. False for a sword that is not rigid.
inline bool LeftGrip(const float sword[16], float slide, float turn,
                     nativearms::HandTarget* out) {
    if (!nativesword::Rigid(sword) || !std::isfinite(slide) || !std::isfinite(turn)) {
        return false;
    }
    float wrist[3], fingers[3], thumb[3];
    AroundHilt(kLeftWrist, turn, wrist);
    AroundHilt(kLeftFingers, turn, fingers);
    AroundHilt(kLeftThumb, turn, thumb);
    wrist[2] += slide;
    nativedraw::ToModel(wrist, sword, out->wrist);
    for (int k = 0; k < 3; ++k) {
        out->fingers[k] = fingers[0] * sword[k] + fingers[1] * sword[4 + k] +
                          fingers[2] * sword[8 + k];
        out->thumb[k] = thumb[0] * sword[k] + thumb[1] * sword[4 + k] +
                        thumb[2] * sword[8 + k];
    }
    return nativearms::Normalize(out->fingers) && nativearms::Normalize(out->thumb);
}

// When the left hand holds the hilt as well. The right hand alone moves the sword, so the
// player's left hand may be some way from the drawn one.
class LeftHold {
public:
    static constexpr float kReach = 20.0f;   // cm from its place, to take hold
    static constexpr float kLetGo = 40.0f;   // further than this, it lets go
    static constexpr float kTake = 0.15f;    // s to glide there
    static constexpr float kLeave = 0.25f;   // and back
    static constexpr float kTurn = 0.06f;    // s to turn around the hilt with the player

    // The rule before 2026-12-18 (second_grip.txt `old`): `free`: the sword is in his right
    // hand, and his left is free to hold it. `wrist` is the player's own, in the sword's space.
    // `right` is where the right hand holds it, and `turn` is from LeftTurnFor.
    void Update(bool free, bool grip, const float wrist[3], float right, float turn, float dt) {
        secondgrip::Config old;
        old.old = true;
        secondgrip::Input stay;
        stay.dt = dt;
        stay.grip = grip;
        Update(free, free, stay, wrist, right, turn, old);
    }

    // The second hand that stays as the first (SecondGrip.h): `sword` the sword is in his right
    // hand (without it, it lets go at once: Cause::Main); `take` a new press of `stay.grip` may
    // take the hilt now (the sword there, the arms the player's, the grab allows it). `stay`
    // without `known`, `away` or `dt`: filled here. `tally` (may be null): for the 10 s log.
    void Update(bool sword, bool take, secondgrip::Input stay, const float wrist[3], float right,
                float turn, const secondgrip::Config& rule, secondgrip::Tally* tally = nullptr) {
        const float dt = stay.dt;
        const bool grip = stay.grip;
        if (std::isfinite(turn)) {
            const float by = std::remainder(turn - turn_, 6.2831853f);  // the short way
            const float share =
                time_ > 0.0f ? (dt >= 0.0f ? 1.0f - std::exp(-dt / kTurn) : 0.0f) : 1.0f;
            turn_ = std::remainder(turn_ + by * share, 6.2831853f);
        }
        const bool known = std::isfinite(wrist[0]) && std::isfinite(wrist[1]) &&
                           std::isfinite(wrist[2]);
        const bool pressed = grip && !was_;
        was_ = grip;
        const float next = LeftSlideFor(wrist[2], right);
        // As before: only where it may be taken (the read of both hands, kBothHandsCm, uses it).
        distance_ = take && known ? Away(wrist, next) : kNone;
        why_ = secondgrip::Cause::None;
        if (hold_) {
            if (!sword) {
                why_ = secondgrip::Cause::Main;
                number_ = 0.0f;
                secondgrip::Keep::Note(why_, number_, tally);
            } else {
                stay.known = known;
                stay.away = known ? Away(wrist, slide_) : NAN;
                why_ = keep_.Update(stay, rule, tally);
                number_ = keep_.number();
            }
            hold_ = why_ == secondgrip::Cause::None;
        } else if (take && pressed && distance_ <= kReach) {
            hold_ = true;
            slide_ = next;
            keep_.Start();
            if (tally) ++tally->taken;
        }
        if (dt >= 0.0f) {  // not NAN
            time_ = hold_ ? std::fmin(1.0f, time_ + dt / kTake)
                          : std::fmax(0.0f, time_ - dt / kLeave);
        }
    }

    static constexpr float kNone = 1.0e9f;
    bool hold() const { return hold_; }
    float slide() const { return slide_; }
    float turn() const { return turn_; }
    float away(const float wrist[3]) const { return Away(wrist, slide_); }
    float distance() const { return distance_; }  // from where it would take hold
    float weight() const { return nativedraw::SmoothStep(0.0f, 1.0f, time_); }
    // Why it let go in the last Update (Cause::None: it did not), and the deciding number.
    secondgrip::Cause why() const { return why_; }
    float number() const { return number_; }

private:
    float Away(const float wrist[3], float slide) const {
        float at[3];
        AroundHilt(kLeftWrist, turn_, at);
        return std::hypot(wrist[0] - at[0], wrist[1] - at[1], wrist[2] - at[2] - slide);
    }

    bool was_ = true;  // a grip that is already held takes nothing
    bool hold_ = false;
    float slide_ = 0.0f;
    float turn_ = 0.0f;
    float distance_ = kNone;
    float time_ = 0.0f;
    secondgrip::Keep keep_;
    secondgrip::Cause why_ = secondgrip::Cause::None;
    float number_ = 0.0f;
};

// Glides a hand from where it is (share 0) to a grip (1).
inline void Glide(const nativearms::HandTarget& grip, float share,
                  nativearms::HandTarget* hand) {
    if (!(share > 0.0f)) {  // not a number, too
        return;
    }
    const float u = std::fmin(1.0f, share);
    nativearms::HandTarget mixed{};
    for (int k = 0; k < 3; ++k) {
        mixed.wrist[k] = hand->wrist[k] + (grip.wrist[k] - hand->wrist[k]) * u;
        mixed.fingers[k] = hand->fingers[k] * (1.0f - u) + grip.fingers[k] * u;
        mixed.thumb[k] = hand->thumb[k] * (1.0f - u) + grip.thumb[k] * u;
    }
    // Opposite directions meet in the middle at zero, or along each other. The nearer end
    // is used there.
    float side[3];
    nativearms::Cross(mixed.fingers, mixed.thumb, side);
    if (!(nativearms::Dot(side, side) > 1.0e-4f) || !nativearms::Normalize(mixed.fingers) ||
        !nativearms::Normalize(mixed.thumb)) {
        const nativearms::HandTarget& end = u < 0.5f ? *hand : grip;
        std::memcpy(mixed.fingers, end.fingers, sizeof(mixed.fingers));
        std::memcpy(mixed.thumb, end.thumb, sizeof(mixed.thumb));
    }
    *hand = mixed;
}

// The right hand's joint for a hand: X points back along the fingers, and Z is the thumb.
inline bool HandJoint(const nativearms::HandTarget& hand, float out[16]) {
    float x[3], y[3], z[3];
    const float along = nativearms::Dot(hand.thumb, hand.fingers);
    for (int k = 0; k < 3; ++k) {
        x[k] = -hand.fingers[k];
        z[k] = hand.thumb[k] - hand.fingers[k] * along;
    }
    if (!nativearms::Normalize(x) || !nativearms::Normalize(z)) {
        return false;
    }
    nativearms::Cross(z, x, y);
    for (int k = 0; k < 3; ++k) {
        out[k] = x[k];
        out[4 + k] = y[k];
        out[8 + k] = z[k];
        out[12 + k] = hand.wrist[k];
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
    return nativesword::Rigid(out);
}

// The sword that a drawn right hand (its joint) holds `slide` along: always the same grip.
// The game moves the sword in the hand as part of its animations. In the recording, its tip
// moved up to 41 cm between two samples, usually 63 ms apart, and it was over 10 degrees
// from its usual grip in 36% of them. With tracked hands, that looks like shaking.
inline bool SwordFromHand(const float hand[16], float slide, float out[16]) {
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (!std::isfinite(slide)) {
        return false;
    }
    nativearms::HandTarget grip{};
    float joint[16];
    return Grip(kIdentity, std::fmax(kLowest, std::fmin(0.0f, slide)), &grip) &&
           HandJoint(grip, joint) && nativesword::Carry(kIdentity, joint, hand, out);
}

// The middle of what the fingers hold, along the sword.
inline float Middle(float slide) {
    const float by = std::isfinite(slide) ? std::fmax(kLowest, std::fmin(0.0f, slide)) : 0.0f;
    return 0.5f * (-1.8f + 5.3f) + by;
}

// How much the drawn hand stays on the sword in the scabbard. Once the blade is free
// (`held`), it stays on it until the blade is out (`place` is 1), and then it takes it to
// the player's hand.
inline float HandShare(bool held, float place, float weight) {
    return held ? place : weight;
}

// How much the sword is still where the scabbard has it, instead of in the drawn hand. The
// hand is on it at first, so this soon ends. Any longer, and it would leave the hand.
inline float SwordShare(float place) {
    const float t = std::fmax(0.0f, std::fmin(1.0f, (place - 0.8f) / 0.2f));
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace tsv::hilt
