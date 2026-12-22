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

// The swing's start (the combat arbiter tells `foe` the tip comes at him; the game thread, the
// camera update). `bound`: the mod has him (the air dash's target, a perfect's slow motion). His
// answer, logged with its source. A guard or soft parry of the mod's is SHOWN here, at once: his own
// Blocked (9) or Reversed (10) reaction starts (EnemyReactionGame.cpp OnAsked), so the player sees it
// before the blade comes; when it does not start, his answer is none. `shown`: such a reaction
// started, and the caller does not tell him the swing (fake_attack.txt), so the game starts no guard
// of its own beside it.
struct Started {
    Answer answer = Answer::None;
    bool shown = false;
    bool outOfReach = false;  // the swing cannot reach him: the game is not told it (no guard of its own)
    bool inHurt = false;      // his hurt plays: not told either
};
// The blade landed on him moments ago (enemy_react.txt hurt_hold): this swing is not told him yet, so
// neither the mod nor the game raises a guard over his hurt. Aim asks on every image of the swing.
bool InHurt(uintptr_t foe, uint32_t swing);
// `broken`: his guard is broken (GuardStagger): he is open.
Started AtSwing(uintptr_t foe, uintptr_t jin, uint32_t swing, const float tip[3], const float velocity[3],
                bool bound, bool broken = false);

// His answer for `swing` could not be played (EnemyDodge refused the sidestep): none, for the
// contact and the log.
void NotPlayed(uintptr_t foe, uint32_t swing, const char* why);

// What the mod showed at `swing`'s start on him (Guard: his Blocked, Parry: his Reversed), or None.
Answer ShownFor(uintptr_t person, uint32_t swing);
// A reaction the mod started on him within `ms` (the guard stagger does not start his Blocked again
// over it).
bool ShownWithin(uintptr_t person, uint64_t ms);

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
