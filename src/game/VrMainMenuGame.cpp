#include "game/VrMainMenuGame.h"

#include <windows.h>
#include <shlobj.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include "common/Log.h"
#include "debug/WideGlyphs.h"
#include "game/AutoCalibration.h"
#include "game/MainMenuGame.h"
#include "game/PracticeYardGame.h"
#include "game/SeamlessBootGame.h"
#include "game/VrMainMenu.h"
#include "game/VrMainMenuPanel.h"
#include "platform/CrashGuard.h"
#include "xr/VrUiFile.h"

namespace tsv::vrmainmenu {
namespace {

namespace dp = tsv::debugpanel;

std::mutex g_mutex;  // the machine and what the game's thread tells the panel

// The launch's (Setup, the control thread; read after it).
std::atomic<bool> g_wanted{false};
std::atomic<bool> g_menuUp{false};
std::atomic<bool> g_yard{false};  // main_menu.txt `yard` (on by default), with `vr`
std::atomic<bool> g_yardSwitch{true};  // main_menu.txt `yard`, whatever `vr` says
std::wstring g_dir;
std::vector<SaveEntry> g_saves;  // under g_mutex
bool g_hasSave = false;          // under g_mutex: Continue can load something
bool g_autoLoadTicked = false;   // under g_mutex: the box (menu_auto_load=1)

// The auto load's run (VrMainMenu.h AutoRun): the panel up with its spinner while the newest
// save loads; B cancels (the menu in time, else a restart into the menu).
AutoRun g_auto;                  // under g_mutex
std::string g_autoSave;          // under g_mutex: what it loads ("Autosave   2026-12-11 14:12")
std::atomic<bool> g_autoRunning{false};
std::atomic<bool> g_restartTried{false};  // once a launch: B twice never closes the game twice
constexpr uint64_t kSpinStepMs = 90;      // the spinner's step (the panel redrawn at that rate)

// The XR thread's.
Machine g_machine;
bool g_open = false;
bool g_placed = false;  // the panel stands somewhere (placed at the first frame with the head)
bool g_panelFailed = false;
prompt::Panel g_panel;
Follow g_follow;
dp::Canvas g_canvas;
bool g_dirty = true;
bool g_bgra = false;
Hand g_hands[2];
int g_dotKey[2] = {-1, -1};  // where each dot was drawn (to redraw only when it moves)
vrmenu::Ray g_rays[2];
float g_rayLength[2] = {0.0f, 0.0f};
float g_eye[3] = {};

const char* HandName(int hand) {
    return hand == 0 ? "the left hand's laser" : hand == 1 ? "the right hand's laser" : "the stick and A";
}

// The game's thread and the control thread tell the panel something (under g_mutex).
std::string g_pendingStatus;
bool g_pendingRefuse = false;

// A pick for the game's thread (under g_mutex): Continue, Load or New game.
struct Pending {
    Action action = Action::None;
    int slot = -1;
    uint64_t at = 0;
};
Pending g_pending;
// Not taken by the game's thread in this long (the title never up): the realm lifts.
constexpr uint64_t kPickWaitMs = 60000;

std::atomic<StartFreshFn> g_startFresh{nullptr};
std::atomic<SavesRootFn> g_savesRoot{nullptr};
std::atomic<StartFreshOfferedFn> g_startFreshOffered{nullptr};

// Start fresh lit: a handler is there and (when asked) the mod's own save is in use.
bool StartFreshOffered() {
    if (!g_startFresh.load(std::memory_order_relaxed)) return false;
    const StartFreshOfferedFn offered = g_startFreshOffered.load(std::memory_order_relaxed);
    return !offered || offered();
}

// The game's own window (top level, visible, this process's).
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

std::string ReadAll(const std::wstring& path, bool* there) {
    std::ifstream file(path, std::ios::binary);
    if (there) *there = static_cast<bool>(file);
    return file ? std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()) : std::string();
}

std::string Narrow(const std::wstring& w) {
    char out[MAX_PATH * 2] = {};
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, out, sizeof(out), nullptr, nullptr);
    return out;
}

// "2026-12-09 21:14" (local time) of a FILETIME's ticks.
std::string When(uint64_t ticks) {
    FILETIME utc{static_cast<DWORD>(ticks & 0xFFFFFFFFu), static_cast<DWORD>(ticks >> 32)}, local{};
    SYSTEMTIME t{};
    if (!FileTimeToLocalFileTime(&utc, &local) || !FileTimeToSystemTime(&local, &t)) return "";
    char text[32];
    std::snprintf(text, sizeof(text), "%04u-%02u-%02u %02u:%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    return text;
}

// The game's saves' folder of all players, ending in a backslash: the mod-save redirect's
// (SetSavesRoot), else Documents\Ghost of Tsushima DIRECTOR'S CUT, as the game builds it.
std::wstring SavesRoot() {
    if (const SavesRootFn own = g_savesRoot.load(std::memory_order_relaxed)) {
        std::wstring root = own();
        if (!root.empty()) return root;
    }
    PWSTR docs = nullptr;
    std::wstring root;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs)) && docs) {
        root = std::wstring(docs) + L"\\Ghost of Tsushima DIRECTOR'S CUT\\";
    }
    if (docs) CoTaskMemFree(docs);
    return root;
}

// The saves of the player with the newest one (several players: that one, logged), newest first.
std::vector<SaveEntry> ScanSaves(std::string* where) {
    const std::wstring root = SavesRoot();
    std::vector<SaveEntry> best;
    uint64_t bestTime = 0;
    int players = 0;
    if (root.empty()) {
        *where = "the Documents folder is not known";
        return best;
    }
    WIN32_FIND_DATAW user{};
    HANDLE users = FindFirstFileW((root + L"*").c_str(), &user);
    if (users == INVALID_HANDLE_VALUE) {
        *where = "no save folder (" + Narrow(root) + ")";
        return best;
    }
    do {
        if (!(user.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || user.cFileName[0] == L'.') continue;
        const std::wstring dir = root + user.cFileName + L"\\";
        std::vector<SaveFile> files;
        WIN32_FIND_DATAW f{};
        HANDLE h = FindFirstFileW((dir + L"*.sav").c_str(), &f);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            SaveFile s;
            s.name = Narrow(f.cFileName);
            s.writeTime = (static_cast<uint64_t>(f.ftLastWriteTime.dwHighDateTime) << 32) | f.ftLastWriteTime.dwLowDateTime;
            files.push_back(s);
        } while (FindNextFileW(h, &f));
        FindClose(h);
        std::vector<SaveEntry> list = SaveList(files);
        if (list.empty()) continue;
        ++players;
        if (list[0].writeTime >= bestTime) {
            bestTime = list[0].writeTime;
            best = std::move(list);
            *where = "player " + Narrow(user.cFileName);
        }
    } while (FindNextFileW(users, &user));
    FindClose(users);
    if (players > 1) *where += " (the newest of " + std::to_string(players) + " players with saves)";
    if (best.empty()) *where = "no saves in " + Narrow(root);
    for (SaveEntry& e : best) e.label = SlotTitle(e.slot) + "   " + When(e.writeTime);
    return best;
}

// menu_auto_load= into tsushimavr_state.txt (the other keys kept). XR thread.
void SaveAutoLoad(bool on) {
    const std::wstring path = g_dir + kStateFile;
    const std::string text = WithAutoLoad(ReadAll(path, nullptr), on);
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << text;
    Log("vr main menu: Auto load %s (menu_auto_load=%d in tsushimavr_state.txt%s)",
        on ? "ticked: the next launch loads the newest save in the realm (hold B for the menu)"
           : "unticked: the menu at each launch",
        on ? 1 : 0, file ? "" : "; it could NOT be written");
}

void Open(const char* why) {
    const bool fresh = StartFreshOffered();
    const bool yard = g_yard.load(std::memory_order_relaxed);
    if (g_auto.Running()) {
        g_machine.OpenAuto(g_hasSave, g_saves, fresh, yard, AutoLine(g_auto.state(), g_autoSave, g_autoLoadTicked));
    } else {
        g_machine.Open(g_hasSave, g_autoLoadTicked, g_saves, fresh, yard);
    }
    if (!fresh) Log("vr main menu: Start fresh greyed (the mod's own save is not in use this launch)");
    g_open = true;
    g_placed = false;
    g_dirty = true;
    g_dotKey[0] = g_dotKey[1] = -1;
    Log("vr main menu: SHOWN (%s): the panel 1.2 m ahead; the lasers on both hands (trigger clicks), the sticks "
        "move the highlight, A clicks, B %s",
        why, g_auto.Running() ? "cancels the auto load (the spinner by the Auto load box)" : "goes back");
}

}  // namespace

void Setup(const std::wstring& dir) {
    static bool done = false;
    if (done) return;
    done = true;
    g_dir = dir;
    // The ink look's letters (game/MenuInk.h: the serif, Segoe UI, the seals' kanji), the common
    // ones drawn ahead on a thread of their own.
    debugpanel::wideglyphs::Install();
    debugpanel::wideglyphs::WarmBannerLetters();
    bool menuThere = false;
    const std::string menuText = ReadAll(dir + L"main_menu.txt", &menuThere);
    const bool vr = VrFromText(menuText);
    const bool yard = YardFromText(menuText);
    g_yard.store(vr && yard, std::memory_order_relaxed);
    g_yardSwitch.store(yard, std::memory_order_relaxed);
    Log("training yard: main_menu.txt %s: the training yard %s", menuThere ? "read" : "not there",
        yard ? "ON (the in-game menu's Training page)" : "OFF (`yard off`)");
    bool stateThere = false;
    const std::string stateText = ReadAll(dir + kStateFile, &stateThere);
    const AutoLoad autoLoad = AutoLoadFromText(stateText);
    // menu_once=1: the last start's auto load was cancelled with a restart: the menu this once.
    const bool menuOnce = MenuOnceFromText(stateText);
    if (menuOnce) {
        std::ofstream file(dir + kStateFile, std::ios::binary | std::ios::trunc);
        file << WithMenuOnce(stateText, false);
        Log("vr main menu: menu_once=1 in tsushimavr_state.txt (the last start's auto load was cancelled): the menu "
            "this start; the line %s",
            file ? "is dropped (one start only)" : "could NOT be dropped");
    }
    std::string where;
    std::vector<SaveEntry> saves = ScanSaves(&where);
    const bool hasSave = NewestContinue(saves) >= 0;
    const Boot boot = Decide(vr, autoLoad, hasSave, menuOnce);
    {
        std::lock_guard lock(g_mutex);
        g_saves = saves;
        g_hasSave = hasSave;
        g_autoLoadTicked = autoLoad == AutoLoad::On;
        if (boot.autoLoad) {
            const int newest = NewestContinue(saves);
            g_autoSave = newest >= 0 ? saves[static_cast<size_t>(newest)].label : std::string("the newest save");
            g_auto.Start();
            g_autoRunning.store(true, std::memory_order_relaxed);
        }
    }
    g_wanted.store(vr, std::memory_order_relaxed);
    g_menuUp.store(boot.menu, std::memory_order_relaxed);
    if (!vr) {
        Log("vr main menu: OFF (main_menu.txt: vr off): the seamless boot as its own file says");
        return;
    }
    Log("vr main menu: ON (main_menu.txt %s): Auto load %s, %zu save%s (%s)%s", menuThere ? "with no `vr off`" : "not there",
        AutoLoadName(autoLoad), saves.size(), saves.size() == 1 ? "" : "s", where.c_str(),
        hasSave ? "" : ": Continue and Load greyed");
    if (!saves.empty()) {
        const int newest = NewestContinue(saves);
        Log("vr main menu: Continue would load %s",
            newest >= 0 ? saves[static_cast<size_t>(newest)].label.c_str() : "nothing (only backups)");
    }
    Log("vr main menu: the boot: %s", boot.why);
    if (boot.autoLoad) {
        Log("vr main menu: auto load: %s (the panel stays up with a spinner by the Auto load box; B cancels: the "
            "menu before the game's load, a restart into the menu after it)",
            AutoStateName(AutoState::Waiting));
    }
    Log("vr main menu: Training yard %s", yard ? (hasSave ? "offered (main_menu.txt: yard, on by default)"
                                                          : "offered but greyed (no save to load)")
                                               : "greyed (main_menu.txt: yard off)");
}

bool Wanted() { return g_wanted.load(std::memory_order_relaxed); }

bool YardWanted() { return g_yard.load(std::memory_order_relaxed); }

bool YardSwitch() { return g_yardSwitch.load(std::memory_order_relaxed); }

bool MenuUp() { return g_wanted.load(std::memory_order_relaxed) && g_menuUp.load(std::memory_order_relaxed); }

bool AutoRunning() { return g_autoRunning.load(std::memory_order_relaxed); }

void OpenMenu(const char* why) {
    if (!Wanted() || g_menuUp.exchange(true, std::memory_order_relaxed)) return;
    std::lock_guard lock(g_mutex);
    g_open = false;  // opened afresh at the next XR frame
    Log("vr main menu: asked for (%s)", why);
}

void CloseMenu(const char* why) {
    if (!g_menuUp.exchange(false, std::memory_order_relaxed)) return;
    Log("vr main menu: done (%s)", why && *why ? why : "?");
}

namespace {

// The XR thread's frame, under g_mutex: the picks it made in `picked`.
XrOut UpdateLocked(const XrIn& in, Output* picked) {
    XrOut out;
    const bool up = g_menuUp.load(std::memory_order_relaxed) || g_auto.Running();
    if (g_panelFailed || !up) {
        if (g_open) {
            g_open = false;
            Log("vr main menu: hidden (%s)", g_panelFailed ? "its panel could not be made" : "the menu is done");
        }
        return out;
    }
    if (!in.realm) return out;  // no boot cover this frame (tracking lost a moment): kept as it was
    if (!g_open) Open("the realm is up");
    if (!g_pendingStatus.empty()) {
        if (g_pendingRefuse) {
            g_machine.Refuse(g_pendingStatus);
        } else {
            g_machine.SetStatus(g_pendingStatus);
        }
        g_pendingStatus.clear();
        g_pendingRefuse = false;
        g_dirty = true;
    }
    // Where it stands: placed at the first frame with the head, and brought round when the
    // player has looked away for a second.
    if (in.headValid) {
        float fx = 0.0f, fz = -1.0f;
        LevelForward(in.headQ, &fx, &fz);
        float px = 0.0f, pz = -1.0f;
        PanelForward(g_panel, &px, &pz);
        if (!g_placed || g_follow.Update(fx, fz, px, pz, in.dt)) {
            g_panel = Place(in.head, fx, fz);
            Log("vr main menu: the panel %s at (%.2f, %.2f, %.2f)", g_placed ? "comes round" : "is placed",
                g_panel.centre[0], g_panel.centre[1], g_panel.centre[2]);
            g_placed = true;
        }
        for (int i = 0; i < 3; ++i) g_eye[i] = in.head[i];
    }
    if (!g_placed) return out;
    out.shown = true;
    // The auto load's spinner and line.
    if (g_machine.autoRun()) {
        const int spin = static_cast<int>((GetTickCount64() / kSpinStepMs) % kSpinDots);
        if (spin != g_machine.spin()) {
            g_machine.SetSpin(spin);
            g_dirty = true;
        }
        const std::string line = AutoLine(g_auto.state(), g_autoSave, g_autoLoadTicked);
        if (line != g_machine.autoLine()) {
            g_machine.SetAutoLine(line);
            g_dirty = true;
        }
    }

    Input input;
    for (int h = 0; h < 2; ++h) {
        float distance = 0.0f;
        input.hand[h] = Aim(g_panel, in.ray[h], in.trigger[h], &distance);
        g_rays[h] = in.ray[h];
        g_rayLength[h] = input.hand[h].onPanel ? distance : kLaserFree;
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
        const int hand = o.clickHand >= 0 && o.clickHand < 2 ? o.clickHand : 1;
        out.pulse[hand] = o.refused ? 0.3f : 0.6f;
        out.pulseNs[hand] = o.refused ? 15000000 : 30000000;
        Log("vr main menu: %s clicked with %s%s", ItemName(o.clicked), HandName(o.clickHand),
            o.refused ? " (greyed: nothing)" : "");
    }
    if (g_machine.page() != before) {
        Log("vr main menu: page %s -> %s", PageName(before), PageName(g_machine.page()));
    }
    if (o.action != Action::None) {
        Log("vr main menu: pick: %s%s", ActionName(o.action),
            o.slot >= 0 ? (" (slot " + std::to_string(o.slot) + ")").c_str() : "");
    }
    if (o.action == Action::AutoLoadOn || o.action == Action::AutoLoadOff) {
        g_autoLoadTicked = o.action == Action::AutoLoadOn;
        SaveAutoLoad(g_autoLoadTicked);
    }
    if (o.action == Action::Continue || o.action == Action::LoadSlot || o.action == Action::NewGame ||
        o.action == Action::PracticeYard) {
        g_pending = Pending{o.action, o.slot, GetTickCount64()};
        const AutoStep done = g_auto.Finish("a pick from the menu loads");
        if (done.changed) {
            g_autoRunning.store(false, std::memory_order_relaxed);
            Log("vr main menu: auto load: %s (%s)", AutoStateName(g_auto.state()), done.why);
        }
    }
    *picked = o;
    // The picture.
    if (g_bgra != in.bgra || g_canvas.width != kWidth) {
        g_bgra = in.bgra;
        g_canvas = dp::Canvas(kWidth, kHeight, g_bgra);
        g_dirty = true;
    }
    if (g_dirty) {
        // vr_ui.txt `style ink` (the default): the ink look, its picture kept per state (only the
        // lasers' dots drawn when nothing else changed); `style shared|old`: as before.
        static menuink::Painter painter;
        static int lastInk = -1;
        const bool ink = menuink::InkMenus(vrui::Current(g_dir));
        if (static_cast<int>(ink) != lastInk) {
            lastInk = ink;
            Log("vr main menu: drawn in the %s look (vr_ui.txt style)", ink ? "ink" : "old panel");
        }
        Draw(&g_canvas, g_machine, g_hands, &painter, ink);
    }
    return out;
}

// The picks done here (any thread will do), outside g_mutex: Quit, Settings, Start fresh.
void PickNow(const Output& o) {
    switch (o.action) {
        case Action::Quit: {
            HWND window = GameWindow();
            if (window && PostMessageW(window, WM_CLOSE, 0, 0)) {
                Log("vr main menu: Quit: WM_CLOSE sent to the game's window");
            } else {
                Log("vr main menu: Quit: the game's window was NOT found: the realm lifts instead");
                seamless::MenuLift("Quit: the game's window was not found");
                CloseMenu("Quit could not close the game");
            }
            break;
        }
        case Action::Settings:
            // The game's own options: its title (the Options row) or its pause menu, on the
            // floating screen once the realm lifts.
            Log("vr main menu: Settings: the realm lifts onto the game (its Options are on the title)");
            seamless::MenuLift("Settings: the game's options (the realm lifted onto the title)");
            CloseMenu("Settings");
            break;
        case Action::Recalibrate:
            // The prompt, as on the first start: it shows once the game is in play.
            autocal::RequestNow("the VR main menu's Recalibrate");
            Log("vr main menu: Recalibrate: the calibration prompt is asked for (it shows in play)");
            break;
        case Action::StartFresh: {
            std::string message;
            const StartFreshFn fresh = g_startFresh.load(std::memory_order_relaxed);
            if (fresh) {
                const bool ok = fresh(&message);
                Log("vr main menu: Start fresh: %s (%s)", ok ? "done" : "NOT done", message.c_str());
                if (message.empty()) message = ok ? "Fresh: done." : "Fresh could not be done.";
            } else {
                message = "Fresh is coming: a new save of the mod's own.";
                Log("vr main menu: Start fresh: coming (the mod's save is not in this build)");
            }
            std::lock_guard lock(g_mutex);
            g_pendingStatus = message;
            g_pendingRefuse = false;
            break;
        }
        default:
            break;
    }
}

// B while the auto load runs (`untick`: the box unticked instead). Before the game's load:
// the menu in its place (the boot refuses the load). After: the game restarts into the menu.
void CancelAuto(bool untick) {
    AutoState state;
    {
        std::lock_guard lock(g_mutex);
        state = g_auto.state();
    }
    bool inTime = false;
    if (state == AutoState::Waiting) {
        // Up first: the boot's next tick keeps its menu flag (no load taken while it is up).
        g_menuUp.store(true, std::memory_order_relaxed);
        inTime = seamless::CancelAutoLoad();
        if (!inTime) g_menuUp.store(false, std::memory_order_relaxed);
    }
    std::lock_guard lock(g_mutex);
    const AutoStep s = g_auto.Cancel(GetTickCount64(), inTime, untick);
    Log("vr main menu: auto load: %s %s: %s (%s)", untick ? "the box unticked" : "B pressed",
        AutoStateName(state), s.changed ? AutoStateName(g_auto.state()) : "nothing changes", s.why);
    if (!s.changed) return;
    g_dirty = true;
    if (s.showMenu) {
        g_autoRunning.store(false, std::memory_order_relaxed);
        g_machine.EndAuto(untick ? "Auto load is off: pick what to play."
                                 : "Auto load cancelled: pick what to play. (The box stays as it is for the next start.)");
        Log("vr main menu: the menu in the auto load's place: nothing loads until a pick");
    } else if (g_auto.state() == AutoState::Restarting) {
        g_machine.ShowRestart("Cancelling: restarting to the menu",
                              "The game closes and starts again at this menu. Your save is not touched.");
    }
}

// The restart into the menu (once a launch): menu_once=1 in the state file (read back), the
// launcher started to wait for this process and start the game again through Steam, then the
// process ends here, at once: the game writes nothing on the way out (no save, no options),
// and its own close (WM_CLOSE) is not waited for in the middle of its load. Any step failing:
// nothing is closed, the load goes on, and the panel goes.
void RestartToMenu() {
    if (g_restartTried.exchange(true)) return;
    const std::wstring state = g_dir + kStateFile;
    const std::string before = ReadAll(state, nullptr);
    const char* failed = nullptr;
    {
        std::ofstream file(state, std::ios::binary | std::ios::trunc);
        file << WithMenuOnce(before, true);
    }
    if (!MenuOnceFromText(ReadAll(state, nullptr))) failed = "menu_once=1 could not be written to tsushimavr_state.txt";
    const std::wstring exe = g_dir + L"TsushimaVR.exe";
    if (!failed && GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) failed = "TsushimaVR.exe is not in the game folder";
    if (!failed) {
        std::wstring command = L"\"" + exe + L"\" " + kRestartGameArg + L" " + std::to_wstring(GetCurrentProcessId());
        STARTUPINFOW si{sizeof(si)};
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, g_dir.c_str(), &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        } else {
            failed = "the launcher could not be started";
        }
    }
    if (failed) {
        {
            std::ofstream file(state, std::ios::binary | std::ios::trunc);
            file << WithMenuOnce(before, false);
        }
        std::lock_guard lock(g_mutex);
        const AutoStep s = g_auto.RestartFailed();
        g_autoRunning.store(false, std::memory_order_relaxed);
        g_dirty = true;
        Log("vr main menu: auto load: the restart could NOT be done (%s): %s; the game's load goes on", failed,
            s.why);
        return;
    }
    Log("vr main menu: auto load: restarting to the menu: menu_once=1 written, TsushimaVR.exe %ls %lu waits for this "
        "game to end and starts it again through Steam; the game ends now (nothing written on the way out)",
        kRestartGameArg, GetCurrentProcessId());
    LogFlush();
    crash::MarkExited();  // not a crash: the launcher offers no safe mode for it
    TerminateProcess(GetCurrentProcess(), 0);
}

}  // namespace

XrOut XrUpdate(const XrIn& in) {
    Output picked;
    XrOut out;
    bool stale = false;
    bool restart = false;
    bool autoPanel = false;
    // The boot's state, asked before our lock (seamless's lock is never taken under ours).
    const seamless::AutoInfo info = Wanted() ? seamless::Info() : seamless::AutoInfo{};
    {
        std::lock_guard lock(g_mutex);
        if (g_auto.Running() || g_auto.state() == AutoState::Cancelled) {
            const AutoStep step = g_auto.Update(GetTickCount64(), info.loadTaken && !info.menuLoad, info.arriving,
                                                info.holding);
            if (step.changed) {
                Log("vr main menu: auto load: %s (%s)", AutoStateName(g_auto.state()), step.why);
                g_dirty = true;
                if (!g_auto.Running() && g_auto.state() != AutoState::Cancelled) {
                    g_autoRunning.store(false, std::memory_order_relaxed);
                }
                if (g_auto.state() == AutoState::Restarting) {
                    g_menuUp.store(false, std::memory_order_relaxed);
                    g_machine.ShowRestart("Cancelling: restarting to the menu",
                                          "The game closes and starts again at this menu. Your save is not touched.");
                }
            }
            restart = step.restart;
        }
        out = UpdateLocked(in, &picked);
        autoPanel = g_machine.autoRun();
        if (g_pending.action != Action::None && GetTickCount64() - g_pending.at >= kPickWaitMs) {
            stale = true;
            g_pending = Pending{};
        }
    }
    if (stale) {
        Log("vr main menu: the pick was not taken by the game in %.0f s (the title never came up): the realm lifts",
            kPickWaitMs / 1000.0);
        seamless::MenuLift("the menu's pick was not taken by the game");
        CloseMenu("the pick was not taken");
    }
    PickNow(picked);
    // B (or the box unticked) while the auto load runs.
    if (autoPanel && (picked.cancel || picked.action == Action::AutoLoadOff)) {
        CancelAuto(!picked.cancel);
    }
    if (restart) RestartToMenu();
    return out;
}

void GameTick() {
    Pending p;
    {
        std::lock_guard lock(g_mutex);
        p = g_pending;
    }
    if (p.action == Action::None) return;
    // Continue over the boot's own load needs no request; the others wait for the title world
    // (or the loaded world) to take requests. Asked outside g_mutex (seamless's lock is taken
    // before this one on the XR thread).
    // The training yard loads as Continue does, and arms the yard (PracticeYard.h).
    const bool yard = p.action == Action::PracticeYard;
    const bool resume = (p.action == Action::Continue || yard) && seamless::BootLoadQueued();
    if (!resume && !mainmenu::MenuPickReady()) {
        static uint64_t logged = 0;
        if (logged != p.at) {
            logged = p.at;
            Log("vr main menu: %s waits for the title world to take it", ActionName(p.action));
        }
        return;
    }
    {
        std::lock_guard lock(g_mutex);
        if (g_pending.at != p.at || g_pending.action != p.action) return;  // gone (the wait's cap)
        g_pending = Pending{};
    }
    if ((p.action == Action::Continue || yard) && seamless::BootLoadQueued()) {
        Log("vr main menu: %s: the newest save's load the boot queued goes on", ActionName(p.action));
        if (yard) practiceyard::Arm();
        CloseMenu("Continue: the boot's load goes on");
        seamless::MenuResume("Continue over the boot's own load");
        return;
    }
    std::string how;
    bool lasting = false;
    const bool ok = p.action == Action::NewGame ? mainmenu::MenuQueueNewGame(&how, &lasting)
                                                : mainmenu::MenuQueueLoad(p.slot, &how, &lasting);
    if (ok) {
        Log("vr main menu: %s: queued: %s; the realm holds through the load, until Jin, the game's own camera after it, or 60 s", ActionName(p.action), how.c_str());
        if (yard) practiceyard::Arm();
        CloseMenu("the game's load is queued");
        seamless::MenuLoad(how.c_str());
        return;
    }
    Log("vr main menu: %s: NOT queued (%s)%s", ActionName(p.action), how.c_str(),
        lasting ? ": the realm lifts onto the title instead" : ": back to the menu");
    if (lasting) {
        seamless::MenuLift(p.action == Action::NewGame ? "New game could not be called: the title's New Game instead"
                                                       : "the game's load could not be called: the title instead");
        CloseMenu("the pick could not be done");
        return;
    }
    std::lock_guard lock(g_mutex);
    g_pendingStatus = "Not now: " + how + ".";
    g_pendingRefuse = true;
}

void SetStartFresh(StartFreshFn fn) {
    g_startFresh.store(fn, std::memory_order_relaxed);
    Log("vr main menu: Start fresh is %s", fn ? "there (the mod's save)" : "not there");
}

void SetSavesRoot(SavesRootFn fn) { g_savesRoot.store(fn, std::memory_order_relaxed); }

void SetStartFreshOffered(StartFreshOfferedFn fn) { g_startFreshOffered.store(fn, std::memory_order_relaxed); }

const uint32_t* Pixels(bool* changed) {
    std::lock_guard lock(g_mutex);
    if (changed) *changed = g_dirty;
    return g_open && g_canvas.width == kWidth ? g_canvas.pixels.data() : nullptr;
}

void PixelsSent() {
    std::lock_guard lock(g_mutex);
    g_dirty = false;
}

bool PanelPose(float position[3], float orientation[4], float size[2]) {
    std::lock_guard lock(g_mutex);
    if (!g_open) return false;
    QuadPose(g_panel, position, orientation, size);
    return true;
}

int Lasers(float position[2][3], float orientation[2][4], float size[2][2]) {
    std::lock_guard lock(g_mutex);
    if (!g_open) return 0;
    int n = 0;
    for (int h = 0; h < 2; ++h) {
        prompt::Panel strip;
        if (!vrmenu::RayStrip(g_rays[h], g_rayLength[h], g_eye, &strip)) continue;
        QuadPose(strip, position[n], orientation[n], size[n]);
        ++n;
    }
    return n;
}

void PanelFailed() {
    {
        std::lock_guard lock(g_mutex);
        if (g_panelFailed) return;
        g_panelFailed = true;
        // No panel for the auto load's spinner: holding B is its way to the menu again.
        if (g_auto.Finish("its panel could not be made").changed) g_autoRunning.store(false, std::memory_order_relaxed);
    }
    Log("vr main menu: its panel could not be made: no menu this launch; the realm lifts onto the title");
    if (MenuUp()) {
        CloseMenu("the panel could not be made");
        seamless::MenuLift("the menu's panel could not be made: the title instead");
    }
}

}  // namespace tsv::vrmainmenu
