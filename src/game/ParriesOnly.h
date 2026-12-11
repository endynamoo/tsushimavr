#pragma once

// Parries only (physical_blocks.txt, the owner 2026-12-11: "You see how I'm standing still?
// Like this, I don't take any damage, and I just guard the whole time. Maybe disable guarding,
// and we just keep it to parries only, that you can't guard."). No game code here, so it can be
// tested on its own (block_selftest).
//
// The rule, by default:
// - A blade (or held guard, or forearm) held still or moved slowly in an attack's path is no
//   guard: the hit lands on Jin, with the game's damage. The grade that used to be a plain
//   block (Guard::Block) is no guard at all.
// - Only a parry counts: the blade moving INTO the attack at the soft-parry speed or more within
//   the timing window is a soft parry, and the perfect parry rules stay as they are.
// - A pole's thrust: a blade or forearm merely held across its line is no parry any more (the
//   pole rule's `still`); a swing or flick into the shaft still is.
// - LB is never pressed for a plain block, and the player's own LB never reaches the game while
//   the sword is known (xr/SwordButtons.h), so no block can be held from the pad either.
// The word `guard` (or `block`, `blocks`) in physical_blocks.txt brings the plain blocks back.

#include <cctype>
#include <cmath>
#include <string>

#include "game/BladeBlock.h"
#include "game/PoleParry.h"

namespace tsv::blade {

// physical_blocks.txt's text: parries only, unless one of its words is guard, guards, block or
// blocks. Any other word (parries_only, say) leaves the default.
inline bool ParseParriesOnly(const std::string& text) {
    std::string word;
    bool only = true;
    auto take = [&]() {
        if (word == "guard" || word == "guards" || word == "block" || word == "blocks") {
            only = false;
        }
        word.clear();
    };
    for (char c : text) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (std::isalnum(u) || c == '_') {
            word += static_cast<char>(std::tolower(u));
        } else {
            take();
        }
    }
    take();
    return only;
}

// What a grade becomes under parries only: a plain block is no guard (the hit lands), and so is
// a soft parry made without the soft-parry speed (`swing` below `soft`, cm/s: a pole or a forearm
// held across an attack). Parries are kept. With parries only not set, the grade is kept.
inline Guard ParriesOnlyGrade(Guard guard, float swing, float soft, bool only = true) {
    if (!only) {
        return guard;
    }
    if (guard == Guard::Block) {
        return Guard::None;
    }
    if (guard == Guard::Soft && !(std::isfinite(swing) && swing >= soft)) {
        return Guard::None;
    }
    return guard;
}

// Whether parries only took a guard away: the grade was a guard and is none now.
inline bool ParriesOnlyDropped(Guard before, Guard after) {
    return before != Guard::None && after == Guard::None;
}

// For the log: a blade below kMoving (100 cm/s) is "still", below the soft parry's speed "slow".
inline const char* NotParryWhy(float swing, float soft) {
    if (!(std::isfinite(swing) && swing >= kMoving)) {
        return "still";
    }
    return swing < soft ? "slow" : "not into the attack";
}

// A pole's rule under parries only: a blade held still across the thrust's line is no parry.
inline PoleParry ParriesOnlyPole(PoleParry p, bool only = true) {
    if (only) {
        p.still = false;
    }
    return p;
}

}  // namespace tsv::blade
