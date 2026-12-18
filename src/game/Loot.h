#pragma once

// equip-loot: the loot table v1 (docs/EQUIPMENT-LOOT.md 5). What an enemy drops when he dies:
// whether (his class's chance, plus the fortress level), what (a weighted kind per class: the
// katana, the pouches, armour, a kept weapon, a charm), how good (the rarity table, one tier
// better for the Oni, bosses and strong fortresses), and for a kept weapon which one (his own
// when the mod follows it, else one of his class's). The item model is Gear.h's; the weapon
// classes and their names are ForeignWeapon.h's. No game or Windows code (loot_selftest); the
// game's side is GearGame.cpp (OnDeath, and the first take or sling of a weapon type).

#include <cmath>
#include <cstdint>
#include <string>

#include "game/ForeignWeapon.h"
#include "game/Gear.h"
#include "game/HitsToKill.h"

namespace tsv::loot {

inline constexpr int kMostFortLevel = 3;
inline constexpr float kFortChance = 0.05f;  // more drop chance per fortress level

// The kind weights per class, in gear::Kind order (kunai pouch, smoke pouch, katana, armour, kept
// weapon, charm).
inline void KindWeights(hitskill::Kind k, float out[gear::kKinds]) {
    static constexpr float kNormal[gear::kKinds] = {2, 2, 2, 2, 3, 1};
    static constexpr float kBrute[gear::kKinds] = {1, 1, 1, 3, 3, 1};
    static constexpr float kElite[gear::kKinds] = {1, 1, 3, 2, 2, 2};
    static constexpr float kOni[gear::kKinds] = {1, 1, 2, 3, 1, 3};
    static constexpr float kBoss[gear::kKinds] = {1, 1, 3, 3, 1, 3};
    const float* w = kNormal;
    switch (k) {
        case hitskill::Kind::Brute: w = kBrute; break;
        case hitskill::Kind::Elite: w = kElite; break;
        case hitskill::Kind::Oni:
        case hitskill::Kind::OniBrute: w = kOni; break;
        case hitskill::Kind::Boss: w = kBoss; break;
        default: break;
    }
    for (int i = 0; i < gear::kKinds; ++i) out[i] = w[i];
}

inline int ClampFort(int fort) { return fort < 0 ? 0 : fort > kMostFortLevel ? kMostFortLevel : fort; }

// The chance an enemy of class `k` in a place of fortress level `fort` (0..3) drops anything.
inline float Chance(hitskill::Kind k, int fort) {
    const float c = gear::DropChance(k) + kFortChance * static_cast<float>(ClampFort(fort));
    return c > 1.0f ? 1.0f : c;
}

// Rarity steps: the class's (Oni, Oni brute, boss: one), and one more from fortress level 2.
inline int Bonus(hitskill::Kind k, int fort) { return gear::RarityBonus(k) + (ClampFort(fort) >= 2 ? 1 : 0); }

// The kind for `unit` (0 to 1) over weights `w`.
inline gear::Kind PickKind(float unit, const float w[gear::kKinds]) {
    float sum = 0.0f;
    for (int i = 0; i < gear::kKinds; ++i) sum += w[i] > 0.0f ? w[i] : 0.0f;
    if (!(sum > 0.0f)) return gear::Kind::Katana;
    float at = unit * sum;
    for (int i = 0; i < gear::kKinds; ++i) {
        const float wi = w[i] > 0.0f ? w[i] : 0.0f;
        if (at < wi) return static_cast<gear::Kind>(i);
        at -= wi;
    }
    for (int i = gear::kKinds - 1; i >= 0; --i) {
        if (w[i] > 0.0f) return static_cast<gear::Kind>(i);
    }
    return gear::Kind::Katana;
}

// --- Kept weapons ------------------------------------------------------------------------------

// The weapon types a class carries when his own is not known (ForeignWeapon.h kClasses): normal
// a saber, a spear, a pike; a brute a mace, a heavy axe, a tall shield; an elite the elite sword,
// a glaive, a halberd; the Oni and the bosses a katana, a bladed staff, a glaive.
inline const int32_t* ClassWeapons(hitskill::Kind k) {
    static constexpr int32_t kNormal[3] = {8, 15, 48};
    static constexpr int32_t kBrute[3] = {33, 50, 18};
    static constexpr int32_t kElite[3] = {49, 53, 16};
    static constexpr int32_t kStrong[3] = {7, 59, 53};
    switch (k) {
        case hitskill::Kind::Brute: return kBrute;
        case hitskill::Kind::Elite: return kElite;
        case hitskill::Kind::Oni:
        case hitskill::Kind::OniBrute:
        case hitskill::Kind::Boss: return kStrong;
        default: return kNormal;
    }
}

// The kept weapon's type: the enemy's own (a class of ForeignWeapon.h) or one of his class's.
inline int32_t TakenTypeFor(gear::Rng& rng, hitskill::Kind k, int32_t own) {
    if (foreignweapon::Takeable(own)) return own;
    return ClassWeapons(k)[rng.Below(3)];
}

// "enemy's spear" (ForeignWeapon.h's highlight name).
inline std::string TakenName(int32_t type) { return foreignweapon::LitOf(type); }

// A kept weapon of `type` at `rarity`: its perk (hit or weight) rolled.
inline gear::Item MakeTaken(gear::Rng& rng, hitskill::Kind k, int32_t type, gear::Rarity rarity, uint32_t id,
                            gear::Source source) {
    gear::Item item;
    item.id = id;
    item.kind = gear::Kind::Taken;
    item.rarity = rarity;
    item.type = type;
    item.source = static_cast<uint8_t>(source);
    item.name = TakenName(type);
    item.augment = "Taken";
    item.level = gear::BaseLevel(k) + 10 * static_cast<int>(rarity) + rng.Below(10);
    if (item.level > gear::kMostLevel) item.level = gear::kMostLevel;
    item.stat = rng.Below(2) == 0 ? gear::Stat::TakenHit : gear::Stat::TakenLight;
    item.value = gear::RollPerkValue(rng, item.stat, rarity);
    return item;
}

// The kept item made the first time a weapon of a type is taken or slung: Common, a level-20 hit
// perk at its range's low end (better ones drop).
inline gear::Item KeptFromTake(int32_t type, uint32_t id) {
    gear::Item item;
    item.id = id;
    item.kind = gear::Kind::Taken;
    item.rarity = gear::Rarity::Common;
    item.type = type;
    item.source = static_cast<uint8_t>(gear::Source::Taken);
    item.name = TakenName(type);
    item.augment = "Taken";
    item.level = 20;
    item.stat = gear::Stat::TakenHit;
    item.value = gear::PerkRange(item.stat, item.rarity).low;
    item.fresh = true;
    return item;
}

// --- Charms --------------------------------------------------------------------------------------

inline const char* CharmName(gear::Stat s) {
    switch (s) {
        case gear::Stat::MeleeDamageScale: return "Blade charm";
        case gear::Stat::DamageVsOniScale: return "Oni-slayer charm";
        case gear::Stat::Defence: return "Iron charm";
        case gear::Stat::ResolveGain: return "Resolve charm";
        case gear::Stat::TakenHit: return "Taker's charm";
        case gear::Stat::TakenLight: return "Feather charm";
        default: return "Charm";
    }
}

inline gear::Item MakeCharm(gear::Rng& rng, hitskill::Kind k, gear::Rarity rarity, uint32_t id) {
    gear::Item item;
    item.id = id;
    item.kind = gear::Kind::Charm;
    item.rarity = rarity;
    gear::Stat perks[gear::kMostPerks];
    const int n = gear::PerksOf(gear::Kind::Charm, perks);
    item.stat = perks[rng.Below(n)];
    item.value = gear::RollPerkValue(rng, item.stat, rarity);
    item.name = CharmName(item.stat);
    item.augment = "Charm";
    item.level = gear::BaseLevel(k) + 10 * static_cast<int>(rarity) + rng.Below(10);
    if (item.level > gear::kMostLevel) item.level = gear::kMostLevel;
    return item;
}

// --- The roll ------------------------------------------------------------------------------------

// --- The place's fortress level (equipment v2, docs/MACRO-LOOP.md 4.4) -------------------------
// The territory book's places the Mongols hold (camps and fortresses not freed), their dig-in level
// (Territory.h Place::fort, 0..3): a death within kFortRadiusCm of one rolls its loot at that level
// (the nearest when several). The same reach as ki levels' fort_radius (KiLevel.h, 150 m).
struct HeldPlace {
    float x = 0.0f, y = 0.0f;  // cm, the game's world
    int fort = 0;
};
inline constexpr float kFortRadiusCm = 15000.0f;

// The fortress level of the held place nearest (`x`, `y`) within `radiusCm`, 0 when none is.
// `*which`: its index (-1 none).
inline int FortAt(const HeldPlace* held, int count, float x, float y, float radiusCm = kFortRadiusCm,
                  int* which = nullptr) {
    if (which) *which = -1;
    if (!held || count <= 0 || !std::isfinite(x) || !std::isfinite(y)) return 0;
    float best = radiusCm * radiusCm;
    int at = -1;
    for (int i = 0; i < count; ++i) {
        const float dx = held[i].x - x, dy = held[i].y - y;
        const float d = dx * dx + dy * dy;
        if (std::isfinite(d) && d <= best) {
            best = d;
            at = i;
        }
    }
    if (which) *which = at;
    return at < 0 ? 0 : ClampFort(held[at].fort);
}

// What an enemy of class `k` drops when he dies, or an invalid item (no drop). `from`: his source
// for armour (gear::SourceOf); `ownType`: his weapon's game type when the mod follows it (0: not
// known); `fort`: the place's fortress level (0..3). A drop is "new" (fresh) and "dropped".
// Equipment v2 (`perks`, perks.txt): its secondary perks rolled for its rarity (1/1/2/2/3 in all);
// false: one perk, as before (and the rolls after it as before).
inline gear::Item RollLoot(gear::Rng& rng, hitskill::Kind k, uint32_t id, uint8_t from = gear::kFromMongol,
                           int32_t ownType = 0, int fort = 0, bool perks = true) {
    if (!(rng.Unit() < Chance(k, fort))) return gear::Item{};
    float w[gear::kKinds];
    KindWeights(k, w);
    const gear::Kind kind = PickKind(rng.Unit(), w);
    const gear::Rarity rarity = gear::RollRarity(rng.Unit(), Bonus(k, fort));
    gear::Item item;
    if (kind == gear::Kind::Taken) {
        item = MakeTaken(rng, k, TakenTypeFor(rng, k, ownType), rarity, id, gear::Source::Dropped);
    } else if (kind == gear::Kind::Charm) {
        item = MakeCharm(rng, k, rarity, id);
    } else {
        item = gear::RollKind(rng, k, kind, rarity, id, from);
    }
    if (item.Valid()) {
        item.source = static_cast<uint8_t>(gear::Source::Dropped);
        item.fresh = true;
        if (perks) gear::RollExtraPerks(rng, &item);
    }
    return item;
}

}  // namespace tsv::loot
