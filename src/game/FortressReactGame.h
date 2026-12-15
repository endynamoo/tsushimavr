#pragma once

#include <cstdint>
#include <string>

#include "game/FortressReact.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Fortress reactions, the game side (fortress_react.txt; the rules in FortressReact.h, the design
// in docs/FORTRESS-REACT-RESEARCH.md "Friday's first version"). Reads and writes the territory
// book's v2 fields (Territory.h: fort, restore, fails); spawns through the one spawn system
// (caller Fortress); task-graph requests through the TaskGraphGate (writer Fortress), each one
// appended to fortress_changes.txt so fortress.txt `restore` can undo it, only on the mod's save
// (or with allow_original_save) and after a backup of the save folder (the story stamp's path).
namespace tsv::fortressreact {

// fortress.txt's counter-attack on `key` was LOST (FortressGame.cpp): a failed attempt. The
// game's thread.
void NoteCounterLost(uint64_t key);

// overrun.txt towns (OverrunGame.cpp StartGarrison): a town's garrison size for its fortify level
// (`baseSize`, `baseOni` at level 0); `*oni` its Oni. The base when fortress_react.txt is off or
// fortifies nothing. Any thread.
int TownGarrison(uint64_t territoryId, int baseSize, int baseOni, int* oni);

// fortress_react.txt has `dev` (and is on): the testing words run and the war table shows its
// two test rows. Any thread.
bool DevOn();

// The war table's test rows (dev only; any thread): the book's place nearest the onryō won
// (`won`), else its level one up (past 3 back to 0). Run on the game's thread once the menu is
// closed, each with a "fortress_react: TEST" line.
void AskTest(bool won);

// The feature table's row (src/feature/Features.cpp): fortress_react.txt's read (control
// thread), every image (the game's thread).
feature::Feature& TableRow();

}  // namespace tsv::fortressreact
