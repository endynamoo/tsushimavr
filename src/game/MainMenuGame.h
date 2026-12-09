#pragma once

#include <cstdint>
#include <string>

// The title menu's game side (main_menu.txt in the game folder, a dev switch, off with no
// file; the rules in MainMenu.h, the decode in docs/MAIN-MENU.md). The first time the file
// (or auto_continue.txt) is there, one byte-checked mid hook goes into the text boxes' layout
// (+0x97AC41); while the title world is loaded (else the menu camera is up, as before) it
// renames, blanks or shrinks the labels the rules name, and auto_continue.txt confirms the
// title's Continue once a launch. If a check
// fails, no hook goes in and the menu stays the game's.
namespace tsv::mainmenu {

// main_menu.txt in `dir`, live (its rules re-read when it changes). Control thread.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view (as cutsceneskip::NoteImage has them). Game thread.
void NoteImage(bool gameplay, bool menu);

// The newest save of the one player who has saves (in the game's folder in Documents, as
// auto-continue finds it): its slot, or -1 with `why`. `players`: how many player folders hold
// saves. The seamless boot's check at the start (SeamlessBootGame.cpp).
int FindNewestSave(std::string* name, std::string* folder, const char** why, int* players);

// The game object the title world check found (0: not found, or not looked for yet).
uintptr_t GameObject();

// The VR main menu's picks (game/VrMainMenuGame.cpp), on the game's thread: the game's own load
// of `slot` (as the seamless boot queues it), or its NewGame. True when the request is in the
// game's queue; else `how` says why, and `lasting` whether trying again cannot help.
// MenuPickReady: the title world (or a world after a load) is up, so the game's flow takes
// requests; before that the pick waits.
bool MenuPickReady();
bool MenuQueueLoad(int slot, std::string* how, bool* lasting);
bool MenuQueueNewGame(std::string* how, bool* lasting);

// A game menu screen is up (its pause menu and its tabs: Map, Gear, Techniques, Options...): the
// game's options pause count (game +0x80F40) above 0, or the menu camera's image in the last
// 250 ms. `count` (may be null): the pause count (-1 when it cannot be read). Any thread.
bool GameMenuUp(int* count = nullptr);

}  // namespace tsv::mainmenu
