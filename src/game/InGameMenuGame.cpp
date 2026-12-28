#include "game/InGameMenuGame.h"

#include <windows.h>

#include <atomic>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include "common/Log.h"
#include "debug/WideGlyphs.h"
#include "game/CutsceneSkipGame.h"
#include "game/GameMenu.h"
#include "game/Gear.h"
#include "game/InGameMenuEquipment.h"
#include "game/InGameMenuPanel.h"
#include "game/ItemModelGame.h"
#include "game/ItemShelf.h"
#include "game/VrMainMenuPanel.h"
#include "xr/HeadTracking.h"
#include "xr/ViGEmGamepad.h"
#include "xr/VrUiFile.h"

namespace tsv::ingamemenu {
namespace {

namespace dp = tsv::debugpanel;
namespace vm = tsv::vrmainmenu;

std::mutex g_mutex;  // everything below but the atomics

std::wstring g_dir;
Settings g_settings;
bool g_setUp = false;
std::string g_settingsText;   // menu_button.txt as last read ("\x01" when not there)
uint64_t g_settingsRead = 0;  // when it was last read (live: every kSettingsEveryMs)
constexpr uint64_t kSettingsEveryMs = 1000;

struct Added {
    std::string name;
    PageFn content = nullptr;
    RowFn row = nullptr;
    uint64_t refreshMs = 0;
};
std::vector<Added> g_pages;  // in the order added
std::vector<Added> g_openPages;  // the pages as they were when the panel opened

Router g_router;
LetGo g_letGo;
GameMenuWatch g_gameMenu;
Machine g_machine;
bool g_open = false;
bool g_placed = false;
bool g_failed = false;
bool g_paused = false;  // the pause asked this opening
prompt::Panel g_panel;
vm::Follow g_follow;
vm::HeadingGlide g_glide;  // vr_ui.txt menu_glide (R9)
dp::Canvas g_canvas;
bool g_dirty = true;
bool g_bgra = false;
Hand g_hands[2];
int g_dotKey[2] = {-1, -1};
vrmenu::Ray g_rays[2];
float g_rayLength[2] = {0.0f, 0.0f};
float g_eye[3] = {};

std::atomic<bool> g_shown{false};
std::atomic<bool> g_menuScreen{false};
std::atomic<uint64_t> g_shownPage{0};  // NameKey of the added page shown, 0 none (PageShown)
std::atomic<uint64_t> g_shownPageTick{0};  // when the XR thread last said it (a stale one is none)
constexpr uint64_t kShownPageFreshMs = 250;
std::atomic<uint64_t> g_changedPage{0};  // PageChanged: NameKey of the page whose content is to be asked again
// KeepPlayView's pages (g_mutex): name and the near stop asked while it is shown.
struct Keep {
    std::string name;
    float scale = 0.0f;
};
std::vector<Keep> g_keeps;
// The near stop kept for the rest of this opening once a KeepPlayView page was shown (g_mutex):
// leaving that page back to the menu's own never drops the slot to 0 on the way out (09:28:13:
// Back put 0.01 -> 0.00, the camera stopped under the panel), and the close lets go from it.
float g_keepThisOpening = 0.0f;
std::atomic<float> g_stickX{0.0f}, g_stickY{0.0f};  // Stick: the last XR frame's, while shown
PageAsk g_ask;              // OpenPage's (g_mutex)
std::string g_askWhy;       // g_mutex
uint64_t g_contentAt = 0;   // when the shown page's content was last asked (g_mutex)
std::string g_gridSaid;     // the last rows' layout logged (page, rows, how), g_mutex
thread_local Ask t_ask = Ask::Open;
thread_local bool t_inRow = false;      // inside a RowFn (Confirm is heard only there)
thread_local std::string t_confirm;     // Confirm's text, taken after the RowFn returns
dp::Canvas g_toastArt;                  // the confirmation's picture (g_mutex)
uint64_t g_tickAt = 0;                  // the confirmation's light tick, due then (0 none; g_mutex)
int g_tickHand = 1;
constexpr uint64_t kTickAfterMs = 110;  // after the click's own pulse (30 ms), felt as a second tick
constexpr float kTickStrength = 0.22f;
constexpr uint64_t kTickNs = 12000000;

// A page's name as one number (FNV-1a 64), never 0.
uint64_t NameKey(const std::string& name) {
    uint64_t h = 14695981039346656037ull;
    for (const char c : name) {
        h ^= static_cast<uint8_t>(c);
        h *= 1099511628211ull;
    }
    return h ? h : 1;
}

const char* HandName(int hand) {
    switch (hand) {
        case 0: return "the left hand's laser";
        case 1: return "the right hand's laser";
        case 2: return "A";
        case 3: return "B";
    }
    return "?";
}

std::string ReadAll(const std::wstring& path, bool* there) {
    std::ifstream file(path, std::ios::binary);
    if (there) *there = static_cast<bool>(file);
    return file ? std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()) : std::string();
}

// The game's own window (top level, visible, this process's), as the main menu's Quit finds it.
HWND GameWindow() {
    struct Find {
        HWND found = nullptr;
    } find;
    EnumWindows(
        [](HWND window, LPARAM param) -> BOOL {
            DWORD process = 0;
            GetWindowThreadProcessId(window, &process);
            if (process != GetCurrentProcessId() || !IsWindowVisible(window) || GetWindow(window, GW_OWNER)) return TRUE;
            reinterpret_cast<Find*>(param)->found = window;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&find));
    return find.found;
}

// The Equipment page's place until the VR inventory puts its own there (inventory.txt): the
// mod's gear save, read when the page opens (read only).
PageContent EquipmentContent() {
    std::wstring dir;
    {
        std::lock_guard lock(g_mutex);
        dir = g_dir;
    }
    bool there = false;
    const std::string text = ReadAll(dir + L"tsushimavr_gear.json", &there);
    gear::Inventory inv;
    std::string error;
    if (there && !gear::FromJson(text, &inv, &error)) {
        inv = gear::Inventory{};
        if (error.empty()) error = "unreadable";
    }
    return EquipmentPage(inv, there, error);
}

// Under g_mutex.
void AddLocked(const std::string& name, PageFn content, RowFn row, uint64_t refreshMs = 0, int at = -1) {
    for (Added& a : g_pages) {
        if (a.name == name) {
            a.content = content;
            a.row = row;
            a.refreshMs = refreshMs;
            return;
        }
    }
    if (at >= 0 && at < static_cast<int>(g_pages.size())) {
        g_pages.insert(g_pages.begin() + at, Added{name, content, row, refreshMs});
        return;
    }
    g_pages.push_back(Added{name, content, row, refreshMs});
}

bool HasLocked(const std::string& name) {
    for (const Added& a : g_pages) {
        if (a.name == name) return true;
    }
    return false;
}

int FindOpenLocked(const std::string& name) {
    for (size_t i = 0; i < g_openPages.size(); ++i) {
        if (g_openPages[i].name == name) return static_cast<int>(i);
    }
    return -1;
}

void SetPause(bool on) {
    if (g_paused == on) return;
    g_paused = on;
    clockslot::WantMenuPause(on);
}

// Under g_mutex.
void OpenLocked(const XrIn& in, const char* by = "the menu button") {
    // The same pages, in the same places, as the machine keeps (InGameMenu.h OpenedPages).
    std::vector<std::string> names;
    for (const Added& a : g_pages) names.push_back(a.name);
    g_openPages.clear();
    for (const size_t i : OpenedPages(names)) g_openPages.push_back(g_pages[i]);
    g_machine.Open(names);
    g_changedPage.store(0, std::memory_order_relaxed);
    g_open = true;
    g_placed = false;
    g_keepThisOpening = 0.0f;
    g_glide.Stop();
    g_dirty = true;
    g_dotKey[0] = g_dotKey[1] = -1;
    const bool pause = g_settings.pause && !in.cutscene;
    SetPause(pause);
    Log("vr menu (in game): SHOWN by %s: the panel %.1f m ahead; %s; the lasers click with "
        "the triggers, the sticks move the highlight, A clicks, B goes back, the menu button closes it",
        by, static_cast<double>(vm::kDistance), pause                 ? "the game's time stopped (menu_button.txt pause)"
        : in.cutscene         ? "the game's time runs (a cutscene: only its controls are held)"
                              : "the game's time runs (menu_button.txt pause off: only its controls are held)");
}

// Under g_mutex.
void CloseLocked(const char* why) {
    if (!g_open) return;
    g_open = false;
    g_letGo.Arm();
    g_keepThisOpening = 0.0f;
    SetPause(false);
    Log("vr menu (in game): closed (%s); the game's controls come back once everything is let go", why);
}

// menu_button.txt again, live (bout 254: `screen off` changed nothing until a restart). Under
// g_mutex; read at most every kSettingsEveryMs.
void ReloadLocked(uint64_t now) {
    if (!g_setUp || now - g_settingsRead < kSettingsEveryMs) return;
    g_settingsRead = now;
    bool there = false;
    const std::string read = ReadAll(g_dir + kSwitchFile, &there);
    const std::string text = there ? read : std::string("\x01");
    if (text == g_settingsText) return;
    g_settingsText = text;
    g_settings = SettingsFromText(there ? read : std::string());
    Log("vr menu (in game): menu_button.txt %s again: the menu button %s; pause %s; game menu screen %s",
        there ? "read" : "gone (the defaults)",
        g_settings.mode == ButtonMode::Game ? "is the game's START (game)" : "opens the mod's VR menu, never START (vr)",
        g_settings.pause ? "on" : "off", g_settings.screen ? "on (its menus on the floating screen)" : "off");
}

}  // namespace

void Setup(const std::wstring& dir) {
    std::lock_guard lock(g_mutex);
    if (g_setUp) return;
    g_setUp = true;
    g_dir = dir;
    debugpanel::wideglyphs::Install();  // the pages' letters past ASCII (kanji, the o of onryo)
    debugpanel::wideglyphs::WarmBannerLetters();  // the ink look's letters, drawn ahead
    bool there = false;
    const std::string text = ReadAll(dir + kSwitchFile, &there);
    g_settings = SettingsFromText(text);
    g_settingsText = there ? text : std::string("\x01");
    g_settingsRead = GetTickCount64();
    // The read-only Equipment page only as a place holder: the VR inventory's own page, when it
    // was added first, stays (it was replaced by this one before 2026-12-15).
    if (HasLocked(kPageEquipment)) {
        Log("vr menu (in game): the Equipment page is the VR inventory's (kept; the read-only one not put over it)");
    } else {
        AddLocked(kPageEquipment, EquipmentContent, nullptr);
    }
    Log("vr menu (in game): menu_button.txt %s: the menu button %s; pause %s; game menu screen %s",
        there ? "read" : "not there", g_settings.mode == ButtonMode::Game ? "is the game's START (game)"
                                                                          : "opens the mod's VR menu, never START (vr)",
        g_settings.pause ? "on" : "off", g_settings.screen ? "on (its menus on the floating screen)" : "off");
}

Settings Current() {
    std::lock_guard lock(g_mutex);
    return g_settings;
}

void AddPage(const std::string& asked, PageFn content, RowFn row, uint64_t refreshMs, int at) {
    if (asked.empty() || !content) return;
    const std::string name = PageNameNow(asked);  // an old name (before the one-word rule): the new
    std::lock_guard lock(g_mutex);
    AddLocked(name, content, row, refreshMs, at);
    if (HiddenPage(name)) {
        Log("vr menu (in game): page \"%s\" added%s, with no button on the first page: it is opened by its part", name.c_str(),
            refreshMs ? " (its numbers asked again while shown)" : "");
        return;
    }
    int place = 0;
    for (size_t i = 0; i < g_pages.size(); ++i) {
        if (g_pages[i].name == name) place = static_cast<int>(i);
    }
    Log("vr menu (in game): page \"%s\" added%s, place %d of the first page's column%s%s%s", name.c_str(),
        refreshMs ? " (its numbers asked again while shown)" : "", place + 1, name != asked ? " (asked as \"" : "",
        name != asked ? asked.c_str() : "", name != asked ? "\", its old name)" : "");
    if (!OneWord(name)) {
        Log("vr menu (in game): page \"%s\" BREAKS the one-word rule (InGameMenu.h OneWord): its button shows it "
            "anyway; give it one word",
            name.c_str());
    }
}

bool HasPage(const std::string& name) {
    std::lock_guard lock(g_mutex);
    return HasLocked(PageNameNow(name));
}

void OpenPage(const std::string& name, const char* why) {
    if (name.empty()) return;
    std::lock_guard lock(g_mutex);
    g_ask.Ask(PageNameNow(name), GetTickCount64());
    g_askWhy = why && *why ? why : "?";
    Log("vr menu (in game): page \"%s\" asked for (%s)%s", name.c_str(), g_askWhy.c_str(),
        g_open ? "" : ": the panel opens on it once no game menu screen is up");
}

Ask CurrentAsk() { return t_ask; }

void Confirm(const std::string& text) {
    if (t_inRow) t_confirm = text;
}

void PageChanged(const std::string& name) {
    g_changedPage.store(NameKey(PageNameNow(name)), std::memory_order_relaxed);
}

void Close(const char* why) {
    std::lock_guard lock(g_mutex);
    CloseLocked(why && *why ? why : "?");
    g_shown.store(g_open, std::memory_order_relaxed);
    if (!g_open) g_shownPage.store(0, std::memory_order_relaxed);
}

bool Shown() { return g_shown.load(std::memory_order_relaxed); }

void KeepPlayView(const std::string& asked, float timeScale) {
    if (asked.empty()) return;
    const std::string name = PageNameNow(asked);  // an old name (before the one-word rule): the new
    std::lock_guard lock(g_mutex);
    for (Keep& k : g_keeps) {
        if (k.name != name) continue;
        if (k.scale != timeScale) {
            Log("vr menu (in game): page \"%s\" %s", name.c_str(),
                timeScale > 0.0f ? "keeps the play view while shown (the pause a near stop, not 0)"
                                 : "stops the game's time while shown, as the others");
        }
        k.scale = timeScale;
        return;
    }
    g_keeps.push_back(Keep{name, timeScale});
    if (timeScale > 0.0f) {
        Log("vr menu (in game): page \"%s\" keeps the play view while shown (the pause x%.3f, not 0)",
            name.c_str(), timeScale);
    }
}

bool Stick(float* x, float* y) {
    if (!g_shown.load(std::memory_order_relaxed)) return false;
    if (x) *x = g_stickX.load(std::memory_order_relaxed);
    if (y) *y = g_stickY.load(std::memory_order_relaxed);
    return true;
}

bool PageShown(const std::string& name) {
    // The XR thread's word, if it still speaks: a stopped XR loop never leaves a page "shown".
    const uint64_t shown = g_shownPage.load(std::memory_order_relaxed);
    const uint64_t tick = g_shownPageTick.load(std::memory_order_relaxed);
    const uint64_t now = GetTickCount64();
    return shown != 0 && now >= tick && now - tick <= kShownPageFreshMs && shown == NameKey(PageNameNow(name));
}

bool GameMenuScreen() { return g_menuScreen.load(std::memory_order_relaxed); }

XrOut XrUpdate(const XrIn& in) {
    XrOut out;
    // What is done outside the lock (the pages' handlers may take their own).
    Action action = Action::None;
    int page = -1;
    std::string rowId;
    PageFn content = nullptr;
    RowFn row = nullptr;
    Ask ask = Ask::Open;
    {
        std::lock_guard lock(g_mutex);
        // A game menu screen (bout 251): logged, and (screen on) its image on the floating
        // screen and the player's buttons straight to the game.
        const uint64_t now = GetTickCount64();
        ReloadLocked(now);
        const MenuEvent event = g_gameMenu.Update(in.gameMenu, now);
        if (event == MenuEvent::Opened) {
            Log("game menu: OPEN (screen %s; the game's options pause count %d, its time scale %.2f)%s",
                in.gameMenuScreen >= 0 ? gamemenu::ScreenName(in.gameMenuScreen) : "not read: the pause count's sign",
                in.gameMenuCount, in.timeScale,
                g_settings.screen ? ": on the floating screen; the player's buttons and sticks straight to the game"
                                  : " (menu_button.txt screen off: the view as it was)");
        } else if (event == MenuEvent::Closed) {
            Log("game menu: CLOSED after %.1f s (pause count %d, time scale %.2f)",
                static_cast<double>(now - g_gameMenu.since()) / 1000.0, in.gameMenuCount, in.timeScale);
        }
        const bool screen = g_settings.screen && g_gameMenu.up();
        g_menuScreen.store(screen, std::memory_order_relaxed);
        out.gameMenuScreen = screen;

        RouteIn route;
        route.button = in.button;
        route.mode = g_failed ? ButtonMode::Game : g_settings.mode;
        route.open = g_open;
        route.bootMenu = in.bootMenu;
        route.guideOpen = in.guideOpen;
        route.gameMenu = g_gameMenu.up() || in.gameMenu;
        const RouteOut r = g_router.Update(route);
        out.startToGame = r.startToGame;
        if (r.press) Log("vr menu (in game): the menu button: %s", r.why);
        if (r.open) OpenLocked(in);
        if (r.close) CloseLocked("the menu button");
        // The boot's menu took the hands, or the game's menu came up some other way: ours goes.
        if (g_open && (in.bootMenu || g_gameMenu.up())) {
            CloseLocked(in.bootMenu ? "the VR main menu is up" : "a game menu screen came up");
        }
        // A page asked for (OpenPage): shown once the panel may be up.
        int askPage = -1;
        {
            const bool vr = !g_failed && g_settings.mode == ButtonMode::Vr;
            const bool canOpen = g_open || (vr && !in.bootMenu && !in.guideOpen && !in.gameMenu && !g_gameMenu.up());
            std::string name;
            const AskResult ar = g_ask.Update(now, canOpen, &name);
            if (ar == AskResult::Dropped) {
                Log("vr menu (in game): page \"%s\" (%s) NOT shown: the panel could not open for %.1f s (%s)",
                    name.c_str(), g_askWhy.c_str(), static_cast<double>(kPageAskMs) / 1000.0,
                    !vr ? "menu_button.txt game, or no panel" : in.bootMenu ? "the VR main menu is up"
                    : in.guideOpen ? "the controls guide is open" : "a game menu screen stayed up");
            } else if (ar == AskResult::Open) {
                const bool was = g_open;
                if (!g_open) OpenLocked(in, "a page asked for (OpenPage)");
                askPage = FindOpenLocked(name);
                if (askPage >= 0 && g_machine.ShowPage(askPage)) {
                    g_dirty = true;
                    Log("vr menu (in game): page \"%s\" shown (%s)%s", name.c_str(), g_askWhy.c_str(),
                        was ? "" : ": the panel opened on it");
                } else {
                    askPage = -1;
                    Log("vr menu (in game): page \"%s\" (%s) is not one of the panel's pages: the first page", name.c_str(),
                        g_askWhy.c_str());
                }
            }
        }

        if (g_open) {
            if (in.headValid) {
                float fx = 0.0f, fz = -1.0f;
                vm::LevelForward(in.headQ, &fx, &fz);
                float px = 0.0f, pz = -1.0f;
                vm::PanelForward(g_panel, &px, &pz);
                const bool comeRound = g_placed && g_follow.Update(fx, fz, px, pz, in.dt);
                const float glide = vrui::MenuGlide(vrui::Current(g_dir));
                if (!g_placed || (comeRound && !(glide > 0.0f))) {
                    g_panel = vm::Place(in.head, fx, fz);
                    g_placed = true;
                    g_glide.Stop();
                } else if (comeRound) {
                    // vr_ui.txt menu_glide: round to where the player looks, gliding (it jumped).
                    g_glide.Start(px, pz, fx, fz);
                    Log("vr menu (in game): the panel glides round to the head's heading (%.0f deg, %.2f s; "
                        "vr_ui.txt menu_glide)",
                        std::fabs(std::atan2(px * fz - pz * fx, px * fx + pz * fz)) * 57.2958f, glide);
                }
                float gx = 0.0f, gz = -1.0f;
                if (g_glide.Update(in.dt, glide, &gx, &gz)) g_panel = vm::Place(in.head, gx, gz);
                for (int i = 0; i < 3; ++i) g_eye[i] = in.head[i];
            }
            if (g_placed) {
                Input input;
                for (int h = 0; h < 2; ++h) {
                    float distance = 0.0f;
                    input.hand[h] = vm::Aim(g_panel, in.ray[h], in.trigger[h], &distance);
                    g_rays[h] = in.ray[h];
                    g_rayLength[h] = input.hand[h].onPanel ? distance : vm::kLaserFree;
                    g_hands[h] = input.hand[h];
                    const int key = input.hand[h].onPanel ? static_cast<int>(input.hand[h].u * 480.0f) * 1000 +
                                                                 static_cast<int>(input.hand[h].v * 320.0f)
                                                           : -1;
                    if (key != g_dotKey[h]) {
                        g_dotKey[h] = key;
                        g_dirty = true;
                    }
                }
                input.stickY = in.stickY;
                input.a = in.a;
                input.b = in.b;
                const Page before = g_machine.page();
                const Output o = g_machine.Update(input);
                if (o.changed) g_dirty = true;
                for (int h = 0; h < 2; ++h) {
                    if (o.hoverTick[h]) {
                        out.pulse[h] = 0.15f;
                        out.pulseNs[h] = 10000000;
                    }
                }
                if (o.clicked != Item::None) {
                    const int hand = o.clickHand == 0 || o.clickHand == 1 ? o.clickHand : 1;
                    g_tickHand = hand;
                    out.pulse[hand] = o.refused ? 0.3f : 0.6f;
                    out.pulseNs[hand] = o.refused ? 15000000 : 30000000;
                    Log("vr menu (in game): %s clicked with %s%s", ItemName(o.clicked), HandName(o.clickHand),
                        o.refused ? " (greyed: nothing)" : "");
                }
                if (g_machine.page() != before) {
                    const int shown = g_machine.added();
                    Log("vr menu (in game): page %s -> %s%s%s%s", PageName(before), PageName(g_machine.page()),
                        shown >= 0 && shown < static_cast<int>(g_openPages.size()) ? " (\"" : "",
                        shown >= 0 && shown < static_cast<int>(g_openPages.size())
                            ? g_openPages[static_cast<size_t>(shown)].name.c_str()
                            : "",
                        shown >= 0 && shown < static_cast<int>(g_openPages.size()) ? "\")" : "");
                }
                action = o.action;
                page = o.page;
                rowId = o.rowId;
                if (action == Action::OpenPage || action == Action::Row) askPage = -1;  // the player's click wins
                switch (action) {
                    case Action::Close: CloseLocked("B"); break;
                    case Action::Resume: CloseLocked("Resume"); break;
                    case Action::GameMenu:
                        CloseLocked("Game menu: the game's own pause menu");
                        break;
                    case Action::Map: CloseLocked("Map: the game's map"); break;
                    default: break;
                }
            }
        }
        // The confirmation: its tick when due, its picture down when its time is over.
        if (g_tickAt && now >= g_tickAt) {
            g_tickAt = 0;
            if (g_open && out.pulse[g_tickHand] <= 0.0f) {
                out.pulse[g_tickHand] = kTickStrength;
                out.pulseNs[g_tickHand] = kTickNs;
            }
        }
        if (g_open && g_machine.ExpireToast(now)) g_dirty = true;
        if (g_open && askPage >= 0 && action == Action::None) {
            action = Action::OpenPage;
            page = askPage;
        }
        if (g_open && action == Action::None && g_machine.page() == Page::Added) {
            // A page with live numbers: asked again while it is shown.
            const int shown = g_machine.added();
            if (shown >= 0 && shown < static_cast<int>(g_openPages.size())) {
                const Added& a = g_openPages[static_cast<size_t>(shown)];
                // Its part says it changed (PageChanged): at once, not at the next round.
                uint64_t changed = g_changedPage.load(std::memory_order_relaxed);
                const bool asked = changed && changed == NameKey(a.name) &&
                                   g_changedPage.compare_exchange_strong(changed, 0, std::memory_order_relaxed);
                if (asked || (a.refreshMs && now - g_contentAt >= a.refreshMs)) {
                    action = Action::OpenPage;
                    page = shown;
                    ask = Ask::Refresh;
                }
            }
        }
        if (action == Action::Row) ask = Ask::Row;
        if (action == Action::OpenPage || action == Action::Row) {
            g_contentAt = now;
            if (page >= 0 && page < static_cast<int>(g_openPages.size())) {
                content = g_openPages[static_cast<size_t>(page)].content;
                row = g_openPages[static_cast<size_t>(page)].row;
            }
        }
    }
    // The picks done outside the lock.
    switch (action) {
        case Action::GameMenu:
            input::PressStart(input::PressWho::InGameMenu);
            out.pressedStart = true;
            Log("vr menu (in game): Game menu: START sent once (the game's pause menu; the menu button or B closes "
                "it, its screen on the floating screen)");
            break;
        case Action::Map:
            // Not BACK: that is the game's Focus, the focused hearing (MapScroll.h "The game's map").
            xr::AskGameMap("the VR menu's Map row");
            Log("vr menu (in game): Map: the game's map asked (START, then LB to the game menu's Map tab)");
            break;
        case Action::Quit: {
            HWND window = GameWindow();
            const bool sent = window && PostMessageW(window, WM_CLOSE, 0, 0);
            Log("vr menu (in game): Quit game: %s", sent ? "WM_CLOSE sent to the game's window"
                                                        : "the game's window was NOT found");
            std::lock_guard lock(g_mutex);
            if (!sent) g_machine.SetStatus("The game's window was not found: quit from the game's own menu (Game).");
            g_dirty = true;
            break;
        }
        case Action::OpenPage:
        case Action::Row: {
            std::string status;
            bool ok = true;
            std::string confirm;
            if (action == Action::Row) {
                t_inRow = true;
                t_confirm.clear();
                ok = row && row(rowId, &status);
                t_inRow = false;
                confirm.swap(t_confirm);
                if (!ok) confirm.clear();
                Log("vr menu (in game): row \"%s\" of page %d: %s%s%s", rowId.c_str(), page, ok ? "done" : "nothing",
                    status.empty() ? "" : ": ", status.c_str());
                if (!ok) {
                    out.pulse[1] = 0.3f;
                    out.pulseNs[1] = 15000000;
                }
            }
            t_ask = ask;
            const PageContent c = content ? content() : PageContent{};
            t_ask = Ask::Open;
            std::lock_guard lock(g_mutex);
            if (g_open && g_machine.page() == Page::Added && g_machine.added() == page) {
                g_machine.SetContent(c);
                if (!status.empty()) g_machine.SetStatus(status);
                if (!confirm.empty()) {
                    const uint64_t at = GetTickCount64();
                    g_machine.SetToast(confirm, at + kToastMs);
                    ToastArt(&g_toastArt, confirm, g_bgra);
                    g_tickAt = at + kTickAfterMs;
                    Log("vr menu (in game): confirmed: \"%s\" (shown %.1f s at the panel's foot in the banners' look, "
                        "a light tick in %s)",
                        confirm.c_str(), static_cast<double>(kToastMs) / 1000.0,
                        g_tickHand == 0 ? "the left hand" : "the right hand");
                }
                // How the rows are laid out, once per change (a tight or two-column grid, or rows cut).
                if (!c.side && !c.rows.empty()) {
                    const RowGrid grid = RowsLayout(c.lines.size(), c.rows.size());
                    const char* how = grid.columns > 1 ? "tight, in two columns" : grid.Tight() ? "tight" : "full size";
                    const std::string key = std::to_string(page) + "/" + std::to_string(c.lines.size()) + "/" +
                                            std::to_string(c.rows.size()) + "/" + how;
                    if (key != g_gridSaid) {
                        g_gridSaid = key;
                        Log("vr menu (in game): page %d's rows: %zu of %zu shown, %s, under %zu line(s)%s", page,
                            grid.shown, c.rows.size(), how, c.lines.size(),
                            grid.shown < c.rows.size() ? " (the rest NOT shown: too many for the panel)" : "");
                    }
                }
                g_dirty = true;
            }
            break;
        }
        default:
            break;
    }
    {
        std::lock_guard lock(g_mutex);
        // The picture.
        if (g_open) {
            if (g_bgra != in.bgra || g_canvas.width != kWidth) {
                g_bgra = in.bgra;
                g_canvas = dp::Canvas(kWidth, kHeight, g_bgra);
                if (!g_machine.toast().empty()) ToastArt(&g_toastArt, g_machine.toast(), g_bgra);
                g_dirty = true;
            }
            // Inventory v2 (ItemShelf.h): the page's item cells are drawn over the kept picture each
            // time it is sent; a new model picture from the worker (ItemModelGame.cpp) sends it again.
            const bool cells = g_machine.page() == Page::Added && !g_machine.content().models.empty();
            if (cells) {
                static uint64_t seen = 0;
                const uint64_t version = itemmodels::Version();
                if (version != seen) {
                    seen = version;
                    g_dirty = true;
                }
                // A turning model asks for its next step (ItemShelf.h kStepMs: 8 a second at most).
                static int step = -1;
                if (itemshelf::AnyTurning(g_machine.content().models)) {
                    const int now = itemshelf::StepAt(GetTickCount64());
                    if (now != step) {
                        step = now;
                        g_dirty = true;
                    }
                }
            }
            if (g_dirty && g_placed) {
                // vr_ui.txt `style ink` (the default): the ink look (game/MenuInk.h), its picture kept
                // per state, only the lasers' dots drawn when nothing else changed; else as before.
                static menuink::Painter painter;
                static int lastInk = -1;
                const bool ink = menuink::InkMenus(vrui::Current(g_dir));
                if (static_cast<int>(ink) != lastInk) {
                    lastInk = ink;
                    Log("vr menu (in game): drawn in the %s look (vr_ui.txt style)", ink ? "ink" : "old panel");
                }
                Draw(&g_canvas, g_machine, g_hands, g_paused, &g_toastArt, &painter, ink);
                // A cell with no model shows the menu art's icon for it (game/MenuArt.h, the painter's
                // library), in the cell's middle at the size that fits.
                if (!itemshelf::IconSource()) {
                    itemshelf::IconSource() = [](dp::Canvas* c, const itemshelf::Cell& cell, int x, int y, int w, int h) {
                        const int side = w < h ? w : h;
                        return menuart::Draw(c, painter.Art(), cell.icon, x + (w - side) / 2, y + (h - side) / 2, side, side);
                    };
                }
                if (cells) {
                    const itemshelf::Drawn d = itemshelf::DrawCells(&g_canvas, g_machine.content().models,
                                                                    itemmodels::BlitModel, itemshelf::IconSource());
                    static std::string said;
                    const std::string now = std::to_string(g_machine.content().models.size()) + "/" +
                                            std::to_string(d.models) + "/" + std::to_string(d.icons);
                    if (now != said) {
                        said = now;
                        Log("vr menu (in game): %zu item cell(s) on the page: %d with the game's model, %d with an icon, "
                            "%d bare (a model not read yet, or none and no icon)",
                            g_machine.content().models.size(), d.models, d.icons, d.bare);
                    }
                }
            }
        }
        out.shown = g_open;
        if (!g_open) {
            out.held = g_letGo.Update(in.down);
            out.holdPad = out.held.any();
        }
        g_shown.store(g_open, std::memory_order_relaxed);
        const int shownPage = g_open && g_machine.page() == Page::Added ? g_machine.added() : -1;
        g_shownPage.store(shownPage >= 0 && shownPage < static_cast<int>(g_openPages.size())
                              ? NameKey(g_openPages[static_cast<size_t>(shownPage)].name)
                              : 0,
                          std::memory_order_relaxed);
        g_shownPageTick.store(GetTickCount64(), std::memory_order_relaxed);
        g_stickX.store(g_open ? in.stickX : 0.0f, std::memory_order_relaxed);
        g_stickY.store(g_open ? in.stickY : 0.0f, std::memory_order_relaxed);
        // KeepPlayView: the shown page's near stop while the pause is on (0 otherwise), each frame,
        // so the slot follows a page change, a close and a camera that already stopped.
        float keep = 0.0f;
        if (g_open && g_paused && shownPage >= 0 && shownPage < static_cast<int>(g_openPages.size())) {
            const std::string& name = g_openPages[static_cast<size_t>(shownPage)].name;
            for (const Keep& k : g_keeps) {
                if (k.name == name) keep = k.scale;
            }
        }
        keep = KeepFor(g_open && g_paused, keep, &g_keepThisOpening);
        clockslot::WantMenuPauseScale(keep);  // logs each change ("focus: the VR menu's pause at x...")
    }
    return out;
}

const uint32_t* Pixels(bool* changed) {
    std::lock_guard lock(g_mutex);
    if (changed) *changed = g_dirty;
    return g_open && g_placed && g_canvas.width == kWidth ? g_canvas.pixels.data() : nullptr;
}

void PixelsSent() {
    std::lock_guard lock(g_mutex);
    g_dirty = false;
}

bool PanelPose(float position[3], float orientation[4], float size[2]) {
    std::lock_guard lock(g_mutex);
    if (!g_open || !g_placed) return false;
    vm::QuadPose(g_panel, position, orientation, size);
    return true;
}

int Lasers(float position[2][3], float orientation[2][4], float size[2][2]) {
    std::lock_guard lock(g_mutex);
    if (!g_open || !g_placed) return 0;
    int n = 0;
    for (int h = 0; h < 2; ++h) {
        prompt::Panel strip;
        if (!vrmenu::RayStrip(g_rays[h], g_rayLength[h], g_eye, &strip)) continue;
        vm::QuadPose(strip, position[n], orientation[n], size[n]);
        ++n;
    }
    return n;
}

void PanelFailed() {
    std::lock_guard lock(g_mutex);
    if (g_failed) return;
    g_failed = true;
    CloseLocked("its panel could not be made");
    Log("vr menu (in game): its panel could not be made: the menu button is the game's START this start");
}

}  // namespace tsv::ingamemenu
