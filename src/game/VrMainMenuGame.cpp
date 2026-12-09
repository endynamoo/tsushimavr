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
#include "game/VrMainMenu.h"
#include "game/VrMainMenuPanel.h"

namespace tsv::vrmainmenu {
namespace {

namespace dp = tsv::debugpanel;

std::mutex g_mutex;  // the machine and what the game's thread tells the panel

// The launch's (Setup, the control thread; read after it).
std::atomic<bool> g_wanted{false};
std::atomic<bool> g_menuUp{false};
std::wstring g_dir;
std::vector<SaveEntry> g_saves;  // under g_mutex
bool g_hasSave = false;          // under g_mutex: Continue can load something
bool g_autoLoadTicked = false;   // under g_mutex: the box (menu_auto_load=1)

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

// The game's saves' folder of all players (ending in '\'): Documents\Ghost of Tsushima
// DIRECTOR'S CUT\, as the game builds it.
std::wstring SavesRoot() {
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
    g_machine.Open(g_hasSave, g_autoLoadTicked, g_saves);
    g_open = true;
    g_placed = false;
    g_dirty = true;
    g_dotKey[0] = g_dotKey[1] = -1;
    Log("vr main menu: SHOWN (%s): the panel 1.2 m ahead; the lasers on both hands (trigger clicks), the sticks "
        "move the highlight, A clicks, B goes back",
        why);
}

}  // namespace

void Setup(const std::wstring& dir) {
    static bool done = false;
    if (done) return;
    done = true;
    g_dir = dir;
    bool menuThere = false;
    const bool vr = VrFromText(ReadAll(dir + L"main_menu.txt", &menuThere));
    bool stateThere = false;
    const AutoLoad autoLoad = AutoLoadFromText(ReadAll(dir + kStateFile, &stateThere));
    std::string where;
    std::vector<SaveEntry> saves = ScanSaves(&where);
    const bool hasSave = NewestContinue(saves) >= 0;
    const Boot boot = Decide(vr, autoLoad, hasSave);
    {
        std::lock_guard lock(g_mutex);
        g_saves = saves;
        g_hasSave = hasSave;
        g_autoLoadTicked = autoLoad == AutoLoad::On;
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
}

bool Wanted() { return g_wanted.load(std::memory_order_relaxed); }

bool MenuUp() { return g_wanted.load(std::memory_order_relaxed) && g_menuUp.load(std::memory_order_relaxed); }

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

XrOut XrUpdate(const XrIn& in) {
    XrOut out;
    std::lock_guard lock(g_mutex);
    const bool up = g_menuUp.load(std::memory_order_relaxed);
    if (!in.realm || g_panelFailed || !up) {
        if (g_open) {
            g_open = false;
            Log("vr main menu: hidden (%s)", g_panelFailed ? "its panel could not be made"
                                             : !up       ? "the menu is done"
                                                         : "the realm lifted");
        }
        return out;
    }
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
    // The picture.
    if (g_bgra != in.bgra || g_canvas.width != kWidth) {
        g_bgra = in.bgra;
        g_canvas = dp::Canvas(kWidth, kHeight, g_bgra);
        g_dirty = true;
    }
    if (g_dirty) Draw(&g_canvas, g_machine, g_hands);
    return out;
}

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
    std::lock_guard lock(g_mutex);
    if (!g_panelFailed) Log("vr main menu: its panel could not be made: no menu this launch");
    g_panelFailed = true;
}

}  // namespace tsv::vrmainmenu
