#pragma once

#include <cstdint>
#include <string>

#include "game/EnemyWeaponProbe.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// enemy_weapons.txt (EnemyWeaponProbe.h; captures/ENEMY-WEAPONS-RESEARCH-2026-12-07.md, E0/P2):
// the game's side. It only reads the game.
namespace tsv::enemyweapons {

void Install(uintptr_t base);
void Remove();
// From the control thread: enemy_weapons.txt's state and text (a change is logged).
void SetFile(bool exists, const std::string& text);
Switch Current();
// The camera update (the game's thread): deaths near Jin, their weapons followed.
void Step(uintptr_t jin);

// Any thread, for the force pull (`pull`): the loose enemy weapon whose handle segment is nearest
// `wrist` (world cm). Its handle segment's ends (the origin -10 to +10 cm along its blade), the
// weapon, its type and class. False when none is loose (or `pull` is off).
struct Loose {
    uintptr_t weapon = 0;
    int32_t type = -1;
    Class cls = Class::Other;
    float from[3] = {}, to[3] = {};
    float frame[16] = {};          // its world matrix (+0x150) as last read
    float low = 0.0f, high = 0.0f;  // its box along its blade (cm)
};
bool NearestLoose(const float wrist[3], Loose* out);
// Any thread: every loose one (`pull` or `take`), nearest `wrist` first, at most `most`.
int AllLoose(const float wrist[3], Loose* out, int most);
// The same, and when the list was last made (GetTickCount64; 0 never): the collision layer's
// lying registry (CollisionLayer.h C3) drops a list older than 100 ms.
int AllLoose(const float wrist[3], Loose* out, int most, uint64_t* tick);
// Any thread (gear.txt, GearLook.h): every followed weapon of the dead, loose or still in a dead
// hand, taken or not (a taken one is listed with `taken`), as of the last camera update. One
// no longer listed is gone (despawned) or no longer followed (Jin went far). `place` its handle.
struct FollowedBlade {
    uintptr_t weapon = 0;
    uintptr_t owner = 0;
    int32_t type = -1;
    Class cls = Class::Other;
    bool loose = false;
    bool taken = false;
    float place[3] = {};
};
int AllFollowed(FollowedBlade* out, int most);
// Any thread (ForeignWeapon, E3): `weapon` is in Jin's hand or on its way there (true), or not
// any more (false). A taken one is never published as loose, and its life is not followed
// while it is taken.
void SetTaken(uintptr_t weapon, bool taken);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::enemyweapons
