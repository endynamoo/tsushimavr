#pragma once

#include <cstddef>
#include <cstdint>

#include "game/SpiritFx.h"

// The Legends spawn-in's visual, the game's side (SpiritFx.h; docs/SPIRIT-RESPAWN.md section 8):
// the hero script's `fxp_spawn` member found on Jin's own script context (the game's member rows,
// read only, under SEH), its value read, and the particle system it holds started on Jin with the
// game's TriggerPsys (Chi-Homura's PsysPlayResource). Nothing is written to the game but the start.
namespace tsv::spirit::fxgame {

// At the mod's start: the member search's layout byte-checked (+0x843B40, +0x8441B0); the event
// post (+0x7E0810) mid-hooked to see the script contexts the game posts to (a context found there
// is kept only while its class is the hero's).
void Install(uintptr_t base);
void Remove();

// The game's thread, at a spawn: the hero's spawn-in effect started on `jin`. 1 started
// (`*object`, `*kept` for chihomura::PsysLetGo), 0 not found or not a psys (why in `why`), -1 the
// game's code not found (another build). Every member of SpiritFx.h's table is logged once per Jin.
int PlaySpawnIn(uintptr_t jin, uintptr_t* object, bool* kept, char* why, size_t whySize);

// The game's thread, at a spawn with spirit.txt `spawn_fx probe`: the same search as PlaySpawnIn
// (the walk, the event post, the memory scan's finds), logged, and what it would start said in
// `why`; nothing is started. 1 something playable found, 0 not, -1 the game's code not found.
int FindSpawnIn(uintptr_t jin, char* why, size_t whySize);

// Any thread, at any spawn while `spawn_fx` is legends, legends_only or probe: the memory scan
// (SpiritFx.h stage 2: read only, a background thread, at most 3 a session) started if it has not
// run, so its finds are there by the respawn. `who` is logged.
void Prepare(const char* who);

}  // namespace tsv::spirit::fxgame
