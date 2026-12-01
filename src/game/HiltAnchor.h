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

#include "game/NativeArms.h"
#include "game/NativeDraw.h"
#include "game/NativeSword.h"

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
