#pragma once

// A shield taken from a dead enemy (2026-12-12, the owner by two dead Heavy Shieldmen: "I should
// be able to pick up and use brute shield and weapons"): held in a hand (ForeignWeapon.h
// MakeShield), it guards that side. No game code here (foreign_weapon_selftest).
//
// The guard rides the forearms' path (BlockHit.cpp MeetArms, hand_to_hand.txt's arm guards): the
// hand that holds the shield gets, in place of its forearm, the shield's own guard, a capsule
// along the shield's long axis (its Z) `radius` wide (half the shield's width), so an attack whose
// blade passes within it is met, from wherever it comes, and only there. Three differences from a
// forearm, all here:
// - It always guards while held (no "arm in front" rule): the shield's place decides.
// - Held still it BLOCKS, even under parries only (ParriesOnly.h): that is what a shield is for.
//   Swung into the attack it parries as a forearm would (soft, perfect).
// - A pole's thrust into it is met as any attack (a forearm needs a flick across a pole).

#include <cmath>

#include "game/ParriesOnly.h"

namespace tsv::shieldguard {

// The capsule's segment along the shield's Z, in its own frame (cm): `radius` in from each end,
// so the capsule's ends are the shield's; a round one (shorter than twice its radius) is a ball
// at its middle. False when the numbers are not a shield's.
inline bool Segment(float low, float high, float radius, float from[3], float to[3]) {
    if (!std::isfinite(low) || !std::isfinite(high) || !std::isfinite(radius) || !(high > low) ||
        !(radius > 0.0f)) {
        return false;
    }
    float a = low + radius, b = high - radius;
    if (a > b) {
        a = b = 0.5f * (low + high);
    }
    from[0] = to[0] = 0.0f;
    from[1] = to[1] = 0.0f;
    from[2] = a;
    to[2] = b;
    return true;
}

// A tall shield's, along its X: the long side, upright as it is held (measured 2026-12-17 from the
// game's mesh: 126 cm along X, 83 across Z). The segment above, along Z, covered 83 cm across but only
// 54 from top to bottom. False for a shield that is not `high`er than it is wide.
inline bool TallSegment(float low, float high, float halfHigh, float halfWide, float from[3], float to[3]) {
    if (!std::isfinite(low) || !std::isfinite(high) || !(high > low) || !std::isfinite(halfHigh) ||
        !(halfWide > 0.0f) || !(halfHigh > halfWide)) {
        return false;
    }
    from[0] = -(halfHigh - halfWide);
    to[0] = halfHigh - halfWide;
    from[1] = to[1] = 0.0f;
    from[2] = to[2] = 0.5f * (low + high);
    return true;
}

// The grade an attack met by this guard keeps: a shield's grade as it was graded (a block kept
// under parries only); a forearm's by the parries-only rule.
inline blade::Guard Grade(blade::Guard graded, bool shield, float swing, float soft, bool onlyParries) {
    return shield ? graded : blade::ParriesOnlyGrade(graded, swing, soft, onlyParries);
}

// The reach (cm) the guard of a side meets an attack within: the shield's radius, else the
// forearm's own.
inline float Reach(bool shield, float shieldRadius, float forearmReach) {
    return shield && std::isfinite(shieldRadius) && shieldRadius > 0.0f ? shieldRadius : forearmReach;
}

// Whether the guard of a side guards this image: a shield whenever it is held (its place
// decides); a forearm by its own rule.
inline bool Guards(bool shield, bool forearmGuards) { return shield || forearmGuards; }

}  // namespace tsv::shieldguard
