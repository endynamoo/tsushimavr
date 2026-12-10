#pragma once

#include <cstdint>
#include <string>

#include "game/InGameMenu.h"
#include "game/VrMenu.h"

// The in-game VR menu's game side (game/InGameMenu.h, docs/VR-MAIN-MENU.md section 4.6). The XR
// thread feeds it the menu button and the hands each frame (XrUpdate) and draws what it says
// (Pixels, PanelPose, Lasers, through xr/MainMenuXr.h InGameLayers).
namespace tsv::ingamemenu {

// Reads menu_button.txt in `dir` (the game folder) once, and adds the Equipment page. XR thread,
// before the first XrUpdate.
void Setup(const std::wstring& dir);

// menu_button.txt this start.
Settings Current();

// --- The pages the mod's parts add ------------------------------------------------------------

// The page's content, asked when it opens and after each of its rows is clicked.
using PageFn = PageContent (*)();
// One of its rows was clicked (`id`: PageRow::id). `status`: a line for the panel. False: the
// click did nothing (a dull tick).
using RowFn = bool (*)(const std::string& id, std::string* status);

// Adds a page to the first page's right column (kMaxPages at most, in the order added), or
// replaces the page of the same name (the equipment work's Equipment page replaces the
// placeholder). `row` may be null (a page of text). Any thread; shown at the next opening.
void AddPage(const std::string& name, PageFn content, RowFn row);

// Closes the panel (a row's handler that leads elsewhere: the controls guide). Any thread but
// inside XrUpdate's lock (the row handlers are called outside it).
void Close(const char* why);

// --- The XR thread ----------------------------------------------------------------------------

struct XrIn {
    bool button = false;     // the left controller's menu button
    bool bootMenu = false;   // the VR main menu has the hands (the boot's realm is up)
    bool guideOpen = false;  // the controls guide is open
    bool gameMenu = false;   // a game menu screen is up (mainmenu::GameMenuUp): the game's menu screens
    int gameMenuCount = -1;  // the game's options pause count (-1: not read), for the log
    int gameMenuScreen = -1; // the first menu screen up (GameMenu.h ids; -1 none), for the log
    float timeScale = -1.0f; // the game's time scale (for the log)
    bool cutscene = false;   // a scripted camera (no pause: a movie would run on)
    bool anyDown = false;    // a trigger, a grip, A, B, X or Y down (the let-go after closing)
    vrmenu::Ray ray[2];
    float trigger[2] = {0.0f, 0.0f};
    float stickY = 0.0f;
    bool a = false;
    bool b = false;
    bool headValid = false;
    float head[3] = {};
    float headQ[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float dt = 0.0f;
    bool bgra = false;
};

struct XrOut {
    bool startToGame = false;  // the pad's START this frame
    bool shown = false;        // the panel is up: the game gets a neutral pad
    bool holdPad = false;      // closed, but not let go yet: the game gets a neutral pad
    bool pressedStart = false; // Game menu sent the game's START (for the log's fast-travel hint)
    // A game menu screen is up (menu_button.txt `screen`): the player's own buttons and sticks
    // go straight to the game, past the mod's blocks, so its menus can always be left.
    bool gameMenuScreen = false;
    float pulse[2] = {0.0f, 0.0f};
    uint64_t pulseNs[2] = {0, 0};
};

XrOut XrUpdate(const XrIn& in);

// The panel is up (any thread; the last XR frame's).
bool Shown();
// A game menu screen is up and menu_button.txt `screen` is on: the headset shows the game's image
// on the floating screen instead of Jin's eyes (any thread; the last XR frame's).
bool GameMenuScreen();

// The picture (redrawn when `changed`; PixelsSent once it is in the swapchain), the panel's quad
// and the lasers' quads, as the main menu's.
const uint32_t* Pixels(bool* changed);
void PixelsSent();
bool PanelPose(float position[3], float orientation[4], float size[2]);
int Lasers(float position[2][3], float orientation[2][4], float size[2][2]);
// The panel's layer could not be made: the button goes back to the game's START this start.
void PanelFailed();

}  // namespace tsv::ingamemenu
