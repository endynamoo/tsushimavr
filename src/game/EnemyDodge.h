#pragma once

// Enemy evades, as their own class (owner, bout 76: "movement should live in a locomotion
// class"). The game lets an enemy evade a swing only while he is already in an exchange with
// the attacker (his combat state 0, 1 or 2, the attacker his opponent, +0xB20A40) and his
// evade cooldown (+0xB114F0) is over; it answers with reaction 4 or 5, stores it on him
// (+0x564 the time, +0x56C which, +0x550 the attacker's place, +0x568 his heading) and
// plays it (+0xB0BEF0). A VR swing at an idle enemy is always "no". With enemy_dodge.txt,
// a VR swing asks the game first and, when it says no, evades anyway by a chance, the way
// the game stores one, with a cooldown of our own per enemy.

#include <cstdint>

namespace tsv::enemydodge {

// base: the game's image. If any of the game's code is not as expected, nothing is forced.
void Install(uintptr_t base);
// enemy_dodge.txt: "<chance 0..1> <cooldown ms> <reaction 4 or 5>"; no file: off.
void Set(bool on, float chance, int cooldownMs, int reaction);
bool On();
// Jin's VR swing starts at this enemy (foe: the person; holder: his combat component).
// kind: the game's attack kind (0 one hand, 3 two hands). True if he evades.
bool OnSwing(uintptr_t foe, uintptr_t holder, uintptr_t jin, int kind);

}  // namespace tsv::enemydodge
