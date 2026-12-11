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

}  // namespace tsv::spirit::fxgame
