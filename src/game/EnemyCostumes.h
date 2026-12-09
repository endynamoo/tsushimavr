#pragma once

// Enemies in different armour (legends_enemies.txt `costumes on|off`, on by default;
// docs/ARMOUR.md section 3). The pure part: which Mongols are dressed, the rotation of the
// story's own tribe costumes and helmets per body type, the random pick among the ones the
// enemy's own prefab carries, and the ids handed to the game's ApplyFlavors. Tested on its own
// (legends_enemies_selftest). The game side is LegendsEnemiesGame.cpp's ApplyFlavors hook.
//
// [data, docs/ARMOUR.md 3; LEGENDS-LOOKS.md 1.3] A Mongol's tribe costume is a flavor option of
// his prefab: mongols_melee_tribe_01..05_costume, mongols_ranged_tribe_01..05_costume,
// mongols_heavy_tribe_01..05_costume and the helmets, all in the always-loaded core_common. An
// id handed to ApplyFlavors that the prefab's flavor table does not carry is skipped by the
// game itself; the mod also asks the table first, so a costume the model does not carry is
// never handed over (and is logged as refused). A costume never crosses prefabs: a Mongol
// cannot wear a samurai's armour.
//
// Who: the plain Mongols only (people, the hostile-human bit, none of the Oni, intro, Japanese,
// bandit, pirate, ronin or samurai tribes, no duelist or warlord, not Jin). The Oni keep the
// Oni looks (`looks`); the story's named enemies keep theirs.

#include <cstdint>

#include "game/AnimalKind.h"
#include "game/LegendsLooks.h"

namespace tsv::legends {

enum class CostumeClass : uint8_t { None, Melee, Ranged, Heavy };

inline const char* CostumeClassName(CostumeClass c) {
    switch (c) {
        case CostumeClass::Melee: return "melee";
        case CostumeClass::Ranged: return "ranged";
        case CostumeClass::Heavy: return "heavy";
        default: return "none";
    }
}

// The flags' named bits (LegendsEnemies.h has the same names): the body types, and the tribes
// and ranks a costume is never given to.
inline constexpr uint32_t kCostumeHuman = 0x1;
inline constexpr uint32_t kCostumeBodyMelee = 0x4, kCostumeBodyRanged = 0x8, kCostumeBodyHeavy = 0x10;
inline constexpr uint32_t kCostumeHostile = 0x04000000;
inline constexpr uint32_t kCostumeNever = 0x8000      // Oni
                                          | 0x10000   // the intro's
                                          | 0x20000   // Japanese (villagers)
                                          | 0x40000   // samurai
                                          | 0x80000   // ronin, Una
                                          | 0x100000  // bandits
                                          | 0x200000  // pirates (Iki)
                                          | 0x400000  // Oni elites
                                          | 0x800000  // Jin
                                          | 0x1000000;  // duelists and warlords

// Which rotation an archetype wears (None: never dressed).
inline CostumeClass CostumeClassOf(int32_t archetype) {
    if (!animal::Known(archetype)) return CostumeClass::None;
    const uint32_t f = animal::Flags(archetype);
    if (!(f & kCostumeHuman) || !(f & kCostumeHostile) || (f & kCostumeNever)) return CostumeClass::None;
    if (f & kCostumeBodyHeavy) return CostumeClass::Heavy;
    if (f & kCostumeBodyRanged) return CostumeClass::Ranged;
    if (f & kCostumeBodyMelee) return CostumeClass::Melee;
    return CostumeClass::None;
}

// The rotations: the story's tribes 01..05 of each body type (docs/armour-catalogue.csv,
// enemy-armour rows, resident in core_common).
inline constexpr int kCostumesPerClass = 5;
inline constexpr const char* kMeleeCostumes[kCostumesPerClass] = {
    "mongols_melee_tribe_01_costume", "mongols_melee_tribe_02_costume", "mongols_melee_tribe_03_costume",
    "mongols_melee_tribe_04_costume", "mongols_melee_tribe_05_costume"};
inline constexpr const char* kRangedCostumes[kCostumesPerClass] = {
    "mongols_ranged_tribe_01_costume", "mongols_ranged_tribe_02_costume", "mongols_ranged_tribe_03_costume",
    "mongols_ranged_tribe_04_costume", "mongols_ranged_tribe_05_costume"};
inline constexpr const char* kHeavyCostumes[kCostumesPerClass] = {
    "mongols_heavy_tribe_01_costume", "mongols_heavy_tribe_02_costume", "mongols_heavy_tribe_03_costume",
    "mongols_heavy_tribe_04_costume", "mongols_heavy_tribe_05_costume"};

// The helmets, given on top of the costume to a share of them (kHelmetChance).
inline constexpr int kHelmetsPerClass = 3;
inline constexpr const char* kMeleeHelmets[kHelmetsPerClass] = {
    "mongols_proto_helmet_basic", "mongols_proto_helmet_warlord", "mongols_melee_tribe_05_mongols_warlord_leader_helmet"};
inline constexpr const char* kRangedHelmets[kHelmetsPerClass] = {
    "mongols_grenadier_helmets", "mongols_proto_helmet_grenader", "mongols_ranged_tribe_05_costume_shaman_helmet"};
inline constexpr const char* kHeavyHelmets[kHelmetsPerClass] = {
    "mongols_heavy_proto_helmet_basic", "mongols_heavy_tribe_06_costume_helmet", "mongols_heavy_proto_helmet_warlord"};
inline constexpr float kHelmetChance = 0.35f;

inline const char* const* Costumes(CostumeClass c) {
    switch (c) {
        case CostumeClass::Melee: return kMeleeCostumes;
        case CostumeClass::Ranged: return kRangedCostumes;
        case CostumeClass::Heavy: return kHeavyCostumes;
        default: return nullptr;
    }
}
inline const char* const* Helmets(CostumeClass c) {
    switch (c) {
        case CostumeClass::Melee: return kMeleeHelmets;
        case CostumeClass::Ranged: return kRangedHelmets;
        case CostumeClass::Heavy: return kHeavyHelmets;
        default: return nullptr;
    }
}

// One of `names` (`count`) the prefab carries, chosen by `roll` in [0, 1) among the carried
// ones only. `carried(hash)` asks the prefab's table. Returns the hash, 0 if none is carried;
// `*carriedCount` how many were. `*index` (optional) the chosen one's place in `names`.
template <typename Carried>
uint64_t PickCarried(const char* const* names, int count, double roll, Carried carried, int* carriedCount,
                     int* index = nullptr) {
    uint64_t hashes[8] = {};
    int places[8] = {};
    int n = 0;
    for (int i = 0; names && i < count && i < 8; ++i) {
        const uint64_t h = NameHash(names[i]);
        if (carried(h)) {
            hashes[n] = h;
            places[n++] = i;
        }
    }
    if (carriedCount) *carriedCount = n;
    if (index) *index = -1;
    if (n == 0) return 0;
    if (!(roll >= 0.0)) roll = 0.0;
    int k = static_cast<int>(roll * n);
    if (k >= n) k = n - 1;
    if (index) *index = places[k];
    return hashes[k];
}

// What one spawn wears.
struct CostumeChoice {
    CostumeClass cls = CostumeClass::None;
    uint64_t costume = 0;  // 0: none carried
    uint64_t helmet = 0;   // 0: none (not rolled, or none carried)
    int costumeIndex = -1, helmetIndex = -1;  // in the rotation
    int costumesCarried = 0, helmetsCarried = 0;
    bool helmetRolled = false;
};

// The costume (and maybe a helmet) for a person of `archetype`: `roll` picks the costume among
// the carried ones, `helmetRoll` under kHelmetChance gives a helmet, `helmetPick` picks it.
template <typename Carried>
CostumeChoice ChooseCostume(int32_t archetype, double roll, double helmetRoll, double helmetPick, Carried carried) {
    CostumeChoice c;
    c.cls = CostumeClassOf(archetype);
    if (c.cls == CostumeClass::None) return c;
    c.costume = PickCarried(Costumes(c.cls), kCostumesPerClass, roll, carried, &c.costumesCarried, &c.costumeIndex);
    c.helmetRolled = helmetRoll < static_cast<double>(kHelmetChance);
    if (c.helmetRolled) {
        c.helmet = PickCarried(Helmets(c.cls), kHelmetsPerClass, helmetPick, carried, &c.helmetsCarried,
                               &c.helmetIndex);
    }
    return c;
}

// The ids handed to ApplyFlavors: the game's `given` (`count`), unless `replace`, then the
// `extras` (0s skipped, one already asked for not twice). At most `room`. Returns how many, or 0
// when nothing is added (leave the game's call as it is) or it does not fit.
inline int ComposeIds(const uint64_t* given, int count, const uint64_t* extras, int extraCount, bool replace,
                      uint64_t* out, int room) {
    if (!out || room <= 0 || count < 0 || count > kMostIds || extraCount < 0) return 0;
    int n = 0;
    if (!replace) {
        for (int i = 0; i < count && given; ++i) {
            if (n >= room) return 0;
            out[n++] = given[i];
        }
    }
    int added = 0;
    for (int e = 0; e < extraCount && extras; ++e) {
        const uint64_t id = extras[e];
        if (!id) continue;
        bool there = false;
        for (int i = 0; i < n; ++i) there = there || out[i] == id;
        if (there) continue;
        if (n >= room) return 0;
        out[n++] = id;
        ++added;
    }
    return added > 0 ? n : 0;
}

}  // namespace tsv::legends
