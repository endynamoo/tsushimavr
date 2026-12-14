#pragma once

#include <cstdint>

// The one owner of the hook at the waves' SetInstruction (+0xA84280, build v1053.9.1110.1020;
// docs/RE-NOTES.md "Attackers at once"; docs/TRAINING-YARD-RESEARCH.md task 1).
//
// Two parts of the mod care about those bytes: MoreAttackers (MoreAttackers.cpp) checks them
// before its arrow-wave and ranged-wave changes, and the training yard (PracticeYardGame.cpp)
// puts a mid hook there to hold its dummies passive. A mid hook changes the bytes, so a check
// made after it would fail. Here the bytes are checked ONCE, before any hook, and the answer is
// kept: MoreAttackers asks CodeAsExpected() instead of reading the bytes itself, whatever the
// order. The hook goes in at the mod's start (Probe.cpp, after jin buffs), never later.
namespace tsv::instrhook {

// SetInstruction's first 26 bytes: `cmp edx,-1; je; cmp edx,[rcx+0x50]; je; mov r8,[rcx+0x28];
// mov [rcx+0x50],edx; mov eax,[clock]; mov [rcx+0x54],eax`. rcx the holder, edx the
// instruction, [holder+0x28] the brain.
inline constexpr uintptr_t kSetInstructionAt = 0xA84280;
inline constexpr uint8_t kSetInstruction[] = {0x83, 0xFA, 0xFF, 0x74, 0x4A, 0x3B, 0x51, 0x50, 0x74,
                                              0x45, 0x4C, 0x8B, 0x41, 0x28, 0x89, 0x51, 0x50, 0x8B,
                                              0x05, 0x5D, 0xAB, 0xA1, 0x00, 0x89, 0x41, 0x54};
inline constexpr uintptr_t kHolderBrain = 0x28;

// Given the brain and the instruction the game is about to set, the one to set instead (the
// same: unchanged). Called on the game's threads, inside SetInstruction: quick, no locks.
using Filter = int32_t (*)(uintptr_t brain, int32_t told);

// Whether SetInstruction's bytes were as expected, checked once (the first ask, always before
// the hook). `base`: the image's base. Any thread.
bool CodeAsExpected(uintptr_t base);

// At the mod's start: the check, then the hook (nothing in safe mode, or when the bytes differ).
// Logged. Once; later calls do nothing.
void Start(bool safeMode);

// The filter the hook calls (one; nullptr: none, every instruction as it is). Any thread.
void SetFilter(Filter filter);

// Whether the hook is in.
bool Hooked();

void Remove();

}  // namespace tsv::instrhook
