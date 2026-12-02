#pragma once

#include <cmath>

// Steering the horse with the left stick alone. The game reads the stick against the
// main view, which faces where the player looks, so looking around steered the horse.
// While riding, the stick is turned by the gap between the horse and the view before the
// game gets it, so forward is the horse's own forward and a push to the side turns it,
// whichever way the player looks. Reins are planned for the beta; horse_gaze_steer.txt
// brings back steering by the view. Pure logic, tested in tests/stick_shift_selftest.cpp.
namespace tsv::xr {

inline constexpr bool kHorseByStickOnly = true;  // the default; the file turns it off

// Turns a stick push (x right, y forward) counter-clockwise by `angle` radians, seen
// from above. `angle` is the horse's heading minus the view's (the game's +Z up, headings
// counter-clockwise), so the game's goal, view + stick angle, becomes horse + stick angle.
inline void TurnStick(float x, float y, float angle, float* outX, float* outY) {
    if (!std::isfinite(angle) || !std::isfinite(x) || !std::isfinite(y)) {
        *outX = x;
        *outY = y;
        return;
    }
    const float c = std::cos(angle), s = std::sin(angle);
    const float forward = y, left = -x;
    const float turnedForward = forward * c - left * s;
    const float turnedLeft = forward * s + left * c;
    *outX = -turnedLeft;
    *outY = turnedForward;
}

}  // namespace tsv::xr
