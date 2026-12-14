#pragma once

#include <cmath>
#include <cstdint>

#include "game/EnemyWeaponProbeGame.h"
#include "game/ForeignWeapon.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// enemy_weapons.txt `take` (ForeignWeapon.h, E3): the game's side. The pose's thread asks for a
// take, gives the weapon's place each image and lets it go; the camera update (the game's
// thread) makes it Keyframed at the take and Dynamic at the release, writes the place each image
// through the game's TransformChanged (bout 240) and sees it despawn.
namespace tsv::foreignweapon {

void Install(uintptr_t base);
void Remove();
// The game's code is as expected (SetMotionKind found): a take may be asked.
bool Ready();

// --- The pose's thread --------------------------------------------------------------------------
// The hand of `side` holds a taken weapon, or it is coming to it.
bool Busy(int side);
// A take of `l` by the hand of `side`, from `distance` cm, held `grip`, as enemy_weapons.txt
// has it (`turn`, `slide`, `damage`). False (and logged) when it cannot be.
// `holdAt`: the fingers' middle along its Z, from the take's grab anchor (Weapon.h PickAnchor);
// NAN: its authored place.
bool AskTake(int side, const enemyweapons::Loose& l, float distance, weapon::Grip grip,
             const enemyweapons::Switch& sw, float holdAt = NAN);

// What is taken now, for the pose.
struct Now {
    Phase phase = Phase::Idle;
    int side = -1;
    uintptr_t weapon = 0;
    weapon::Grip grip = weapon::Grip::Forward;
    float distance = 0.0f;
    Foreign foreign;
    float from[16] = {};   // where it was when it was taken (the world's, unit rows)
    uint32_t take = 0;     // a new number for each take
    bool open = false;     // back_slot.txt: swapped out of the slot into an open hand (GripHold)
    // back_slot.txt: handed over to the second hand on a pole (HandOver): held where that hand
    // closed on it, `local` the weapon's frame in that hand's joint (model = local, then the hand).
    bool handLocal = false;
    float local[16] = {};
};
bool NowTaken(Now* out);
// The glide is over: it is in the hand.
void Arrived(uint32_t take);
// Its place this image (the world's, unit rows): kept, and written to the game's object by the
// camera update (the game's thread; the game's own calls are not made from the pose's).
void Place(uint32_t take, const float world[16]);
// The hand is not known this image (the game has the arm, tracking lost): the last place is
// kept and written again, so the hold does not time out while the pose runs.
void Keep(uint32_t take);
// Let go with the hand's launch (cm/s and rad/s, the world's; null: none), and why.
void Let(uint32_t take, const float velocity[3], const float spin[3], const char* why);

// --- The back slot (back_slot.txt, BackSlot.h; the pose's thread) ---------------------------------
// The held one (Held, take `take`) into the slot: it stays Keyframed and taken (never "dropped",
// so the game's cleanup keeps it). A full slot swaps: the old one comes into the same hand,
// gliding from where it hung (`swapped` true), or is dropped when that cannot be. False when
// nothing was slung (not held, another take).
bool Sling(uint32_t take, bool forearm, bool* swapped);
// The slot's one into the hand of `side` (nothing else taken), held as it was when slung.
bool Unsling(int side);
// What the slot holds now.
struct SlungNow {
    uintptr_t weapon = 0;
    Foreign foreign;
    bool forearm = false;   // a shield on the left forearm
    weapon::Grip grip = weapon::Grip::Forward;  // its grip when it was slung
};
bool Slung(SlungNow* out);
// Its place this image (the world's, the def's frame, unit rows): written by the camera update.
// Not given (a menu, a load): it stays where it was last written.
void PlaceSlung(const float world[16]);
// Let it fall (Dynamic, no launch), and why.
void DropSlung(const char* why);
// A pole's main hand let go while the other still holds its haft: the other hand keeps it, held
// where it is (`local`: the weapon's frame in that hand's joint). A new take number.
bool HandOver(uint32_t take, int side, const float local[16]);

// --- The camera update (the game's thread) --------------------------------------------------------
void Step(uintptr_t jin);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::foreignweapon
