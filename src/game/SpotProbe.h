#pragma once

// "Record the spot" (the owner, 2026-12-10, on the tanto's sheath and hilt anchors: "if you want
// we could do the same thing and measure it in game so you know exactly where it is"): with
// tanto.txt `spot`, the player holds a hand where it should be on a thing and presses a chord;
// each hand is logged in that thing's own frame (the tanto's sheath, the tanto), so exact grab
// anchors can be pasted into its def next build. No game code here (tanto_selftest).
//
// The chord: the RIGHT stick clicked (R3) while BOTH triggers are held. Nothing else in the mod
// reads that combination (the jank mark is both sticks; the left trigger alone wipes or draws
// the bow; R3 alone is the game's), and the triggers alone never take anything. One line per
// press, on its rising edge.

#include <cmath>
#include <cstddef>
#include <cstdio>

namespace tsv::spot {

class Chord {
public:
    // True once, as the chord closes.
    bool Update(bool rightStick, bool leftTrigger, bool rightTrigger) {
        const bool now = rightStick && leftTrigger && rightTrigger;
        const bool edge = now && !was_;
        was_ = now;
        return edge;
    }

private:
    bool was_ = false;
};

// A hand (its wrist, and the ways of its fingers and thumb, the same space as `frame`) in the
// frame's own space: the wrist a point, the fingers and thumb ways. `frame` rigid, rows X Y Z
// and its place (as the rest of the mod).
struct Local {
    float wrist[3] = {};
    float fingers[3] = {};
    float thumb[3] = {};
};
inline Local InFrame(const float frame[16], const float wrist[3], const float fingers[3], const float thumb[3]) {
    Local l;
    const float v[3] = {wrist[0] - frame[12], wrist[1] - frame[13], wrist[2] - frame[14]};
    for (int r = 0; r < 3; ++r) {
        const float* axis = frame + r * 4;
        l.wrist[r] = v[0] * axis[0] + v[1] * axis[1] + v[2] * axis[2];
        l.fingers[r] = fingers[0] * axis[0] + fingers[1] * axis[1] + fingers[2] * axis[2];
        l.thumb[r] = thumb[0] * axis[0] + thumb[1] * axis[1] + thumb[2] * axis[2];
    }
    return l;
}

// "the left hand in the tanto's sheath: wrist (1.2, -3.4, 5.6) cm, fingers (...), thumb (...)".
inline void Describe(const char* hand, const char* thing, const Local& l, char* out, size_t size) {
    if (!out || size == 0) {
        return;
    }
    std::snprintf(out, size,
                  "the %s hand in %s: wrist (%.1f, %.1f, %.1f) cm, fingers (%.2f, %.2f, %.2f), thumb (%.2f, %.2f, %.2f)",
                  hand, thing, l.wrist[0], l.wrist[1], l.wrist[2], l.fingers[0], l.fingers[1], l.fingers[2],
                  l.thumb[0], l.thumb[1], l.thumb[2]);
}

}  // namespace tsv::spot
