#pragma once

#include <cstdint>

// Jin's health and life state for readers outside the combat code (RealHit.cpp reads them on
// the camera update and keeps them here). Kept apart from RealHit.h, whose headers do not mix
// with <windows.h>'s macros (`small`, `near`).
namespace tsv::realhit {

// Any thread: Jin's health and life state (gamemove::kLifeState: 0 alive, 2 downed, 3 dead) as
// the camera update last read them; each with whether it was read in the last half second.
// The HUD's prompt line uses them (xr/WorldUi.h PromptLine).
void JinState(bool* healthRead, float* health, bool* lifeRead, int32_t* life);

}  // namespace tsv::realhit
