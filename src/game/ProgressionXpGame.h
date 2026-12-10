#pragma once

#include "game/ProgressionXp.h"

// The game's side of ProgressionXp.h: a mid hook in the game's one experience writer
// (+0x519039), made the first time the mode is set (GameMenuGame.cpp reads progression.txt).
// The fixed place is checked byte for byte; on another build the hook is found by its signature
// (XpAdjustHook) and its bytes checked again; on neither nothing is hooked, and that is logged.
namespace tsv::progressionxp {

// progression.txt's experience mode, live. Any thread; installs the hook on its first call.
void SetMode(Mode mode);

// Whether the writer is hooked.
bool Hooked();

}  // namespace tsv::progressionxp
