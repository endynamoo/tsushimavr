#pragma once

#include <cstdint>
#include <string>

#include "game/GameMenu.h"

// The game's side of GameMenu.h (game_menu.txt `probe`, docs/GAME-MENU.md): the game's screens,
// their menus, the pause counts, the focus and the lit rows and tabs, logged whenever they
// change; Ctrl+F10 writes a full dump to game_menu_dump_N.log. Read only: nothing of the game's
// is written or called. Called from cutsceneskip::NoteImage on the game's thread.
namespace tsv::gamemenu {

// Once per image of the main view, on the game's thread (any camera: play, menus, cutscenes).
void OnGameThread(uint64_t now);

// game_menu.txt in `dir` (the game folder), live. Control thread.
void ReadSettings(const std::wstring& dir);

}  // namespace tsv::gamemenu
