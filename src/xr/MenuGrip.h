#pragma once

// A menu never takes a weapon out of a hand (docs/JUMP.md "The tanto after the jump"). The owner,
// 2026-12-10: "I just tried to jump with the tanto in my hand and it did an animation instead and
// it took my weapon state away." Today's log, 14:31:09.746: the VR menu SHOWN, and 4 ms later
// "throw: the tanto released from the right hand at 42 cm/s" / "tanto: DROPPED (it falls)"; the
// same at 14:14:26.225 with the katana. While a menu has the pad (the in-game VR menu, the boot's,
// the clap menu) HeadTracking.cpp made the pad neutral, the grips included, and the mod's own
// grips (xr::GripHeld, what holds every weapon) read that: let go, so whatever was held fell.
//
// The rule: the mod's grips are kept as they were the moment before a menu took the pad, for as
// long as it has it. After it, a kept grip stays held until the player's own grip is next seen
// down; from then on it is the player's again (a release then drops, as always). So a weapon held
// into a menu is still held after it, whether the player kept the grip squeezed or not, and a
// hand that held nothing gains nothing (a kept grip never makes a new press).
// No game or Windows code here (menu_grip_selftest).

namespace tsv::menugrip {

class Keep {
public:
    // `menu`: a menu has the pad now. `player`: the mod's grips as they would be read without the
    // menu (the pad after the fist gate and the reins). `out`: the grips the mod reads.
    void Update(bool menu, const bool player[2], bool out[2]) {
        for (int side = 0; side < 2; ++side) {
            if (menu) {
                if (!inMenu_) kept_[side] = last_[side];
                out[side] = kept_[side];
            } else if (kept_[side] && !player[side]) {
                out[side] = true;  // held into the menu, not squeezed yet: still held
            } else {
                kept_[side] = false;
                out[side] = player[side];
            }
            last_[side] = out[side];
        }
        inMenu_ = menu;
    }
    bool kept(int side) const { return side >= 0 && side < 2 && kept_[side]; }

private:
    bool inMenu_ = false;
    bool kept_[2] = {false, false};
    bool last_[2] = {false, false};
};

}  // namespace tsv::menugrip
