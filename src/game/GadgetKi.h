#pragma once

// The gadgets paid with Ki instead of ammunition (2026-12-17, the owner: "Make gadgets cost ki so
// there's always a gadet option available. 1 ki per gadet or arrow or kunai or smoke or black bomb
// or gourd"; then of the kunai: "Fan should be 5 since we have 5 and all 5 cost 1 ki, but 1/5th for
// individual"; docs/TORSO-GADGETS.md "Paid with Ki"). The pure rules; the game side is
// GadgetKiGame.cpp, the prices and the pool Ki.h (ki.txt: `cost arrow|kunai|smoke|bomb|gourd <Ki>`,
// `gadgets ammo` for the old ammunition).
//
// When a use is paid, once each:
//   an arrow      the game's scripts take one off the count, 15 to 30 ms after the shot and only
//                 when an arrow really flew [log: 13 of 13 lines, reason 10882B3D60B3A521; a draw
//                 loosed too soon took none]. The count setter's hook pays one Ki and keeps the
//                 count. The extra arrows of a multi-nock, made by the mod, pay as each is made.
//   a thrown one  the mod makes it at the hand: paid just before, given back if nothing was made.
//                 Thrown the old way (RB), or any of the game's own throws: the count's, as an arrow.
//   the gourd     the game's heal takes one Resolve in the very call that starts it [log: every
//                 heal read, reason 000000000672DF16]: paid before the ask, given back if the game
//                 says no, and the Resolve stays as it was.
// May it be used: asked as the thing is taken from the body (an arrow: again as it is nocked; the
// gourd: as it comes to the mouth and as its trigger is pressed there), before anything leaves.
// Taking it out and putting it back costs nothing.
//
// Pure: no game or Windows code (tests/gadget_ki_selftest.cpp).

#include <cmath>
#include <cstdint>

#include "game/InfiniteArrows.h"
#include "game/Ki.h"
#include "game/TorsoGadgets.h"

namespace tsv::gadgetki {

// What the game's scripts say as they take the arrow just shot, and as the heal takes its Resolve.
inline constexpr uint64_t kShotReason = 0x10882B3D60B3A521ull;  // for the log only
inline constexpr uint64_t kHealReason = 0x000000000672DF16ull;

// The price of a craft item kind (InfiniteArrows.h KindName): the six arrows and the blowgun's
// darts are arrows; the kunai; the smoke bomb; the sticky, black powder, flash and concussion
// bombs, the firecracker and the bell are bombs. Ability::Count: not paid with Ki (the fire
// blade's oil and the ingredients).
inline ki::Ability OfKind(int kind) {
    if (kind < 0) return ki::Ability::Count;
    if (kind <= 9) return ki::Ability::Arrow;
    if (kind <= 14) return ki::Ability::Bomb;
    if (kind == 15) return ki::Ability::Kunai;
    if (kind == 16) return ki::Ability::Smoke;
    if (kind == 17) return ki::Ability::Bomb;
    return ki::Ability::Count;
}

inline ki::Ability OfItem(torsogadgets::Item item) {
    if (item == torsogadgets::Item::Gourd) return ki::Ability::Gourd;
    return OfKind(torsogadgets::CraftKind(item));
}

// How many uses a change of the player's count is: the game took 1 to 4 (its own kunai throw may
// take three). 0: not a use, and the change is written as the game asked: a gain, a kind Ki does
// not pay for, more at once (a story taking things away), the horse's refill of the player, and the
// mod's own changes (reason 0: the pouches' and the kunai cap's).
inline constexpr int kMostAtOnce = 4;
inline int Uses(int kind, int was, int wanted, uint64_t reason) {
    if (OfKind(kind) == ki::Ability::Count || wanted >= was || wanted < 0) return 0;
    if (reason == 0 || reason == infinitearrows::kRefillReason) return 0;
    const int taken = was - wanted;
    return taken <= kMostAtOnce ? taken : 0;
}

// How many at `cost` can be paid from `have`, `reserved` of it already in the hands. -1: as many as
// wanted (they cost nothing).
inline int Payable(float have, float reserved, float cost, bool free) {
    if (free || !(cost > 0.0f)) return -1;
    const float left = have - (reserved > 0.0f ? reserved : 0.0f);
    if (!(left + ki::kSlack >= cost)) return 0;
    return static_cast<int>(std::floor((left + ki::kSlack) / cost));
}

// A gadget's count as the body shows it while Ki pays: one the player has, or has learned and is
// out of, is "not counted" (-1: shown, a full row of kunai). One never learned stays hidden.
// `learned`: the game's own answer (its quick-fire tool's permission), false when it is not known.
inline int ShownCount(bool active, int count, bool learned) {
    if (!active || count < 0) return count;
    return count > 0 || learned ? -1 : 0;
}

// The one thing ever added to a save: the game nocks no arrow at a count of 0, so a bow out of the
// arrows it is set to is given one, which then stays.
inline bool LendsArrow(bool active, bool quiver, int kind, int count, int most) {
    return active && quiver && kind >= 0 && kind < infinitearrows::kArrowKinds && count == 0 &&
           most >= 1;
}

// The Resolve a heal's ask needs under it (the game refuses one under a whole unit).
inline constexpr float kHealNeeds = 1.0f;
inline bool LendsResolve(float now) {
    return std::isfinite(now) && now >= 0.0f && now < kHealNeeds;
}

// The Resolve kept as a heal paid with Ki would take some: what there was before the loan.
inline float ResolveKept(bool lent, float before, float was) { return lent ? before : was; }

}  // namespace tsv::gadgetki
