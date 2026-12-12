#pragma once

// The game's types of carried things, in one table (docs/MORE-WEAPONS.md 1.1, P0). No game code
// here (weapon_types_selftest).
//
// The type of a carried thing is [[thing+0x28]+0x330] (RE-NOTES "Jin's things"); its 80 names are
// the string pointers at +0x17B7830 from the image's base, read from the installed exe (build
// v1053.9.1110.1020) as data. Every place that names a type or lists types asks this table:
// the eweapon logs (EnemyWeaponProbe.h TypeName), the guard (EnemyGuard.h IsWeapon, IsShield)
// and the recoil's class (Recoil.h ClassOf). What Jin may TAKE stays ForeignWeapon.h kClasses
// (swords, poles, the brutes' heavy weapons and shields).

#include <cstdint>

namespace tsv::weapontypes {

enum class Kind : uint8_t {
    Sword,    // a one-handed or two-handed blade
    Pole,     // spear, halberd, pike, glaive, bladed staff, fire lance
    Heavy,    // mace, heavy axe
    Shield,   // shield, heavy shield, buckler
    Dagger,   // a short blade in the hand (the grenadier's; Jin's tanto)
    Torch,
    Bow,
    Thrown,   // grenades, darts, throwing daggers: ammo, no blade in the hand
    Sheath,   // scabbards and sheaths
    Gear,     // quiver, lantern, warhorn, flute, banner and such
    Action,   // abilities, emotes, animals, interactions: not objects
    Flag,     // 60 to 79: mode and mission flags, and the hands / storage
};

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::Sword: return "sword";
        case Kind::Pole: return "pole";
        case Kind::Heavy: return "heavy";
        case Kind::Shield: return "shield";
        case Kind::Dagger: return "dagger";
        case Kind::Torch: return "torch";
        case Kind::Bow: return "bow";
        case Kind::Thrown: return "thrown";
        case Kind::Sheath: return "sheath";
        case Kind::Gear: return "gear";
        case Kind::Action: return "action";
        default: return "flag";
    }
}

struct Row {
    int32_t type;
    const char* game;  // the exe's own name
    const char* name;  // as the logs say it
    Kind kind;
    bool enemy;   // an object an enemy can hold (research 1.1, bold)
    bool guards;  // an enemy's weapon that can stop the player's blade (EnemyGuard.h IsWeapon)
};

inline constexpr int kCount = 80;
inline constexpr Row kTypes[kCount] = {
    {0, "Ultimate", "ultimate", Kind::Action, false, false},
    {1, "BrutalStance", "brutal stance", Kind::Action, false, false},
    {2, "QuickFire", "quick fire", Kind::Action, false, false},
    {3, "Carry", "carry", Kind::Action, false, false},
    {4, "Challenge", "challenge", Kind::Action, false, false},
    {5, "StealthKill", "stealth kill", Kind::Action, false, false},
    {6, "Tanto", "tanto", Kind::Dagger, false, false},
    {7, "Katana", "katana", Kind::Sword, true, true},
    {8, "Saber", "saber", Kind::Sword, true, true},
    {9, "Saber2", "saber", Kind::Sword, true, true},
    {10, "Mediumbow", "bow", Kind::Bow, false, false},
    {11, "Longbow", "longbow", Kind::Bow, false, false},
    {12, "Throw", "throw", Kind::Action, false, false},
    {13, "Quiver", "quiver", Kind::Gear, false, false},
    {14, "Lantern", "lantern", Kind::Gear, false, false},
    {15, "Spear", "spear", Kind::Pole, true, true},
    {16, "Halberd", "halberd", Kind::Pole, true, true},
    {17, "Shield", "round shield", Kind::Shield, true, false},
    {18, "HeavyShield", "tall shield", Kind::Shield, true, false},
    {19, "MediumbowMongol", "Mongol bow", Kind::Bow, true, false},
    {20, "LongbowMongol", "Mongol longbow", Kind::Bow, true, false},
    {21, "GrenadeMongol", "Mongol grenade", Kind::Thrown, true, false},
    {22, "Interact", "interact", Kind::Action, false, false},
    {23, "Heal", "heal", Kind::Action, false, false},
    {24, "Focus", "focus", Kind::Action, false, false},
    {25, "GrappleRope", "grapple rope", Kind::Gear, false, false},
    {26, "Dog", "dog", Kind::Action, false, false},
    {27, "Blowdart", "blowdart", Kind::Thrown, true, false},
    {28, "Whistle", "whistle", Kind::Gear, false, false},
    {29, "Warhorn", "warhorn", Kind::Gear, false, false},
    {30, "Boar", "boar", Kind::Action, false, false},
    {31, "Snake", "snake", Kind::Action, false, false},
    {32, "Bear", "bear", Kind::Action, false, false},
    {33, "Mace", "mace", Kind::Heavy, true, true},
    {34, "Wolf", "wolf", Kind::Action, false, false},
    {35, "Flute", "flute", Kind::Gear, false, false},
    {36, "SpiritBow", "spirit bow", Kind::Bow, false, false},
    {37, "HeroEmote", "hero emote", Kind::Action, false, false},
    {38, "NpcEmote", "NPC emote", Kind::Action, false, false},
    {39, "RoleAbility", "role ability", Kind::Action, false, false},
    {40, "Oni", "oni", Kind::Action, false, false},
    {41, "KatanaSaya", "katana scabbard", Kind::Sheath, false, false},
    {42, "TantoSaya", "tanto sheath", Kind::Sheath, false, false},
    {43, "SaberSheath", "saber sheath", Kind::Sheath, false, false},
    {44, "HookSword", "hook sword", Kind::Sword, true, true},
    {45, "HookSword2", "hook sword", Kind::Sword, true, true},
    {46, "GrenadierDagger", "grenadier's dagger", Kind::Dagger, true, true},
    {47, "FireLance", "fire lance", Kind::Pole, true, true},
    {48, "Pike", "pike", Kind::Pole, true, true},
    {49, "EliteSword", "elite sword", Kind::Sword, true, true},
    {50, "HeavyAxe", "heavy axe", Kind::Heavy, true, true},
    {51, "Banner", "banner", Kind::Gear, false, false},
    {52, "ThrowingDaggerMongol", "Mongol throwing dagger", Kind::Thrown, true, false},
    {53, "Glaive", "glaive", Kind::Pole, true, true},
    {54, "Torch", "torch", Kind::Torch, true, true},
    {55, "LegendsInvestment", "Legends investment", Kind::Action, false, false},
    {56, "Buckler", "buckler", Kind::Shield, true, false},
    {57, "Dodge", "dodge", Kind::Action, false, false},
    {58, "NpcWeaponSwitch", "NPC weapon switch", Kind::Action, false, false},
    {59, "BladeStaff", "bladed staff", Kind::Pole, true, true},
    {60, "HardEnemies", "HardEnemies", Kind::Flag, false, false},
    {61, "HeroDeathFail", "HeroDeathFail", Kind::Flag, false, false},
    {62, "PlayerLink", "PlayerLink", Kind::Flag, false, false},
    {63, "EndOnFail", "EndOnFail", Kind::Flag, false, false},
    {64, "LethalEnemies", "LethalEnemies", Kind::Flag, false, false},
    {65, "NoWait", "NoWait", Kind::Flag, false, false},
    {66, "Async", "Async", Kind::Flag, false, false},
    {67, "Blocking", "Blocking", Kind::Flag, false, false},
    {68, "UnlimitedContinues", "UnlimitedContinues", Kind::Flag, false, false},
    {69, "LimitedContinues", "LimitedContinues", Kind::Flag, false, false},
    {70, "NoContinues", "NoContinues", Kind::Flag, false, false},
    {71, "15WaveMax", "15WaveMax", Kind::Flag, false, false},
    {72, "20WaveMax", "20WaveMax", Kind::Flag, false, false},
    {73, "25WaveMax", "25WaveMax", Kind::Flag, false, false},
    {74, "Hwacha", "Hwacha", Kind::Flag, false, false},
    {75, "EyesOfIyo", "EyesOfIyo", Kind::Flag, false, false},
    {76, "SupportingEnemies", "SupportingEnemies", Kind::Flag, false, false},
    {77, "RightHand", "RightHand", Kind::Flag, false, false},
    {78, "LeftHand", "LeftHand", Kind::Flag, false, false},
    {79, "Storage", "Storage", Kind::Flag, false, false},
};

// Its row, or null for a type outside the table (unread: -1).
inline constexpr const Row* Find(int32_t type) {
    return type >= 0 && type < kCount ? &kTypes[type] : nullptr;
}

inline const char* NameOf(int32_t type) {
    const Row* r = Find(type);
    return r ? r->name : "?";
}
inline const char* GameNameOf(int32_t type) {
    const Row* r = Find(type);
    return r ? r->game : "?";
}
inline bool Known(int32_t type) { return Find(type) != nullptr; }
inline bool Is(int32_t type, Kind k) {
    const Row* r = Find(type);
    return r && r->kind == k;
}
inline bool IsShield(int32_t type) { return Is(type, Kind::Shield); }
inline bool Guards(int32_t type) {
    const Row* r = Find(type);
    return r && r->guards;
}
inline bool EnemyHolds(int32_t type) {
    const Row* r = Find(type);
    return r && r->enemy;
}

}  // namespace tsv::weapontypes
