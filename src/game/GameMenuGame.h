#pragma once

#include <cstdint>
#include <string>

#include "game/GameMenu.h"

// The game's side of GameMenu.h (game_menu.txt `probe`, docs/GAME-MENU.md): the game's screens,
// their menus, the pause counts, the focus and the lit rows and tabs, logged whenever they
// change; Ctrl+F10 writes a full dump to game_menu_dump_N.log. Read only: nothing of the game's
// is written or called, except the full-screen cards' close (Progression.h) and the stuck HUD
// notice's Hide (GameMenu.h StuckNoticeText; `keep_notice` keeps it), and that notice's source:
// the HUD message kind 42's row set to "no letterbox" and its queued copies dequeued (GameMenu.h
// reminder). Called from
// cutsceneskip::NoteImage on the game's thread.
namespace tsv::gamemenu {

// Once per image of the main view, on the game's thread (any camera: play, menus, cutscenes).
void OnGameThread(uint64_t now);

// The fail screen (77 MissionFail, Jin's final death) is up, or went less than kFailHoldMs ago
// (GameMenu.h FailHold): the game's time stops are its own then. Read every image with the menu
// screens (OnGameThread first). The game's thread.
bool FailScreenHeld(uint64_t now);

// The game's menu screens up now (GameMenu.h MenuScreenUp), read on the game's thread every image
// whether or not `probe` is on. Returns false when the screens cannot be read (not this build's
// table, or not yet). `up`: how many; `first`: the first one's id (-1 none). Any thread.
bool MenuScreens(int* up, int* first = nullptr);

// The first of the game's modal screens up now (xr/FlatUi.h kModalScreens: a choice, the confirm
// box, the full-screen cards), -1 none or not read; read with MenuScreens. For flat_ui.txt (the
// game's flat image in the headset while the game waits). Any thread.
int ModalScreen();

// The game's focused menu screen (the newest of its menu screens whose menu is active; GameMenu.h
// ids), -1 none or not read; read with MenuScreens. For the VR inventory (screen 32, the Gear
// tab, sent to our Equipment page). Any thread.
int FocusScreen();

// Whether the game's menu screen `id` (GameMenu.h ids; a menu screen or a card) is up now (shown and
// active, or its menu active: GameMenu.h MenuScreenUp); read with MenuScreens. For the map's way
// (MapScroll.h MapOpener: 36 WorldMap, the Map tab). False when not read. Any thread.
bool ScreenUp(int id);

// game_menu.txt in `dir` (the game folder), live. Control thread.
void ReadSettings(const std::wstring& dir);

}  // namespace tsv::gamemenu
