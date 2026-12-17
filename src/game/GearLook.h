#pragma once

// How a gear pickup looks in the world (gear.txt, docs/LEGENDS-GEAR.md section 8). Pure: tested
// in tests/gear_selftest.cpp; GearGame.cpp asks it at each drop and logs the choice.
//
// A katana is shown by a GAME blade when there is one: the dead enemy's own sword, a loose game
// weapon object the mod already follows and can take (enemy_weapons.txt `take`,
// EnemyWeaponProbeGame.h, ForeignWeapon.h). The game draws it (its mesh, light, shadow and
// depth), the force pull and a grip take it as any enemy weapon, and the gear item rides on it:
// its rarity is the highlight's and the marker's colour. No game-derived file is needed: the
// object is the game's own, in its world. Without one (gear off for enemy weapons, a spearman
// with no sword near, the blade gone) the mod's own gadget-mesh marker stays (a kunai blade at
// 2.2x, tinted by rarity). Pouches are always the mod's meshes (the game drops no pouch).

#include <cmath>
#include <cstdint>

#include "game/Gear.h"

namespace tsv::gear {

// A loose (or still falling) game weapon the mod follows (EnemyWeaponProbeGame.h AllFollowed).
struct BladeSeen {
    uintptr_t weapon = 0;
    uintptr_t owner = 0;     // the enemy who held it
    bool takeable = false;   // a sword the mod can take into the hand (ForeignWeapon.h Takeable)
    bool loose = false;      // let go by its owner (on the ground or falling)
    bool taken = false;      // in Jin's hand now
    bool claimed = false;    // another gear pickup rides on it
    float at[3] = {};        // its handle (the world, cm)
    int32_t type = 0;        // equip-loot: its game weapon type (the loot table's kept weapon)
};

enum class Look : uint8_t { GameBlade, Marker, Wait };
inline const char* LookName(Look l) {
    return l == Look::GameBlade ? "the game's blade" : l == Look::Marker ? "the mod's marker" : "waiting";
}

struct LookChoice {
    Look look = Look::Marker;
    int index = -1;      // into the blades, for GameBlade
    const char* why = "";
};

inline constexpr float kOwnBladeCm = 1500.0f;    // his own sword: as far as it may have flown
inline constexpr float kNearBladeCm = 300.0f;    // a death's: a loose sword this near is reused
inline constexpr float kGivenBladeCm = 150.0f;   // an item given back or let go: nearer still
inline constexpr uint64_t kWaitForBladeMs = 1500;  // his sword may be seen a moment after his death

// The look of a pickup of `kind` at `at`. `owner`: the enemy whose death dropped it (0: given
// back, let go). `takeOn`: enemy_weapons.txt `take` (the game's blades can be held). `waitedMs`:
// since the death (a death's own sword may be followed a moment later: Wait until
// kWaitForBladeMs).
inline LookChoice ChooseLook(Kind kind, uintptr_t owner, const float at[3], const BladeSeen* blades, int count,
                             bool takeOn, uint64_t waitedMs) {
    LookChoice c;
    if (kind != Kind::Katana) {
        // The log's reason by kind (before 2026-12-16 every kind said "a pouch").
        c.why = kind == Kind::KunaiPouch || kind == Kind::SmokePouch
                    ? "a pouch: the mod's gadget mesh (the game drops no pouch)"
                : kind == Kind::Taken  ? "a kept weapon: the mod's marker (no game weapon can be made, EQUIPMENT-LOOT.md 3)"
                : kind == Kind::Armour ? "armour: the mod's marker (no game object of a piece on the ground is known)"
                : kind == Kind::Charm  ? "a charm: the mod's scroll"
                                       : "the mod's gadget mesh";
        return c;
    }
    if (!takeOn) {
        c.why = "enemy_weapons.txt has no take: the game's blades cannot be held";
        return c;
    }
    const auto usable = [&](const BladeSeen& b) {
        return b.weapon && b.takeable && !b.taken && !b.claimed && std::isfinite(b.at[0] + b.at[1] + b.at[2]);
    };
    // His own sword first, loose or not yet (it falls from his hand as he dies).
    if (owner) {
        for (int i = 0; i < count; ++i) {
            if (usable(blades[i]) && blades[i].owner == owner && Distance(blades[i].at, at) <= kOwnBladeCm) {
                c.look = Look::GameBlade;
                c.index = i;
                c.why = "his own sword";
                return c;
            }
        }
    }
    // Else the nearest loose sword lying near.
    const float reach = owner ? kNearBladeCm : kGivenBladeCm;
    float best = reach;
    for (int i = 0; i < count; ++i) {
        if (!usable(blades[i]) || !blades[i].loose) continue;
        const float d = Distance(blades[i].at, at);
        if (d <= best) {
            best = d;
            c.index = i;
        }
    }
    if (c.index >= 0) {
        c.look = Look::GameBlade;
        c.why = "a loose sword near";
        return c;
    }
    if (owner && waitedMs < kWaitForBladeMs) {
        c.look = Look::Wait;
        c.why = "his sword is not seen yet";
        return c;
    }
    c.why = owner ? "no sword of his, none loose near" : "no loose sword near";
    return c;
}

// What a pickup riding on a game blade does when the blade is looked at again.
enum class Ride : uint8_t { Lies, InHand, Gone };
inline Ride RideOf(const BladeSeen* seen) {
    if (!seen) return Ride::Gone;  // no longer followed: despawned, or Jin went far
    return seen->taken ? Ride::InHand : Ride::Lies;
}

// A blade still in a dead hand this long after it was chosen (a death whose weapon the game never
// lets go) gives the item back to the marker: nothing could take it.
inline constexpr uint64_t kStillHeldMs = 5000;
inline bool StillHeldTooLong(uint64_t heldMs) { return heldMs >= kStillHeldMs; }

// The highlight's hue for a rarity (render/GlowMath.h Glow::hue, shaders/highlight.hlsl): 0 is the
// highlight's own orange, 1 + the rarity its colour.
inline float RarityHue(Rarity r) { return 1.0f + static_cast<float>(static_cast<int>(r)); }

}  // namespace tsv::gear
