#pragma once

#include <cstdint>
#include <string>

#include "game/InGameMenu.h"
#include "game/VrMenu.h"

// The in-game VR menu's game side (game/InGameMenu.h, docs/VR-MAIN-MENU.md section 4.6). The XR
// thread feeds it the menu button and the hands each frame (XrUpdate) and draws what it says
// (Pixels, PanelPose, Lasers, through xr/MainMenuXr.h InGameLayers).
namespace tsv::ingamemenu {

// Reads menu_button.txt in `dir` (the game folder) once, and adds the Equipment page's place (the
// mod's gear, read only) unless the VR inventory (GameInventoryGame.cpp) already put its own page
// there: it never replaces it (2026-12-15: every log of 12-14/12-15 had Setup run after the VR
// inventory's page was added, so the menu showed the read-only page with no rows).
// XR thread, before the first XrUpdate.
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
// replaces the page of the same name (the VR inventory's Equipment page replaces the read-only
// one). `row` may be null (a page of text). `refreshMs` > 0: while the page is shown, its content
// is asked again that often (CurrentAsk() == Ask::Refresh), for pages that show live numbers.
// `at` >= 0: a new page goes in at that place of the column (0: the top; the Inventory page),
// else last. Any thread; shown at the next opening.
void AddPage(const std::string& name, PageFn content, RowFn row, uint64_t refreshMs = 0, int at = -1);

// A page of that name has been added. Any thread.
bool HasPage(const std::string& name);

// Shows page `name`: at once when the panel is up, else the panel opens on it as soon as it may
// (no game menu screen, the VR main menu or the controls guide up; menu_button.txt vr). Dropped,
// and logged, after kPageAskMs. Any thread (a row handler too: a link to another page).
void OpenPage(const std::string& name, const char* why);

// Inside a PageFn: why its content is asked (Open, Row, Refresh). Open otherwise.
Ask CurrentAsk();

// Inside a RowFn that returns true: the pick is confirmed with `text` ("Tracking: Town"), shown in
// the banners' ink look at the panel's foot for kToastMs (InGameMenuPanel.h ToastArt) and felt as a
// light second tick in the hand that clicked, just after the click's. Ignored elsewhere.
void Confirm(const std::string& text);

// Page `name`'s content changed: asked again at the panel's next frame while it is the page shown
// (Ask::Refresh), not only when its refresh comes round (the Talk page: a payment made). Any thread.
void PageChanged(const std::string& name);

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
    Buttons down;            // the triggers, grips, A/X and B/Y down now (the let-go after closing)
    vrmenu::Ray ray[2];
    float trigger[2] = {0.0f, 0.0f};
    float stickY = 0.0f;
    float stickX = 0.0f;     // the stronger sideways push of the two sticks (Stick)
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
    bool holdPad = false;      // closed, a button from then not let go yet (held, below)
    Buttons held;              // those buttons: kept from the game each until its own release;
                               // the sticks and the rest of the pad are the game's at once
    bool pressedStart = false; // Game sent the game's START (for the log's fast-travel hint)
    // A game menu screen is up (menu_button.txt `screen`): the player's own buttons and sticks
    // go straight to the game, past the mod's blocks, so its menus can always be left.
    bool gameMenuScreen = false;
    float pulse[2] = {0.0f, 0.0f};
    uint64_t pulseNs[2] = {0, 0};
};

XrOut XrUpdate(const XrIn& in);

// The panel is up (any thread; the last XR frame's).
bool Shown();
// The panel is up on the added page `name` (any thread, lock-free; the last XR frame's): a page
// that changes the view while it is shown (the samurai creator's preview).
bool PageShown(const std::string& name);
// While the added page `name` is shown and the menu's pause is on, the game's time runs at
// `timeScale` (a near stop, Mushin.h MenuPauseScale: 0.001 to 0.25) instead of stopping, so the
// game keeps posing its gameplay camera and the headset keeps the play view instead of the
// floating screen (the samurai creator's preview looks at the body). 0: the page stops the time
// as every other. Any thread; the XR thread asks clockslot::WantMenuPauseScale each frame.
void KeepPlayView(const std::string& name, float timeScale);
// The sticks while the panel is up (the stronger of the two hands on each axis; the last XR
// frame's): a page that uses the sideways push (the creator's preview walks around the body).
// False when the panel is not up.
bool Stick(float* x, float* y);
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
