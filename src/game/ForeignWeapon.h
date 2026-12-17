#pragma once

// Enemy weapons, phase E3 (captures/ENEMY-WEAPONS-RESEARCH-2026-12-07.md section 7): a dead
// enemy's dropped sword taken into Jin's hand as a weapon of the weapon system. Pure: the
// def, the grips, the take's state and the rules; ForeignWeaponGame.cpp drives the game's
// object and CameraProbe.cpp (PoseForeign) the hand. Tested on its own (foreign_weapon_selftest).
//
// The owner, 2026-12-07: "begin the research for making enemy weapons equipable and grabbable
// and usable". The beta gate (2026-12-08): "a dead enemy's dropped weapon becomes a real
// weapon in the mod's weapon system".
//
// How the world object is driven (research H1, chosen over H3): the game's OWN weapon object
// is moved, not hidden behind a copy. It keeps the game's mesh, its light and its shadow, and
// needs no game-derived file (no unshippable dependencies). At the take it is made Keyframed
// (+0x9E4770, motion kind 1; the game's solver stops moving it) with no velocity or spin; each
// image its world place is written from the hand (FrameFromHand, the same grip maths as the
// katana and the tanto). At the release it is made Dynamic again with the hand's velocity and
// spin (ThrowRelease.h, the weapon system's W4): the game's own drop (DROP_GADGET does exactly
// this), so it falls, bounces and lies under the game's physics, and can be taken again.
//
// Fail safe: anything not as expected (its vtable, its parent, the setter's bytes, the motion
// kind not taking) is logged and the item is left alone.
//
// E3 takes the sword class (katana 7, sabers 8 and 9, the elite sword 49); docs/MORE-WEAPONS.md
// P1 adds the poles (spear 15, halberd 16, pike 48, glaive 53, bladed staff 59) through the SAME
// weapon system (the owner, 2026-12-11: "we'll use the same system for weapon handling"): a pole
// is a row of data, held, two-handed, swung, blocked with, dropped and pulled as the swords are,
// with two differences the row turns on: both hands steer it (Weapon.h steersWithBoth) and its
// real hits are the head's, the point's or the haft's (HitShare). 2026-12-12 (the owner, by two
// dead Heavy Shieldmen: "I should be able to pick up and use brute shield and weapons"): the
// brutes' heavy weapons (mace 33, the kanabo and hammer class; heavy axe 50) are rows too, held
// as the poles are (two hands steer them, a head and a haft), heavier and, the mace, blunt; and
// the shields (round 17, tall 18, buckler 56) are taken into a hand to guard with (Shield below,
// ShieldGuard.h): no real hits, a block surface round the hand instead.
// 2026-12-15 (the owner: "Research and implement the Oni weapons and the remaining weapons"): the
// last enemy types get rows: the hook swords (44, 45: one-hand, saber-like), the grenadier's
// dagger (46: one-hand, its blade at its box's LOW end, turned round as a pole_head low pole is),
// the fire lance (47: a two-hand pole) and the torch (54: one-hand, wood, blunt). The Oni carry
// no weapon types of their own: they are the Mongol fighters given an Oni archetype and keep the
// Mongol's weapon (docs/LEGENDS-ENEMIES.md "The Oni's weapons"), so these rows cover them too.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "game/CollisionLayer.h"
#include "game/EnemyWeaponProbe.h"
#include "game/HeldBlade.h"
#include "game/HiltAnchor.h"
#include "game/Swing.h"
#include "game/Weapon.h"
#include "game/WeaponTypes.h"

namespace tsv::foreignweapon {

inline constexpr char kName[] = "foreign";

// --- The game's code (static, build v1053.9.1110.1020) ---------------------------------------
// SetMotionKind(body = weapon + 0x300, kind): `cmp edx, 3; ja; ... mov [rcx+0x3C], edx; ...`;
// it stores the kind and, when the body is in a world, updates the body there. Kinds: 0 Fixed,
// 1 Keyframed, 2 Dynamic.
inline constexpr uint32_t kSetMotionKind = 0x9E4770;
inline constexpr char kSetMotionKindPattern[] =
    "83 FA 03 77 ?? 48 63 41 58 44 8B 44 C1 34 89 51 3C 48 63 41 58 44 39 44 C1 34";
inline constexpr uintptr_t kBody = 0x300;
// The weapon's vtable +0x178 / +0x180: its velocity and spin setters (float4*), the ones the
// ammo's throw uses (CameraProbe.cpp SetAmmoVelocity); checked at each use.
inline constexpr uint32_t kSetVelocity = 0x591F50;
inline constexpr uint32_t kSetSpin = 0x591F80;
inline constexpr uintptr_t kSetVelocitySlot = 0x178;
inline constexpr uintptr_t kSetSpinSlot = 0x180;
inline constexpr int kKeyframed = 1;
inline constexpr int kDynamic = 2;
// The weapon's vtable +0x160: TransformChanged (+0x5930B0), the game's own "my local place
// moved" (bout 240). With the world flag (+0xE2 bit 4) it calls +0x158, which rebuilds +0x150
// from the local scale/turn/place (+0x100/+0x110/+0x120) through +0x93B370, rebuilds the
// joints at [w+0x278] and stamps +0x1D4 with a new transform number; then it updates the
// physics body at +0x300 (+0x9E4A50 and +0x9E5220 copy [w+0x278] and the stamp into it), the
// render proxy at [w+0x2E8] (+0x9DBF80) and wakes the body ([w+0x328], +0x9DF140). The game's
// own mover (+0x9DF160: a body's step adds to +0x110/+0x120) calls it after each move.
// Writing +0x150 alone (E3's first build) moved none of these: the mesh is drawn from the
// joints and the body still had the old place, so the sword stayed where it was taken.
inline constexpr uint32_t kTransformChanged = 0x5930B0;
inline constexpr uintptr_t kTransformChangedSlot = 0x160;
inline constexpr uintptr_t kWorldFlags = 0xE2;  // byte: bit 4 is "in the world"
inline constexpr uint8_t kInWorld = 4;
inline constexpr uintptr_t kTransformStamp = 0x1D4;  // uint32: the game's transform number

// --- What E3 takes: one row per class (2026-12-10, the owner: "It should be inheriting the
// weapon system class ... so when we instantiate these weapons, they can inherit those properties
// from the class") ---------------------------------------------------------------------------------
// Each class is DATA for the weapon system: its names, its share of the katana's hit and weight,
// its geometry along its Z, both grips (forward and reverse, how clearly along the handle a hand
// must lie to snap to one), its default grip, its meet reach and throw. Make turns a row and the
// game's box into a weapon::WeaponDef, its grab anchors from its handle (Weapon.h
// DefaultAnchors), and the take uses the weapon system's own rules on it (DecideGrip, PickAnchor,
// LastGripFor, FrameFromHand, ThrowRelease): nothing here is per weapon code. A new class is a
// new row.
// 2026-12-11: the poles' weight x1.2 (the owner: "give it 20% more weight, that glaive class").
struct ClassSpec {
    int32_t type = -1;
    const char* name = "";      // "an enemy's saber"
    const char* lit = "";       // as the highlight names it
    float damage = 0.9f;        // of the katana's hit (a pole's: its head's cut)
    float mass = 0.9f;          // of the katana's weight
    float guardAbove = 8.0f;    // cm above the origin (research 4: "about +8")
    float pommelDefault = -14.0f;
    weapon::Grip defaultGrip = weapon::Grip::Forward;
    float snapCos = 0.2f;       // the grab core's `across`, as the katana's
    float meetReach = 15.0f;    // cm
    float throwScale = 1.0f;
    // docs/MORE-WEAPONS.md P1, the poles (WeaponTypes.h Kind::Pole); 0 for a sword.
    float head = 0.0f;          // cm: its head (blade or point) back from its tip
    float thrust = 0.0f;        // of the katana's hit: a thrust that lands with the head
    float haft = 0.0f;          // of the katana's hit: the haft (a shove, no edge)
    // 2026-12-12, the brutes' gear: a weapon with no edge at all (the mace: every hit a blow),
    // and a shield's guard (cm: half its width, ShieldGuard.h; 0 for a weapon).
    bool blunt = false;
    float radius = 0.0f;
    // The collision layer (CollisionLayer.h C4): a heavy's head, how thick round its axis (cm; 0:
    // the blade's radius). A shield's face is `radius` each way of its axis.
    float headRadius = 0.0f;
    // Its traits (2026-12-15, the owner: "big brute swords are grabbed upside down ... And it was
    // missing the 2-hand trait, so it's not inheriting the right class"):
    //   twoHand: both hands steer it (Weapon.h steersWithBoth: the line through both palms, the
    //     weight shared, real hits as two hands), as a pole is; false: one hand only.
    //   minLength: a row for the type only from this box length on (cm; 0: any), so one game type
    //     in two sizes gets two classes (the elite sword 49: 91 cm, and the brutes' 135 cm one).
    //   cls: its weapon class (null: by its kind, kForeignClass for a sword).
    bool twoHand = false;
    float minLength = 0.0f;
    const weapon::WeaponClass* cls = nullptr;
    // Its collision layer's materials (CollisionLayer.h: sparks and sound at a clash) for a sword
    // row (a pole's or shield's come from its kind): its blade, and its handle.
    collisionlayer::Material material = collisionlayer::Material::Steel;
    collisionlayer::Material grip = collisionlayer::Material::Steel;
};
inline constexpr weapon::WeaponClass kForeignClass{"an enemy's sword", false};
inline constexpr weapon::WeaponClass kGreatswordClass{"an enemy's greatsword", false};
inline constexpr weapon::WeaponClass kPoleClass{"an enemy's pole", false};
inline constexpr weapon::WeaponClass kHeavyClass{"an enemy's heavy weapon", false};
inline constexpr weapon::WeaponClass kShieldClass{"an enemy's shield", false};
inline constexpr weapon::WeaponClass kHookSwordClass{"an enemy's hook sword", false};
inline constexpr weapon::WeaponClass kDaggerClass{"an enemy's dagger", false};
inline constexpr weapon::WeaponClass kTorchClass{"an enemy's torch", false};
// A row with its traits set.
constexpr ClassSpec WithTraits(ClassSpec c, bool twoHand, float minLength = 0.0f,
                               const weapon::WeaponClass* cls = nullptr) {
    c.twoHand = twoHand;
    c.minLength = minLength;
    c.cls = cls;
    return c;
}
constexpr ClassSpec TwoHanded(ClassSpec c) { return WithTraits(c, true); }
// A row with its materials set.
constexpr ClassSpec MadeOf(ClassSpec c, collisionlayer::Material material, collisionlayer::Material grip) {
    c.material = material;
    c.grip = grip;
    return c;
}
// The elite sword (type 49) from this length on is the brutes' greatsword (bout of 2026-12-14
// 15:09:40: `type 49 (elite sword, sword), box -27..108 along its blade (135 cm long)`, drawn in
// joint 632 at its origin, its X along the hand's, as the 91 cm one: the same axes as a saber's,
// its blade along +Z from the fist).
inline constexpr float kGreatswordLeast = 115.0f;
// Every pole's haft: a blunt shove (research 2.1: "the haft 0.4 (no blood)").
inline constexpr float kHaftShare = 0.4f;
inline constexpr float kPoleMeetReach = 25.0f;  // cm (research P1: `meetReach` 25 cm)
inline constexpr float kButtRoom = 10.0f;       // cm of the butt end no hand holds
inline constexpr ClassSpec kClasses[] = {
    // The katana and the elite sword are two-handed blades (as Jin's katana is); the sabers one-handed.
    TwoHanded({7, "an enemy's katana", "enemy's katana", 1.0f, 1.0f, 8.0f, -14.0f, weapon::Grip::Forward, 0.2f, 15.0f,
               1.0f}),
    {8, "an enemy's saber", "enemy's saber", 0.9f, 0.9f, 8.0f, -14.0f, weapon::Grip::Forward, 0.2f, 15.0f, 1.0f},
    {9, "an enemy's saber", "enemy's saber", 0.9f, 0.9f, 8.0f, -14.0f, weapon::Grip::Forward, 0.2f, 15.0f, 1.0f},
    TwoHanded({49, "an enemy's elite sword", "enemy's elite sword", 1.0f, 1.0f, 8.0f, -14.0f, weapon::Grip::Forward,
               0.2f, 15.0f, 1.0f}),
    // The brutes' greatsword (an odachi's size: 135 cm, a long handle, -27 cm below the fist):
    // two-handed, heavier (about 2 kg against the katana's 1.1), a heavier cut, thrown less far.
    WithTraits({49, "an enemy's greatsword", "enemy's greatsword", 1.3f, 1.8f, 8.0f, -14.0f, weapon::Grip::Forward,
                0.2f, 15.0f, 0.7f},
               true, kGreatswordLeast, &kGreatswordClass),
    // The poles (P1): forward grip only to start (the head away from the body), the whole haft
    // one long grab anchor, the head's cut, the point's thrust and the haft's shove. Lengths seen
    // (research 1.2): spear 262 to 268 cm, halberd 255, pike 268, a 187 cm glaive or halberd.
    TwoHanded({15, "an enemy's spear", "enemy's spear", 0.8f, 1.44f, 0.0f, 0.0f, weapon::Grip::Forward, 0.2f, kPoleMeetReach,
     0.8f, 30.0f, 1.2f, kHaftShare}),
    TwoHanded({16, "an enemy's halberd", "enemy's halberd", 1.1f, 1.68f, 0.0f, 0.0f, weapon::Grip::Forward, 0.2f,
     kPoleMeetReach, 0.7f, 45.0f, 1.0f, kHaftShare}),
    TwoHanded({48, "an enemy's pike", "enemy's pike", 0.7f, 1.56f, 0.0f, 0.0f, weapon::Grip::Forward, 0.2f, kPoleMeetReach,
     0.7f, 25.0f, 1.2f, kHaftShare}),
    TwoHanded({53, "an enemy's glaive", "enemy's glaive", 1.1f, 1.56f, 0.0f, 0.0f, weapon::Grip::Forward, 0.2f,
     kPoleMeetReach, 0.7f, 50.0f, 0.9f, kHaftShare}),
    TwoHanded({59, "an enemy's bladed staff", "enemy's bladed staff", 1.0f, 1.44f, 0.0f, 0.0f, weapon::Grip::Forward, 0.2f,
     kPoleMeetReach, 0.8f, 40.0f, 1.0f, kHaftShare}),
    // The brutes' heavy weapons (2026-12-12; docs/MORE-WEAPONS.md P2: "mass 1.7, damage 1.4, head
    // high - 30"), heavier still: a brute's club or hammer (the game's Mace, 183 cm seen) is about
    // 5 to 7 kg against the katana's 1.1, a heavy axe 4 to 5. Held as a pole is (two hands steer
    // it, the head at its high end); in one hand its whole weight trails (NativeWeight.h), in two
    // hands 0.6 of it, so it wants two hands. The mace is blunt: every hit a blow, never a cut.
    TwoHanded({33, "an enemy's mace", "enemy's mace", 1.4f, 2.4f, 0.0f, 0.0f, weapon::Grip::Forward, 0.2f, kPoleMeetReach,
     0.6f, 50.0f, 0.6f, kHaftShare, true, 0.0f, 9.0f}),
    TwoHanded({50, "an enemy's heavy axe", "enemy's heavy axe", 1.3f, 2.0f, 0.0f, 0.0f, weapon::Grip::Forward, 0.2f,
     kPoleMeetReach, 0.6f, 30.0f, 0.5f, kHaftShare, false, 0.0f, 6.0f}),
    // The shields (2026-12-12; P3): no hit of their own (damage 0), a guard round the hand. Sizes
    // seen (research 1.2 and bout 308): the round shield 62 cm, the tall shield 83 cm, the buckler
    // 34 cm along their Z; `radius` is half the width that guards. Weights: a wooden round shield
    // about 1.5 kg, the Heavy Shieldman's tall one 2.5 to 3, a buckler under 1.
    {17, "an enemy's round shield", "enemy's round shield", 0.0f, 1.3f, 0.0f, 0.0f, weapon::Grip::Forward, 0.2f,
     35.0f, 0.7f, 0.0f, 0.0f, 0.0f, false, 31.0f},
    {18, "an enemy's tall shield", "enemy's tall shield", 0.0f, 2.2f, 0.0f, 0.0f, weapon::Grip::Forward, 0.2f,
     35.0f, 0.5f, 0.0f, 0.0f, 0.0f, false, 27.0f},
    {56, "an enemy's buckler", "enemy's buckler", 0.0f, 0.6f, 0.0f, 0.0f, weapon::Grip::Forward, 0.2f, 25.0f, 0.9f,
     0.0f, 0.0f, 0.0f, false, 17.0f},
    // 2026-12-15, the remaining enemy types (no box of 44, 45 or 54 in any log yet: the sword
    // path takes whatever box they have, a blade at either end).
    // The hook swords (the dual swordsmen's pair, 44 and 45, one per hand; one is taken at a time):
    // one-handed, saber-like, a little heavier for the hook and the crescent guard (about 1 kg).
    WithTraits({44, "an enemy's hook sword", "enemy's hook sword", 0.9f, 1.0f, 8.0f, -14.0f, weapon::Grip::Forward,
                0.2f, 15.0f, 0.9f},
               false, 0.0f, &kHookSwordClass),
    WithTraits({45, "an enemy's hook sword", "enemy's hook sword", 0.9f, 1.0f, 8.0f, -14.0f, weapon::Grip::Forward,
                0.2f, 15.0f, 0.9f},
               false, 0.0f, &kHookSwordClass),
    // The grenadier's dagger (bout of 2026-12-14 16:26:17: `type 46 (grenadier's dagger, sword),
    // box -37..10 along its blade (47 cm long)`, joint 632 at its origin): its blade runs DOWN the
    // fist (the game's -Z), so the def is turned round (BladeLow), its blade along the grip's +Z:
    // the forward grip by default. Light (about 0.4 kg) and short: the tanto's share of a hit.
    WithTraits({46, "an enemy's dagger", "enemy's dagger", 0.6f, 0.4f, 8.0f, -10.0f, weapon::Grip::Forward, 0.2f,
                12.0f, 1.2f},
               false, 0.0f, &kDaggerClass),
    // The fire lance (bout of 2026-12-15 07:51:43: `type 47 (fire lance, pole), box -126..142 along
    // its blade (268 cm long)`, the spear's shape): a spear with a powder tube lashed under its head,
    // so a longer head and a little heavier than the spear; two hands steer it. Its fire is the
    // game's (the enemy's ability), not the held weapon's: a plain thrust and cut here.
    TwoHanded({47, "an enemy's fire lance", "enemy's fire lance", 0.8f, 1.6f, 0.0f, 0.0f, weapon::Grip::Forward, 0.2f,
               kPoleMeetReach, 0.7f, 40.0f, 1.2f, kHaftShare}),
    // The torch: a wooden club with a burning head, one-handed, blunt (every hit a blow, no cut),
    // light (about 0.7 kg). Fire on a hit is not done (the mod has no call that sets a person
    // alight; Chi-Homura's flames are particles only): a plain blow.
    MadeOf(WithTraits({54, "an enemy's torch", "enemy's torch", 0.5f, 0.6f, 8.0f, -14.0f, weapon::Grip::Forward, 0.2f,
                       15.0f, 1.0f, 0.0f, 0.0f, 0.0f, true},
                      false, 0.0f, &kTorchClass),
           collisionlayer::Material::Wood, collisionlayer::Material::Wood),
};
// Its row: the type's row for its box `length` (cm; NAN: not known, its base row, minLength 0),
// the one with the longest minLength it reaches.
inline const ClassSpec* ClassOf(int32_t type, float length = NAN) {
    const ClassSpec* best = nullptr;
    for (const ClassSpec& c : kClasses) {
        if (c.type != type) {
            continue;
        }
        const bool fits = c.minLength <= 0.0f || (std::isfinite(length) && length >= c.minLength);
        if (fits && (!best || c.minLength > best->minLength)) {
            best = &c;
        }
    }
    return best;
}

// A pole of the table (WeaponTypes.h Kind::Pole) with a row here.
inline bool IsPole(int32_t type) { return ClassOf(type) != nullptr && weapontypes::Is(type, weapontypes::Kind::Pole); }
// A brute's heavy weapon (Kind::Heavy: the mace, the heavy axe) with a row here.
inline bool IsHeavy(int32_t type) { return ClassOf(type) != nullptr && weapontypes::Is(type, weapontypes::Kind::Heavy); }
// Held as a pole is (MakePole: two hands steer it, a head and a haft): the poles and the heavies.
inline bool IsLong(int32_t type) { return IsPole(type) || IsHeavy(type); }
// A shield (Kind::Shield) with a row here.
inline bool IsShield(int32_t type) { return ClassOf(type) != nullptr && weapontypes::Is(type, weapontypes::Kind::Shield); }

// Any class with a row (swords, poles, heavies and shields).
inline bool Takeable(int32_t type) { return ClassOf(type) != nullptr; }
// As enemy_weapons.txt has it: `poles` (on with `take`; `nopoles` keeps to swords) for a pole.
// Swords and poles only (never a dagger or a torch: a gear katana rides only on a sword).
inline bool Takeable(int32_t type, bool poles) {
    return Takeable(type) && (poles || !IsPole(type)) &&
           (weapontypes::Is(type, weapontypes::Kind::Sword) || IsPole(type));
}
// And `heavy` and `shields` (on with `take`; `noheavy`, `noshields`) for the brutes' gear.
inline bool Takeable(int32_t type, bool poles, bool heavy, bool shields) {
    return Takeable(type) && (poles || !IsPole(type)) && (heavy || !IsHeavy(type)) && (shields || !IsShield(type));
}
inline bool Takeable(int32_t type, const enemyweapons::Switch& sw) {
    return Takeable(type, sw.poles, sw.heavy, sw.shields);
}
// Why enemy_weapons.txt keeps it from the hand (a word), or null.
inline const char* NotTakenWhy(int32_t type, const enemyweapons::Switch& sw) {
    if (!Takeable(type)) return "not a class the weapon system takes";
    if (IsPole(type) && !sw.poles) return "enemy_weapons.txt has nopoles";
    if (IsHeavy(type) && !sw.heavy) return "enemy_weapons.txt has noheavy";
    if (IsShield(type) && !sw.shields) return "enemy_weapons.txt has noshields";
    return nullptr;
}

// Its class's numbers (research section 4): its share of the katana's hit and its weight.
struct Numbers {
    float damage = 0.9f;
    float mass = 0.9f;
};
inline Numbers NumbersOf(int32_t type) {
    const ClassSpec* c = ClassOf(type);
    return c ? Numbers{c->damage, c->mass} : Numbers{};
}

inline const char* NameOf(int32_t type, float length = NAN) {
    const ClassSpec* c = ClassOf(type, length);
    return c ? c->name : "an enemy's weapon";
}

// As the highlight names it ("the dropped enemy's saber lit").
inline const char* LitOf(int32_t type, float length = NAN) {
    const ClassSpec* c = ClassOf(type, length);
    return c ? c->lit : "enemy's weapon";
}

inline constexpr float kPoleShortest = 150.0f;  // cm: BlockHit.cpp's poles are over 150 cm
inline constexpr float kHeavyShortest = 60.0f;  // cm: a heavy axe may be short, a mace is not
inline constexpr float kHaftRadius = collisionlayer::kHaftRadius;  // cm: a pole's haft, for the stops (P1b)

// Its geometry along its Z (the blade's way; its origin, the game's handle, is where an
// enemy's fist holds it: research 1.2).
inline constexpr float kGuardAbove = 8.0f;    // cm above the origin (research 4: "about +8")
inline constexpr float kPommelLeast = -6.0f;  // the handle reaches at least this far down
inline constexpr float kPommelMost = -35.0f;
inline constexpr float kPommelDefault = -14.0f;

// A sword whose blade runs DOWN from the fist (the game's -Z; the grenadier's dagger, box -37..10):
// its box's high end too short for a blade above the guard, its low end long enough for one. Its
// def is turned half round its X (as `pole_head low`'s: Foreign::flipped, FlipFrame).
inline bool BladeLow(float low, float high) {
    return std::isfinite(low) && std::isfinite(high) && !(high > kGuardAbove + 10.0f) && -low > kGuardAbove + 10.0f;
}

// A taken weapon as the weapon system has it.
struct Foreign {
    bool ok = false;
    int32_t type = -1;
    float low = 0.0f, high = 0.0f;  // its box along its Z
    float damage = 1.0f;            // of the katana's hit (a pole's head's cut)
    bool pole = false;              // P1: a pole (HitShare by zone, both hands steer)
    // P1b: enemy_weapons.txt `pole_head low`: the pole's head is at the box's LOW end. Its def
    // then runs the other way (its +Z from the butt to the head as always): the def's frame is
    // the game's turned half round its X (FlipFrame), and `low`/`high` are the def's.
    bool flipped = false;
    float thrust = 0.0f;            // a pole's: a thrust with its head
    float haft = 0.0f;              // a pole's: its haft
    // 2026-12-12, the brutes' gear: a heavy (held as a pole is, `pole` set too), one with no
    // edge (the mace), and a shield (no real hits; it guards: ShieldGuard.h) with its guard's
    // half width (cm).
    bool heavy = false;
    bool blunt = false;
    bool shield = false;
    float radius = 0.0f;
    // 2026-12-15/16, a shield's hold in the hand (HoldShield): its grip pose in each hand (0 the
    // left, 1 the right), the solved hold with the live trims; ForSide puts the holding hand's
    // into the def. `rolled` false: the def's own pose in either hand.
    bool rolled = false;
    float rollDeg[2] = {0.0f, 0.0f};
    float pitchDeg[2] = {0.0f, 0.0f};  // then tipped forward round the hand's left-right axis
    float spinDeg[2] = {0.0f, 0.0f};   // the round shield first spun round its face (its cutout)
    float sidePose[2][16] = {};
    weapon::WeaponDef def;
    const char* why = "";           // when not ok
};

// The weapon in the katana's FORWARD grip frame (Weapon.h: the fingers' middle at
// hilt::Middle(0)), held `reverse` or not, turned `turnDeg` round its blade, the hand `slide` cm
// up its Z from its origin. Forward: its Z along the grip's; reverse: half way round the grip's
// Y through the fingers' middle (as the katana's reverse grip, HeldBlade.h InGrip).
inline void GripPoseOf(bool reverse, float turnDeg, float slide, float out[16]) {
    const float a = std::isfinite(turnDeg) ? turnDeg * 0.0174532925f : 0.0f;
    const float c = std::cos(a), s = std::sin(a);
    const float m = hilt::Middle(0.0f);
    const float h = std::isfinite(slide) ? slide : 0.0f;
    for (int i = 0; i < 16; ++i) {
        out[i] = 0.0f;
    }
    const float flip = reverse ? -1.0f : 1.0f;
    out[0] = c * flip;
    out[1] = s * flip;
    out[4] = -s;
    out[5] = c;
    out[10] = flip;
    out[14] = reverse ? m + h : m - h;
    out[15] = 1.0f;
}

// A pole's def (P1), from Make: the same weapon system as a sword's, with its own geometry.
// Its +Z runs from the butt to the head (as a sword's from the pommel to the tip; a live check:
// research 1.2 saw a pole's origin near its middle, -115 to 140 cm, or near its butt, -22 to
// 165, and the head is taken to be at the high end). Its haft is one long grab anchor from
// kButtRoom above the butt to where the head begins; the hand holds at the origin (where the
// enemy's fist was: its balance) or, met, where it closed. Forward grip only. Its swing points
// run from just ahead of the hand to the tip: blocks guard with that length of haft and head,
// and real hits take the head's, the point's or the haft's share (HitShare).
// A brute's heavy weapon (2026-12-12) is made here too: shorter allowed (kHeavyShortest), its
// own class, blunt or not.
inline Foreign MakePole(Foreign f, const ClassSpec& c, float turnDeg, float slide, float damage, float holdAt) {
    const float low = f.low, high = f.high;
    const float lowBox[4] = {0.0f, 0.0f, low, 1.0f}, highBox[4] = {0.0f, 0.0f, high, 1.0f};
    const float length = enemyweapons::BoxLength(lowBox, highBox);
    const bool heavy = IsHeavy(c.type);
    if (!std::isfinite(length) || !(length >= (heavy ? kHeavyShortest : kPoleShortest))) {
        f.why = heavy ? "its box is not a heavy weapon's" : "its box is not a pole's";
        return f;
    }
    const float headLen = std::fmin(c.head, 0.4f * length);
    const float headFrom = high - headLen;
    const weapon::HandleSpan haft{low + kButtRoom, headFrom};
    const float holdLow = haft.from + 0.5f * weapon::kFist, holdHigh = haft.to - 0.5f * weapon::kFist;
    if (!(holdHigh - holdLow >= 2.0f * weapon::kFist)) {
        f.why = "its box is not a pole's";
        return f;
    }
    const auto onHaft = [&](float z) { return std::fmax(holdLow, std::fmin(holdHigh, z)); };
    const float scale = std::isfinite(damage) && damage > 0.0f ? damage / c.damage : 1.0f;
    f.pole = true;
    f.heavy = heavy;
    f.blunt = c.blunt;
    f.damage = c.damage * scale;
    f.thrust = c.thrust * scale;
    f.haft = c.haft * scale;
    const float authored = onHaft(std::isfinite(slide) ? std::fmax(-20.0f, std::fmin(20.0f, slide)) : 0.0f);
    const float h = std::isfinite(holdAt) ? onHaft(holdAt) : authored;

    heldblade::Spec s = heldblade::Katana(0.0f);  // its radii; the rest below
    s.pommel = low;
    s.hand = h;
    s.guard = headFrom;
    s.tip = high;
    s.mass = c.mass;
    s.balance = onHaft(0.0f);  // the origin, where the enemy held it
    s.curved = false;
    s.swingFrom = std::fmin(h + 0.5f * weapon::kFist + 2.0f, headFrom - 20.0f);
    s.swingTo = high;
    s.slide = 0.0f;

    weapon::WeaponDef& d = f.def;
    d.name = c.name;
    d.spec = s;
    d.cls = heavy ? kHeavyClass : kPoleClass;
    GripPoseOf(false, turnDeg, h, d.grips[0].pose);
    GripPoseOf(true, turnDeg, h, d.grips[1].pose);
    d.grips[0].snapCos = d.grips[1].snapCos = c.snapCos;
    d.grips[0].allowed = true;
    d.grips[1].allowed = false;  // the head behind (a butt strike): later
    d.defaultGrip = weapon::Grip::Forward;
    d.handle = haft;
    d.slides = false;
    d.meetReach = c.meetReach;
    d.throwScale = c.throwScale;
    d.steersWithBoth = c.twoHand;  // every pole and heavy row is two-handed
    d.headFrom = headFrom;
    // Its collision layer (CollisionLayer.h): a pole, or a heavy; a wooden haft, a steel head
    // (the mace's iron: blunt).
    d.collision.build = heavy ? collisionlayer::Build::Heavy : collisionlayer::Build::Pole;
    d.collision.haft = collisionlayer::Material::Wood;
    d.collision.material = c.blunt ? collisionlayer::Material::Iron : collisionlayer::Material::Steel;
    if (c.headRadius > 0.0f) {
        d.collision.headRadius = c.headRadius;  // C4: its fat head (a mace about 9 cm, an axe 6)
    }
    d.spec.hand = authored;
    weapon::DefaultAnchors(d, "haft");
    d.spec.hand = h;
    f.ok = true;
    return f;
}

// A shield's def (2026-12-12): held as the enemy held it. Bout 308's death line put his left hand
// (joint 634) at the shield's origin with its axes (`joint 634 at 0.0 0.0 0.0 in its frame (its X
// 1.00 0.00 -0.00)`), as his right hand is on a sword's: so the forward grip pose with no slide
// holds it the enemy's way, its long axis (Z) along the fist, its middle in the hand. One grip
// (forward), one anchor: its handle, a fist round its origin; a grab anywhere near its face takes
// it (meetReach). No real hits: its swing points are not fed (the caller), it guards instead
// (ShieldGuard.h). Its box from -20 to 150 cm along Z.
inline constexpr float kShieldShortest = 20.0f;
inline constexpr float kShieldLongest = 150.0f;
inline constexpr float kShieldHandle = 6.0f;  // cm each way of its origin: the strap or grip
inline constexpr int kTallShieldType = 18;
inline constexpr float kTallGuardHigh = 63.0f;  // cm, half of each
inline constexpr float kTallGuardWide = 35.0f;  // of its 41.5: the capsule is as thick as it is wide
inline Foreign MakeShield(Foreign f, const ClassSpec& c, float turnDeg) {
    const float low = f.low, high = f.high;
    const float length = high - low;
    if (!std::isfinite(length) || !(length >= kShieldShortest && length <= kShieldLongest) || !(low < 0.0f) ||
        !(high > 0.0f)) {
        f.why = "its box is not a shield's (its middle not in it)";
        return f;
    }
    f.shield = true;
    f.damage = 0.0f;
    f.radius = std::fmin(c.radius > 0.0f ? c.radius : 0.5f * length, 0.5f * length);
    heldblade::Spec s = heldblade::Katana(0.0f);  // its radii; the rest below
    s.pommel = low;
    s.hand = 0.0f;
    s.guard = std::fmin(kShieldHandle, 0.5f * high);
    s.tip = high;
    s.mass = c.mass;
    s.balance = 0.0f;
    s.curved = false;
    s.swingFrom = s.guard;
    s.swingTo = high;
    s.slide = 0.0f;
    weapon::WeaponDef& d = f.def;
    d.name = c.name;
    d.spec = s;
    d.cls = kShieldClass;
    GripPoseOf(false, turnDeg, 0.0f, d.grips[0].pose);
    GripPoseOf(true, turnDeg, 0.0f, d.grips[1].pose);
    d.grips[0].snapCos = d.grips[1].snapCos = c.snapCos;
    d.grips[0].allowed = true;
    d.grips[1].allowed = false;  // a shield has one way in the hand
    d.defaultGrip = weapon::Grip::Forward;
    // Its collision layer (CollisionLayer.h): a shield, wooden.
    d.collision.build = collisionlayer::Build::Shield;
    d.collision.width = 2.0f * f.radius;  // C4: its face, the guard's half width each way
    if (c.type == kTallShieldType) {  // its guard upright, 126 by 70 cm (ShieldGuard.h TallSegment)
        d.collision.guardHigh = kTallGuardHigh;
        d.collision.guardWide = kTallGuardWide;
    }
    d.collision.material = collisionlayer::Material::Wood;
    d.collision.haft = collisionlayer::Material::Wood;
    d.handle = weapon::HandleSpan{-std::fmin(kShieldHandle, -0.5f * low), s.guard};
    d.slides = false;
    d.meetReach = c.meetReach;
    d.throwScale = c.throwScale;
    d.steersWithBoth = false;
    weapon::DefaultAnchors(d, "handle");
    f.ok = true;
    return f;
}

// --- A shield's hold in the hand (2026-12-15, solved 2026-12-16) -------------------------------
// The owner (headset): "Shields need to be rotated 90 degrees clockwise when gripped to feel
// natural in either hand", then "The shield needs to rotate 90 degrees forwards if I hold it with
// the controller pointing up", then (2026-12-16, L3 marks 5 to 8 on a tall and a round shield in
// the left hand) "how the shield is and how I want it to be when I hold it straight up". At those
// marks the controller was UPRIGHT (its little-finger-to-thumb line, NativeArms.h TargetFromGrip's
// thumb, 0.96 to 0.99 up) and the fingers' way level ahead; the roll and the tip (90 and 90) had
// left the tall shield's long axis across the view or on a slant, and the round one's face tilted
// up. In the desktop recording the side facing the eye at every mark was the one with the
// handle, the rings and the straps, and it was the shield's +Y each time: its +Y is its INNER
// side (its handle is on it, as the enemy held it: his hand joint at its origin, bout 308).
//
// The hold, solved from each hand's own thumb and fingers (the hand joint: the right one's X back
// along the fingers and Z the thumb, the left one's X along the fingers and Z away from the
// thumb; HiltAnchor.h HandJoint, DualWield.h HandJoint):
//   its long axis (Z)  along the controller's handle, the thumb's line: -thumb (its +Z toward
//                      the little finger, as the enemy held it: his thumb's line, its +Z away
//                      from his thumb), so with the controller upright the long axis stands up;
//   its inner side (+Y) toward the player, back along the fingers: -fingers, so its outer face
//                      looks ahead, the way the fingers point;
//   its width (X)      across: fingers x thumb (the palm's normal in the left hand, the back of
//                      the hand in the right), so the frame stays right-handed in either hand.
// Its origin (its handle) stays at the fingers' middle (the grip pose's place): the handle in the
// fist, its board ahead of the knuckles. Each hand by its own thumb and fingers, so the hold is
// mirrored by the hands themselves. Its collision layer (CollisionLayer.h: the face across its X
// along its Z) and its guard (ShieldGuard.h) are in its own frame, so they turn with what is drawn.
//
// Live trims round that hold (enemy_weapons.txt, 0 by default): `shield_roll` turns it round the
// fingers' way (clockwise as the player looks along it), then `shield_pitch` tips it forward
// round the hand's left-right axis (the thumb's way to the fingers'). `shield_pitch 90` is the
// strapped hold for a forearm raised upright: the long axis along the forearm, the face ahead.
//
// The round shield's spin (2026-12-16, headset QA on the solved hold; the owner: "L hand round
// needs a symmetrical flip. R hand round needs to keep its position and rotate around the model's
// center 90 degrees either way so the sword cutout works correctly"): the Mongol round shield
// (type 17) has a cutout in its rim. In bout 355 (10:32 to 10:33) the cutout sat on the player's
// LEFT in either hand, round its local -X (the solved hold's +X is the player's right in both
// hands: fingers x thumb): toward the other hand in the right hand, away from it in the left; so
// the two were not mirrors. The round shield is spun round its own face (its centre kept, the
// handle in the fist) by `shield_spin`, CLOCKWISE as the player sees it from behind, before the
// trims. The left hand's default is the mirror of the right's (180 less it, EnemyWeaponProbe.h
// MirroredSpin): a cutout at the player's left turned clockwise 90 degrees (the default) stands
// at the top in the right hand, and the left hand's 90 puts it at the top there too. The tall
// shield and the buckler are not spun.
inline constexpr float kShieldSpin = enemyweapons::kShieldSpinDefault;  // enemy_weapons.txt shield_spin
inline bool SpinsRound(int32_t type) { return type == 17; }  // the Mongol round shield, with its cutout
inline constexpr float kShieldRoll = enemyweapons::kShieldRollDefault;    // enemy_weapons.txt shield_roll
inline constexpr float kShieldPitch = enemyweapons::kShieldPitchDefault;  // enemy_weapons.txt shield_pitch

// A direction given in the hand joint's space of `side`, in that hand's grip frame (unit).
inline bool JointToGrip(int side, const float joint[3], float out[3]) {
    float cal[16];
    if (!weapon::Calibration(side, cal)) {
        return false;
    }
    float n = 0.0f;
    for (int k = 0; k < 3; ++k) {
        out[k] = cal[4 * k] * joint[0] + cal[4 * k + 1] * joint[1] + cal[4 * k + 2] * joint[2];
        n += out[k] * out[k];
    }
    n = std::sqrt(n);
    if (!(n > 1e-4f)) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        out[k] /= n;
    }
    return true;
}

// The hand's fingers' way and thumb in its joint's space (the controller's -Y and -Z,
// NativeArms.h TargetFromGrip).
inline void HandAxesInJoint(int side, float fingers[3], float thumb[3]) {
    fingers[0] = side == 0 ? 1.0f : -1.0f;
    fingers[1] = fingers[2] = 0.0f;
    thumb[0] = thumb[1] = 0.0f;
    thumb[2] = side == 0 ? -1.0f : 1.0f;
}

// The fingers' way (the forearm's, elbow to hand, unit) in the grip frame of the hand `side`.
inline bool ForearmInGrip(int side, float out[3]) {
    float fingers[3], thumb[3];
    HandAxesInJoint(side, fingers, thumb);
    return JointToGrip(side, fingers, out);
}

// The thumb's way (the controller's handle, little finger to thumb) in the grip frame of `side`.
inline bool ThumbInGrip(int side, float out[3]) {
    float fingers[3], thumb[3];
    HandAxesInJoint(side, fingers, thumb);
    return JointToGrip(side, thumb, out);
}

// The hand's left-right axis for the forward tip (the thumb crossed with the fingers), unit, in
// the grip frame of the hand `side`: a turn round it takes the thumb's way to the fingers'.
inline bool TipAxisInGrip(int side, float out[3]) {
    float fingers[3], thumb[3];
    HandAxesInJoint(side, fingers, thumb);
    const float axis[3] = {thumb[1] * fingers[2] - thumb[2] * fingers[1], thumb[2] * fingers[0] - thumb[0] * fingers[2],
                           thumb[0] * fingers[1] - thumb[1] * fingers[0]};
    return JointToGrip(side, axis, out);
}

// `in` (a frame: rows X, Y, Z and its place) turned `deg` round the unit `axis` through its own
// place (the right-hand rule): its place kept.
inline void TurnAbout(const float axis[3], float deg, const float in[16], float out[16]) {
    std::memcpy(out, in, 16 * sizeof(float));
    if (!std::isfinite(deg) || deg == 0.0f) {
        return;
    }
    const float a = deg * 0.0174532925f, c = std::cos(a), s = std::sin(a), t = 1.0f - c;
    const float x = axis[0], y = axis[1], z = axis[2];
    const float r[3][3] = {{t * x * x + c, t * x * y - s * z, t * x * z + s * y},
                           {t * x * y + s * z, t * y * y + c, t * y * z - s * x},
                           {t * x * z - s * y, t * y * z + s * x, t * z * z + c}};
    for (int row = 0; row < 3; ++row) {
        for (int i = 0; i < 3; ++i) {
            out[4 * row + i] = r[i][0] * in[4 * row] + r[i][1] * in[4 * row + 1] + r[i][2] * in[4 * row + 2];
        }
    }
}

// The solved hold (above) in the grip frame of the hand `side`: its axes from that hand's thumb
// and fingers, its place `made`'s (the grip pose's: the handle at the fingers' middle).
inline bool ShieldHoldInGrip(int side, const float made[16], float out[16]) {
    float fingers[3], thumb[3];
    HandAxesInJoint(side, fingers, thumb);
    const float z[3] = {-thumb[0], -thumb[1], -thumb[2]};        // the long axis: the thumb's line
    const float y[3] = {-fingers[0], -fingers[1], -fingers[2]};  // the inner side: toward the player
    const float x[3] = {y[1] * z[2] - y[2] * z[1], y[2] * z[0] - y[0] * z[2], y[0] * z[1] - y[1] * z[0]};
    std::memcpy(out, made, 16 * sizeof(float));
    return JointToGrip(side, x, out) && JointToGrip(side, y, out + 4) && JointToGrip(side, z, out + 8);
}

// Each hand's grip pose of a shield: the solved hold, rolled `rightDeg` / `leftDeg` round that
// hand's fingers' way, then tipped forward `rightPitch` / `leftPitch` (the live trims). Nothing
// for a weapon that is not a shield; the def's own pose kept for a hand whose axes are not known.
inline void HoldShield(Foreign& f, float rightDeg, float leftDeg, float rightPitch = 0.0f, float leftPitch = 0.0f,
                       float rightSpin = 0.0f, float leftSpin = 0.0f, float rightFace = 0.0f, float leftFace = 0.0f,
                       float rightLong = 0.0f, float leftLong = 0.0f) {
    if (!f.ok || !f.shield) {
        return;
    }
    f.rolled = true;
    for (int side = 0; side < 2; ++side) {
        const float deg = side == 0 ? leftDeg : rightDeg;
        const float pitch = side == 0 ? leftPitch : rightPitch;
        const float spin = SpinsRound(f.type) ? (side == 0 ? leftSpin : rightSpin) : 0.0f;
        float forearm[3], tip[3], base[16], spun[16], rolled[16];
        f.rollDeg[side] = deg;
        f.pitchDeg[side] = pitch;
        f.spinDeg[side] = spin;
        if (!ForearmInGrip(side, forearm) || !TipAxisInGrip(side, tip) ||
            !ShieldHoldInGrip(side, f.def.grips[0].pose, base)) {
            f.rollDeg[side] = f.pitchDeg[side] = f.spinDeg[side] = 0.0f;
            std::memcpy(f.sidePose[side], f.def.grips[0].pose, sizeof(f.sidePose[side]));
            continue;
        }
        // The spin: round its outer face's way (its -Y, ahead), clockwise as the player sees it.
        const float ahead[3] = {-base[4], -base[5], -base[6]};
        TurnAbout(ahead, spin, base, spun);
        TurnAbout(forearm, deg, spun, rolled);
        float tipped[16];
        TurnAbout(tip, pitch, rolled, tipped);
        // The owner's last turns, in the shield's own frame as it now sits (2026-12-16 ~15:00):
        // round its face's normal (its Y), then round its long axis (its Z).
        const float face = side == 0 ? leftFace : rightFace;
        const float along = side == 0 ? leftLong : rightLong;
        const float normal[3] = {tipped[4], tipped[5], tipped[6]};
        float faced[16];
        TurnAbout(normal, face, tipped, faced);
        const float longAxis[3] = {faced[8], faced[9], faced[10]};
        TurnAbout(longAxis, along, faced, f.sidePose[side]);
    }
}

// The def as held in the hand `side`: a held shield gets that hand's pose (both grips: one is
// allowed). Everything else as it was made.
inline void ForSide(Foreign& f, int side) {
    if (!f.rolled) {
        return;
    }
    const float* pose = f.sidePose[side == 0 ? 0 : 1];
    std::memcpy(f.def.grips[0].pose, pose, 16 * sizeof(float));
    std::memcpy(f.def.grips[1].pose, pose, 16 * sizeof(float));
}

// The shield's held frame in the hand `side`, for the take's log line: its long axis (Z) against
// the thumb's line (the controller's handle; 1 or -1: along it) and the fingers' way, and its
// outer face (-Y) against the fingers' way (1: it looks ahead).
inline int DescribeShieldHold(const Foreign& f, int side, char* out, size_t size) {
    float forearm[3] = {NAN, NAN, NAN}, thumb[3] = {NAN, NAN, NAN};
    const bool known = ForearmInGrip(side, forearm) && ThumbInGrip(side, thumb);
    const int h = side == 0 ? 0 : 1;
    const float* p = f.rolled ? f.sidePose[h] : f.def.grips[0].pose;
    const auto dot = [](const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    return std::snprintf(out, size,
                         "shield hold (%s hand): the solved hold (long axis along the controller's handle, "
                         "the outer face ahead), spun %.0f deg round its face (clockwise; the round shield's "
                         "cutout), trims: rolled %.0f deg round the fingers' way, tipped %.0f "
                         "deg forward; in the grip frame its long axis Z (%.2f %.2f %.2f), its inner side Y "
                         "(%.2f %.2f %.2f)%s; the long axis along the thumb %.2f and the fingers %.2f, the "
                         "outer face along the fingers %.2f",
                         side == 0 ? "left" : "right", static_cast<double>(f.rolled ? f.spinDeg[h] : 0.0f),
                         static_cast<double>(f.rolled ? f.rollDeg[h] : 0.0f),
                         static_cast<double>(f.rolled ? f.pitchDeg[h] : 0.0f), p[8], p[9], p[10], p[4], p[5],
                         p[6], known ? "" : " (the hand's axes not known)", known ? dot(p + 8, thumb) : NAN,
                         known ? dot(p + 8, forearm) : NAN, known ? -dot(p + 4, forearm) : NAN);
}

// The def from the game's type and box (`low`, `high` along its Z), and enemy_weapons.txt's
// `turn`, `slide` and `damage` (0: its class's). `holdAt`: where the fingers' middle is along its
// Z (the take's anchor, Weapon.h PickAnchor); NAN: `slide`, its authored place (the origin, where
// an enemy's fist holds it, moved by `slide`).
// `headLow` (P1b, enemy_weapons.txt `pole_head low`): a pole's head at its box's low end; then
// `holdAt` is along the def's Z (FlipAlong of the game's).
inline Foreign Make(int32_t type, float low, float high, float turnDeg = 0.0f, float slide = 0.0f,
                    float damage = 0.0f, float holdAt = NAN, bool headLow = false) {
    Foreign f;
    f.type = type;
    f.low = low;
    f.high = high;
    if (!Takeable(type)) {
        f.why = "not a class the weapon system takes (swords, daggers, torches, poles, heavies and shields)";
        return f;
    }
    if (IsShield(type)) {
        return MakeShield(f, *ClassOf(type), turnDeg);
    }
    if (IsLong(type)) {
        if (headLow) {
            f.flipped = true;
            f.low = -high;
            f.high = -low;
        }
        return MakePole(f, *ClassOf(type), turnDeg, slide, damage, holdAt);
    }
    if (BladeLow(low, high)) {
        // Its blade down from the fist: the def turned round (its +Z from the pommel to the tip).
        f.flipped = true;
        f.low = -high;
        f.high = -low;
        low = f.low;
        high = f.high;
    }
    const float lowBox[4] = {0.0f, 0.0f, low, 1.0f}, highBox[4] = {0.0f, 0.0f, high, 1.0f};
    const float length = enemyweapons::BoxLength(lowBox, highBox);
    if (!std::isfinite(length) || !(high > kGuardAbove + 10.0f)) {
        f.why = "its box is not a sword's";
        return f;
    }
    const ClassSpec& c = *ClassOf(type, length);
    f.damage = std::isfinite(damage) && damage > 0.0f ? damage : c.damage;
    f.blunt = c.blunt;  // the torch: every hit a blow
    const float authored = std::isfinite(slide) ? std::fmax(-20.0f, std::fmin(20.0f, slide)) : 0.0f;
    const float h = std::isfinite(holdAt) ? std::fmax(-35.0f, std::fmin(c.guardAbove, holdAt)) : authored;

    heldblade::Spec s = heldblade::Katana(0.0f);  // its radii; the rest below
    s.pommel = low < kPommelLeast ? std::fmax(kPommelMost, low) : c.pommelDefault;
    s.hand = h;
    s.guard = c.guardAbove;
    s.tip = high;
    s.mass = c.mass;
    s.balance = s.guard + 0.1f * (s.tip - s.guard);
    s.curved = false;
    s.swingFrom = std::fmax(s.hand + 3.0f, s.guard - 4.0f);
    s.swingTo = s.tip;
    s.slide = 0.0f;

    weapon::WeaponDef& d = f.def;
    d.name = c.name;
    d.spec = s;
    d.cls = c.cls ? *c.cls : kForeignClass;
    GripPoseOf(false, turnDeg, h, d.grips[0].pose);
    GripPoseOf(true, turnDeg, h, d.grips[1].pose);
    for (weapon::GripPose& g : d.grips) {
        g.snapCos = c.snapCos;
        g.allowed = true;  // both grips, as the katana's
    }
    d.defaultGrip = c.defaultGrip;
    d.handle = weapon::HandleSpan{s.pommel, s.guard};
    d.slides = false;
    d.meetReach = c.meetReach;
    d.throwScale = c.throwScale;
    // Two-handed (the katana, the elite sword, the greatsword): the other hand on its handle
    // steers it too, as on a pole (CameraProbe.cpp PoleTwoHand, TwoHand.h BothPalmsFrame).
    d.steersWithBoth = c.twoHand;
    // Its collision layer (CollisionLayer.h): a blade (the guard to the tip), of its row's stuff.
    d.collision.build = collisionlayer::Build::Blade;
    d.collision.material = c.material;
    d.collision.haft = c.grip;
    // Its grab anchor (Weapon.h): its handle, its authored place (not the take's) for a pull.
    d.spec.hand = authored;
    weapon::DefaultAnchors(d, "handle");
    d.spec.hand = h;
    f.ok = true;
    return f;
}

// --- The grip at a take (2026-12-15) -----------------------------------------------------------
// The owner: "big brute swords are grabbed upside down when they should be in forward grip.
// Reverse grip should be an option." The log (07:53:23): `pull: the right grip takes enemy weapon
// 45627FF1E00 (type 49, elite sword, 141 cm): reverse grip (the hand never met the handle: its
// last grip, along -0.96; its last grip reverse, this hand's last blade grip)`: the right hand had
// just held the tanto (reverse, its default), so the pulled sword came reverse, and every later
// take of it kept that (`this weapon's own`). Its axes were right (its blade along +Z, as a
// saber's). Now the grip a take falls back on is enemy_weapons.txt's `grip` (forward by default:
// the forward grip pose, its +Z the grip's, the blade up from the thumb's side), never another
// blade's; `grip auto` is the old rule (LastGripFor). This weapon's own last grip (a take of it)
// still holds (the force pull keeps the last grip), and a hand that meets its handle clearly one
// way still snaps to that grip (DecideGrip: the grip snap, reverse on request).
struct TakeGrip {
    weapon::Grip grip = weapon::Grip::Forward;
    weapon::GripWhy why = weapon::GripWhy::Unknown;
    weapon::Grip last = weapon::Grip::Forward;  // what it fell back on
    const char* lastFrom = "";                  // and why, for the log
};
inline TakeGrip ChooseGrip(const weapon::WeaponDef& d, enemyweapons::GripDefault mode, float along, bool met,
                           bool weaponTaken, weapon::Grip weaponLast, bool handKnown, weapon::Grip handLast) {
    using weapon::Grip;
    TakeGrip t;
    if (mode == enemyweapons::GripDefault::Auto) {
        t.last = weapon::LastGripFor(weaponTaken, weaponLast, handKnown, handLast, d.defaultGrip);
        t.lastFrom = weaponTaken ? "this weapon's own (grip auto)"
                     : handKnown ? "this hand's last blade grip (grip auto)"
                                 : "its class's default (grip auto)";
    } else {
        const Grip base = mode == enemyweapons::GripDefault::Reverse && d.grips[1].allowed ? Grip::Reverse
                                                                                          : Grip::Forward;
        t.last = weaponTaken ? weaponLast : base;
        t.lastFrom = weaponTaken ? "this weapon's own, from a take of it"
                     : base == Grip::Reverse ? "enemy_weapons.txt grip reverse"
                                             : "the forward grip (enemy_weapons.txt grip forward)";
    }
    t.grip = weapon::DecideGrip(d, along, met, t.last, &t.why);
    return t;
}

// Its class and traits, for the take's line: "an enemy's greatsword: two-hand, blade 100 cm, ...".
inline int DescribeTraits(const Foreign& f, char* out, size_t size) {
    if (!f.ok) {
        return std::snprintf(out, size, "not taken (%s)", f.why);
    }
    const weapon::WeaponDef& d = f.def;
    const float blade = d.spec.tip - d.spec.guard;
    return std::snprintf(out, size,
                         "class %s: %s, %s%s%s, mass x%.2f, damage x%.2f, blade %.0f cm, handle %.0f..%.0f cm "
                         "(the hand at %.1f), blade along +Z%s, grips %s; collision layer %s, %s on %s",
                         d.cls.name, d.steersWithBoth ? "TWO-HAND (both hands steer it)" : "one-hand",
                         f.shield ? "shield" : f.heavy ? "heavy" : f.pole ? "pole" : "sword",
                         f.blunt ? ", blunt" : "",
                         !f.flipped ? "" : f.pole ? ", head at its low end (pole_head low)"
                                                  : ", blade at its low end (turned round)",
                         d.spec.mass, f.damage, blade, d.handle.from, d.handle.to, d.spec.hand,
                         f.flipped ? " of the def (the game's -Z)" : " from the fist (the game's own axis)",
                         d.grips[0].allowed && d.grips[1].allowed ? "forward and reverse"
                         : d.grips[1].allowed                    ? "reverse only"
                                                                 : "forward only",
                         collisionlayer::BuildName(d.collision.build), collisionlayer::MaterialName(d.collision.material),
                         collisionlayer::MaterialName(d.collision.haft));
}

// The places along it that real hits and blocks follow (swing::kPoints, the tip last), on its Z.
// A pole's (P1b, the owner: "they should meet enemies, hits along the shaft and head"): the
// first kHaftPoints along the haft from its butt (a butt or haft strike, a block anywhere on
// it), the rest in its head, close together (the head's cut and the point's thrust).
inline constexpr int kHaftPoints = 5;
inline constexpr float kButtPoint = 5.0f;  // cm in from the butt end
inline float SwingZ(const Foreign& f, int i) {
    if (!f.pole || !std::isfinite(f.def.headFrom)) {
        return heldblade::SwingZ(f.def.spec, i);
    }
    const heldblade::Spec& s = f.def.spec;
    const float from = s.pommel + kButtPoint, head = f.def.headFrom, tip = s.tip;
    if (i < kHaftPoints) {
        return from + (head - from) * static_cast<float>(i) / static_cast<float>(kHaftPoints);
    }
    const int headPoints = swing::kPoints - kHaftPoints;
    return head + (tip - head) * static_cast<float>(i - kHaftPoints) / static_cast<float>(headPoints - 1);
}

// --- Where a real hit lands on it (P1: the hit zones) ---------------------------------------------
// A sword is one blade: every point its share. A pole (research 2.1): the HEAD (its swing points
// from where its head begins, `def.headFrom`, to the tip) cuts with its class's share; a THRUST
// (Swing.h's stroke) that lands with the head is the point's share; anything behind the head is
// the HAFT, a blunt shove at kHaftShare, never a cut (no blood: the caller's).
enum class Zone : uint8_t { Blade, Head, Point, Haft };
inline const char* ZoneName(Zone z) {
    switch (z) {
        case Zone::Blade: return "the blade";
        case Zone::Head: return "the head";
        case Zone::Point: return "the point";
        case Zone::Haft: return "the haft";
    }
    return "?";
}
inline Zone ZoneOf(const Foreign& f, int point, bool thrust) {
    if (!f.pole) {
        return Zone::Blade;
    }
    const int i = point < 0 ? 0 : point >= swing::kPoints ? swing::kPoints - 1 : point;
    const bool head = std::isfinite(f.def.headFrom) && SwingZ(f, i) >= f.def.headFrom - 0.5f;
    return !head ? Zone::Haft : thrust ? Zone::Point : Zone::Head;
}
inline float ShareOf(const Foreign& f, Zone z) {
    switch (z) {
        case Zone::Point: return f.thrust;
        case Zone::Haft: return f.haft;
        default: return f.damage;
    }
}

// Its share of the katana's hit at each swing point, for a cut and for a thrust (RealHit.h
// BladeShares): what the real hit multiplies by, `point` the swing point it landed with.
struct Shares {
    bool on = false;
    float cut[swing::kPoints] = {};
    float thrust[swing::kPoints] = {};
    bool blunt[swing::kPoints] = {};  // the haft: no cut, no blood
    bool blow = false;                // no edge anywhere (the mace): every hit a blunt blow
};
inline Shares SharesOf(const Foreign& f) {
    Shares s;
    if (!f.ok) {
        return s;
    }
    s.on = f.pole || f.blunt;  // a pole's zones, or a blunt sword's (the torch) blows
    for (int i = 0; i < swing::kPoints; ++i) {
        const Zone cut = ZoneOf(f, i, false), thrust = ZoneOf(f, i, true);
        s.cut[i] = ShareOf(f, cut);
        s.thrust[i] = ShareOf(f, thrust);
        s.blunt[i] = cut == Zone::Haft || f.blunt;
    }
    s.blow = f.blunt;
    return s;
}

// Where the highlight lights a loose one along its Z (`out` from, to): a sword round its handle
// and guard, as the katana's (its origin is the enemy's fist); a pole along its haft.
inline void LitRange(int32_t type, float low, float high, float out[2], bool headLow = false) {
    if (IsShield(type) && std::isfinite(low) && std::isfinite(high) && high > low) {
        out[0] = low;  // a shield all over
        out[1] = high;
        return;
    }
    if (IsLong(type) && std::isfinite(low) && std::isfinite(high) && high > low) {
        out[0] = headLow ? low : low + kButtRoom;  // the game's Z: the butt end left unlit
        out[1] = headLow ? high - kButtRoom : high;
        return;
    }
    if (BladeLow(low, high)) {
        out[0] = -(kGuardAbove + 4.0f);  // its handle above the fist (the game's Z), the blade below
        out[1] = std::fmin(high, -kPommelMost);
        return;
    }
    out[0] = std::fmax(low, kPommelMost);
    out[1] = kGuardAbove + 4.0f;
}

// --- P1b: which end is the head, and the collision layer -------------------------------------
// The def's frame from the game's object frame, or back (the same turn): half round its X, so
// its Y and Z rows change sign. Only for a `flipped` pole; else a copy.
inline void FlipFrame(bool flipped, const float in[16], float out[16]) {
    float m[16];
    for (int i = 0; i < 16; ++i) {
        m[i] = in[i];
    }
    if (flipped) {
        for (int k = 4; k < 12; ++k) {
            m[k] = -m[k];
        }
    }
    for (int i = 0; i < 16; ++i) {
        out[i] = m[i];
    }
}
// A point in the game's object frame into the def's (or back).
inline void FlipPoint(bool flipped, const float in[3], float out[3]) {
    out[0] = in[0];
    out[1] = flipped ? -in[1] : in[1];
    out[2] = flipped ? -in[2] : in[2];
}

// The spec of a taken enemy weapon as it is held: in hand `side` (0 the left, 1 the right) and
// grip `grip`. A def's spec is built from the katana's (the right hand, forward), whichever hand
// took it; the body stop frees the holding hand's forearm and palm (and a reverse blade's or a
// shield's upper arm) by this side (WeaponCollide.h ArmStopsFor).
inline heldblade::Spec HeldSpec(const heldblade::Spec& spec, int side, weapon::Grip grip) {
    return heldblade::InHand(spec, side, grip);
}

// Its shape for the stop at Jin's body (SwordBody.h): a sword's blade as the katana's; a pole's
// WHOLE length, the butt end too (held at the hip it must not pass through him), the haft thin,
// the head as a blade. The player's own hands and forearms on it are left out by the caller
// (WeaponCollide.h ArmStopsFor). Now its collider's body view (CollisionLayer.h, C1: moved there).
inline swordbody::Shape BodyShapeOf(const Foreign& f) {
    return collisionlayer::BodyView(collisionlayer::ColliderOf(f.def));
}

// A frame moved as a stop's correction moves the player's weapon (BladeTouch.h Place, round
// `pivot`, the player's hand point on it).
inline void Corrected(const bladetouch::Correction& c, const float pivot[3], const float in[16], float out[16]) {
    float m[16];
    for (int i = 0; i < 16; ++i) {
        m[i] = in[i];
    }
    bladetouch::Place(c, pivot, in + 12, m + 12);
    for (int r = 0; r < 3; ++r) {
        bladetouch::PlaceDirection(c, in + r * 4, m + r * 4);
    }
    for (int i = 0; i < 16; ++i) {
        out[i] = m[i];
    }
}

// The rigid change from `before` to `after` (both frames in one space): `after` = Compose(before,
// out), so a frame placed at `before` this image is moved as the stops moved the other. False
// when either is not rigid.
inline bool RigidDelta(const float before[16], const float after[16], float out[16]) {
    if (!nativesword::Rigid(before) || !nativesword::Rigid(after)) {
        return false;
    }
    // before's inverse: its rows' transpose, and the place brought back.
    float inv[16] = {};
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            inv[r * 4 + c] = before[c * 4 + r];
        }
    }
    for (int k = 0; k < 3; ++k) {
        inv[12 + k] = -(before[12] * inv[k] + before[13] * inv[4 + k] + before[14] * inv[8 + k]);
    }
    inv[15] = 1.0f;
    nativedraw::Compose(inv, after, out);
    return nativesword::Rigid(out);
}
// A hand (its wrist point and two ways) moved by that change.
inline void MoveByDelta(const float delta[16], float wrist[3], float fingers[3], float thumb[3]) {
    float w[3];
    nativedraw::ToModel(wrist, delta, w);
    for (int k = 0; k < 3; ++k) {
        wrist[k] = w[k];
    }
    for (float* way : {fingers, thumb}) {
        const float v[3] = {way[0], way[1], way[2]};
        for (int k = 0; k < 3; ++k) {
            way[k] = v[0] * delta[k] + v[1] * delta[4 + k] + v[2] * delta[8 + k];
        }
    }
}

// --- The take ---------------------------------------------------------------------------------
enum class Phase : uint8_t {
    Idle,     // nothing taken
    Asked,    // a hand took it: the game's thread makes it Keyframed
    Coming,   // Keyframed: it glides (a snap or the pull) into the hand
    Held,     // in the hand: its place is written every image
    Letting,  // let go: the game's thread makes it Dynamic with the hand's motion
};

inline const char* PhaseName(Phase p) {
    switch (p) {
        case Phase::Idle: return "none";
        case Phase::Asked: return "asked";
        case Phase::Coming: return "coming";
        case Phase::Held: return "held";
        case Phase::Letting: return "let go";
    }
    return "?";
}

// One hand's weapon (E3): one at a time in it. 2026-12-17: each hand has its own (a shield in the
// left and a saber in the right, ForeignWeaponGame.cpp g_hand), so what one holds never keeps the
// other from taking. The pose's thread asks, arrives and lets go; the game's thread takes,
// releases, refuses and sees it gone. The caller locks.
class Holder {
public:
    Phase phase() const { return phase_; }
    int side() const { return side_; }
    uintptr_t weapon() const { return weapon_; }
    weapon::Grip grip() const { return grip_; }
    float distance() const { return distance_; }
    // The game's object was made Keyframed (and must be made Dynamic again at the end).
    bool touched() const { return touched_; }

    // The hand of `side` holds it or it is coming to it: the hand is busy.
    bool Busy(int side) const {
        return side == side_ && (phase_ == Phase::Asked || phase_ == Phase::Coming || phase_ == Phase::Held);
    }
    bool Holding() const { return phase_ == Phase::Coming || phase_ == Phase::Held; }

    // A take by the hand of `side` from `distance` cm, held `grip`. Only with nothing taken.
    bool Ask(uintptr_t weapon, int side, weapon::Grip grip, float distance) {
        if (phase_ != Phase::Idle || weapon == 0 || side < 0 || side > 1) {
            return false;
        }
        weapon_ = weapon;
        side_ = side;
        grip_ = grip;
        distance_ = distance;
        touched_ = false;
        phase_ = Phase::Asked;
        return true;
    }
    // The game's thread made it Keyframed.
    bool Taken() {
        if (phase_ == Phase::Letting && !touched_) {
            touched_ = true;  // let go before the take was done: undo it at once
            return true;
        }
        if (phase_ != Phase::Asked) {
            return false;
        }
        touched_ = true;
        phase_ = Phase::Coming;
        return true;
    }
    // The game's thread could not take it: nothing of it was changed.
    void Refused() {
        if (phase_ == Phase::Asked || (phase_ == Phase::Letting && !touched_)) {
            Clear();
        }
    }
    // The glide is over.
    bool Arrived() {
        if (phase_ != Phase::Coming) {
            return false;
        }
        phase_ = Phase::Held;
        return true;
    }
    // Let go (the grip, the katana into its hand, Jin's death...). From Asked too: the take is
    // then undone as soon as the game's thread has done it, or never done.
    bool Let() {
        if (phase_ != Phase::Asked && phase_ != Phase::Coming && phase_ != Phase::Held) {
            return false;
        }
        phase_ = Phase::Letting;
        return true;
    }
    // The game's thread made it Dynamic again (or never took it).
    void Released() {
        if (phase_ == Phase::Letting) {
            Clear();
        }
    }
    // Gone (despawned, unreadable): whatever it was doing.
    void Gone() { Clear(); }
    // back_slot.txt (BackSlot.h): put on the back while Held. The game's object
    // stays Keyframed and taken: the slot has it now, and the hand is free.
    bool Slung() {
        if (phase_ != Phase::Held) {
            return false;
        }
        Clear();
        return true;
    }
    // back_slot.txt (2026-12-14): a pole held in two hands whose main hand lets go stays in the
    // other one (the second hand lets go last). Only while Held.
    bool HandOver(int side) {
        if (phase_ != Phase::Held || side < 0 || side > 1 || side == side_) {
            return false;
        }
        side_ = side;
        return true;
    }
    // back_slot.txt: a weapon from the slot (already Keyframed) into the hand of `side`, gliding
    // to it from where it hung. Only with nothing taken.
    bool Resume(uintptr_t weapon, int side, weapon::Grip grip, float distance) {
        if (phase_ != Phase::Idle || weapon == 0 || side < 0 || side > 1) {
            return false;
        }
        weapon_ = weapon;
        side_ = side;
        grip_ = grip;
        distance_ = distance;
        touched_ = true;
        phase_ = Phase::Coming;
        return true;
    }

private:
    void Clear() {
        phase_ = Phase::Idle;
        weapon_ = 0;
        side_ = -1;
        touched_ = false;
    }
    Phase phase_ = Phase::Idle;
    uintptr_t weapon_ = 0;
    int side_ = -1;
    weapon::Grip grip_ = weapon::Grip::Forward;
    float distance_ = 0.0f;
    bool touched_ = false;
};

// --- The rules while it is held ----------------------------------------------------------------
// Why the hand of `side` must let it go now, or null. Hands are exclusive (the katana's and the
// tanto's TantoMayBeTaken / KatanaMayBeTaken pattern): the katana or the tanto coming into its
// hand drops it, as does Jin's death, riding, or the hand's grip going up.
struct HandsNow {
    bool gripHeld[2] = {};
    int katanaHand = -1;  // the katana's hand while it is in a hand, else -1
    int tantoHand = -1;   // the tanto's
    bool dead = false;
    bool riding = false;
};
inline const char* MustLetGo(const HandsNow& h, int side) {
    if (side < 0 || side > 1) {
        return "no hand";
    }
    if (h.dead) {
        return "Jin is dead";
    }
    if (h.riding) {
        return "riding";
    }
    if (h.katanaHand == side) {
        return "the katana came into its hand";
    }
    if (h.tantoHand == side) {
        return "the tanto came into its hand";
    }
    if (!h.gripHeld[side]) {
        return "the grip let go";
    }
    return nullptr;
}

// What the hand of `side` has of a take in `phase` by the hand `holderSide`, for every gate of
// that hand as the katana's: `held` closes the fingers round it and makes the hand hold
// something (the fist gate's "holds nothing" is false: its grip and trigger never make a free
// fist that drops it; Unarmed.h HandHolds.weapon), `coming` is a pull on its way (HandHolds.
// pulled). Either makes the hand busy for the force pull (ForcePull.h HandHolds.weapon).
struct InHand {
    bool held = false;
    bool coming = false;
    bool any() const { return held || coming; }
};
inline InHand InHandOf(Phase phase, int holderSide, int side) {
    InHand h;
    if (side < 0 || side > 1 || side != holderSide) {
        return h;
    }
    h.held = phase == Phase::Held;
    h.coming = phase == Phase::Asked || phase == Phase::Coming;
    return h;
}

// The katana's release rule (NativeDraw.h State::Held: "Only letting go drops it, and never a
// hand that was lost"), for a taken weapon's hand: it is let go only by a release of the grip
// seen while the hand is known, and stays let go until the grip is pressed again. A grip that
// reads up while the hand is lost does not drop it. One per take (`take`): the press that took
// it had the grip down. (Bout 239, 17:41:49.533: the take's own press was a 0.17 s tap among
// refused presses, so it was let go mid-glide, as the katana would be; the hand also counted as
// EMPTY to the fist gate and the fingers, fixed with Busy in CameraProbe.cpp's `holds`.)
//
// And its watchdog (2026-12-17, bout 368: a saber stayed 6 s in an open hand): whatever put it
// there, and whatever release was missed (one while the hand was lost), a known hand whose grip
// has read up for kOpenMs lets go. There is no tap-to-hold: nothing stays in an open hand.
inline constexpr uint64_t kOpenMs = 250;
class GripHold {
public:
    // True while the hand has let go (MustLetGo's "the grip let go"). `now` in ms.
    bool Update(uint32_t take, bool grip, bool handKnown, uint64_t now) {
        if (!started_ || take != take_) {
            started_ = true;
            take_ = take;
            was_ = true;
            letGo_ = false;
            open_ = false;
        }
        const bool released = was_ && !grip;
        letGo_ = (letGo_ || (released && handKnown)) && !grip;
        was_ = grip;
        watchdog_ = false;
        if (grip || !handKnown) {
            open_ = false;
        } else if (!open_) {
            open_ = true;
            openSince_ = now;
        } else if (!letGo_ && now - openSince_ > kOpenMs) {
            letGo_ = watchdog_ = true;
        }
        return letGo_;
    }
    // The last Update let go by the watchdog, not by a release it saw (once, for the log).
    bool watchdog() const { return watchdog_; }

private:
    bool started_ = false;
    uint32_t take_ = 0;
    bool was_ = false;
    bool letGo_ = false;
    bool open_ = false;        // the grip up with the hand known, since openSince_
    uint64_t openSince_ = 0;
    bool watchdog_ = false;
};

// Its blade for real hits and blocks (RealHit.h): the FIRST blade with no other blade in a
// hand, the SECOND with the katana or the tanto in the other one (dual_wield.txt's tracks). With
// an enemy's blade in each hand (2026-12-17) the right one is the first (`side`, `otherBlade`: the
// other hand holds an enemy's too, no shield).
enum class Role : uint8_t { First, Second };
inline Role RoleOf(bool katanaHeld, bool tantoHeld, int side = 1, bool otherBlade = false) {
    return katanaHeld || tantoHeld || (otherBlade && side == 0) ? Role::Second : Role::First;
}

// --- Writing its place -------------------------------------------------------------------------
// The game's +0x150 rows may carry a scale: its rows' lengths, kept at the take, so that what is
// written is the hand's frame at its own scale.
inline bool RowLengths(const float m[16], float out[3]) {
    for (int r = 0; r < 3; ++r) {
        const float l = std::sqrt(m[r * 4] * m[r * 4] + m[r * 4 + 1] * m[r * 4 + 1] + m[r * 4 + 2] * m[r * 4 + 2]);
        if (!std::isfinite(l) || l < 0.5f || l > 2.0f) {
            return false;
        }
        out[r] = l;
    }
    return true;
}
// Its rows made unit (Z kept, X and Y made square to it): a frame the weapon system's maths take.
inline bool Unscaled(const float m[16], float out[16]) {
    float z[3] = {m[8], m[9], m[10]}, x[3] = {m[0], m[1], m[2]};
    const float zl = std::sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
    if (!std::isfinite(zl) || zl < 1e-4f) {
        return false;
    }
    for (float& v : z) v /= zl;
    const float along = x[0] * z[0] + x[1] * z[1] + x[2] * z[2];
    for (int k = 0; k < 3; ++k) x[k] -= z[k] * along;
    const float xl = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
    if (!std::isfinite(xl) || xl < 1e-4f) {
        return false;
    }
    for (float& v : x) v /= xl;
    const float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
    for (int k = 0; k < 3; ++k) {
        out[k] = x[k];
        out[4 + k] = y[k];
        out[8 + k] = z[k];
        out[12 + k] = m[12 + k];
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
    return std::isfinite(out[12]) && std::isfinite(out[13]) && std::isfinite(out[14]);
}
// The matrix to write at +0x150: the frame's rows at the kept lengths, its last column as the
// game's (`was`).
inline void Scaled(const float frame[16], const float lengths[3], const float was[16], float out[16]) {
    for (int r = 0; r < 3; ++r) {
        for (int k = 0; k < 3; ++k) {
            out[r * 4 + k] = frame[r * 4 + k] * lengths[r];
        }
        out[r * 4 + 3] = was[r * 4 + 3];
    }
    for (int k = 0; k < 3; ++k) {
        out[12 + k] = frame[12 + k];
    }
    out[15] = was[15];
}

// How the game's local quaternion (+0x110, x y z w) is read against its rows: +1 as
// nativedraw::ToQuaternion has it, -1 its conjugate, 0 neither (then +0x110 is not written).
inline int QuaternionWay(const float game[4], const float rows[16]) {
    float q[4];
    nativedraw::ToQuaternion(rows, q);
    const float gl = std::sqrt(game[0] * game[0] + game[1] * game[1] + game[2] * game[2] + game[3] * game[3]);
    const float ql = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!std::isfinite(gl) || !std::isfinite(ql) || gl < 0.5f || ql < 0.5f) {
        return 0;
    }
    const float same = std::fabs((game[0] * q[0] + game[1] * q[1] + game[2] * q[2] + game[3] * q[3]) / (gl * ql));
    const float conj = std::fabs((-game[0] * q[0] - game[1] * q[1] - game[2] * q[2] + game[3] * q[3]) / (gl * ql));
    if (same > 0.999f && same >= conj) {
        return 1;
    }
    if (conj > 0.999f) {
        return -1;
    }
    return 0;
}
inline void QuaternionFor(int way, const float rows[16], float out[4]) {
    nativedraw::ToQuaternion(rows, out);
    const float l = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2] + out[3] * out[3]);
    for (int k = 0; k < 4; ++k) {
        out[k] = l > 0.0f ? out[k] / l : (k == 3 ? 1.0f : 0.0f);
    }
    if (way < 0) {
        out[0] = -out[0];
        out[1] = -out[1];
        out[2] = -out[2];
    }
}

// Whether the game's object follows what is written (bout 240): each image the game's thread
// writes the place and calls TransformChanged. `Wrote` gets, just after that, how far the
// game's own +0x150 is from the place written and whether its transform number moved; `Kept`
// gets, before the next write, how far +0x150 is from the last place written (something else
// moved it between: the physics, an attachment). It follows when every write was taken (the
// number moved, +0x150 within kFollowCm) and nothing moved it between.
inline constexpr float kFollowCm = 1.0f;
struct Follow {
    unsigned writes = 0;
    unsigned stamped = 0;    // the transform number moved
    unsigned landed = 0;     // +0x150 within kFollowCm just after
    float worstAfter = 0.0f;  // cm, just after a write
    float worstBetween = 0.0f;  // cm, before the next write
    void Clear() { *this = Follow(); }
    void Wrote(float distance, bool stampMoved) {
        ++writes;
        stamped += stampMoved ? 1u : 0u;
        const bool ok = std::isfinite(distance) && distance <= kFollowCm;
        landed += ok ? 1u : 0u;
        worstAfter = std::isfinite(distance) ? std::fmax(worstAfter, distance) : 1.0e9f;
    }
    void Kept(float distance) {
        worstBetween = std::isfinite(distance) ? std::fmax(worstBetween, distance) : 1.0e9f;
    }
    bool Follows() const {
        return writes > 0 && stamped == writes && landed == writes && worstBetween <= kFollowCm;
    }
    // A word for the log.
    const char* Verdict() const {
        if (writes == 0) return "nothing written yet";
        if (stamped < writes) return "the game did NOT take every write (its transform number stayed)";
        if (landed < writes) return "its +0x150 did NOT come to the place written";
        if (worstBetween > kFollowCm) return "something moved it between the writes";
        return "it follows the hand";
    }
};

inline float Distance3(const float a[3], const float b[3]) {
    const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// The hand's pull: how long it takes from `distance` cm (the snap within ForcePull.h kNear,
// else the katana's pull law at `speed` cm/s, as Tanto.h PullSeconds).
inline float ComeSeconds(float distance, float speed) {
    if (std::isfinite(distance) && distance <= weapon::kNear) {
        return weapon::SnapSeconds(distance);
    }
    const float v = std::isfinite(speed) && speed >= 20.0f ? speed : 290.0f;
    const float d = std::isfinite(distance) ? std::fmax(68.0f, std::fmin(170.0f, distance)) : 68.0f;
    return d / v;
}

}  // namespace tsv::foreignweapon
