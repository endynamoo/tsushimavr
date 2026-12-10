#pragma once

#include <string>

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

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2,
// P3): jin_buffs.txt's read, and its removal.
feature::Feature& TableRow();

}  // namespace tsv::jinbuffs
