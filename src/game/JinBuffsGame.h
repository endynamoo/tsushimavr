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

// Genjutsu (Genjutsu.h): a hit on Jin that would kill him may be spared. `guard` is called in the
// damage step's join (the game's thread, after jin_buffs.txt's own scaling) with Jin and his
// health damage, and returns the damage to do instead (the same: unchanged). Puts the damage
// hook in if it is not (never in safe mode); false if it is not in (the code not found).
// nullptr: no guard. Any thread.
using LethalGuard = float (*)(uintptr_t jin, float damage);
bool SetLethalGuard(LethalGuard guard);
// Shuradō: Kanashibari (Kanashibari.h): any hit on Jin may be changed (a bound enemy's does
// nothing). Called in the same join before the lethal guard, with the same rules; its own slot,
// so Genjutsu's is kept. nullptr: none. Any thread.
bool SetHarmGuard(LethalGuard guard);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2,
// P3): jin_buffs.txt's read, and its removal.
feature::Feature& TableRow();

}  // namespace tsv::jinbuffs
