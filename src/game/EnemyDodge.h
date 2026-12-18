#pragma once

// Enemy evades, as their own class (owner, bout 76: "movement should live in a locomotion
// class"). Addresses: game build v1053.9.1110.1020 (old v1053.9.0623.1807 in brackets).
//
// What the earlier version called was not an enemy's evade (static RE, 2026-12-03): the test
// +0xB211A0/+0xB20F30 [+0xB20CB0/+0xB20A40] and React +0xB0C3E0 [+0xB0BEF0] belong to the
// ATTACKER. When a person plays an evade, his animation fires an event (+0x693F30
// [+0x693E30], person vtable +0x1C8: hash DE152D7E7785D189 kind 3, 852483FACF43B2BD kind 0) that runs +0xB14F90
// -> +0xB14DA0 [+0xB14AA0 -> +0xB148B0]: every attacker in his ring of incoming attacks is
// asked whether his attack was dodged (4) or perfectly dodged (5); if so the ATTACKER's move
// gets the outcome Miss/PerfectMiss/NoReaction (+0xB12960 [+0xB12470], lists {7,4} and
// {8,7,4}) and goes to state 3, "missed". Asked about an enemy, it made HIS attack whiff
// (bouts 77-82: 1 -> 3 -> 4 -> 5, no animation).
//
// An enemy's own evade is an ability of his melee weapon that his melee behaviour node plays
// from its evade set (+0xA88A80 [+0xA88590]) when an incoming attack's time comes
// (+0xA87C00 [+0xA87710]) with EvadeToward +0xA7AF40 [+0xA7AA50]. A VR swing never makes that
// time come, so with enemy_dodge.txt a swing asks for the evade and the node's next update
// plays one of its own evade rules, in the direction the game would choose.
//
// Bouts 95 to 98 (2026-12-03): 69 asked, none played; the node's list of reactions was empty
// every time (+0xA87C00 returns at once then, and +0xA88A80 fills it only with an evade set the
// node's data has for his class and stance). A request is now tried again in each update of
// his node for kPendingMs, and its line says why it did not play ("his node had no reactions
// at all", "none of the rule type", "no direction had room") and whether an evade set was
// chosen, so the next bout shows which enemies can evade at all.
//
// 2026-12-06: those evades still almost never played (about 300 asked in the logs of the day,
// 2 played: the node's list was empty). A swing now plays the game's own dodge through the
// enemy's AI movement controller instead (EnemySidestep.h), away from the blade's path, and
// falls back to the evade rules only when he has no such dodge.

#include <cstdint>

#include "game/BrutePress.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::enemydodge {

// base: the game's image. If any of the game's code is not as expected, nothing is hooked.
void Install(uintptr_t base);
void Remove();
// enemy_dodge.txt: "<chance 0..1> <cooldown ms> <rule type> [sidestep]"; no file: off. The rule
// type is 1 (the evade set; the old values 4 and 5 mean 1), or 0 for the node's type-0
// reaction rules. sidestep: 1 (or left out) plays the game's dodge movement first, 0 the
// evade rules only, as before 2026-12-06. shares: each kind's share of the chance (the words
// `brute`, `shield` and `light` after the numbers; BrutePress.h), 0.05 0.05 1 without them.
void Set(bool on, float chance, int cooldownMs, int ruleType, bool sidestep,
         const brutepress::Shares& shares = {});
bool On();
// Jin's VR swing starts at this enemy (foe: the person; holder: his combat component).
// kind: unused (0 one hand, 3 two hands). tip, velocity: the blade's tip (cm) and its
// velocity (cm/s) in the world, or nullptr. True if an evade was asked for.
// `decided`: EnemyAI's React part (enemy_react.txt, EnemyAIReact.h) chose this dodge: the chance
// and the cooldown are not rolled again here, only whether he can (alive, not attacking, not in a
// reaction, Jin before him).
bool OnSwing(uintptr_t foe, uintptr_t holder, uintptr_t jin, int kind, const float* tip,
             const float* velocity, bool decided = false);
// A sidestep of his runs now (his AI's requests wait for it); `ageMs` how long it has run. Any thread.
bool Dodging(uintptr_t person, uint64_t* ageMs = nullptr);
// Since his last sidestep or evade of the mod's (ms), ~0 if none. Any thread.
uint64_t SinceDodgeMs(uintptr_t person);
// enemy_dodge.txt's chance a swing for his kind (its shares, BrutePress.h), and its cooldown.
float ChanceFor(int32_t archetype);
uint64_t CooldownMs();
// Each update of an enemy melee node's reactions (+0xA87C00, the game's thread), before the
// game reads the node's list: `watcher(node)`. One watcher (enemy_defend.txt, EnemyDefend.cpp);
// nullptr removes it. NodeWatchReady: the hook is in (the game's code was as expected).
using NodeWatcher = void (*)(uintptr_t node);
void SetNodeWatcher(NodeWatcher watcher);
bool NodeWatchReady();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

// A kill of the game's starts on `person` (any thread): no sidestep of his that still waits, and the one
// that runs lets go of his movement at once. Bout 376: two finishers found nobody, their victims 0.3 and
// 0.5 s into a sidestep whose hold kept the pair's own request waiting like his AI's.
void LetGo(uintptr_t person, const char* why);

}  // namespace tsv::enemydodge
