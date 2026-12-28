#pragma once

#include <cstdint>

#include "game/Rescue.h"

namespace tsv::feature {
struct ImageCtx;
}  // namespace tsv::feature

// The rescue, the game's side (Rescue.h has the rules, docs/RESCUE-AGGRESSION.md the research).
// Installed, fed and run by the attackers row (MoreAttackers.cpp): its hooks need the wave hook's
// byte checks first, and its words are in more_attackers.txt.
namespace tsv::rescue {

// From attackers::Install, after its checks. `waveHook`: SetMeleeWave's hook is in (the rescue's
// waves go through it). Makes the scheduler's and the director's mid hooks if their code is as
// expected.
void Install(uintptr_t base, bool waveHook);
void Remove();

// The control thread: whether more_attackers.txt is there, and the rescue's words in it.
void SetSettings(bool fileOn, const Settings& settings);

// Every image of the main view, on the game's thread: Jin's kills, the rescuers, the alarm and
// the log.
void OnImage(const feature::ImageCtx& ctx);

// Any thread (RealHit's NoteAttackerOfJin): `attacker`'s hit is on Jin now. For the lock break's
// lines (LockBreak.h): who struck the samurai in a kill move.
void NoteAttacker(uintptr_t attacker);

// Any thread: `person` may start the attack he has ready now, past the wave's cap and his own cooldown, for `ms`
// (EnemyAIReact.h `counter`: he strikes back after a parry or a dodge). The rescue itself need not run.
void StrikeNow(uintptr_t person, uint64_t ms);

}  // namespace tsv::rescue
