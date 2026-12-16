#pragma once

// The Oni masks on the Oni groups' fighters (oni.txt's word `masks`; docs/LEGENDS-ENEMIES.md
// "The masks"). The pure part: which mask set a fighter gets and which of his groups go under it.
// Tested in legends_enemies_selftest. The game's side is OniMasksGame.cpp.
//
// [data, 2026-12-14, the player's own unpacked core_common + meshes, tools/head_groups.py's table
// search] The story's Mongol models carry the Legends Oni masks as model GROUPS, not as flavor
// ids: a group's hash is the game's name hash of "<mesh>_grp" (Dismember.h, proved on the game's
// own rows). The old probe looked for the bare mesh names, so it found none ("Oni looks carried:
// 0"). All 13 melee/ranged group tables of core_common (the 145 and 147 group models the probe
// logged) hold
//   mongols_melee_oni_mask_01, mongols_melee_oni_mask_01_hair,
//   mongols_melee_oni_mask_02_hair, mongols_melee_oni_mask_02_mask, mongols_melee_oni_mask_02_rope,
//   mongols_ranged_oni_mask_01, mongols_ranged_oni_mask_01_hair,
//   mongols_ranged_oni_mask_02_hair, mongols_ranged_oni_mask_02_main, mongols_ranged_oni_mask_02_rope
// and all 6 heavy tables hold mongols_heavy_oni_mask and mongols_heavy_oni_hair. Shown by the
// game's AddGroup +0x587700(pawn, hash); the helmet and hair under it hidden by RemoveGroup
// +0x58F150 (the samurai creator's and dismemberment's calls). The masks' materials have an
// emissive map: the red eyes come with the mesh.

#include <cstdint>

#include "game/AnimalKind.h"
#include "game/HeadGroups.h"
#include "game/LegendsLooks.h"

namespace tsv::onimasks {

inline constexpr int kMostGroupsInSet = 3;

struct MaskSet {
    const char* name;    // for the log
    bool heavy;          // the heavies' model (else the melee/ranged one)
    bool ranged;         // the archers' (ranged) mask
    int count;
    const char* groups[kMostGroupsInSet];  // mesh names; the group is "<mesh>_grp"
};

inline constexpr MaskSet kSets[] = {
    {"mongols_heavy_oni_mask", true, false, 2, {"mongols_heavy_oni_mask", "mongols_heavy_oni_hair", nullptr}},
    {"mongols_melee_oni_mask_01", false, false, 2,
     {"mongols_melee_oni_mask_01", "mongols_melee_oni_mask_01_hair", nullptr}},
    {"mongols_melee_oni_mask_02", false, false, 3,
     {"mongols_melee_oni_mask_02_mask", "mongols_melee_oni_mask_02_hair", "mongols_melee_oni_mask_02_rope"}},
    {"mongols_ranged_oni_mask_01", false, true, 2,
     {"mongols_ranged_oni_mask_01", "mongols_ranged_oni_mask_01_hair", nullptr}},
    {"mongols_ranged_oni_mask_02", false, true, 3,
     {"mongols_ranged_oni_mask_02_main", "mongols_ranged_oni_mask_02_hair", "mongols_ranged_oni_mask_02_rope"}},
};
inline constexpr int kSetCount = static_cast<int>(sizeof(kSets) / sizeof(kSets[0]));

// The group hash of a mesh: the game's name hash of "<mesh>_grp".
inline constexpr uint64_t GroupHash(const char* mesh) {
    return legends::NameHash(mesh) * 101 * 101 * 101 * 101 + legends::NameHash("_grp");
}

inline constexpr uint64_t SetGroup(int set, int i) { return GroupHash(kSets[set].groups[i]); }

// The mesh of an Oni mask set's group by the group's hash (the logs: decapitation names the mask
// that flies with a head), or nullptr.
inline const char* MaskGroupName(uint64_t hash) {
    for (int set = 0; set < kSetCount; ++set) {
        for (int i = 0; i < kSets[set].count; ++i) {
            if (SetGroup(set, i) == hash) return kSets[set].groups[i];
        }
    }
    return nullptr;
}

inline bool InSet(int set, uint64_t hash) {
    if (set < 0 || set >= kSetCount) return false;
    for (int i = 0; i < kSets[set].count; ++i) {
        if (SetGroup(set, i) == hash) return true;
    }
    return false;
}

// An archer's Oni archetype (the ranged bit 0x40 of the game's flags: Archer, OniArcher, ...).
inline bool Ranged(int32_t archetype) {
    return animal::Known(archetype) && (animal::kTable[archetype].flags & 0x40u) != 0;
}

// The set for a fighter: `carried[i]` whether every group of set i is on his model. The heavies'
// model gets the heavy mask; the others a mask of their role (the archers' ranged, the rest
// melee), 01 or 02 by `seed` (his own, so a group is mixed), any mask of the other role if his
// model has none of his own. -1: his model carries none.
inline int Choose(const bool carried[kSetCount], int32_t archetype, uint64_t seed) {
    for (int i = 0; i < kSetCount; ++i) {
        if (kSets[i].heavy && carried[i]) return i;
    }
    const bool ranged = Ranged(archetype);
    for (int pass = 0; pass < 2; ++pass) {
        int options[kSetCount];
        int n = 0;
        for (int i = 0; i < kSetCount; ++i) {
            if (!kSets[i].heavy && carried[i] && (pass == 1 || kSets[i].ranged == ranged)) options[n++] = i;
        }
        if (n) {
            const uint64_t mixed = (seed >> 4) * 0x9E3779B97F4A7C15ull;
            return options[(mixed >> 33) % static_cast<uint64_t>(n)];
        }
    }
    return -1;
}

// Whether a group shown on him goes under the mask: his helmets, hats and masks, and his hair
// (hair, brows, beard), not the mask's own groups. His head stays (the mask is a face mask).
// HeadGroups.h counts this hair as the head (the word "head" in its name): it goes under too.
inline constexpr uint64_t kAlsoUnder = GroupHash("mongols_head_hair_long");

inline bool HideUnder(int set, uint64_t hash) {
    if (InSet(set, hash)) return false;
    if (hash == kAlsoUnder) return true;
    int lo = 0, hi = dismember::kHeadGroupCount;
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if (dismember::kHeadGroups[mid].hash < hash) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo >= dismember::kHeadGroupCount || dismember::kHeadGroups[lo].hash != hash) return false;
    const dismember::HeadKind k = dismember::kHeadGroups[lo].kind;
    return k == dismember::HeadKind::Gear || k == dismember::HeadKind::Hair;
}

}  // namespace tsv::onimasks
