#pragma once

// Animals for the real sword (animal_hits.txt): which of the game's characters are animals,
// what kind, and which of them the blade leaves alone. No game code here, so it can be
// tested on its own (animal_selftest). See "Animals" in RE-NOTES.md.
//
// The game has no class of its own for animals [static]. Deer, boars, bears, wolves, dogs,
// foxes and the rest are characters (`CStep`, vtable +0x113FB70, the same as people), told
// apart by their archetype, the int at +0x3E84 (Dog 4, Deer 5, Bear 6, Boar 9, Wolf 24, ...).
// The game's own flags for each archetype are a table at +0x1821E80: 0x1 for people, 0x2 for
// animals. Horses are `CHorse` (vtable +0x1270860), made from `CStep`, with the archetype
// Horse (11); the byte at +0x41B0 of a horse is the script's IS_HERO_HORSE. Birds are
// `CBird`, which is not a character: not here.

#include <cmath>
#include <cstdint>

#include "game/Damage.h"

namespace tsv::animal {

inline constexpr uintptr_t kArchetype = 0x3E84;      // int in a character
inline constexpr uintptr_t kFlagsTable = 0x1821E80;  // the game's flags, one u32 each
// Byte in a CHorse: the script's IS_HERO_HORSE, set by +0xB7E490.
inline constexpr uintptr_t kHeroHorse = 0x41B0;
inline constexpr uintptr_t kMount = 0xAE8;           // in Jin: the horse he rides, or 0

// The classes made from CStep (their constructors call +0x689940), and Jin's own.
inline constexpr uintptr_t kStepVtable = 0x113FB70;      // type 14: people and animals
inline constexpr uintptr_t kStepSwapVtable = 0x11849C0;  // type 17: CStepSwap
inline constexpr uintptr_t kHorseVtable = 0x1270860;     // type 16: CHorse
inline constexpr uintptr_t kHeroVtable = 0x1214EF0;      // type 15: CHero, Jin

// The game's flags of an archetype.
inline constexpr uint32_t kPersonFlag = 0x1;
inline constexpr uint32_t kAnimalFlag = 0x2;
inline constexpr uint32_t kStockFlag = 0x08000000;  // Horse, Ox
inline constexpr uint32_t kPackFlag = 0x10000000;   // Dog, Wolf, OniDog
inline constexpr uint32_t kBearFlag = 0x20000000;   // Bear
inline constexpr uint32_t kWildFlag = 0x40000000;   // Deer, Boar, Fox, Monkey, Serow, ...

struct Archetype {
    const char* name;
    uint32_t flags;
};

// The names are the game's (the table at +0x17CA5F0, which +0x817EF0 reads); the flags are
// the table at +0x1821E80 (read by +0xB3E4B0). The mod checks that the game's flags are
// these before it uses any of this.
inline constexpr int kArchetypes = 82;
inline constexpr Archetype kTable[kArchetypes] = {
    {"Skirmisher", 0x04000225}, {"Shieldman", 0x04000225}, {"Spearman", 0x04000225},
    {"Archer", 0x04000249}, {"Dog", 0x12000102}, {"Deer", 0x40000022},
    {"Bear", 0x20000032}, {"Khan", 0x05002025}, {"Snake", 0x40000022},
    {"Boar", 0x40000022}, {"Brute", 0x04000231}, {"Horse", 0x08000002},
    {"Hero", 0x04800005}, {"Samurai", 0x05040025}, {"PedMale", 0x04020025},
    {"PedFemale", 0x04020025}, {"Fox", 0x40000002}, {"LeopardCat", 0x40000002},
    {"Monkey", 0x40000022}, {"Ox", 0x08000002}, {"Pheasant", 0x40000002},
    {"Salamander", 0x40000002}, {"Serow", 0x40000002}, {"Tanuki", 0x40000002},
    {"Wolf", 0x12000022}, {"DualSword", 0x04000425}, {"Grenadier", 0x04001189},
    {"Halberdman", 0x04000825}, {"HeavyShieldman", 0x04000431}, {"DualSword2", 0x04001025},
    {"HeavyShieldman2", 0x04002031}, {"FlashGrenadier", 0x04000989}, {"Sniper", 0x04000849},
    {"WarlordShieldman", 0x05000225}, {"Eaglemaster", 0x04000449}, {"WarlordShieldman2", 0x05000425},
    {"WarlordShieldman3", 0x05000825}, {"FireShieldman", 0x04001025}, {"FireLancer", 0x04001031},
    {"FireArcher", 0x04001049}, {"WarlordShieldman4", 0x05001025}, {"EliteSwordman", 0x04000825},
    {"Pikeman", 0x04000825}, {"PoisonArcher", 0x04002049}, {"HeavyAxeman", 0x04000831},
    {"WarlordShieldman5", 0x05002025}, {"Ronin", 0x05080025}, {"BanditSkirmisher", 0x04100025},
    {"BanditShieldman", 0x04100025}, {"BanditSpearman", 0x04100025}, {"BanditArcher", 0x04100049},
    {"OniBrute", 0x04008031}, {"OniShieldman", 0x04008025}, {"Crowmaster", 0x04008025},
    {"OniDog", 0x12008022}, {"UnaThrall", 0x04008025}, {"Una", 0x04080025},
    {"Uchitsune", 0x04008025}, {"EliteSwordman2", 0x04002025}, {"SpikeShieldman", 0x04000425},
    {"Pikeman2", 0x04002025}, {"SpikeShieldman2", 0x04002025}, {"OniLord", 0x04008025},
    {"OniArcher", 0x04008049}, {"OniBerserker", 0x04008025}, {"IntroSkirmisher", 0x04010025},
    {"IntroShieldman", 0x04010025}, {"IntroDualSwordman", 0x04010025}, {"IntroEliteSwordman", 0x04010025},
    {"OniBruteElite", 0x04408031}, {"OniShieldmanElite", 0x04408025}, {"OniLordElite", 0x04408025},
    {"OniArcherElite", 0x04408049}, {"WeaponMaster", 0x05004025}, {"Shaman", 0x04004105},
    {"BloodBrute", 0x05004031}, {"IkiFinalBoss", 0x05004025}, {"PirateSkirmisher", 0x04200025},
    {"PirateDualSwordman", 0x04200025}, {"PirateShieldman", 0x04200025}, {"PirateSpearman", 0x04200025},
    {"PirateArcher", 0x04200049},
};
inline constexpr int32_t kBoar = 9;
inline constexpr int32_t kHorse = 11;

// Whether `flags` (as many as the game has) are the ones above.
inline bool SameFlags(const uint32_t* flags, int count) {
    if (!flags || count != kArchetypes) {
        return false;
    }
    for (int i = 0; i < kArchetypes; ++i) {
        if (flags[i] != kTable[i].flags) {
            return false;
        }
    }
    return true;
}

inline bool Known(int32_t archetype) { return archetype >= 0 && archetype < kArchetypes; }
inline const char* Name(int32_t archetype) {
    return Known(archetype) ? kTable[archetype].name : "unknown";
}
inline uint32_t Flags(int32_t archetype) { return Known(archetype) ? kTable[archetype].flags : 0; }

// An animal by the game's own flags: never one that is also a person.
inline bool IsAnimal(int32_t archetype) {
    const uint32_t flags = Flags(archetype);
    return (flags & kAnimalFlag) != 0 && (flags & kPersonFlag) == 0;
}

// Animals that attack Jin: dogs, wolves, bears and boars. The others run.
inline bool IsHostile(int32_t archetype) {
    return IsAnimal(archetype) &&
           ((Flags(archetype) & (kPackFlag | kBearFlag)) != 0 || archetype == kBoar);
}
inline const char* Temper(int32_t archetype) {
    return IsHostile(archetype) ? "hostile" : "passive";
}

enum class Class { Other, Step, StepSwap, Horse, Hero };
// `vtable` is from the game's image (an offset, not an address).
inline Class ClassOf(uintptr_t vtable) {
    return vtable == kStepVtable       ? Class::Step
           : vtable == kStepSwapVtable ? Class::StepSwap
           : vtable == kHorseVtable    ? Class::Horse
           : vtable == kHeroVtable     ? Class::Hero
                                       : Class::Other;
}
// A character that a blade may meet: not Jin, and not anything else.
inline bool IsCharacter(Class c) {
    return c == Class::Step || c == Class::StepSwap || c == Class::Horse;
}

// What the blade met, as read from the game.
struct Seen {
    uintptr_t target = 0;
    Class cls = Class::Other;
    int32_t archetype = -1;   // -1 if it could not be read
    bool heroHorse = false;   // a horse's IS_HERO_HORSE byte
    uintptr_t mount = 0;      // the horse Jin rides now, or 0
    uintptr_t lastMount = 0;  // the last horse he rode, or 0
};

enum class Target {
    None,      // not a character: a wall, a tree, a bird, Jin
    Person,    // as before (real_hits.txt)
    Animal,    // animal_hits.txt
    Off,       // an animal, but animal_hits.txt is off
    OwnHorse,  // Jin's own horse: never
};

inline bool IsAnimal(const Seen& seen) {
    return seen.cls == Class::Horse ||
           (IsCharacter(seen.cls) && IsAnimal(seen.archetype));
}

// A horse to the blood and the gashes (gash.txt, dismember.txt): the archetype Horse, or a
// CHorse whose archetype is not another animal's. Bears and other big animals are CHorses too
// (the game's vtable +0x1270860; bout 231's Bear), and they are not horses: until 2026-12-08
// every hit on a bear was taken for a horse's, so it got no gash and the katana no blood.
inline bool IsHorse(const Seen& seen) {
    return seen.archetype == kHorse ||
           (seen.cls == Class::Horse && !IsAnimal(seen.archetype));
}

// Who the blade may hit. A person is only a CStep that is not an animal, as before.
inline Target Judge(const Seen& seen, bool animalsOn) {
    if (!seen.target || !IsCharacter(seen.cls)) {
        return Target::None;
    }
    const bool own = seen.target == seen.mount || seen.target == seen.lastMount ||
                     (seen.cls == Class::Horse && seen.heroHorse);
    if (own) {
        return Target::OwnHorse;
    }
    if (!IsAnimal(seen)) {
        return seen.cls == Class::Step ? Target::Person : Target::None;
    }
    return animalsOn ? Target::Animal : Target::Off;
}

// The kind, for the log: the archetype's name, or Horse for any CHorse.
inline const char* KindOf(const Seen& seen) {
    return seen.cls == Class::Horse && !IsAnimal(seen.archetype) ? "Horse" : Name(seen.archetype);
}

// Jin's horses: the one he rides, and the last one he rode, which is his own when he is on
// foot. A new Jin (a load) forgets it.
class Mounts {
public:
    void Update(uintptr_t jin, uintptr_t mount) {
        if (jin != jin_) {
            jin_ = jin;
            last_ = 0;
        }
        mount_ = mount;
        if (mount) {
            last_ = mount;
        }
    }
    uintptr_t mount() const { return mount_; }
    uintptr_t last() const { return last_; }
    bool riding() const { return mount_ != 0; }

private:
    uintptr_t jin_ = 0;
    uintptr_t mount_ = 0;
    uintptr_t last_ = 0;
};

// While Jin rides, only the swing itself counts against an animal: the horse's run carries
// a blade that is held still, and that must not cut down a deer that it passes. So the
// blade's speed is its speed against Jin, and his run gives no shorter cut.
inline float MeetSpeed(bool riding, float own, float world) {
    if (riding || !std::isfinite(world)) {
        return own;
    }
    return std::fmax(own, world);
}
inline float RunCredit(bool riding, float run) { return riding ? 0.0f : run; }

// An animal's damage: by how hard the blade meets it (Damage.h), the same for every place.
// A person's height bands (legs, body, head) do not fit a boar or a deer.
inline float Amount(float weapon, float speed) { return damage::Amount(weapon, speed, NAN); }

}  // namespace tsv::animal
