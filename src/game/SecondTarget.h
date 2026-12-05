#pragma once

#include <cmath>

// One stab, one body (the owner after bout 156: "I stabbed somebody really easily twice and it
// killed 2 people both times"). No game code here: tested in tests/all_foes_selftest.cpp.
//
// The real blade's rays reach past the drawn tip (BladeReach.h: 90 cm longer, 20 cm wider, and
// five rays along the whole blade and its reach), so that swings land. A swing may hit up to 8
// people (Swing.h), once each. So a stab into one enemy went on: the next images' rays along
// the blade, 20 cm to a side of him or starting inside him, met the enemy BEHIND him within the
// 90 cm of reach, and he took the full hit too. In Mushin's focus or the dash chain every hit is
// 6 times the weapon's (Mushin.h FocusAmount), and a killing swing is the game's finisher: both
// died. That is the reach helping a second hit, not the intended cleave, so:
//   - the first person a swing meets may be met anywhere in its reach (as before);
//   - after him, a thrust meets nobody else: the blade is in the first body;
//   - after him, a cut meets another only with the drawn blade itself (not past its tip): a
//     real cut through two that stand side by side still cleaves.
namespace tsv::realhit {

inline constexpr float kOnBlade = 10.0f;  // cm past the drawn tip still counted as the blade

// How far past the drawn blade's tip `at` lies along it (negative: on the blade).
inline float PastTip(const float hilt[3], const float tip[3], const float at[3]) {
    float way[3], size = 0.0f, along = 0.0f;
    for (int k = 0; k < 3; ++k) {
        way[k] = tip[k] - hilt[k];
        size += way[k] * way[k];
    }
    size = std::sqrt(size);
    if (!(size > 0.1f) || !std::isfinite(size)) {
        return 0.0f;
    }
    for (int k = 0; k < 3; ++k) {
        along += (at[k] - hilt[k]) * way[k] / size;
    }
    return along - size;
}

// Whether a swing that already hit `before` people may hit another one here.
inline bool MayHitAnother(int before, bool thrust, float pastTip) {
    if (before <= 0) {
        return true;
    }
    if (thrust) {
        return false;
    }
    return std::isfinite(pastTip) && pastTip <= kOnBlade;
}

}  // namespace tsv::realhit
