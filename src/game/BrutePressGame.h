#pragma once

#include <cstdint>

#include "game/BrutePress.h"

// Brutes press, the game's side (BrutePress.h has the rules, docs/BRUTE-PRESS.md the evidence).
// It has no hooks of its own: the rescue's director and attack-start hooks (RescueGame.cpp) and
// the attackers' ranged-wave hook (MoreAttackers.cpp) call it.
namespace tsv::brutepress {

// From attackers::Install, before any of its hooks: checks the attack picker it calls.
void Install(uintptr_t base);
// The control thread: whether more_attackers.txt is there, and its `press` words.
void SetSettings(bool fileOn, const Settings& settings);

// The AI thread, in a director's update before its wave's: chooses the presser and makes him an
// attacker of the wave.
void OnDirector(uintptr_t director);
// The AI thread, a member of a ranged wave's loop: `pressed` when he is the presser and has an
// attack picked, so that he may be told as in a melee wave.
bool PickInRangedWave(uintptr_t actor, uintptr_t holder);

// The 10 s tally. What happened to an enemy, from any thread.
enum class Event : uint8_t {
    Attack,     // his brain began an attack
    Try,        // his brain was at its attack's start step (+0xA8736E), once an update until it begins
    Asked,      // the mod asked him for a sidestep
    Sidestep,   // and it played
    HeldBack,   // he would have been asked, but for his kind's share
    GameDodge,  // the game's own dodge step (+0xAA0250) played for him
};
inline constexpr int kEvents = 6;
void Count(Event event, uintptr_t person);
// What the ranged wave's hook did with a melee attacker, for the same tally.
enum class Ranged : uint8_t { Attack, CloseIn, Left, Unreadable };
void CountRanged(Ranged outcome);
// The game's thread, each image: the tally's line every 10 s, when there was a fight.
void OnImage(uint64_t now);

}  // namespace tsv::brutepress
