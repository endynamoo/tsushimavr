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

// Moves a sword that is in the game's grip, so that the same hand holds it `slide` along.
inline bool SlideSword(float slide, float sword[16]) {
    if (!nativesword::Rigid(sword) || !std::isfinite(slide)) {
        return false;
    }
    const float by = std::fmax(kLowest, std::fmin(0.0f, slide));
    for (int k = 0; k < 3; ++k) {
        sword[12 + k] -= sword[8 + k] * by;
    }
    return true;
}

}  // namespace tsv::hilt
