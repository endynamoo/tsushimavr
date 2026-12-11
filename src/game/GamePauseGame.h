#pragma once

#include <string>

#include "game/GamePause.h"

// The game's pause count, the game side (GamePause.h has what it is and the pure part). All on
// the game's thread (the camera hook), where the game pauses and unpauses itself.
namespace tsv::gamepause {

// The counts now; all -1 when the code is not as expected (nothing is read). `menuUp`: a game
// menu screen is up (GameMenuGame.h MenuScreens; false when the screens do not read).
Counts Read(bool* menuUp = nullptr);

// Lets go of the stray pauses (GamePause.h Stray) with the game's own Unpause(game, 0), at most
// `most` times. Returns how many were let go (0: none stray, or the code is not as expected).
// `before` / `after` describe the counts for the log.
int LetGoStray(int most, std::string* before, std::string* after);

}  // namespace tsv::gamepause
