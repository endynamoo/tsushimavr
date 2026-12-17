#pragma once

#include <cstdint>
#include <string>

#include "game/JinBuffs.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Jin's buffs (jin_buffs.txt, off with no file; the rules in JinBuffs.h). Three mid hooks, Jin
// only: the damage step's join (+0x854533), the stat getter (+0x8EB23E) and AddResolve's join
// (+0x8E2A41). Each piece of the game's code is found first (at its place or by its pattern,
// logged); with one missing, nothing is hooked.
namespace tsv::jinbuffs {

// Once, at the mod's start: with jin_buffs.txt there (and not in safe mode), the hooks.
void Start(const std::wstring& dir, bool safeMode);

// The file, live (and the hooks the first time it is there). Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

void Remove();

// Another part's buffs on top of jin_buffs.txt's (JinBuffs.h Combine; `who` names it in the log):
// the war table's upgrades and loadout (WarTableGame.cpp). Any thread; applied at the next
// ReadSwitch, which puts the hooks in the first time anything changes (never in safe mode).
// `extra.on` false: the file's alone again.
void SetExtra(const Settings& extra, const std::string& who);

// The lethal guards: a hit on Jin that would kill him may be spared. Genjutsu's (Genjutsu.h) and
// the training yard's (PracticeYardGame.cpp: health kept at 1 or above while it runs). A chain:
// each `guard` set is ADDED (once; up to 4), and in the damage step's join (the game's thread,
// after jin_buffs.txt's own scaling) each is called in the order set, with Jin and the health
// damage the one before left, and returns the damage to do instead (the same: unchanged). Puts
// the damage hook in if it is not (never in safe mode); false if it is not in (the code not
// found) or the chain is full. nullptr: every guard taken out. Any thread.
// `order`: lower first (JinBuffs.h GuardOrder; a tie in the order set): Gofu's ward (-100, the
// jutsu's shield: a blow it takes does nothing) before Genjutsu's death swap and the yard's (0).
using LethalGuard = float (*)(uintptr_t jin, float damage);
bool SetLethalGuard(LethalGuard guard, int order = 0);
// Only inside a guard's call (the game's thread): the step it is asked about: a blow that lands, or
// the game's own estimate of one still coming (JinBuffs.h StepKind), and who strikes with what.
const DamageStep& StepNow();
// Shuradō: Kanashibari (Kanashibari.h): any hit on Jin may be changed (a bound enemy's does
// nothing). Called in the same join before the lethal guard, with the same rules; its own slot,
// so Genjutsu's is kept. nullptr: none. Any thread.
bool SetHarmGuard(LethalGuard guard);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2,
// P3): jin_buffs.txt's read, and its removal.
feature::Feature& TableRow();

}  // namespace tsv::jinbuffs
