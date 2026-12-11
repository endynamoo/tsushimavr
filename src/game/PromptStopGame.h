#pragma once

#include <cstdint>
#include <string>

#include "game/PromptStop.h"

// The game's side of PromptStop.h (prompt_stop.txt): a script's time stop in play taken off the
// game's list of time dilations. Called from cutsceneskip::NoteImage on the game's thread.
namespace tsv::promptstop {

// Once per image of the main view, on the game's thread. `play`: the gameplay camera, not a
// menu or a scripted camera. Returns true when this module answers for slot 22 (its code is
// this build's and prompt_stop.txt is not `off`): the caller then leaves slot 22 alone.
bool OnGameThread(bool play, uint64_t now);

// The hook for the story stamp (StoryStampGame.cpp) and the VR toast (phase 2): how many prompt
// stops in play are over since the start (the game's card confirmed, or taken away) and when
// the last ended. In the prologue the first ones are the new-item cards of the beach ride (bout
// 249/250: the Traveler's Attire and the bonus gear, two batches): "the prologue's gear grant
// happened". Any thread.
Closed ClosedSoFar();

// The script stops standing in play at the last image (any mode, `probe` too; 0 out of play or
// when the list is not read). For flat_ui.txt (xr/FlatUi.h): the game waits for the player. Any
// thread.
int Standing();

// prompt_stop.txt in `dir` (the game folder), live. Control thread.
void ReadSettings(const std::wstring& dir);

}  // namespace tsv::promptstop
