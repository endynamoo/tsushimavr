#pragma once

#include <cstdint>
#include <cstring>

#include "game/NativeDraw.h"
#include "xr/SwordButtons.h"

// The sword around the horse. Pure logic, tested in tests/horse_sword_selftest.cpp.
//
// dismount_draw.txt: a draw right after he leaves the saddle works as on foot.
//   - The scabbard's place on his hips (nativedraw::Holster) was learned in the saddle as
//     well, where the game holds it 11 to 17 cm and 20 to 40 degrees from where it is on
//     foot. It took about 3 s after a dismount to come back (logs of 2026-12-02: 20 cm and
//     51 deg as he landed, still 16 cm and 28 deg 3 s later, as the hand took the hilt;
//     1 to 3 cm on foot otherwise). So the hilt was not where the hand went, and the pull
//     along the scabbard counted only in part. Now the saddle has its own place, and in the
//     air nothing is learned.
//   - Within kSettleMs of the saddle or the air, the game can still be in its dismount or
//     landing. LB is pressed again every kRetryMs instead of once, for up to kSettleTries.
//
// horse_sword.txt: the sword drawn in the saddle. The game may not draw it there with LB
// (no guard on the horse), so the buttons in the file are pressed in turn until it does:
// "LB X" by default, X being the game's own attack from the saddle. Each press is logged.
namespace tsv::horsesword {

using Button = xr::DrawButton;

inline constexpr int kMostTries = 8;
inline constexpr uint64_t kSettleMs = 3000;
inline constexpr int kSettleTries = 6;  // 6 presses, 250 ms apart: 2.05 s before it gives up

struct Plan {
    int count = 1;
    Button button[kMostTries] = {};  // LB
};

inline Plan OneLB() { return Plan{}; }

inline Plan DefaultHorse() {
    Plan plan;
    plan.count = 2;
    plan.button[0] = Button::LB;
    plan.button[1] = Button::X;
    return plan;
}

inline const char* Name(Button button) {
    switch (button) {
    case Button::LB:
        return "LB";
    case Button::X:
        return "X";
    case Button::Y:
        return "Y";
    case Button::RB:
        return "RB";
    }
    return "?";
}

// "LB X", with spaces, commas or new lines between, in any case. False, and `out` left
// alone, if there is no name, an unknown one, or more than kMostTries.
inline bool Parse(const char* text, Plan* out) {
    Plan plan;
    plan.count = 0;
    const char* at = text;
    while (at && *at) {
        while (*at == ' ' || *at == ',' || *at == '\t' || *at == '\r' || *at == '\n') {
            ++at;
        }
        if (!*at) {
            break;
        }
        char word[4] = {};
        int length = 0;
        while (*at && *at != ' ' && *at != ',' && *at != '\t' && *at != '\r' && *at != '\n') {
            if (length < 3) {
                const char c = *at;
                word[length] = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
            }
            ++length;
            ++at;
        }
        Button button;
        if (length == 2 && std::strcmp(word, "LB") == 0) {
            button = Button::LB;
        } else if (length == 1 && word[0] == 'X') {
            button = Button::X;
        } else if (length == 1 && word[0] == 'Y') {
            button = Button::Y;
        } else if (length == 2 && std::strcmp(word, "RB") == 0) {
            button = Button::RB;
        } else {
            return false;
        }
        if (plan.count >= kMostTries) {
            return false;
        }
        plan.button[plan.count++] = button;
    }
    if (plan.count == 0) {
        return false;
    }
    *out = plan;
    return true;
}

// Which buttons draw the sword now, and how often.
class DrawPlan {
public:
    // `riding`: 1 in the saddle, 0 on foot, -1 not known. `airborne`: off the ground.
    Plan Update(int riding, bool airborne, uint64_t now, bool dismountOn, bool horseOn,
                const Plan& horse) {
        if (riding == 1 || (riding == 0 && airborne)) {
            left_ = now;
        }
        settling_ = dismountOn && riding == 0 && left_ != 0 && now - left_ < kSettleMs;
        if (riding == 1) {
            return horseOn ? horse : OneLB();
        }
        if (settling_) {
            Plan plan;
            plan.count = kSettleTries;  // all LB
            return plan;
        }
        return OneLB();
    }
    bool settling() const { return settling_; }

private:
    uint64_t left_ = 0;  // when he was last in the saddle or in the air
    bool settling_ = false;
};

// The scabbard's place on his hips (nativedraw::Holster): with `split`, one for the saddle
// and one on foot, and none learned in the air. Without it, one for both, as before.
class Holsters {
public:
    enum class Which { Foot, Saddle };

    bool Update(bool split, int riding, bool learn, bool airborne, float dt,
                const float hips[16], const float joint[16], float out[16]) {
        if (split && riding == 1) {
            which_ = Which::Saddle;
            return saddle_.Update(learn, dt, hips, joint, out);
        }
        which_ = Which::Foot;
        const bool steady = !split || (riding == 0 && !airborne);
        return foot_.Update(learn && steady, dt, hips, joint, out);
    }
    Which which() const { return which_; }

private:
    nativedraw::Holster foot_;
    nativedraw::Holster saddle_;
    Which which_ = Which::Foot;
};

}  // namespace tsv::horsesword
