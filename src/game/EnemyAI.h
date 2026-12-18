#pragma once

// EnemyAI: one place that says who an enemy is, what the game has him doing, and what the mod
// may do with him (docs/ENEMY-AI.md, 2026-12-18). The owner: "take a deeper look at how the
// EnemyAI works and make a class for it." Before it, every module classified enemies on its
// own (AllFoes.h Judge, BrutePress.h KindOf, HitsToKill.h KindOf, the census's "archers" by
// role); the modules move onto this one at a time (the doc's list). No game or Windows code
// here, so it is tested on its own (tests/enemy_ai_selftest.cpp); the game side is
// EnemyAIGame.cpp, the target pick EnemyAITargets.h.
//
// [static, build v1053.9.1110.1020] An archetype's flags (the table at +0x1821E80, AnimalKind.h)
// have the game's own names, the 32 strings after the archetype names at +0x17CA880
// (captures/LEGENDS-ENEMIES-RESEARCH-2026-12-07.md section 2): bit 0 Human, 1 Animal, 2-4
// BodyType Melee/Ranged/Heavy, 5-7 CombatRole Melee/Ranged/Grenadier, 8 ReluctantMelee, 15
// TribeOni, 17 TribeJapanese (the villagers), 22 OniElite, 23 Hero, 24 Duelist. A director's
// member has a role (+0x10 of the member: 0 a melee attacker of the wave, 2 waiting, 3 the arrow
// wave's shooter, 4 the special ranged wave's) and an instruction (holder +0x50: 0 none, 1 hold
// back, 2 close in, 3 attack now, 4 attacking, 5 a shot ending, 6 other); RE-NOTES.md
// "Attackers at once".

#include <cstdint>

#include "game/AnimalKind.h"
#include "game/EliteBoss.h"

namespace tsv::enemyai {

inline constexpr uint32_t kHuman = 0x1, kAnimal = 0x2;
inline constexpr uint32_t kBodyHeavy = 0x10;
inline constexpr uint32_t kRoleMelee = 0x20, kRoleRanged = 0x40, kRoleGrenadier = 0x80;
inline constexpr uint32_t kTribeOni = 0x8000, kTribeJapanese = 0x20000;
inline constexpr uint32_t kHeroFlag = 0x800000;
inline constexpr int32_t kHeroArchetype = 12;

// --- Who he is ------------------------------------------------------------------------------

enum class Kind : uint8_t {
    Unknown,    // a person of no fighting role (Shaman), or not read
    Melee,      // swords, spears, shields: CombatRoleMelee
    Archer,     // CombatRoleRanged: every bow (Archer, Sniper, Eaglemaster, Fire/Poison/Oni...)
    Grenadier,  // CombatRoleGrenadier
    Brute,      // BodyTypeHeavy (Brute, HeavyShieldman, HeavyAxeman, FireLancer, OniBrute, ...)
    Beast,      // a hostile animal: dog, wolf, bear, boar (AnimalKind.h IsHostile)
    Wildlife,   // an animal that runs: deer, fox, monkey, ...
    Stock,      // a horse or an ox
    Villager,   // TribeJapanese (PedMale, PedFemale)
    Hero,       // Jin's own archetype
};

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::Melee: return "melee";
        case Kind::Archer: return "archer";
        case Kind::Grenadier: return "grenadier";
        case Kind::Brute: return "brute";
        case Kind::Beast: return "beast";
        case Kind::Wildlife: return "wildlife";
        case Kind::Stock: return "horse";
        case Kind::Villager: return "villager";
        case Kind::Hero: return "hero";
        case Kind::Unknown: break;
    }
    return "unknown";
}

struct Who {
    Kind kind = Kind::Unknown;
    bool oni = false;                             // TribeOni
    eliteboss::Rank rank = eliteboss::Rank::Normal;  // people only
};

// `archetype` the int at +0x3E84 (-1 not read); `cls` his vtable's class (AnimalKind.h ClassOf).
// A CHorse is a horse unless its archetype is another animal's (bears are CHorses too).
inline Who Classify(int32_t archetype, animal::Class cls) {
    Who w;
    const uint32_t flags = animal::Flags(archetype);
    if (cls == animal::Class::Hero || archetype == kHeroArchetype || (flags & kHeroFlag)) {
        w.kind = Kind::Hero;
        return w;
    }
    w.oni = (flags & kTribeOni) != 0;
    const bool beast = animal::IsAnimal(archetype) && archetype != animal::kHorse;
    if (cls == animal::Class::Horse && !beast) {
        w.kind = Kind::Stock;
        return w;
    }
    if (animal::IsAnimal(archetype)) {
        w.kind = (flags & animal::kStockFlag)  ? Kind::Stock
                 : animal::IsHostile(archetype) ? Kind::Beast
                                                : Kind::Wildlife;
        return w;
    }
    w.rank = eliteboss::RankOf(flags, archetype);
    w.kind = (flags & kTribeJapanese) ? Kind::Villager
             : (flags & kRoleRanged)  ? Kind::Archer
             : (flags & kRoleGrenadier) ? Kind::Grenadier
             : (flags & kBodyHeavy)   ? Kind::Brute
             : (flags & kRoleMelee)   ? Kind::Melee
                                      : Kind::Unknown;
    return w;
}

inline bool IsArcher(const Who& w) { return w.kind == Kind::Archer; }
inline bool IsAnimal(const Who& w) { return w.kind == Kind::Beast || w.kind == Kind::Wildlife; }

// --- What the game has him doing -------------------------------------------------------------

enum class Slot : uint8_t { None, MeleeAttacker, Waiting, Shooting, Other };

// His role in his director's wave (-9 or below 0: not a member of a director the mod saw).
inline Slot SlotOf(int32_t role) {
    if (role < 0) return Slot::None;
    switch (role) {
        case 0: return Slot::MeleeAttacker;
        case 2: return Slot::Waiting;
        case 3:
        case 4: return Slot::Shooting;
        default: return Slot::Other;
    }
}

inline const char* SlotName(Slot s) {
    switch (s) {
        case Slot::MeleeAttacker: return "melee attacker";
        case Slot::Waiting: return "waiting";
        case Slot::Shooting: return "shooting";
        case Slot::Other: return "other role";
        case Slot::None: break;
    }
    return "no slot";
}

enum class Doing : uint8_t { Unknown, None, HoldBack, CloseIn, Told, Attacking, Recovering, Other };

// What the wave told him (the holder's +0x50; -9 not read).
inline Doing DoingOf(int32_t instruction) {
    switch (instruction) {
        case 0: return Doing::None;
        case 1: return Doing::HoldBack;
        case 2: return Doing::CloseIn;
        case 3: return Doing::Told;
        case 4: return Doing::Attacking;
        case 5: return Doing::Recovering;
        case 6: return Doing::Other;
        default: return Doing::Unknown;
    }
}

inline const char* DoingName(Doing d) {
    switch (d) {
        case Doing::None: return "nothing";
        case Doing::HoldBack: return "holding back";
        case Doing::CloseIn: return "closing in";
        case Doing::Told: return "told to attack";
        case Doing::Attacking: return "attacking";
        case Doing::Recovering: return "ending an attack";
        case Doing::Other: return "other";
        case Doing::Unknown: break;
    }
    return "not read";
}

// --- What the mod may do with him ------------------------------------------------------------

// May a thrown or shot thing (a kunai, an arrow) take him as its target. First: as any enemy.
// Last: only when no First one is in its cone (wildlife: a kunai thrown in a fight never bends
// into a fox). Never: Jin, his horse or the one he rides, any horse or ox, villagers, the dead.
// People come already judged hostile (AllFoes.h Judge: allies and the unaware of another side
// are out); animals have no side.
enum class Tier : int8_t { Never = -1, First = 0, Last = 1 };

inline Tier ThrownTier(const Who& w, bool alive, bool ownMount) {
    if (!alive || ownMount) return Tier::Never;
    switch (w.kind) {
        case Kind::Hero:
        case Kind::Villager:
        case Kind::Stock: return Tier::Never;
        case Kind::Wildlife: return Tier::Last;
        default: return Tier::First;
    }
}

inline const char* TierName(Tier t) {
    return t == Tier::First ? "first" : t == Tier::Last ? "last (wildlife)" : "never";
}

// Where a thrown thing aims on him: his chest above his feet, cm. People the kunai's 130 cm
// (KunaiArc.h kChestCm); animals their own [guess, by eye from the game's models: not measured].
inline constexpr float kPersonChestCm = 130.0f;
inline float AimHeightCm(const Who& w, int32_t archetype) {
    if (!IsAnimal(w)) return kPersonChestCm;
    switch (archetype) {
        case 4: return 50.0f;    // Dog
        case 54: return 60.0f;   // OniDog
        case 24: return 60.0f;   // Wolf
        case 9: return 55.0f;    // Boar
        case 6: return 110.0f;   // Bear
        case 5: return 100.0f;   // Deer
        case 22: return 80.0f;   // Serow
        case 18: return 50.0f;   // Monkey
        case 8: return 10.0f;    // Snake
        default: return 30.0f;   // fox, tanuki, leopard cat, pheasant, salamander
    }
}

}  // namespace tsv::enemyai
