#pragma once

// EnemyAI's React part, the game side (EnemyAIReact.h has the rules, docs/ENEMY-REACTIONS.md the
// why). RealHit.cpp asks it at a swing's start (AtSwing) and at the blade's contact (AtContact,
// Keep); EnemyDodge.cpp tells it his sidesteps (NoteDodge) and reads its dodge_cm. Every enemy's
// memory (his dodges, the hits he took, his guard, the swings in a row, the swing's outcome) is
// here, under one lock: any thread.

#include <cstdint>
#include <string>

#include "game/AnimalKind.h"
#include "game/EnemyAIReact.h"

namespace tsv::enemyai::react {

// enemy_react.txt (the control thread): its presence and text (EnemyAIReact.h Parse). On with no
// file.
void SetFile(bool exists, const std::string& text);
Settings Now();
bool On();
float DodgeCm();  // the sidestep's wanted reach (cm), 0: the game's own

// The swing's start (the combat arbiter tells `foe` the tip comes at him; the game thread).
// `bound`: the mod has him (the air dash's target, a perfect's slow motion). His answer, logged.
Answer AtSwing(uintptr_t foe, uintptr_t jin, uint32_t swing, const float tip[3], const float velocity[3],
               bool bound);

// The blade's contact with `target` (RealHit.cpp Meet, the game thread). `in` as the caller read it;
// `dodging`, `dodgeAgeMs` and `attacking` are read here. The swing's one outcome (not kept yet:
// Keep keeps it once the caller made it so).
ContactOut AtContact(uintptr_t target, ContactIn in);

// The swing's outcome on `target` made so: kept for the rest of the swing, his memory told, one
// line (`animation`: what he plays for it and whether the game took it), and the 10 s tally.
void Keep(uintptr_t target, uint32_t swing, Outcome outcome, const char* why, const char* animation);

// A sidestep of his started (EnemyDodge).
void NoteDodge(uintptr_t person);

// The swing's outcome kept on him, or None.
Outcome Kept(uintptr_t target, uint32_t swing);

}  // namespace tsv::enemyai::react
