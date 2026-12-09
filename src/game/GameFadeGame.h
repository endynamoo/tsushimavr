#pragma once

#include <string>

// The game's own full-screen fade, the game side (GameFade.h has what it is and the pure part).
// All on the game's thread (the camera hook), where the game steps the fade itself.
namespace tsv::gamefade {

// -1: the fade's code is not as expected (nothing is read or written); 0: the game's fade lets
// the world show; 1: it holds the view black (a layer holding, the world not drawn).
int HeldBlack(std::string* describe = nullptr);

// Lets go of every layer that holds the view black, as the game's own warp does at its start
// (its reset `+0x7285E0` for layers 1 and 2; layer 0 written the same way). False when nothing
// was held or the code is not as expected. `before` / `after` describe the fade for the log.
bool LetGo(std::string* before, std::string* after);

}  // namespace tsv::gamefade
