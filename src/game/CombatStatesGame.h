#pragma once

#include <cstdint>

// CombatStates.h, the game's side: what raised each guard, enemy or samurai, for the log (`states:`
// lines; docs/COMBAT-STATES.md). It watches and logs; it never changes a guard. The notes may come
// from any thread; Watch runs on the camera update.
namespace tsv::combatstates {

void NoteTold(uintptr_t person, uint32_t swing);  // the game was told a swing at him, or the mod answered it
void NoteMet(uintptr_t person);                   // the player's blade met him (a hit, a guard, a parry)
void NoteHurt(uintptr_t person);                  // that blow landed on him
void NoteAttackEnded(uintptr_t person);           // event 0x99 told him the samurai's attack ended
void NoteReaction(uintptr_t person, int code, const char* what);  // the mod started a reaction of his
void NoteSamuraiGuard(const char* what);          // the mod asks for the samurai's guard

inline constexpr float kNearCm = 700.0f;  // how far from the samurai an enemy is watched

// An enemy near, as the caller checked him (alive, a person, no ally).
struct Near {
    uintptr_t person = 0;
    float tipCm = 1e9f;  // the blade's tip from his chest; 1e9: no blade in the hand
};
bool Due(uint64_t now);  // whether Watch wants the list now (every 50 ms)
void Watch(const Near* foes, int count, uint64_t now);

}  // namespace tsv::combatstates
