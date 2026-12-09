#pragma once

// The mod's own save folder in the game (game/ModSave.h, docs/MOD-SAVE.md): the game's save
// root sent to <game folder>\TsushimaVR Save\<steam id>\ when NxSave builds it at boot.
//
// The API for the menus (the VR main menu's New / Load and "start fresh"): what is in use,
// and the player's choice for the next start. The save root is built once a launch, so a
// choice takes effect at the next start of the game.

#include <string>

#include "game/ModSave.h"

namespace tsv::modsave {

// Before the game's save system starts (probe::Start, first thing): reads save.txt in `dir`
// (the game folder, ending in '\') and puts the hook in.
void Install(const std::wstring& dir);

// Where the game's saves are this launch: Mod once the hook moved the root, Original when
// save.txt says so, the hook is not in, or the move was refused (logged).
Where ActiveWhere();
// The folder of all players' saves this launch (ending in '\'): <game>\TsushimaVR Save\ or
// Documents\Ghost of Tsushima DIRECTOR'S CUT\. Before the game built its root, the one it
// will use.
std::wstring SavesBase();
// The player's own folder in use (SavesBase() + the Steam id + '\'), once the game built it;
// empty before.
std::wstring PlayerFolder();
// What the first run did this launch (FirstRun::Existing when nothing was to do, or the mod
// folder is not in use).
FirstRun FirstRunDone();
// True when this launch started the mod folder empty on purpose (save.txt `fresh`, or
// `carry` with nothing to carry): the game will offer only New Game. The intro-skipping
// "start fresh" (a queued task) reads this.
bool StartedFresh();

// What save.txt said at this launch (the choice in effect now; the story stamp acts only on
// Fresh).
Choice LaunchChoice();

// save.txt now (the next start's choice), and a new one written (the player's own setting:
// the launcher's Home and the VR menu). False when it could not be written.
Choice CurrentChoice();
bool ChooseSave(Choice choice);

}  // namespace tsv::modsave
