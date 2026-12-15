#pragma once

#include <cstdint>

#include "xr/ViGEmGamepad.h"

// What the game gets from the buttons that the sword uses (see game/NativeDraw.h). Pure
// logic, tested offline in tests/native_draw_selftest.cpp.
//
//   in play           (vr_input.txt `xy_keep`, the default; the owner 2026-12-15: "X attack and
//                     Y attack are coming through when they shouldn't"): the player's own X
//                     never reaches the game (the light attack, and its draw), drawn or put
//                     away; the player's own Y only when the game shows a prompt (its current
//                     interact: HandInteract.h Current) or he rides (the dismount), held as it
//                     began until let go. The prompt not readable: Y as below (the double
//                     press). The mod's own X and Y (the sword's draw, the hand interacts,
//                     the reins, a standoff) are pressed after this and stay the mod's.
//   stored            (`xy_keep off`, or not in play) X, Y and LB do not reach the game, so
//                     they cannot draw it, but a second press of X or Y within kTwiceMs of the
//                     first does (the game's own draw from the pad: never stuck, 2026-12-04)
//   never             D-pad right and the right stick: the game's own sheathe gesture
//                     (input::SheatheGesture) is always the player's
//   in his hand       LB (the left grip) does not reach the game: the guard is only the
//                     sword's own pose (the owner, 2026-12-04). The mod's own LB for a
//                     physical block (BlockHit.cpp Press, ArrowDeflect.cpp) is added later,
//                     in ViGEmGamepad.cpp, and is not the pad's
//   always            RB (the right grip) never reaches the game: the game's quick-fire throw
//                     is the mod's to press (an empty grip threw a kunai, 2026-12-14)
//   a grip that took hold of something stays away from the game until it is let go
//   scabbard held     the left stick click does not reach the game
//   asked to draw     LB, or the button in `drawWith` (horse_sword.txt, HorseSword.h)
//   a blade in hand   LT does not reach the game at all (KeepLeftTrigger)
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
    bool tanto = false;  // the tanto is out of its sheath (in the right hand)
    // The tanto pinched beside the katana (DualWield.h, the pinch): the trigger holds it.
    bool pinch = false;
    // The right trigger is the lethal tanto's assassination trigger (game/Backstab.h TriggerHand):
    // held with the tanto out, it is the decision to assassinate, never the game's RT.
    bool tantoTrigger = false;
    // no_katana.txt (game/JinArms.h, docs/NO-KATANA.md): Jin owns no katana, so nothing draws
    // the game's: not the double press of X or Y either.
    bool noKatana = false;
    // The face buttons' gate (`xy_keep`): set by the caller with the sword known.
    bool xyKeep = false;       // vr_input.txt xy_keep
    bool inPlay = false;       // gameplay: no menu, scene or tutorial's prompt has the buttons
    bool riding = false;       // on the horse: Y is the dismount
    bool promptKnown = false;  // the game's interacts are read (HandInteractGame.cpp hooked)
    bool promptUp = false;     // the game shows a prompt now (a current interact)
};

// Why the player's X or Y was kept from the game on its last press (for the intent's line).
enum class FaceKept : uint8_t { None, Attack, NoPrompt, Stored };

inline const char* FaceKeptText(FaceKept k) {
    switch (k) {
        case FaceKept::Attack:
            return "X in play: attacks come only from the sword (vr_input.txt xy_keep)";
        case FaceKept::NoPrompt:
            return "Y in play with no prompt shown and not riding: the game's heavy attack, kept "
                   "(vr_input.txt xy_keep)";
        case FaceKept::Stored:
            return "the sword put away: only a second press within 400 ms reaches the game";
        case FaceKept::None: return "not kept";
    }
    return "?";
}

// A blade in his hand: the katana drawn, held or on its way, or the tanto out.
inline bool BladeInHand(const SwordState& sword) {
    return sword.known && (!sword.stored || sword.tanto);
}

// The left trigger with a blade in his hand (the owner, bout 167): it is only the blade
// wipe's pinch (BladeWipe.h, which reads the player's own trigger before this). The game
// never gets it, whatever its value (a light squeeze below the bow's 0.3 used to reach the
// game and open the bow's aim, which took Jin out of the mod's pose and put the sword
// away), and nothing of the mod's can bring the bow out with it either. Returns whether a
// left trigger was taken off the pad.
inline bool KeepLeftTrigger(const SwordState& sword, input::GamepadState* pad) {
    if (!BladeInHand(sword) || pad->leftTrigger == 0.0f) {
        return false;
    }
    pad->leftTrigger = 0.0f;
    return true;
}

// The trigger that holds a pinched tanto beside the katana (DualWield.h, the pinch; bout 230)
// is the pinch's, never the game's RT (the left one is kept with any blade in his hand
// already). Returns whether a right trigger was taken off the pad.
// The same for the lethal tanto's right trigger (`tantoTrigger`).
inline bool KeepPinchTrigger(const SwordState& sword, input::GamepadState* pad) {
    if (!sword.known || !(sword.pinch || sword.tantoTrigger) || pad->rightTrigger == 0.0f) {
        return false;
    }
    pad->rightTrigger = 0.0f;
    return true;
}

// Which step of the pad's making last put LT or LB down (for a once-a-second log, bout 167):
// one for each pad, Note after each step with its name; a press already down keeps its
// first name,
// and LT counts as down past 0.1 (the game's own dead zone is about 0.12).
class PadSources {
public:
    void Note(const char* step, const input::GamepadState& pad) {
        const bool lt = pad.leftTrigger > 0.1f;
        lt_ = lt ? (lt_ != nullptr ? lt_ : step) : nullptr;
        lb_ = pad.leftShoulder ? (lb_ != nullptr ? lb_ : step) : nullptr;
    }
    const char* lt() const { return lt_; }  // null when LT is up
    const char* lb() const { return lb_; }  // null when LB is up

private:
    const char* lt_ = nullptr;
    const char* lb_ = nullptr;
};

class SwordButtons {
public:
    static constexpr uint64_t kTwiceMs = 400;  // X or Y twice this quickly: the game's draw

    // `nowMs` (0: no double press) is for the pad's own draw.
    void Update(const SwordState& sword, input::GamepadState* pad, uint64_t nowMs = 0) {
        const bool grip[2] = {pad->leftShoulder, pad->rightShoulder};
        bool* const face[2] = {&pad->x, &pad->y};
        xRose_ = pad->x && !faceWas_[0];
        yRose_ = pad->y && !faceWas_[1];
        for (int i = 0; i < 2; ++i) {
            const bool down = *face[i];
            if (down && !faceWas_[i]) {
                twice_[i] = nowMs != 0 && tapped_[i] != 0 && nowMs - tapped_[i] <= kTwiceMs;
                tapped_[i] = nowMs;
                started_ = started_ || twice_[i];
            }
            twice_[i] = twice_[i] && down;
            faceWas_[i] = down;
        }
        for (int side = 0; side < 2; ++side) {
            if (grip[side] && !was_[side] && sword.known && sword.inReach[side]) {
                taken_[side] = true;
            }
            taken_[side] = taken_[side] && grip[side];
            was_[side] = grip[side];
        }
        pad->leftShoulder = pad->leftShoulder && !taken_[0];
        pad->rightShoulder = pad->rightShoulder && !taken_[1];
        // The player's right grip never reaches the game as RB, sword known or not (the owner,
        // 2026-12-14: "hitting the RG is sending kunai"; docs/CONTROLS.md open point 4). RB is
        // the game's quick-fire throw: an empty grip threw a kunai at every press once Jin had
        // kunai (the training yard's endless ammo kept him at 3). Gadgets are taken from the
        // body and their RB is the mod's (PlayGadgets, Kage-Kubi's smoke), pressed after this;
        // the draw's RB below is the mod's too. The game's menus get the raw grip back later.
        pad->rightShoulder = false;
        if (!sword.known) {
            yPass_ = false;
            if (xRose_) kept_[0] = FaceKept::None;
            if (yRose_) kept_[1] = FaceKept::None;
            return;
        }
        // The player's LB never reaches the game while the sword is known: put away it would
        // draw it, and drawn it would be a guard by grip, and the guard is only the blade's
        // pose (BlockHit.cpp). The draw below may still press it.
        pad->leftShoulder = false;
        if (sword.xyKeep && sword.inPlay) {
            // The player's X never; Y as the press began: a prompt, the horse, or (the prompt not
            // readable) the double press. Held as it began until it is let go, so a held prompt
            // (loot, pray) is not cut when the game's interact moves on from "current".
            if (yRose_) {
                yPass_ = sword.riding || sword.promptUp ||
                         (!sword.promptKnown && twice_[1] && !sword.noKatana);
                kept_[1] = yPass_ ? FaceKept::None : FaceKept::NoPrompt;
                yWhy_ = sword.riding ? "riding (the dismount)"
                        : sword.promptUp ? "the game shows a prompt"
                        : yPass_ ? "the prompt not readable: the double press" : nullptr;
            }
            if (xRose_) kept_[0] = FaceKept::Attack;
            // The double press's line only for the Y that went by it.
            started_ = yRose_ && yPass_ && !sword.riding && !sword.promptUp;
            yPass_ = yPass_ && pad->y;
            pad->x = false;
            pad->y = yPass_;
        } else {
            yPass_ = false;
            if (sword.stored || sword.moving) {
                if (xRose_) kept_[0] = twice_[0] && !sword.noKatana ? FaceKept::None : FaceKept::Stored;
                if (yRose_) kept_[1] = twice_[1] && !sword.noKatana ? FaceKept::None : FaceKept::Stored;
                pad->x = pad->x && twice_[0] && !sword.noKatana;
                pad->y = pad->y && twice_[1] && !sword.noKatana;
            } else {
                if (xRose_) kept_[0] = FaceKept::None;
                if (yRose_) kept_[1] = FaceKept::None;
            }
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

    // Whether a double press started to reach the game since the last call (for the log).
    bool TakeDoublePress() {
        const bool started = started_;
        started_ = false;
        return started;
    }
    // Why the last press of X (0) or Y (1) was kept from the game (None: it was not).
    FaceKept Kept(int i) const { return i == 0 || i == 1 ? kept_[i] : FaceKept::None; }
    // This update's new presses of the player's X (0) and Y (1).
    bool Rose(int i) const { return i == 0 ? xRose_ : i == 1 ? yRose_ : false; }
    // Why the player's Y reached the game on its last press with xy_keep (nullptr: kept or n/a).
    const char* YWhy() const { return yPass_ ? yWhy_ : nullptr; }

private:
    FaceKept kept_[2] = {};
    bool xRose_ = false;
    bool yRose_ = false;
    bool yPass_ = false;
    const char* yWhy_ = nullptr;
    bool was_[2] = {};
    bool taken_[2] = {};
    bool faceWas_[2] = {};
    bool twice_[2] = {};
    uint64_t tapped_[2] = {};
    bool started_ = false;
};

}  // namespace tsv::xr
