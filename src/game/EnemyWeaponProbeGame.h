#pragma once

#include <cstdint>
#include <string>

#include "game/EnemyWeaponProbe.h"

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
};
bool NearestLoose(const float wrist[3], Loose* out);

}  // namespace tsv::enemyweapons
