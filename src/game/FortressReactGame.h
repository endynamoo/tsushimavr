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

// fortress_react.txt is on for real and fortifies (not probe, not no_fortify): the levels may be
// set (the territory's Unbroken softens a neighbour through them). Any thread.
bool LevelsReal();

// The war table's test rows (dev only; any thread): the book's place nearest the onryō won
// (`won`), else its level one up (past 3 back to 0). Run on the game's thread once the menu is
// closed, each with a "fortress_react: TEST" line.
void AskTest(bool won);

// The challenge (ChallengeGame.cpp; docs/CHALLENGE.md "The Oni wave"), the game's thread: a
// challenge started. If the onryō stands in a fortified place (the Mongols', level 1 or more,
// within liberation.txt's clear range), its Oni garrison and its leader are called as a boss wave
// (level x `perLevel` Oni, and the leader with `leader`), made through the one spawn system in the
// place's own rosters, whatever oni.txt's pacing. Beaten, the place is won through the war table's
// own path (a camp: the game completes its liberation first). `why` says why not.
struct OniCall {
    bool called = false;
    std::string place;
    int level = 0;
    int oni = 0;
    bool leader = false;
    std::string why;
};
OniCall CallOniWave(int perLevel, bool leader);
// Any thread: a called wave was beaten since the last ask (once each); `place` its name.
bool TakeOniWaveBeaten(std::string* place);

// The feature table's row (src/feature/Features.cpp): fortress_react.txt's read (control
// thread), every image (the game's thread).
feature::Feature& TableRow();

}  // namespace tsv::fortressreact
