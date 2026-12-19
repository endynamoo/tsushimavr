#pragma once

#include <cstdint>

#include "game/HurtReact.h"

// His hurt at a real hit: the way the blow drove him, and its sound (HurtReact.h has what and why;
// docs/ENEMY-REACTIONS.md section 7). One `hit reaction:` line a blow, kCloseMs after it.
namespace tsv::hurtreact {

// RealHit.cpp Meet (the game thread), just before the landed blow's hit is made: a watch on him.
// `staggerAsked`: the guard stagger will ask a reaction of its own for it.
void Open(uintptr_t target, uint32_t swing, const Blow& blow, bool thrust, float speed, float power,
          bool killed, bool staggerAsked);
// The hit was not made after all: the watch goes, with no line.
void Drop(uintptr_t target);

// HitLog's hook at the start of his damage function (+0x694180(target, hit)), the game thread: the
// mod's hit on a watched man gets its stun's way (the hit record is the hook's own argument).
void OnDamage(uintptr_t target, uintptr_t hit);

// SpiritGame's hook at the audio spawn (+0x5B4615): a cue the game spawns (not dropped). Any thread.
void NoteCue(uint64_t cue, uintptr_t owner, uintptr_t entity, uintptr_t place);

// The game thread, every image (BlockHit.cpp Update): the owed sounds, and each watch's line.
void Tick(uintptr_t jin);

}  // namespace tsv::hurtreact
