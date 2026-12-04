#pragma once

#include <cstdint>

#include "xr/ViGEmGamepad.h"

// What the game gets from the buttons that the sword uses (see game/NativeDraw.h). Pure
// logic, tested offline in tests/native_draw_selftest.cpp.
//
//   stored            X, Y and LB do not reach the game, so they cannot draw it
//   in his hand       LB (the left grip) does not reach the game: the guard is only the
//                     sword's own pose (the owner, 2026-12-04). The mod's own LB for a
//                     physical block (BlockHit.cpp Press, ArrowDeflect.cpp) is added later,
//                     in ViGEmGamepad.cpp, and is not the pad's
//   moving in or out  RB does not reach it either
//   a grip that took hold of something stays away from the game until it is let go
//   scabbard held     the left stick click does not reach the game
//   asked to draw     LB, or the button in `drawWith` (horse_sword.txt, HorseSword.h)
namespace tsv::xr {

enum class DrawButton : uint8_t { LB, X, Y, RB };

struct SwordState {
    bool known = false;   // false when off, or when the pose stopped: changes nothing
    bool stored = false;  // not in his hand, whatever the game has
    bool moving = false;  // on its way out or in
    bool scabbard = false;  // the left hand holds it
    bool handle = false;    // the right hand holds it, until the blade is out
    bool inReach[2] = {};
    bool draw = false;  // press LB, or `drawWith`
    DrawButton drawWith = DrawButton::LB;
};

class SwordButtons {
public:
    void Update(const SwordState& sword, input::GamepadState* pad) {
        const bool grip[2] = {pad->leftShoulder, pad->rightShoulder};
        for (int side = 0; side < 2; ++side) {
            if (grip[side] && !was_[side] && sword.known && sword.inReach[side]) {
                taken_[side] = true;
            }
            taken_[side] = taken_[side] && grip[side];
            was_[side] = grip[side];
        }
        pad->leftShoulder = pad->leftShoulder && !taken_[0];
        pad->rightShoulder = pad->rightShoulder && !taken_[1];
        if (!sword.known) {
            return;
        }
        // The player's LB never reaches the game while the sword is known: put away it would
        // draw it, and drawn it would be a guard by grip, and the guard is only the blade's
        // pose (BlockHit.cpp). The draw below may still press it.
        pad->leftShoulder = false;
        if (sword.stored || sword.moving) {
            pad->x = false;
            pad->y = false;
        }
        if (sword.moving) {
            pad->rightShoulder = false;
        }
        if (sword.scabbard) {
            pad->leftThumb = false;
        }
        if (sword.draw) {
            switch (sword.drawWith) {
            case DrawButton::LB:
                pad->leftShoulder = true;
                break;
            case DrawButton::X:
                pad->x = true;
                break;
            case DrawButton::Y:
                pad->y = true;
                break;
            case DrawButton::RB:
                pad->rightShoulder = true;
                break;
            }
        }
    }

private:
    bool was_[2] = {};
    bool taken_[2] = {};
};

}  // namespace tsv::xr
