#pragma once

#include <cstdint>
#include <string>

#include "game/VrMenu.h"

// The VR main menu's game side (game/VrMainMenu.h, docs/VR-MAIN-MENU.md). The XR thread feeds
// it the hands each frame (XrUpdate) and draws what it says (Pixels, PanelPose, Lasers); the
// picks go to the game's thread (GameTick), which calls the game.
namespace tsv::vrmainmenu {

// --- The launch (the control thread, from seamless::ReadSwitch, before the boot holds) -------

// Reads main_menu.txt's `vr`, menu_auto_load= in tsushimavr_state.txt and the saves, and
// decides (VrMainMenu.h Decide): the menu, or the auto load. Logged. Once a launch.
void Setup(const std::wstring& dir);

// main_menu.txt's `vr` this launch (on: the seamless boot is forced on, B is the menu's).
bool Wanted();
// main_menu.txt's `yard` this launch, with the VR main menu on (its Training yard row offered; on
// by default). Any thread.
bool YardWanted();
// main_menu.txt's `yard` this launch, whatever `vr` says: the training yard itself (the in-game
// menu's page, PracticeYard.h). On by default. Any thread.
bool YardSwitch();
// The menu is up: the seamless boot holds for a pick (any thread).
bool MenuUp();
// The auto load's panel is up (its spinner; a tap of B is its cancel). Any thread.
bool AutoRunning();
// Holding B during the auto load with no panel (seamless::XrTick's fallback): the menu comes up.
void OpenMenu(const char* why);
// The realm lifted (Escape, a cap): the menu goes with it.
void CloseMenu(const char* why);

// --- The XR thread ---------------------------------------------------------------------------

struct XrIn {
    bool realm = false;       // the realm is in the headset this frame (the boot holds)
    vrmenu::Ray ray[2];       // each hand's aim-pose ray (left, right)
    float trigger[2] = {0.0f, 0.0f};
    float stickY = 0.0f;      // the larger of the two sticks' up (+) and down (-)
    bool a = false;           // A or X
    bool b = false;           // B or Y
    bool headValid = false;
    float head[3] = {};       // between the eyes
    float headQ[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float dt = 0.0f;
    bool bgra = false;        // the panel swapchain's byte order
};

struct XrOut {
    bool shown = false;       // the panel is up: the pad gets nothing (the menu has the hands)
    float pulse[2] = {0.0f, 0.0f};    // a haptic tick per hand (amplitude, 0: none)
    uint64_t pulseNs[2] = {0, 0};
};

XrOut XrUpdate(const XrIn& in);

// The panel's picture (XrUpdate redrew it when `changed`; PixelsSent once it is in the
// swapchain), its quad and the lasers' quads.
const uint32_t* Pixels(bool* changed);
void PixelsSent();
bool PanelPose(float position[3], float orientation[4], float size[2]);
// The lasers shown this frame (0 to 2): each one's quad pose and size.
int Lasers(float position[2][3], float orientation[2][4], float size[2][2]);

// The panel's layer could not be made: the menu cannot be used (the caller lifts it).
void PanelFailed();

// --- The game's thread (mainmenu::NoteImage, each image of the main view) ---------------------

// The pick waiting for the game's thread: Continue and Load queue the game's own load of the
// slot (as the seamless boot does), New game the game's NewGame; refused, the menu says why;
// not callable at all, the realm lifts onto the title (its own rows). Continue over the boot's
// own load (Auto load, then B held) lets that load go on.
void GameTick();

// --- For the mod's other parts --------------------------------------------------------------

// Start fresh (feat/mod-save: a new blank save of the mod's own): the handler does it and says
// what happens (shown on the panel). None registered: "coming". Any thread, before or after.
using StartFreshFn = bool (*)(std::string* message);
void SetStartFresh(StartFreshFn fn);
// Whether Start fresh is offered when the menu opens (the mod's own save in use). None: offered
// when a Start fresh handler is registered.
using StartFreshOfferedFn = bool (*)();
void SetStartFreshOffered(StartFreshOfferedFn fn);
// Where the game's saves are (the mod-save redirect): the folder of all players, ending in a
// backslash. None, or empty: Documents\Ghost of Tsushima DIRECTOR'S CUT. Before the boot.
using SavesRootFn = std::wstring (*)();
void SetSavesRoot(SavesRootFn fn);

}  // namespace tsv::vrmainmenu
