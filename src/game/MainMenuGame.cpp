#include "game/MainMenuGame.h"
#include "core/PerfHook.h"  // perf/game-thread
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/GameSound.h"

#include <windows.h>
#include <intrin.h>
#include <shlobj.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/GameWrite.h"
#include "game/GameMenuGame.h"
#include "game/MainMenu.h"
#include "game/ModSaveGame.h"
#include "game/SeamlessBoot.h"
#include "game/SeamlessBootGame.h"
#include "game/StoryHideGame.h"
#include "game/VrMainMenuGame.h"
#include "xr/ViGEmGamepad.h"

namespace tsv::mainmenu {
namespace {

// --- The text boxes' layout (docs/MAIN-MENU.md, "Where the text is laid out") ---------------
//
// +0x97AA30 is CTextBox::Layout(box): the text is the box's text id (+0x1B8, a tbid, -1 none)
// looked up in the language package (+0x4F1EF0), or else its own string (+0x1C0); it is given
// as UTF-8 to the layout at +0x5A8610 (r8 = the string + 4, set at +0x97AC21), with the font
// size in xmm6 (stored to the stack at +0x97AC4B). The hook sits at +0x97AC41, after r8 is set
// and before xmm6 is stored: r8 and xmm6 may be changed there, rdi is the box.
constexpr uintptr_t kHookAt = 0x97AC41;
constexpr uintptr_t kCheckFrom = 0x97AC0A;  // the code around the hook, up to the layout call
constexpr uint8_t kCheckCode[] = {
    0xF3, 0x0F, 0x10, 0x87, 0x40, 0x02, 0x00, 0x00, 0x48, 0x8D, 0x8F, 0x48, 0x01, 0x00,
    0x00, 0xF3, 0x0F, 0x10, 0x9F, 0x3C, 0x02, 0x00, 0x00, 0x4C, 0x8D, 0x43, 0x04, 0xF3,
    0x0F, 0x5C, 0x87, 0x38, 0x02, 0x00, 0x00, 0x8B, 0x87, 0x50, 0x02, 0x00, 0x00, 0xF3,
    0x0F, 0x5C, 0x9F, 0x34, 0x02, 0x00, 0x00, 0x8B, 0x97, 0xF0, 0x01, 0x00, 0x00, 0x89,
    0x44, 0x24, 0x38, 0xF3, 0x0F, 0x11, 0x7C, 0x24, 0x30, 0xF3, 0x0F, 0x11, 0x74, 0x24,
    0x28, 0xF3, 0x0F, 0x11, 0x44, 0x24, 0x20, 0xE8, 0xB4, 0xD9, 0xC2, 0xFF};
// The box's text id, read by the same function (+0x97AA3D: mov rbp, [rcx + 0x1B8]).
constexpr uintptr_t kTbidCheckAt = 0x97AA3D;
constexpr uint8_t kTbidCode[] = {0x48, 0x8B, 0xA9, 0xB8, 0x01, 0x00, 0x00};
constexpr uintptr_t kBoxTbid = 0x1B8;

// --- The title world (docs/MAIN-MENU.md, "The background") ---------------------------------
// +0x50FD50 is IsTitleWorld(game): mov rax, <ghost_title's hash>; cmp [rcx + 0x1E9C8], rax;
// sete al; ret. Its caller at +0x659EF9 loads the game object: lea rcx, [rip + ...]
// (+0x1ED1FD0). Both are checked; the global is read from the lea, not assumed.
constexpr uintptr_t kIsTitleAt = 0x50FD50;
constexpr uint8_t kIsTitleCode[] = {0x48, 0xB8, 0xEA, 0x0A, 0xD6, 0xA3, 0x19, 0xF5, 0x62, 0x03, 0x48,
                                    0x39, 0x81, 0xC8, 0xE9, 0x01, 0x00, 0x0F, 0x94, 0xC0, 0xC3};
constexpr uintptr_t kGameLeaAt = 0x659EF9;  // 48 8D 0D <rel32>, then call +0x50FD50
constexpr uintptr_t kWorldHash = 0x1E9C8;

// --- The probe (main_menu.txt "probe") ------------------------------------------------------
constexpr size_t kDump = 0x300;       // bytes logged and watched of each object
constexpr uintptr_t kParent = 0x38;   // the scene object's parent (+0x93B370 reads it)
constexpr int kChain = 8;             // parents followed
constexpr size_t kMaxWatched = 24;
constexpr uint64_t kWatchEveryMs = 100;
constexpr int kNoisyAfter = 4;        // a byte that changed this often is noise (animation)
constexpr int kWatchLineBudget = 800; // lines a launch

// --- The rows (docs/MAIN-MENU.md, "The rows, decoded from bout 190") -----------------------
// box (CTextBox, 0xFD) -> its row (+0x38, type 0x2D) -> the list (+0x38, type 0x2D) -> the
// menu (+0x38, type 0x46). Siblings: next +0x40, previous +0x48. Local position +0x120 (x),
// +0x124 (y); world +0x180, +0x184. The box: text colour +0x1FC, rectangle +0x234..+0x240.
constexpr uintptr_t kBoxVtable = 0x121E728;
constexpr uintptr_t kRowVtable = 0x1142260;
constexpr uintptr_t kMenuVtable = 0x11602F0;
constexpr uintptr_t kNextSibling = 0x40;
constexpr uintptr_t kPrevSibling = 0x48;
constexpr uintptr_t kLocalX = 0x120;
constexpr uintptr_t kLocalY = 0x124;
constexpr uintptr_t kWorldX = 0x180;
constexpr uintptr_t kWorldY = 0x184;
constexpr uintptr_t kBoxColour = 0x1FC;
constexpr uintptr_t kBoxLeft = 0x234;
constexpr uintptr_t kBoxRight = 0x23C;
constexpr float kOffScreen = 4000.0f;     // a blanked row's x moves this far right
constexpr uint64_t kRowsSettleMs = 300;   // the rows' layout burst is over
constexpr int kMaxRewrites = 40;          // the game put a row back this often: it owns it
constexpr int kSkipLineBudget = 160;      // skip and corner lines in the log, a title

// --- The game's load (docs/MAIN-MENU.md, "The game's load, called directly") ---------------
// The script native UserLoadSlot(slot) (+0xD091C0: mov edx, [rdx]; lea rcx, ...; jmp) ->
// +0x99A790 (lea rcx, [the flow +0x1CF52B0]; jmp) -> +0x525BB0 QueueLoadSlot(flow, slot):
// slot -1 is nothing; else a request of kind 5 (+0x523630, which reuses a queued one of the
// same kind) gets the slot at +0x68. The flow keeps its requests at +0x91300 (pointers) and
// +0x91308 (count), the kind at +0x28; +0x51BB00 is "a request of kind 2..6 is queued".
constexpr uintptr_t kUserLoadSlotNative = 0xD091C0;
constexpr uintptr_t kLoadSlotThunk = 0x99A790;
constexpr uintptr_t kNewGameThunk = 0x9933C0;
constexpr uintptr_t kQueueLoadSlot = 0x525BB0;
constexpr uint8_t kQueueLoadSlotCode[] = {
    0x83, 0xFA, 0xFF, 0x74, 0x20, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x45, 0x33, 0xC0,
    0x8B, 0xDA, 0x41, 0x8D, 0x50, 0x05, 0xE8, 0x68, 0xDA, 0xFF, 0xFF, 0x48, 0x85,
    0xC0, 0x74, 0x03, 0x89, 0x58, 0x68, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3};
constexpr uintptr_t kGetRequestAt = 0x523630;
constexpr uint8_t kGetRequestCode[] = {
    0x48, 0x89, 0x74, 0x24, 0x10, 0x48, 0x89, 0x7C, 0x24, 0x18, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x20,
    0x48, 0x8D, 0xB9, 0x00, 0x13, 0x09, 0x00, 0x4D, 0x8B, 0xF0, 0x48, 0x8B, 0x07, 0x8B, 0xF2, 0x48,
    0x63, 0x4F, 0x08, 0x48, 0x8D, 0x0C, 0xC8, 0x48, 0x3B, 0xC1, 0x74, 0x1D, 0x0F, 0x1F, 0x40, 0x00};
constexpr uintptr_t kLoadPendingAt = 0x51BB00;
constexpr uint8_t kLoadPendingCode[] = {
    0x48, 0x63, 0x81, 0x08, 0x13, 0x09, 0x00, 0x85, 0xC0, 0x7E, 0x2F, 0x4C, 0x8B, 0x81, 0x00, 0x13,
    0x09, 0x00, 0x4C, 0x8B, 0xC8, 0x33, 0xC0, 0x66, 0x0F, 0x1F, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x49, 0x8B, 0x08, 0x8B, 0x51, 0x28, 0x83, 0xC2, 0xFE, 0x83, 0xFA, 0x04, 0x76, 0x0F, 0x48, 0xFF,
    0xC0, 0x49, 0x83, 0xC0, 0x08, 0x49, 0x3B, 0xC1, 0x7C, 0xE6, 0x32, 0xC0, 0xC3};
constexpr uintptr_t kFlowRequests = 0x91300;
constexpr uintptr_t kFlowCount = 0x91308;
constexpr uintptr_t kRequestKind = 0x28;

// --- The early load (seamless_boot.txt "early"; captures/SEAMLESS-FAST-2026-12-08.md) -------
// The boot's Finalize (state 7) update, +0x5A26CB: "mov dl, 1; lea rcx, [the game object]; call
// WarpForTitleWorld (+0x50FB20)", returning to +0x5A26D9; then the state goes to 8 (Done). An
// inline hook on WarpForTitleWorld's entry, for that caller only, queues the game's own load of
// the newest save (QueueLoadSlot, as Continue) and skips the title's warp. The flow then asks
// the save's warp (+0x5107A0, as from the title). The boot's tick (+0x5A1E90) calls its update
// at +0x5A1F89 and then tests "state != 8" at +0x5A1F8E (it is called again next frame while
// so): a mid hook there puts the state back to 7 while the early load waits for its warp, so
// the Finalize update calls the hook again each frame on the game's thread: the warp up ends
// the boot with no title; none in 3 s calls the title's warp after all.
// +0x918190 (the game object's warps: [+0x98] an array, [+0xA0] the count) is checked whole.
constexpr uintptr_t kTitleWarpAt = 0x50FB20;
constexpr uint8_t kTitleWarpCode[] = {0x4C, 0x8B, 0xDC, 0x55, 0x53, 0x49, 0x8D, 0xAB, 0xA8, 0xFE,
                                      0xFF, 0xFF, 0x48, 0x81, 0xEC, 0x48, 0x02, 0x00, 0x00};
constexpr uintptr_t kBootTitleCallAt = 0x5A26CB;      // B2 01 48 8D 0D <game> E8 <+0x50FB20>
constexpr uintptr_t kBootTitleCallReturn = 0x5A26D9;
constexpr uintptr_t kBootTickCallAt = 0x5A1F86;       // 48 8B CD E8 <+0x5A24F0>, 83 7D 30 08
constexpr uintptr_t kBootTickTestAt = 0x5A1F8E;
constexpr uint8_t kBootTickTestCode[] = {0x83, 0x7D, 0x30, 0x08, 0x48, 0x8B, 0x7C, 0x24, 0x30};
constexpr uintptr_t kBootUpdate = 0x5A24F0;
constexpr uintptr_t kBootState = 0x30;
constexpr int32_t kBootFinalize = 7;
constexpr int32_t kBootDone = 8;
constexpr uintptr_t kWarpsAt = 0x918190;
constexpr uint8_t kWarpsCode[] = {
    0x48, 0x8B, 0x81, 0x98, 0x00, 0x00, 0x00, 0x48, 0x63, 0x89, 0xA0, 0x00, 0x00, 0x00, 0x48, 0x8D,
    0x0C, 0xC8, 0x48, 0x3B, 0xC1, 0x74, 0x12, 0x4C, 0x8B, 0x00, 0x41, 0x39, 0x50, 0x08, 0x74, 0x0C,
    0x48, 0x83, 0xC0, 0x08, 0x48, 0x3B, 0xC1, 0x75, 0xEE, 0x32, 0xC0, 0xC3, 0xB0, 0x01, 0xC3};
constexpr uintptr_t kGameWarpCount = 0xA0;
constexpr uint64_t kEarlyHoldMs = seamless::kEarlyWaitMs + 3000;  // the boot is never held longer

// --- The game's options pause (docs/MAIN-MENU.md, "The boot menu") --------------------------
// CMenu's SetActive (+0x7D7D10) pauses the game for a menu whose IS_OPTIONS_MENU (+0x7FB) is
// set: at +0x7D7D56 "cmp byte [rcx + 0x7FB], 0; lea rbx, [the game object]; je; mov edx, 4;
// mov rcx, rbx; call Pause" (+0x59B390), which counts reason 4 at game +0x80F40 (+0x59B4CF:
// "test sil, 4; ...; je; inc dword [rbx + 0x80F40]"). Both are checked, and the lea must name
// the game object the title check found. The pause menu open = that count above 0.
constexpr uintptr_t kMenuPauseAt = 0x7D7D56;
constexpr uint8_t kMenuPauseHead[] = {0x80, 0xB9, 0xFB, 0x07, 0x00, 0x00, 0x00, 0x48, 0x8D, 0x1D};
constexpr uint8_t kMenuPauseTail[] = {0x74, 0x12, 0xBA, 0x04, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xCB, 0xE8};
constexpr uintptr_t kPauseFn = 0x59B390;
constexpr uintptr_t kPauseReason4At = 0x59B4CF;
constexpr uint8_t kPauseReason4Code[] = {0x40, 0xF6, 0xC6, 0x04, 0x48, 0x8B, 0xB4, 0x24, 0x80, 0x00,
                                         0x00, 0x00, 0x74, 0x06, 0xFF, 0x83, 0x40, 0x0F, 0x08, 0x00};
constexpr uintptr_t kOptionsPauses = 0x80F40;
constexpr uintptr_t kBoxDirty = 0x269;     // the box's text laid out again at its next update
constexpr uint64_t kMenuCameraMs = 250;    // the menu camera's last image this recent: it is up
constexpr int kBootLineBudget = 200;       // the boot menu's lines in the log, a launch

constexpr uint64_t kMenuGapMs = 3000;  // the menu camera gone this long: a new menu next time
constexpr size_t kMaxLabel = 120;      // longer texts are not labels: never touched

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

bool Copy(uintptr_t from, void* to, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Same(uintptr_t rva, const uint8_t* bytes, size_t n) {
    uint8_t now[128] = {};
    return n <= sizeof(now) && Copy(Base() + rva, now, n) && std::memcmp(now, bytes, n) == 0;
}

// The text at `p` (UTF-8, zero-ended), up to kMaxLabel bytes. False if it cannot be read or is
// longer (a body text, not a label).
bool ReadLabel(uintptr_t p, std::string* out) {
    char buffer[kMaxLabel + 1] = {};
    for (size_t i = 0; i <= kMaxLabel; ++i) {
        if (!Copy(p + i, &buffer[i], 1)) return false;
        if (buffer[i] == '\0') {
            out->assign(buffer, i);
            return true;
        }
    }
    return false;
}

std::atomic<bool> g_on{false};      // main_menu.txt
std::atomic<bool> g_autoOn{false};  // auto_continue.txt
std::atomic<bool> g_ready{false};   // the hook is in (the checks passed)
bool g_installed = false;
safetyhook::MidHook g_hook;

std::atomic<uintptr_t> g_game{0};          // the game object (0: the title check is not there)
std::atomic<bool> g_worldTrusted{true};    // false once a title row came outside "the title"

std::atomic<uint64_t> g_lastMenu{0};      // the menu camera's last image
std::atomic<bool> g_gameplaySeen{false};  // the gameplay camera since this start

std::mutex g_mutex;  // all below
Settings g_settings = Defaults();
std::vector<std::string> g_seen;    // the keys of the labels laid out in this menu
std::vector<std::string> g_logged;  // "<key>|<action>" logged in this menu
std::deque<std::string> g_texts;    // the new texts given to the game: kept for good
AutoSettings g_auto;
AutoState g_autoState;

struct Watched {
    uintptr_t at = 0;
    std::string name;  // "Continue box", "Continue box's parent 1", ...
    uint8_t last[kDump] = {};
    uint8_t changes[kDump] = {};  // how often each byte changed (to kNoisyAfter)
};
std::deque<Watched> g_watched;      // the probe's objects
std::vector<uintptr_t> g_dumped;    // objects already dumped this launch
int g_watchLines = 0;
uint64_t g_lastWatch = 0;

// The title's rows as the hook lays them out (g_mutex).
struct RowSeen {
    uint64_t tbid = 0;
    uintptr_t box = 0;
    uintptr_t row = 0;
    bool blanked = false;
};
std::vector<RowSeen> g_rowsSeen;
uint64_t g_lastRowSeen = 0;

// What the mod does to them (g_mutex): built once a title, from the rows seen.
struct RowPlan {
    uint64_t tbid = 0;    // 0: Options found between its neighbours (its box not seen)
    int rank = -1;        // RowRank
    uintptr_t row = 0;
    uintptr_t box = 0;    // 0: not known
    bool blanked = false;
    float x0 = 0, y0 = 0;  // as the game laid it out
    float x = 0, y = 0;    // the mod's place for it
    int rewrites = 0;
    bool leftAlone = false;
};
struct Plan {
    bool built = false;
    bool off = false;      // a check failed, or the game owns the places: nothing more written
    bool moved = false;    // the places were written at least once
    std::vector<RowPlan> rows;  // top to bottom
    MenuNav nav;  // the cursor past the blanked rows, and Right to Options and back (MainMenu.h)
    uint64_t pushSeen[4] = {};  // the player's pushes (up, down, left, right) already taken
    uint64_t confirmSeen = 0;   // the player's confirm already taken
    bool inputPrimed = false;   // the pushes before the plan are not taken
    int skipLines = 0;
};
Plan g_plan;
// The last plan's rows that were written, kept while the title is up: the title's rows laid out
// again as they were (Back from the game's Options, bout 251) take them at once (RowsTick).
std::vector<RowPlan> g_lastRows;

// The game's load (auto_continue.txt): found by Install (InstallLoad).
std::atomic<uintptr_t> g_flow{0};
using QueueLoadFn = void(__fastcall*)(void* flow, int slot);
QueueLoadFn g_queueLoad = nullptr;
safetyhook::MidHook g_loadHook;
std::atomic<bool> g_ourLoad{false};
bool g_nativeTried = false;  // once a launch (g_mutex)

// The early load (seamless_boot.txt "early"): found by InstallEarly.
safetyhook::InlineHook g_titleWarpHook;
safetyhook::MidHook g_bootTickHook;
std::atomic<bool> g_earlyHold{false};  // the boot held at Finalize while the early load waits
std::atomic<uint64_t> g_earlyAt{0};    // when it was queued (GetTickCount64)
int g_earlyWarps = 0;                  // the game's warps when it was queued (game thread)
bool g_earlyHoldLogged = false;        // the hold's own limit logged (game thread)

// The boot menu (boot_menu.txt): the pause menu opened once after auto-continue's load.
std::atomic<bool> g_bootOn{false};
std::atomic<bool> g_bootSession{false};    // the pause menu is the boot menu now
std::atomic<bool> g_autoLoadTaken{false};  // auto-continue's load was queued or pressed
std::atomic<bool> g_pauseKnown{false};     // the options pause count can be read (Install)
BootSettings g_boot;                       // g_mutex, all below
BootMachine g_bootMachine;
struct BootBox {
    uint64_t tbid = 0;
    uintptr_t box = 0;
    uintptr_t row = 0;   // its parent, when a row (vtable +0x1142260), else 0
    uintptr_t list = 0;  // the row's parent, when the same class, else 0
    std::string label;
    BootRowKind kind = BootRowKind::Other;
};
std::vector<BootBox> g_tabBoxes;   // the pause menu's tab labels (laid out at boot, on the title)
std::vector<BootBox> g_bootBoxes;  // the labels laid out while the boot menu is open
uint64_t g_bootLastBox = 0;
std::vector<std::string> g_bootLogged;
int g_bootLines = 0;
struct BootRowPlan {
    uintptr_t row = 0;
    uintptr_t box = 0;  // 0: never laid out while open
    std::string label;
    bool blanked = false;
    bool start = false;
    float x0 = 0, y0 = 0, x = 0, y = 0;
    bool leftAlone = false;
    int rewrites = 0;
};
struct BootPlan {
    bool built = false;
    bool off = false;
    bool moved = false;
    uintptr_t list = 0;
    std::vector<BootRowPlan> rows;
    SkipMachine skip;
    int lastHigh = -3;     // the highlight last logged (probe)
    uint64_t aSeen = 0;    // the player's A already taken
    bool aPrimed = false;
    bool flatWas = false;  // flat: the confirm key down last image
    bool closeAsked = false;
};
BootPlan g_bootPlan;

const char* Keep(const std::string& text) {
    for (const std::string& t : g_texts) {
        if (t == text) return t.c_str();
    }
    g_texts.push_back(text);
    return g_texts.back().c_str();
}

// The title world is loaded (the game object's world hash), when the check is there.
bool TitleWorld(bool* known) {
    const uintptr_t game = g_game.load(std::memory_order_relaxed);
    uint64_t hash = 0;
    *known = game && g_worldTrusted.load(std::memory_order_relaxed) &&
             Copy(game + kWorldHash, &hash, sizeof(hash));
    return *known && hash == kTitleWorldHash;
}

// The menu camera now or a moment ago, or no gameplay yet since the start (the title's labels
// are laid out before its camera's first image): the first version's test, kept for when the
// title world cannot be read.
bool MenuUp(uint64_t now) {
    const uint64_t last = g_lastMenu.load(std::memory_order_relaxed);
    if (last && now - last < kMenuGapMs) return true;
    return !g_gameplaySeen.load(std::memory_order_relaxed);
}

// The rules act on the title only: the title world when it can be read (the pause menu and
// the game's other screens are never touched), else the menu camera as before.
bool OnTitle(uint64_t now) {
    bool known = false;
    const bool title = TitleWorld(&known);
    return known ? title : MenuUp(now);
}

std::string RvaText(uintptr_t p) {
    char buffer[48];
    const uintptr_t base = Base();
    if (p >= base && p < base + 0x4000000) {
        std::snprintf(buffer, sizeof(buffer), "+0x%llX", static_cast<unsigned long long>(p - base));
    } else {
        std::snprintf(buffer, sizeof(buffer), "%p", reinterpret_cast<void*>(p));
    }
    return buffer;
}

// One object's vtable and type id (read from its slot +0x20's code, never called).
std::string Describe(uintptr_t object) {
    uintptr_t vtable = 0, slot = 0;
    uint8_t code[6] = {};
    uint32_t type = 0;
    std::string out = "vtable ";
    if (!Copy(object, &vtable, sizeof(vtable))) return "unreadable";
    out += RvaText(vtable);
    if (Copy(vtable + 0x20, &slot, sizeof(slot)) && Copy(slot, code, sizeof(code)) &&
        TypeIdOf(code, &type)) {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), ", type 0x%X", type);
        out += buffer;
    }
    return out;
}

// Logs kDump bytes of `object`, once a launch per object (g_mutex held).
void Dump(uintptr_t object, const std::string& name) {
    for (uintptr_t d : g_dumped) {
        if (d == object) return;
    }
    if (g_dumped.size() >= 64) return;
    g_dumped.push_back(object);
    uint8_t bytes[kDump];
    if (!Copy(object, bytes, kDump)) {
        Log("mainmenu: probe: %s %p not readable", name.c_str(), reinterpret_cast<void*>(object));
        return;
    }
    Log("mainmenu: probe: %s %p (%s), 0x%zX bytes:", name.c_str(), reinterpret_cast<void*>(object),
        Describe(object).c_str(), kDump);
    for (size_t i = 0; i < kDump; i += 32) {
        Log("mainmenu: probe:   +%03zX %s", i, Hex(bytes + i, 32).c_str());
    }
}

void Watch(uintptr_t object, const std::string& name) {
    for (const Watched& w : g_watched) {
        if (w.at == object) return;
    }
    if (g_watched.size() >= kMaxWatched) return;
    Watched w;
    w.at = object;
    w.name = name;
    if (!Copy(object, w.last, kDump)) return;
    g_watched.push_back(w);
}

// A title row laid out with "probe": the box, its parent chain (+0x38), the first two
// parents in full; all three watched while the title is up (g_mutex held).
void ProbeRow(uintptr_t box, const std::string& label, uint64_t tbid) {
    for (uintptr_t d : g_dumped) {
        if (d == box) return;  // once a box (a re-layout is not logged again)
    }
    const std::string name = "\"" + label + "\" box (text id " + [&] {
        char b[24];
        std::snprintf(b, sizeof(b), "0x%llX", static_cast<unsigned long long>(tbid));
        return std::string(b);
    }() + ")";
    Dump(box, name);
    Watch(box, name);
    uintptr_t p = box;
    std::string chain;
    for (int i = 1; i <= kChain; ++i) {
        uintptr_t parent = 0;
        if (!Copy(p + kParent, &parent, sizeof(parent)) || parent < 0x10000) break;
        char b[40];
        std::snprintf(b, sizeof(b), " -> [%d] %p ", i, reinterpret_cast<void*>(parent));
        chain += b;
        chain += "(" + Describe(parent) + ")";
        if (i <= 2) {
            const std::string pname = "\"" + label + "\" box's parent " + std::to_string(i);
            Dump(parent, pname);
            Watch(parent, pname);
        }
        p = parent;
    }
    Log("mainmenu: probe: \"%s\" box %p (%s) parents (+0x38):%s", label.c_str(),
        reinterpret_cast<void*>(box), Describe(box).c_str(), chain.empty() ? " none" : chain.c_str());
}

// Every kWatchEveryMs on the title: what changed in the watched objects (the cursor's field
// is what changes when the player moves up and down). Bytes that keep changing are noise.
void WatchTick(uint64_t now, bool title) {
    std::lock_guard lock(g_mutex);
    if (g_watched.empty()) return;
    if (!title) {
        Log("mainmenu: probe: the title is gone: %zu objects no longer watched", g_watched.size());
        g_watched.clear();
        return;
    }
    if (now - g_lastWatch < kWatchEveryMs) return;
    g_lastWatch = now;
    for (size_t k = 0; k < g_watched.size();) {
        Watched& w = g_watched[k];
        uint8_t bytes[kDump];
        if (!Copy(w.at, bytes, kDump)) {
            Log("mainmenu: probe: %s no longer readable", w.name.c_str());
            g_watched.erase(g_watched.begin() + static_cast<long long>(k));
            continue;
        }
        for (const Span& s : Changed(w.last, bytes, kDump, 3)) {
            bool quiet = true;
            for (size_t i = s.from; i < s.to; ++i) {
                if (w.last[i] != bytes[i] && w.changes[i] < 255) ++w.changes[i];
                quiet = quiet && w.changes[i] <= kNoisyAfter;
            }
            if (!quiet || g_watchLines >= kWatchLineBudget) continue;
            ++g_watchLines;
            const size_t n = s.to - s.from > 16 ? 16 : s.to - s.from;
            Log("mainmenu: probe: changed %s +%03zX..+%03zX: %s -> %s", w.name.c_str(), s.from,
                s.to, Hex(w.last + s.from, n).c_str(), Hex(bytes + s.from, n).c_str());
        }
        std::memcpy(w.last, bytes, kDump);
        ++k;
    }
}

// --- The rows: places, and the cursor past the blanked ones ----------------------------------

template <typename T>
bool ReadAt(uintptr_t p, T* v) {
    return Copy(p, v, sizeof(T));
}

bool VtableIs(uintptr_t object, uintptr_t rva) {
    uintptr_t vtable = 0;
    return ReadAt(object, &vtable) && vtable == Base() + rva;
}

bool Finite(float v) { return std::isfinite(v) && std::fabs(v) < 100000.0f; }

// A remembered row of a menu list (the memory gate, core/GameWrite.h): taken again at each write
// with the row's vtable expected, so a row whose memory went to another object (the list rebuilt,
// the menu closed) is not written. The value compare before it (where the game or the mod put it)
// stays the plan's own rule; the generation does not apply (the title's pauses are not a new row).
class MenuRowRef final : public game::GameObjectRef {
public:
    bool TakeRow(uintptr_t row) { return Take(row, Base() + kRowVtable); }
    bool Valid(const char** why = nullptr) const override { return Live(why); }
    const char* Kind() const override { return "menu row"; }
};

const char* RowName(uint64_t tbid, int rank) {
    switch (rank) {
        case 0: return "Continue";
        case 1: return "New Game";
        case 2: return "Enter Legends Mode";
        case 3: return "Load Game";
        case 4: return "Sign in to PlayStation";
        case 5: return "Options";
        case 6: return "Play Credits";
        case 7: return "Quit Game";
        default: return tbid ? "?" : "Options";
    }
}

// One press of the menu's Down (way > 0) or Up, held `ms`: in VR the virtual pad's D-pad, or
// its left stick pushed (`kind` Stick); flat the arrow key, into the game's own window only.
bool PressStep(int way, PressKind kind, unsigned ms) {
    gamesound::QuietFor(ms + 250);  // the skip's presses are silent (the owner, bout 197)
    if (input::Active()) {
        if (kind == PressKind::Stick) {
            input::PushLeftStick(0.0f, way > 0 ? -1.0f : 1.0f, ms);
        } else if (way > 0) {
            input::PressDpadDown(ms, input::PressWho::MainMenu);
        } else {
            input::PressDpadUp(ms, input::PressWho::MainMenu);
        }
        return true;
    }
    HWND window = GetForegroundWindow();
    DWORD process = 0;
    if (!window || !GetWindowThreadProcessId(window, &process) || process != GetCurrentProcessId()) {
        return false;
    }
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = static_cast<WORD>(way > 0 ? VK_DOWN : VK_UP);
    in.ki.wScan = static_cast<WORD>(way > 0 ? 0x50 : 0x48);
    in.ki.dwFlags = KEYEVENTF_EXTENDEDKEY;
    SendInput(1, &in, sizeof(INPUT));
    INPUT up = in;
    up.ki.dwFlags = KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP;
    std::thread([up, ms]() mutable {
        Sleep(ms);
        SendInput(1, &up, sizeof(INPUT));
    }).detach();
    return true;
}

// When the player last held a way to move the menu: the virtual pad's stick or D-pad in VR,
// the arrow keys flat (GetAsyncKeyState also sees the mod's own arrow while it is down, which
// only spaces the next press further).
uint64_t PlayerNavAt(uint64_t now) {
    if (input::Active()) return input::LastPlayerNav();
    static uint64_t lastHeld = 0;  // the game thread only
    for (int vk : {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT}) {
        if (GetAsyncKeyState(vk) & 0x8000) lastHeld = now;
    }
    return lastHeld;
}

// The player's new pushes and confirms since the last image (g_mutex held), for the corner:
// in VR the virtual pad's (the player's own, not the mod's presses); flat the arrow keys, and
// Enter, Space, E or the left mouse button for the confirm (the mod's own arrows are seen too,
// but it never presses Left or Right, and Up and Down on Options are the game's when flat).
void PlayerInput(uint64_t now, NavPush* push, bool* confirm) {
    *push = NavPush::None;
    *confirm = false;
    uint64_t at[4] = {};
    uint64_t a = 0;
    if (input::Active()) {
        for (int i = 0; i < 4; ++i) at[i] = input::LastPlayerPush(i);
        a = input::LastPlayerA();
    } else {
        static bool was[4] = {}, aWas = false;  // the game thread only
        static uint64_t flatAt[4] = {}, flatA = 0;
        const int keys[4] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT};
        for (int i = 0; i < 4; ++i) {
            const bool down = (GetAsyncKeyState(keys[i]) & 0x8000) != 0;
            if (down && !was[i]) flatAt[i] = now;
            was[i] = down;
            at[i] = flatAt[i];
        }
        bool aDown = false;
        for (int vk : {VK_RETURN, VK_SPACE, static_cast<int>('E'), VK_LBUTTON}) {
            aDown = aDown || (GetAsyncKeyState(vk) & 0x8000) != 0;
        }
        if (aDown && !aWas) flatA = now;
        aWas = aDown;
        a = flatA;
    }
    if (!g_plan.inputPrimed) {
        for (int i = 0; i < 4; ++i) g_plan.pushSeen[i] = at[i];
        g_plan.confirmSeen = a;
        g_plan.inputPrimed = true;
        return;
    }
    static const NavPush ways[4] = {NavPush::Up, NavPush::Down, NavPush::Left, NavPush::Right};
    uint64_t newest = 0;
    for (int i = 0; i < 4; ++i) {
        if (at[i] > g_plan.pushSeen[i]) {
            g_plan.pushSeen[i] = at[i];
            if (at[i] >= newest) {
                newest = at[i];
                *push = ways[i];
            }
        }
    }
    if (a > g_plan.confirmSeen) {
        g_plan.confirmSeen = a;
        *confirm = true;
    }
}

// Options' row when it is in the corner and the cursor goes to it by Right: -1 otherwise.
int CornerRow() {
    if (!g_settings.skip || !g_settings.corner || g_plan.off) return -1;
    for (size_t i = 0; i < g_plan.rows.size(); ++i) {
        const RowPlan& r = g_plan.rows[i];
        if (r.rank == 5 && !r.leftAlone && (r.x != r.x0 || r.y != r.y0)) return static_cast<int>(i);
    }
    return -1;
}

void PlanOff(const char* why) {
    g_plan.off = true;
    Log("mainmenu: rows: %s; the rows are left where the game put them", why);
}

// The rows' plan, once the title's rows are laid out (g_mutex held). Every check must pass,
// else nothing is written this title.
void BuildPlan() {
    g_plan = Plan{};
    g_plan.built = true;
    if (g_rowsSeen.size() < 3) return PlanOff("fewer than 3 rows seen");
    const uintptr_t list = [] {
        uintptr_t l = 0;
        ReadAt(g_rowsSeen[0].row + kParent, &l);
        return l;
    }();
    uintptr_t menu = 0;
    if (!VtableIs(list, kRowVtable) || !ReadAt(list + kParent, &menu) || !VtableIs(menu, kMenuVtable)) {
        return PlanOff("the list or its menu is not the shape decoded (vtables +0x1142260, +0x11602F0)");
    }
    for (const RowSeen& r : g_rowsSeen) {
        uintptr_t parent = 0, boxParent = 0;
        uint64_t tbid = 0;
        if (!VtableIs(r.row, kRowVtable) || !ReadAt(r.row + kParent, &parent) || parent != list ||
            !VtableIs(r.box, kBoxVtable) || !ReadAt(r.box + kParent, &boxParent) || boxParent != r.row ||
            !ReadAt(r.box + kBoxTbid, &tbid) || tbid != r.tbid) {
            return PlanOff("a row is not the shape decoded (box -> row -> list)");
        }
    }
    auto isRow = [&](uintptr_t p) {
        uintptr_t parent = 0;
        return p >= 0x10000 && VtableIs(p, kRowVtable) && ReadAt(p + kParent, &parent) && parent == list;
    };
    // The siblings, first to last.
    uintptr_t first = g_rowsSeen[0].row;
    for (int i = 0; i < 32; ++i) {
        uintptr_t prev = 0;
        if (!ReadAt(first + kPrevSibling, &prev) || !isRow(prev)) break;
        first = prev;
    }
    std::vector<uintptr_t> chain;
    for (uintptr_t p = first; isRow(p) && chain.size() < 32;) {
        chain.push_back(p);
        uintptr_t next = 0;
        if (!ReadAt(p + kNextSibling, &next)) break;
        p = next;
    }
    // The rows among them, in the menu's order.
    std::vector<RowPlan> rows;
    std::vector<size_t> unknown;  // chain positions that are no seen row
    for (size_t i = 0; i < chain.size(); ++i) {
        const RowSeen* seen = nullptr;
        for (const RowSeen& r : g_rowsSeen) {
            if (r.row == chain[i]) seen = &r;
        }
        if (!seen) {
            unknown.push_back(i);
            continue;
        }
        RowPlan p;
        p.tbid = seen->tbid;
        p.rank = RowRank(seen->tbid);
        p.row = seen->row;
        p.box = seen->box;
        p.blanked = seen->blanked;
        rows.push_back(p);
    }
    if (rows.size() != g_rowsSeen.size()) return PlanOff("a row seen is not among the list's siblings");
    for (size_t i = 1; i < rows.size(); ++i) {
        if (rows[i].rank <= rows[i - 1].rank) return PlanOff("the rows are not in the order decoded");
    }
    // Options' box is not always laid out on the title (bout 190): its row is the one sibling
    // between the rows before and after it.
    bool haveOptions = false;
    for (const RowPlan& r : rows) haveOptions = haveOptions || r.rank == 5;
    if (!haveOptions) {
        size_t before = 0, after = rows.size();
        while (before < rows.size() && rows[before].rank < 5) ++before;
        after = before;
        if (before > 0 && after < rows.size()) {
            size_t lo = 0, hi = chain.size();
            for (size_t i = 0; i < chain.size(); ++i) {
                if (chain[i] == rows[before - 1].row) lo = i;
                if (chain[i] == rows[after].row) hi = i;
            }
            if (hi == lo + 2) {
                RowPlan p;
                p.rank = 5;
                p.row = chain[lo + 1];
                rows.insert(rows.begin() + static_cast<long long>(before), p);
                haveOptions = true;
            }
        }
    }
    std::vector<float> ys;
    for (RowPlan& r : rows) {
        if (!ReadAt(r.row + kLocalX, &r.x0) || !ReadAt(r.row + kLocalY, &r.y0) || !Finite(r.x0) ||
            !Finite(r.y0)) {
            return PlanOff("a row's place cannot be read");
        }
        r.x = r.x0;
        r.y = r.y0;
        ys.push_back(r.y0);
    }
    if (!EvenSlots(ys)) return PlanOff("the rows are not on evenly spaced slots (the layout decoded)");
    const Settings& s = g_settings;
    std::vector<bool> stays;
    for (const RowPlan& r : rows) stays.push_back(!r.blanked && !(r.rank == 5 && s.corner));
    if (s.collapse) {
        const std::vector<float> to = CompactYs(ys, stays);
        for (size_t i = 0; i < rows.size(); ++i) {
            if (stays[i]) rows[i].y = to[i];
            if (rows[i].blanked) rows[i].x = rows[i].x0 + kOffScreen;
        }
    }
    if (s.corner) {
        float listX = 0, listY = 0, left = 0, right = 0;
        bool width = false;
        for (const RowPlan& r : rows) {
            if (!width && r.box && ReadAt(r.box + kBoxLeft, &left) && ReadAt(r.box + kBoxRight, &right) &&
                Finite(left) && Finite(right) && std::fabs(left + right) < 0.5f && right >= 50.0f &&
                right <= 2000.0f) {
                width = true;
            }
        }
        if (!haveOptions) {
            Log("mainmenu: rows: Options' row not found among the siblings; it stays in its place");
        } else if (!width || !ReadAt(list + kWorldX, &listX) || !ReadAt(list + kWorldY, &listY) ||
                   !Finite(listX) || !Finite(listY)) {
            Log("mainmenu: rows: the list's place or the boxes' width cannot be read; Options stays");
        } else {
            for (RowPlan& r : rows) {
                if (r.rank == 5) CornerLocal(s.cornerX, s.cornerY, right, listX, listY, &r.x, &r.y);
            }
        }
    }
    g_plan.rows = rows;
    std::string text;
    for (const RowPlan& r : rows) {
        char b[160];
        std::snprintf(b, sizeof(b), "%s%s (%.0f, %.0f) -> (%.0f, %.0f)", text.empty() ? "" : "; ",
                      RowName(r.tbid, r.rank), r.x0, r.y0, r.x, r.y);
        text += b;
    }
    Log("mainmenu: rows: %zu rows under list %p (step %.0f): %s", rows.size(),
        reinterpret_cast<void*>(list), ys[0] - ys[1], text.c_str());
}

// The places, every image while the title is up (g_mutex held). A row is written only while it
// is where the game put it or where the mod put it; a game that keeps putting it back owns it.
void ApplyPlan(bool restore) {
    if (g_plan.off) return;
    for (RowPlan& r : g_plan.rows) {
        if (r.leftAlone) continue;
        const float wantX = restore ? r.x0 : r.x;
        const float wantY = restore ? r.y0 : r.y;
        float x = 0, y = 0;
        if (!ReadAt(r.row + kLocalX, &x) || !ReadAt(r.row + kLocalY, &y)) {
            r.leftAlone = true;
            continue;
        }
        if (x == wantX && y == wantY) continue;
        const bool atGame = x == r.x0 && y == r.y0;
        const bool atMod = x == r.x && y == r.y;
        if (!atGame && !atMod) {
            r.leftAlone = true;
            Log("mainmenu: rows: \"%s\" was moved by the game to (%.0f, %.0f); left alone",
                RowName(r.tbid, r.rank), x, y);
            continue;
        }
        if (!restore && atGame && g_plan.moved && ++r.rewrites > kMaxRewrites) {
            // The layout puts it back every image: the places are the game's to keep.
            Log("mainmenu: rows: the game puts \"%s\" back each time (%d writes); the rows are given "
                "back to it",
                RowName(r.tbid, r.rank), kMaxRewrites);
            g_plan.off = false;
            ApplyPlan(true);
            g_plan.off = true;
            return;
        }
        MenuRowRef row;  // remembered since the plan was made (REMEMBERED): through the gate
        if (!row.TakeRow(r.row)) {
            r.leftAlone = true;
            Log("mainmenu: rows: \"%s\" is no longer a row (its memory another object's): left alone, not written",
                RowName(r.tbid, r.rank));
            continue;
        }
        row.WriteValue<float>(kLocalX, wantX, "mainmenu: a title row's place");
        row.WriteValue<float>(kLocalY, wantY, "mainmenu: a title row's place");
    }
    if (!restore) g_plan.moved = true;
}

// The corner's log line (MainMenu.h CornerMachine).
void LogCorner(const CornerOut& c, const char* row, const char* target, const char* origin, bool sent,
               const SkipTiming& timing) {
    const char* way = c.press > 0 ? "Down" : "Up";
    switch (c.event) {
        case CornerEvent::Started:
            Log("mainmenu: rows: Right on \"%s\": %d %s through the menu's order to Options in the corner",
                row, c.presses, c.presses == 1 ? "press" : "presses");
            break;
        case CornerEvent::Queued:
            Log("mainmenu: rows: Right while the cursor moves: to Options once it is on a row");
            break;
        case CornerEvent::Ignored:
            Log("mainmenu: rows: Right on \"%s\": not one of Start, Load Game, Quit Game; nothing", row);
            break;
        case CornerEvent::Pressed:
            Log("mainmenu: rows: corner press %d: %s %s from \"%s\" (to \"%s\")%s", c.presses,
                c.kind == PressKind::Stick ? "the stick" : (input::Active() ? "the D-pad" : "the arrow key"),
                way, row, target, sent ? "" : " (not sent: the game's window is not in front)");
            break;
        case CornerEvent::Stepped:
            Log("mainmenu: rows: the corner press moved it to \"%s\" in %llu ms", row,
                static_cast<unsigned long long>(c.latencyMs));
            break;
        case CornerEvent::Arrived:
            if (c.backHome) {
                Log("mainmenu: rows: the corner press moved it back to \"%s\" in %llu ms: done", row,
                    static_cast<unsigned long long>(c.latencyMs));
            } else {
                Log("mainmenu: rows: the corner press moved it to Options in %llu ms: on Options (A "
                    "opens it; Left, Up or Down back to \"%s\")",
                    static_cast<unsigned long long>(c.latencyMs), origin);
            }
            break;
        case CornerEvent::Returning:
            Log("mainmenu: rows: back from Options: %d %s to \"%s\"", c.presses,
                c.presses == 1 ? "press" : "presses", target);
            break;
        case CornerEvent::Missed:
            Log("mainmenu: rows: the corner press did not move it from \"%s\" in %llu ms; again", row,
                static_cast<unsigned long long>(timing.verifyMs));
            break;
        case CornerEvent::GaveUp:
            Log("mainmenu: rows: %d corner presses did not move it from \"%s\"; the corner lets go",
                timing.tries, row);
            break;
        case CornerEvent::PlayerMoved:
            Log("mainmenu: rows: the cursor went to \"%s\", not where the corner's presses go: the corner "
                "lets go",
                row);
            break;
        case CornerEvent::Opened:
            Log("mainmenu: rows: A on Options: the Options screen has the pad (nothing kept from the game)");
            break;
        case CornerEvent::Closed:
            Log("mainmenu: rows: \"%s\" lit after Options: the title's list has the pad again", row);
            break;
        case CornerEvent::None:
            break;
    }
}

// The cursor: when the highlight lands on a blanked row, one more press the way it went; Right
// to Options in the corner and back (CornerMachine).
void SkipTick(uint64_t now) {
    if (g_plan.rows.empty()) return;
    std::vector<uint32_t> colours;
    std::vector<int> at;  // the row of each colour
    int boxless = -1;
    for (size_t i = 0; i < g_plan.rows.size(); ++i) {
        const RowPlan& r = g_plan.rows[i];
        uint32_t c = 0;
        if (!r.box) {
            boxless = static_cast<int>(i);
            continue;
        }
        if (!ReadAt(r.box + kBoxColour, &c)) return;
        colours.push_back(c);
        at.push_back(static_cast<int>(i));
    }
    const int h = HighlightOf(colours);
    const int n = static_cast<int>(g_plan.rows.size());
    const int last = g_plan.nav.Skip().Last();
    // None of the known boxes lit: the highlight is on the one row whose box is not known, but
    // only when it came there from a row next to it, or was there already (else it is a frame
    // between two rows). The skip now presses on from Options, so it must stay known there.
    int high = h >= 0 ? at[static_cast<size_t>(h)] : -1;
    if (h == -1 && boxless >= 0 && (last == boxless || StepWay(last, boxless, n) != 0)) high = boxless;
    std::vector<bool> blanked;
    for (const RowPlan& r : g_plan.rows) blanked.push_back(r.blanked);
    const SkipTiming timing;
    auto name = [&](int row) {
        return row >= 0 && row < n ? RowName(g_plan.rows[static_cast<size_t>(row)].tbid,
                                             g_plan.rows[static_cast<size_t>(row)].rank)
                                   : "?";
    };
    // Options in the corner: Right to it, Left (or Up, Down) back; Up and Down pass over it.
    const int options = CornerRow();
    NavPush push = NavPush::None;
    bool confirm = false;
    PlayerInput(now, &push, &confirm);
    const NavOut nav = g_plan.nav.Tick(now, high, blanked, options, push, confirm, PlayerNavAt(now),
                                       input::Active(), g_settings.skip, timing);
    const SkipOut& out = nav.skip;
    const CornerOut& corner = nav.corner;
    if (input::Active()) {
        // While it is on a blanked row, or moving to or from Options, the game's confirm would
        // pick a row it passes: A is held back.
        if (nav.holdA) input::HoldBackA(50);
        // The player's Left and Right are the corner's (every way while it moves the cursor or
        // it rests on Options): kept from the game, renewed each image.
        if (nav.holdSides) input::HoldBackNav(100, nav.holdAll);
    }
    bool sent = true;
    if (nav.press != 0) sent = PressStep(nav.press, nav.kind, static_cast<unsigned>(timing.holdMs));
    if (corner.event != CornerEvent::None && g_plan.skipLines < kSkipLineBudget) {
        ++g_plan.skipLines;
        LogCorner(corner, name(corner.row), name(corner.target), name(g_plan.nav.Corner().Origin()), sent,
                  timing);
    }
    if (out.event == SkipEvent::None || g_plan.skipLines >= kSkipLineBudget) return;
    ++g_plan.skipLines;
    const char* down = g_plan.nav.Skip().Way() > 0 ? "Down" : "Up";
    // Options in the corner is passed over by Up and Down, not blanked.
    auto kind = [&](int row) { return row == options && options >= 0 ? "passed-over" : "blanked"; };
    switch (out.event) {
        case SkipEvent::Landed:
            Log("mainmenu: rows: the cursor came to %s \"%s\" (%s): %d %s to \"%s\", once the "
                "player's stick and D-pad are let go",
                kind(out.row), name(out.row), g_plan.nav.Skip().Way() > 0 ? "down" : "up", out.presses,
                out.presses == 1 ? "press" : "presses", name(out.target));
            break;
        case SkipEvent::Jumped:
            Log("mainmenu: rows: the cursor jumped to %s \"%s\" (not one row): which way is not "
                "known, no press",
                kind(out.row), name(out.row));
            break;
        case SkipEvent::Pressed:
            Log("mainmenu: rows: press %d: %s %s, %llu ms after it came to \"%s\"%s", out.presses,
                out.kind == PressKind::Stick ? "the stick" : (input::Active() ? "the D-pad" : "the arrow key"),
                down, static_cast<unsigned long long>(out.waitedMs), name(out.row),
                sent ? "" : " (not sent: the game's window is not in front)");
            break;
        case SkipEvent::Stepped:
            Log("mainmenu: rows: the press moved it to %s \"%s\" in %llu ms", kind(out.row), name(out.row),
                static_cast<unsigned long long>(out.latencyMs));
            break;
        case SkipEvent::Arrived:
            Log("mainmenu: rows: the press moved it to \"%s\" in %llu ms: done", name(out.row),
                static_cast<unsigned long long>(out.latencyMs));
            break;
        case SkipEvent::Missed:
            Log("mainmenu: rows: the press did not move it from \"%s\" in %llu ms; again",
                name(out.row), static_cast<unsigned long long>(timing.verifyMs));
            break;
        case SkipEvent::GaveUp:
            Log("mainmenu: rows: %d presses did not move it from \"%s\"; no more on this row (A is "
                "held back while it is there)",
                timing.tries, name(out.row));
            break;
        case SkipEvent::PlayerMoved:
            Log("mainmenu: rows: the player moved it to \"%s\"", name(out.row));
            break;
        case SkipEvent::None:
            break;
    }
}

// The title's rows laid out again as the last plan had them (bout 251: Back from the game's
// Options): the last plan is kept at once, so the game's own places never show for the settle
// (everything shown for a moment, then collapsed). Only while every row is still where the game
// or the mod put it (g_mutex held).
bool KeepLastPlan() {
    if (g_lastRows.empty()) return false;
    std::vector<RowKey> plan, seen;
    for (const RowPlan& r : g_lastRows) plan.push_back(RowKey{r.row, r.tbid, r.blanked});
    for (const RowSeen& r : g_rowsSeen) seen.push_back(RowKey{r.row, r.tbid, r.blanked});
    if (!RelaidAsBefore(plan, seen)) return false;
    std::vector<RowPlan> rows = g_lastRows;
    for (RowPlan& r : rows) {
        float x = 0, y = 0;
        if (!VtableIs(r.row, kRowVtable) || !ReadAt(r.row + kLocalX, &x) || !ReadAt(r.row + kLocalY, &y) ||
            !((x == r.x0 && y == r.y0) || (x == r.x && y == r.y))) {
            return false;
        }
        for (const RowSeen& s : g_rowsSeen) {
            if (s.row == r.row) r.box = s.box;
        }
        r.rewrites = 0;
        r.leftAlone = false;
    }
    g_plan = Plan{};
    g_plan.built = true;
    g_plan.rows = rows;
    Log("mainmenu: rows: the title's rows laid out again as before (%zu rows): their places kept at once",
        rows.size());
    return true;
}

// Every image (game thread): the rows' places and the cursor while the title is up.
void RowsTick(uint64_t now, bool title) {
    std::lock_guard lock(g_mutex);
    if (!title) {
        if (!g_rowsSeen.empty() || g_plan.built) {
            g_rowsSeen.clear();
            g_plan = Plan{};
        }
        g_lastRows.clear();
        return;
    }
    const bool on = g_on.load(std::memory_order_relaxed);
    if (!on) {
        if (g_plan.moved && !g_plan.off) {
            ApplyPlan(true);
            g_plan.off = true;
            Log("mainmenu: rows: main_menu.txt is gone: the rows are back where the game put them");
        }
        return;
    }
    if (!g_plan.built) {
        if (g_rowsSeen.empty()) return;
        if (!KeepLastPlan()) {
            if (now - g_lastRowSeen < kRowsSettleMs) return;
            BuildPlan();
        }
    }
    if (g_settings.collapse || g_settings.corner) ApplyPlan(false);
    if (g_plan.off) {
        g_lastRows.clear();
    } else if (g_plan.moved) {
        g_lastRows = g_plan.rows;
    }
    SkipTick(now);
}

// --- The game's load ---------------------------------------------------------------------------

// A request of kind 2..6 (new game, load, save) in the flow's queue. `known`: it could be read.
bool LoadQueued(bool* known) {
    *known = false;
    const uintptr_t flow = g_flow.load(std::memory_order_relaxed);
    uintptr_t list = 0;
    int32_t count = 0;
    if (!flow || !ReadAt(flow + kFlowRequests, &list) || !ReadAt(flow + kFlowCount, &count) ||
        count < 0 || count > 256 || (count > 0 && list < 0x10000)) {
        return false;
    }
    *known = true;
    for (int32_t i = 0; i < count; ++i) {
        uintptr_t request = 0;
        int32_t kind = 0;
        if (ReadAt(list + 8 * static_cast<uintptr_t>(i), &request) &&
            ReadAt(request + kRequestKind, &kind) && IsLoadKind(kind)) {
            return true;
        }
    }
    return false;
}

// The newest save of the one player who has saves: <saves>\<steam id>\ (auto.sav,
// manual_NNNN.sav), where <saves> is the folder in use this launch: the mod's TsushimaVR Save
// or Documents\Ghost of Tsushima DIRECTOR'S CUT (save.txt, game/ModSaveGame.h). -1 with `why`
// when it is not clear. `players` (if given): how many player folders hold saves.
int NewestSave(std::string* name, std::string* folderText, const char** why, int* players = nullptr) {
    const std::wstring root = modsave::SavesBase();
    if (root.empty()) {
        *why = "the save folder is not known";
        return -1;
    }
    int found = 0, slot = -1;
    WIN32_FIND_DATAW user{};
    HANDLE users = FindFirstFileW((root + L"*").c_str(), &user);
    if (users == INVALID_HANDLE_VALUE) {
        *why = "the game's save folder is not there";
        return -1;
    }
    do {
        if (!(user.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || user.cFileName[0] == L'.') continue;
        std::vector<SaveFile> files;
        WIN32_FIND_DATAW f{};
        const std::wstring dir = root + user.cFileName + L"\\";
        HANDLE h = FindFirstFileW((dir + L"*.sav").c_str(), &f);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            char narrow[MAX_PATH] = {};
            WideCharToMultiByte(CP_UTF8, 0, f.cFileName, -1, narrow, sizeof(narrow), nullptr, nullptr);
            SaveFile s;
            s.name = narrow;
            s.writeTime = (static_cast<uint64_t>(f.ftLastWriteTime.dwHighDateTime) << 32) |
                          f.ftLastWriteTime.dwLowDateTime;
            files.push_back(s);
        } while (FindNextFileW(h, &f));
        FindClose(h);
        std::string newest;
        const int s = NewestSlot(files, &newest);
        if (s < 0) continue;
        ++found;
        slot = s;
        *name = newest;
        char folder[MAX_PATH] = {};
        WideCharToMultiByte(CP_UTF8, 0, user.cFileName, -1, folder, sizeof(folder), nullptr, nullptr);
        *folderText = folder;
    } while (FindNextFileW(users, &user));
    FindClose(users);
    if (players) *players = found;
    if (found == 0) {
        *why = "no auto.sav or manual_NNNN.sav";
        return -1;
    }
    if (found > 1) {
        *why = "saves of more than one player: which is this one's is not known";
        return -1;
    }
    return slot;
}

bool CallQueueLoad(int slot) {
    const uintptr_t flow = g_flow.load(std::memory_order_relaxed);
    g_ourLoad.store(true, std::memory_order_relaxed);
    bool ok = true;
    __try {
        g_queueLoad(reinterpret_cast<void*>(flow), slot);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    g_ourLoad.store(false, std::memory_order_relaxed);
    return ok;
}

// Every load request the game queues (+0x525BB0's entry): the slot, and whose it is.
void OnQueueLoad(safetyhook::Context& ctx) {
    const int slot = static_cast<int>(static_cast<uint32_t>(ctx.rdx));
    if (slot == -1) return;
    Log("mainmenu: the game queues a load: slot %d (%s.sav)%s", slot, SaveNameOfSlot(slot).c_str(),
        g_ourLoad.load(std::memory_order_relaxed)
            ? ", the mod's auto-continue"
            : ", the game's own (the title's Continue or Load Game)");
}

// The rel32 target of the instruction at `rva` whose displacement is at `rva + at` and which
// ends at `rva + end`.
bool Rel32Target(uintptr_t rva, size_t at, size_t end, uintptr_t* target) {
    int32_t rel = 0;
    if (!ReadAt(Base() + rva + at, &rel)) return false;
    *target = rva + end + static_cast<intptr_t>(rel);
    return true;
}

// The native path's checks; the hook that logs the game's own load requests (g_mutex not held).
void InstallLoad() {
    uint8_t native[14] = {}, thunk[12] = {}, newGame[12] = {};
    uintptr_t toThunk = 0, flow = 0, toQueue = 0, flowNewGame = 0;
    const bool nativeOk = Copy(Base() + kUserLoadSlotNative, native, sizeof(native)) &&
                          native[0] == 0x8B && native[1] == 0x12 && native[2] == 0x48 &&
                          native[3] == 0x8D && native[4] == 0x0D && native[9] == 0xE9 &&
                          Rel32Target(kUserLoadSlotNative, 10, 14, &toThunk) && toThunk == kLoadSlotThunk;
    const bool thunkOk = Copy(Base() + kLoadSlotThunk, thunk, sizeof(thunk)) && thunk[0] == 0x48 &&
                         thunk[1] == 0x8D && thunk[2] == 0x0D && thunk[7] == 0xE9 &&
                         Rel32Target(kLoadSlotThunk, 3, 7, &flow) &&
                         Rel32Target(kLoadSlotThunk, 8, 12, &toQueue) && toQueue == kQueueLoadSlot;
    const bool sameFlow = Copy(Base() + kNewGameThunk, newGame, sizeof(newGame)) && newGame[0] == 0x48 &&
                          newGame[1] == 0x8D && newGame[2] == 0x0D &&
                          Rel32Target(kNewGameThunk, 3, 7, &flowNewGame) && flowNewGame == flow;
    const bool queueOk = Same(kQueueLoadSlot, kQueueLoadSlotCode, sizeof(kQueueLoadSlotCode));
    const bool requestOk = Same(kGetRequestAt, kGetRequestCode, sizeof(kGetRequestCode));
    const bool pendingOk = Same(kLoadPendingAt, kLoadPendingCode, sizeof(kLoadPendingCode));
    if (!(nativeOk && thunkOk && sameFlow && queueOk && requestOk && pendingOk)) {
        Log("mainmenu: the game's load is NOT used (UserLoadSlot +0x%X %s, its thunk +0x%X %s, the "
            "flow %s, QueueLoadSlot +0x%X %s, the request +0x%X %s, the queue +0x%X %s): "
            "auto-continue presses the confirm",
            static_cast<unsigned>(kUserLoadSlotNative), nativeOk ? "matches" : "DIFFERS",
            static_cast<unsigned>(kLoadSlotThunk), thunkOk ? "matches" : "DIFFERS",
            sameFlow ? "matches" : "DIFFERS", static_cast<unsigned>(kQueueLoadSlot),
            queueOk ? "matches" : "DIFFERS", static_cast<unsigned>(kGetRequestAt),
            requestOk ? "matches" : "DIFFERS", static_cast<unsigned>(kLoadPendingAt),
            pendingOk ? "matches" : "DIFFERS");
        return;
    }
    g_flow.store(Base() + flow, std::memory_order_relaxed);
    g_queueLoad = reinterpret_cast<QueueLoadFn>(Base() + kQueueLoadSlot);
    g_loadHook = safetyhook::create_mid(reinterpret_cast<void*>(Base() + kQueueLoadSlot), TSV_PERF_MID(OnQueueLoad, "MainMenuGame: OnQueueLoad"));
    Log("mainmenu: the game's load is there: UserLoadSlot +0x%X -> QueueLoadSlot +0x%X on the flow "
        "+0x%llX (log of the game's own load requests: %s)",
        static_cast<unsigned>(kUserLoadSlotNative), static_cast<unsigned>(kQueueLoadSlot),
        static_cast<unsigned long long>(flow), g_loadHook ? "on" : "NOT, the hook failed");
}

// The game object's warps (running or waiting): -1 when they cannot be read.
int Warps() {
    const uintptr_t game = g_game.load(std::memory_order_relaxed);
    int32_t n = -1;
    if (!game || !g_titleWarpHook || !ReadAt(game + kGameWarpCount, &n) || n < 0 || n > 64) return -1;
    return n;
}

bool WriteInt(uintptr_t p, int32_t v) {
    if (p < 0x10000) return false;
    __try {
        *reinterpret_cast<volatile int32_t*>(p) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The first call from the boot: the game's own load of the newest save instead of the title.
// True when it is queued (the title's warp is then skipped).
bool EarlyQueue() {
    if (!seamless::WantEarly()) return false;
    const char* why = "";
    std::string name, folder;
    int slot = -1;
    bool queueKnown = false;
    const bool queued = LoadQueued(&queueKnown);
    const int warps = Warps();
    std::lock_guard lock(g_mutex);
    if (!g_queueLoad) {
        why = "the game's load: its checks failed (above)";
    } else if (!queueKnown) {
        why = "the game's queue cannot be read";
    } else if (queued) {
        why = "a load is queued already";
    } else if (warps != 0) {
        why = warps < 0 ? "the game's warps cannot be read" : "a warp is up already";
    } else if ((slot = NewestSave(&name, &folder, &why)) >= 0) {
        g_nativeTried = true;
        bool known = false;
        if (CallQueueLoad(slot) && LoadQueued(&known)) {
            g_autoLoadTaken.store(true, std::memory_order_relaxed);
            g_earlyWarps = warps;
            g_earlyHoldLogged = false;
            g_earlyAt.store(GetTickCount64(), std::memory_order_relaxed);
            g_earlyHold.store(true, std::memory_order_relaxed);
            const std::string how = "the game's own load of slot " + std::to_string(slot) + ", " + name +
                                    ", the newest save of player " + folder;
            seamless::NoteEarly(true, how.c_str());
            return true;
        }
        why = "the game's load did not show in its queue";
    }
    seamless::NoteEarly(false, why);
    return false;
}

// WarpForTitleWorld(game, flag) (+0x50FB20). Only the boot's call is changed.
void __fastcall OnTitleWarp(uintptr_t game, uint8_t flag) {
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) != Base() + kBootTitleCallReturn) {
        g_titleWarpHook.call<void>(game, flag);
        return;
    }
    if (!g_earlyHold.load(std::memory_order_relaxed)) {
        if (EarlyQueue()) return;  // the title's warp skipped: the boot held at Finalize
        g_titleWarpHook.call<void>(game, flag);
        return;
    }
    // Each frame while held: the early load's warp, or the title after all.
    const uint64_t now = GetTickCount64();
    const int warps = Warps();
    const bool up = warps > g_earlyWarps;
    switch (seamless::EarlyNext(now, g_earlyAt.load(std::memory_order_relaxed), up)) {
        case seamless::EarlyStep::Wait:
            return;
        case seamless::EarlyStep::Taken:
            g_earlyHold.store(false, std::memory_order_relaxed);
            seamless::NoteEarlyWarp(warps);
            return;  // the boot goes to Done: no title
        case seamless::EarlyStep::Fallback:
            g_earlyHold.store(false, std::memory_order_relaxed);
            seamless::NoteEarlyFallback(warps < 0 ? "the game's warps cannot be read" : "no warp is up");
            g_titleWarpHook.call<void>(game, flag);
            return;
    }
}

// The boot's tick, after its update: while the early load waits, Done (8) back to Finalize (7),
// so the update runs again next frame. Never longer than kEarlyHoldMs.
void OnBootTick(safetyhook::Context& ctx) {
    if (!g_earlyHold.load(std::memory_order_relaxed)) return;
    const uintptr_t boot = ctx.rbp;
    int32_t state = -1;
    if (!ReadAt(boot + kBootState, &state) || state != kBootDone) return;
    const uint64_t at = g_earlyAt.load(std::memory_order_relaxed);
    if (GetTickCount64() - at >= kEarlyHoldMs) {
        g_earlyHold.store(false, std::memory_order_relaxed);
        if (!g_earlyHoldLogged) {
            g_earlyHoldLogged = true;
            Log("mainmenu: early: the boot is let go after %.1f s held (its Finalize never asked again)",
                kEarlyHoldMs / 1000.0);
        }
        return;
    }
    WriteInt(boot + kBootState, kBootFinalize);
}

// The early load's hooks (seamless_boot.txt with "early on"); after InstallLoad.
void InstallEarly() {
    if (!seamless::WantEarly()) return;
    const uintptr_t game = g_game.load(std::memory_order_relaxed);
    uint8_t call[14] = {}, tick[8] = {};
    uintptr_t lea = 0, target = 0, update = 0;
    const bool titleOk = Same(kTitleWarpAt, kTitleWarpCode, sizeof(kTitleWarpCode));
    const bool callOk = Copy(Base() + kBootTitleCallAt, call, sizeof(call)) && call[0] == 0xB2 && call[1] == 0x01 &&
                        call[2] == 0x48 && call[3] == 0x8D && call[4] == 0x0D && call[9] == 0xE8 &&
                        Rel32Target(kBootTitleCallAt + 2, 3, 7, &lea) && game && Base() + lea == game &&
                        Rel32Target(kBootTitleCallAt + 9, 1, 5, &target) && target == kTitleWarpAt;
    const bool tickOk = Copy(Base() + kBootTickCallAt, tick, sizeof(tick)) && tick[0] == 0x48 && tick[1] == 0x8B &&
                        tick[2] == 0xCD && tick[3] == 0xE8 && Rel32Target(kBootTickCallAt + 3, 1, 5, &update) &&
                        update == kBootUpdate && Same(kBootTickTestAt, kBootTickTestCode, sizeof(kBootTickTestCode));
    const bool warpsOk = Same(kWarpsAt, kWarpsCode, sizeof(kWarpsCode));
    if (!(g_queueLoad && titleOk && callOk && tickOk && warpsOk)) {
        Log("mainmenu: early: NOT used (the game's load %s, WarpForTitleWorld +0x%X %s, the boot's call +0x%X %s, "
            "the boot's tick +0x%X %s, the warps +0x%X %s): the title, then its Continue",
            g_queueLoad ? "there" : "NOT there", static_cast<unsigned>(kTitleWarpAt), titleOk ? "matches" : "DIFFERS",
            static_cast<unsigned>(kBootTitleCallAt), callOk ? "matches" : "DIFFERS",
            static_cast<unsigned>(kBootTickCallAt), tickOk ? "matches" : "DIFFERS", static_cast<unsigned>(kWarpsAt),
            warpsOk ? "matches" : "DIFFERS");
        return;
    }
    g_titleWarpHook = safetyhook::create_inline(reinterpret_cast<void*>(Base() + kTitleWarpAt),
                                                reinterpret_cast<void*>(&OnTitleWarp));
    if (g_titleWarpHook) {
        g_bootTickHook = safetyhook::create_mid(reinterpret_cast<void*>(Base() + kBootTickTestAt), TSV_PERF_MID(OnBootTick, "MainMenuGame: OnBootTick"));
    }
    if (!g_titleWarpHook || !g_bootTickHook) {
        g_bootTickHook = {};
        g_titleWarpHook = {};
        Log("mainmenu: early: NOT used (a hook failed): the title, then its Continue");
        return;
    }
    Log("mainmenu: early: ready: at the boot's end (+0x%X) the newest save's load instead of the title's warp; "
        "the title after all if no warp is up in %.0f s",
        static_cast<unsigned>(kBootTitleCallAt), seamless::kEarlyWaitMs / 1000.0);
}

// Presses the confirm once: the virtual pad's A in VR, else the key (flat), and only into the
// game's own window.
bool PressConfirm(ConfirmKey key, const char** how) {
    if (input::Active()) {
        input::PressA(input::PressWho::MainMenu);
        *how = "the virtual pad's A";
        return true;
    }
    HWND window = GetForegroundWindow();
    DWORD process = 0;
    if (!window || !GetWindowThreadProcessId(window, &process) || process != GetCurrentProcessId()) {
        *how = "nothing: the game's window is not in front";
        return false;
    }
    const WORD scan = key == ConfirmKey::Enter ? 0x1C : key == ConfirmKey::Space ? 0x39 : 0x12;
    const WORD vk = key == ConfirmKey::Enter ? VK_RETURN : key == ConfirmKey::Space ? VK_SPACE : 'E';
    INPUT in[2] = {};
    for (INPUT& i : in) {
        i.type = INPUT_KEYBOARD;
        i.ki.wVk = vk;
        i.ki.wScan = scan;
    }
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    // Down now, up a moment later (the game reads the key's state once a frame).
    SendInput(1, &in[0], sizeof(INPUT));
    static INPUT up;
    up = in[1];
    std::thread([] {
        Sleep(90);
        SendInput(1, &up, sizeof(INPUT));
    }).detach();
    *how = key == ConfirmKey::Enter ? "the Enter key" : key == ConfirmKey::Space ? "the Space key" : "the E key";
    return true;
}

void AutoTick(uint64_t now, bool title) {
    // seamless_boot.txt replaces it: its own delay, and no cancel on keyboard or mouse input.
    if (!g_autoOn.load(std::memory_order_relaxed) || seamless::On()) return;
    LASTINPUTINFO info{sizeof(info), 0};
    uint64_t lastInput = 0;
    if (GetLastInputInfo(&info)) {
        // GetTickCount's 32 bits, against GetTickCount64 (the same clock).
        const uint32_t ago = static_cast<uint32_t>(now) - info.dwTime;
        lastInput = ago < now ? now - ago : 0;
    }
    bool queueKnown = false;
    const bool queued = LoadQueued(&queueKnown);
    std::lock_guard lock(g_mutex);
    if (g_autoState.finished) return;
    const int before = g_autoState.pressed;
    const AutoStep step = AutoNext(g_auto, &g_autoState, now, title,
                                   g_gameplaySeen.load(std::memory_order_relaxed), lastInput, queued);
    if (step == AutoStep::Done) {
        Log("mainmenu: auto-continue: done (%s; %d tr%s)", g_autoState.why, g_autoState.pressed,
            g_autoState.pressed == 1 ? "y" : "ies");
    } else if (step == AutoStep::Press && g_auto.how != AutoHow::Input && !g_nativeTried) {
        // The game's own load of the newest save, once a launch, on the game's thread (this is
        // called from the main view's SetPose, as the cutscene skip's clock is).
        g_nativeTried = true;
        const char* why = "";
        std::string name, folder;
        int slot = -1;
        if (!g_queueLoad) {
            why = "its checks failed (above)";
        } else if (!queueKnown) {
            why = "the game's queue cannot be read";
        } else if (queued) {
            why = "a load is queued already";
        } else if ((slot = NewestSave(&name, &folder, &why)) >= 0) {
            const bool called = CallQueueLoad(slot);
            bool known = false;
            if (called && LoadQueued(&known)) {
                g_autoLoadTaken.store(true, std::memory_order_relaxed);  // the boot menu's cue
                g_autoState.finished = true;
                g_autoState.why = "the game's own load is queued";
                Log("mainmenu: auto-continue: Continue on the title for %.1f s: the game's load of "
                    "slot %d (%s, the newest save of player %s) is queued (how %s)",
                    (now - g_autoState.continueAt) / 1000.0, slot, name.c_str(), folder.c_str(),
                    HowText(g_auto.how));
                return;
            }
            why = called ? "the request did not show in the game's queue" : "the call faulted";
        }
        Log("mainmenu: auto-continue: the game's own load is not used (%s)%s", why,
            g_auto.how == AutoHow::Native ? "; nothing is pressed (how native)"
                                          : "; the confirm is pressed instead");
        if (g_auto.how == AutoHow::Native) {
            g_autoState.finished = true;
            g_autoState.why = "the game's load could not be used";
            return;
        }
        const char* how = "";
        const bool sent = PressConfirm(g_auto.key, &how);
        if (!sent) g_autoState.pressed = before;
        if (sent) g_autoLoadTaken.store(true, std::memory_order_relaxed);
        Log("mainmenu: auto-continue: Continue on the title for %.1f s: confirm %s (try %d of %d)",
            (now - g_autoState.continueAt) / 1000.0, how, g_autoState.pressed, g_auto.presses);
    } else if (step == AutoStep::Press) {
        const char* how = "";
        const bool sent = PressConfirm(g_auto.key, &how);
        if (!sent) g_autoState.pressed = before;  // not a try: again when the window is in front
        if (sent) g_autoLoadTaken.store(true, std::memory_order_relaxed);
        Log("mainmenu: auto-continue: Continue on the title for %.1f s: confirm %s (try %d of %d)",
            (now - g_autoState.continueAt) / 1000.0, how, g_autoState.pressed, g_auto.presses);
    }
}

// The seamless boot's load (seamless_boot.txt, SeamlessBoot.h): 0.2 s after Continue is laid
// out, the game's own load of the newest save, as auto-continue does it; else the confirm on
// Continue. Keyboard and mouse input never cancel it (on 2026-12-07 at 12:21 it was cancelled 31
// ms after Continue showed). Game thread.
void SeamlessLoad() {
    if (!seamless::TakeLoad()) return;
    bool queueKnown = false;
    if (LoadQueued(&queueKnown)) {
        seamless::NoteLoad(true, "a load was queued already");
        return;
    }
    // After the early load fell back: its request may have been taken late, its warp waiting
    // behind the title's (a second load would run after it).
    if (seamless::EarlyFailed() && Warps() > 0) {
        seamless::NoteLoad(true, "a warp is up already (the early load's, taken late)");
        return;
    }
    std::lock_guard lock(g_mutex);
    const char* why = "";
    std::string name, folder;
    int slot = -1;
    if (!g_queueLoad) {
        why = "the game's load: its checks failed (above)";
    } else if (!queueKnown) {
        why = "the game's queue cannot be read";
    } else if ((slot = NewestSave(&name, &folder, &why)) >= 0) {
        g_nativeTried = true;
        bool known = false;
        if (CallQueueLoad(slot) && LoadQueued(&known)) {
            g_autoLoadTaken.store(true, std::memory_order_relaxed);
            const std::string how = "the game's own load of slot " + std::to_string(slot) + ", " + name +
                                    ", the newest save of player " + folder;
            seamless::NoteLoad(true, how.c_str());
            return;
        }
        why = "the game's load did not show in its queue";
    }
    const char* how = "";
    const bool sent = PressConfirm(g_auto.key, &how);
    if (sent) g_autoLoadTaken.store(true, std::memory_order_relaxed);
    const std::string text = std::string(why) + "; the confirm instead: " + how;
    seamless::NoteLoad(sent, text.c_str());
}

// --- The boot menu (boot_menu.txt; MainMenu.h BootMachine, docs/MAIN-MENU.md) -------------
// Retired on 2026-12-07 (the owner: the game pauses by itself when the focus goes): the switch
// is ignored and never armed (ReadSwitch logs it); the code stays.

#define BOOT_LOG(...)                                   \
    do {                                                \
        if (g_bootLines < kBootLineBudget) {            \
            ++g_bootLines;                              \
            Log(__VA_ARGS__);                           \
        }                                               \
    } while (0)

// How many options menus hold the game paused (game +0x80F40); -1 when it cannot be read.
int OptionsPauses() {
    const uintptr_t game = g_game.load(std::memory_order_relaxed);
    int32_t n = -1;
    if (!game || !g_pauseKnown.load(std::memory_order_relaxed) || !ReadAt(game + kOptionsPauses, &n) ||
        n < 0 || n > 64) {
        return -1;
    }
    return n;
}

// The pause menu is open: the game's options pause, else (or as well) the menu camera.
bool PauseMenuUp(uint64_t now) {
    const uint64_t last = g_lastMenu.load(std::memory_order_relaxed);
    return OptionsPauses() > 0 || (last && now - last < kMenuCameraMs);
}

// The checks for the options pause count (Install; the game object is known by then).
void InstallPause() {
    const uintptr_t game = g_game.load(std::memory_order_relaxed);
    uintptr_t lea = 0, call = 0;
    const bool head = Same(kMenuPauseAt, kMenuPauseHead, sizeof(kMenuPauseHead));
    const bool tail = Same(kMenuPauseAt + 14, kMenuPauseTail, sizeof(kMenuPauseTail));
    const bool leaOk = head && Rel32Target(kMenuPauseAt + 7, 3, 7, &lea) && game && Base() + lea == game;
    const bool callOk = tail && Rel32Target(kMenuPauseAt + 24, 1, 5, &call) && call == kPauseFn;
    const bool count = Same(kPauseReason4At, kPauseReason4Code, sizeof(kPauseReason4Code));
    g_pauseKnown.store(leaOk && callOk && count, std::memory_order_relaxed);
    Log("mainmenu: the options pause count (game +0x%X) %s (SetActive's pause +0x%X %s, its game object "
        "%s, Pause +0x%X %s)%s",
        static_cast<unsigned>(kOptionsPauses), g_pauseKnown.load() ? "is read" : "is NOT read",
        static_cast<unsigned>(kMenuPauseAt), head && tail ? "matches" : "DIFFERS",
        leaOk ? "matches" : "DIFFERS", static_cast<unsigned>(kPauseReason4At),
        count && callOk ? "matches" : "DIFFERS",
        g_pauseKnown.load() ? "" : ": the boot menu sees the pause menu by its camera only");
}

// Marks a text box for its next layout, so that its label goes through the hook again (blanked
// or given back). Only a box that is still the CTextBox with that text id (g_mutex held).
bool Redo(uintptr_t box, uint64_t tbid) {
    uint64_t now = 0;
    if (!VtableIs(box, kBoxVtable) || !ReadAt(box + kBoxTbid, &now) || now != tbid) return false;
    __try {
        *reinterpret_cast<volatile uint8_t*>(box + kBoxDirty) = 1;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// START in VR (the virtual pad), the Escape key flat (into the game's window only).
bool PressMenuKey(bool close, int tries, const char** how) {
    if (input::Active()) {
        if (close && tries > 1) {
            input::PressB(input::PressWho::MainMenu);  // START did not close it: B backs out of the menu (bout 197)
            *how = "the virtual pad's B";
        } else {
            input::PressStart(input::PressWho::MainMenu);
            *how = "the virtual pad's START";
        }
        return true;
    }
    HWND window = GetForegroundWindow();
    DWORD process = 0;
    if (!window || !GetWindowThreadProcessId(window, &process) || process != GetCurrentProcessId()) {
        *how = "nothing: the game's window is not in front";
        return false;
    }
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = VK_ESCAPE;
    in.ki.wScan = 0x01;
    SendInput(1, &in, sizeof(INPUT));
    INPUT up = in;
    up.ki.dwFlags = KEYEVENTF_KEYUP;
    std::thread([up]() mutable {
        Sleep(90);
        SendInput(1, &up, sizeof(INPUT));
    }).detach();
    *how = "the Escape key";
    return true;
}

const char* KindText(BootRowKind k) {
    return k == BootRowKind::Start ? "Start" : k == BootRowKind::Shown ? "kept" : "other";
}

// A label laid out while the boot menu is open (g_mutex not held). Renames Start, blanks the
// tab bar's labels and the rows the plan took out; notes the rows for the plan.
void BootLayout(safetyhook::Context& ctx, uintptr_t box, uint64_t tbid, const std::string& label,
                uint64_t now) {
    std::lock_guard lock(g_mutex);
    const BootSettings& s = g_boot;
    const BootRowKind kind = BootKind(s, label);
    Action action = Action::Keep;
    const char* why = "no rule";
    if (s.trim && s.tabs && IsPauseTab(tbid)) {
        action = Action::Hide;
        why = "a tab of the tab bar";
    } else if (s.trim && kind == BootRowKind::Start) {
        action = Action::Rename;
        why = "the row shown as Start";
    } else if (kind == BootRowKind::Shown) {
        why = "a row kept";
    }
    if (s.trim && action == Action::Keep && g_bootPlan.built && !g_bootPlan.off) {
        for (const BootRowPlan& r : g_bootPlan.rows) {
            if (r.box == box && r.blanked) {
                action = Action::Hide;
                why = "a row taken out";
            }
        }
    }
    // The row and its list, for the plan.
    uintptr_t row = 0, list = 0;
    if (Copy(box + kParent, &row, sizeof(row)) && row >= 0x10000 && VtableIs(row, kRowVtable)) {
        if (!ReadAt(row + kParent, &list) || !VtableIs(list, kRowVtable)) list = 0;
    } else {
        row = 0;
    }
    if (!IsPauseTab(tbid)) {
        BootBox* seen = nullptr;
        for (BootBox& b : g_bootBoxes) {
            if (b.box == box) seen = &b;
        }
        if (!seen && g_bootBoxes.size() < 256) {
            g_bootBoxes.push_back(BootBox{});
            seen = &g_bootBoxes.back();
            g_bootLastBox = now;
        }
        if (seen) {
            seen->tbid = tbid;
            seen->box = box;
            seen->row = row;
            seen->list = list;
            seen->label = label;
            seen->kind = kind;
        }
    }
    if (s.probe && (kind != BootRowKind::Other || IsPauseTab(tbid) || row)) ProbeRow(box, label, tbid);
    switch (action) {
        case Action::Rename: ctx.r8 = reinterpret_cast<uintptr_t>(Keep("Start")); break;
        case Action::Hide: ctx.r8 = reinterpret_cast<uintptr_t>(kBlank); break;
        default: break;
    }
    if (!s.log && action == Action::Keep) return;
    const std::string mark = Key(label) + "|" + ActionText(action);
    for (const std::string& m : g_bootLogged) {
        if (m == mark) return;
    }
    if (g_bootLogged.size() >= 256) return;
    g_bootLogged.push_back(mark);
    BOOT_LOG("mainmenu: boot: label \"%s\" (text id 0x%llX, box %p, row %p, list %p) %s (%s)", label.c_str(),
             static_cast<unsigned long long>(tbid), reinterpret_cast<void*>(box), reinterpret_cast<void*>(row),
             reinterpret_cast<void*>(list), action == Action::Rename ? "renamed \"Start\"" : ActionText(action),
             why);
}

// The plan for the list that holds the most of Start and the kept rows (g_mutex held).
void BootBuildPlan() {
    g_bootPlan = BootPlan{};
    g_bootPlan.built = true;
    auto off = [](const char* why) {
        g_bootPlan.off = true;
        BOOT_LOG("mainmenu: boot: rows: %s; the rows are the game's", why);
    };
    uintptr_t list = 0;
    int best = 0;
    for (const BootBox& a : g_bootBoxes) {
        if (!a.list) continue;
        int n = 0;
        for (const BootBox& b : g_bootBoxes) {
            if (b.list == a.list && b.kind != BootRowKind::Other) ++n;
        }
        if (n > best) {
            best = n;
            list = a.list;
        }
    }
    if (!list) return off("no list holds Start, Load Game, Options or Quit Game (another tab is shown?)");
    auto isRow = [&](uintptr_t p) {
        uintptr_t parent = 0;
        return p >= 0x10000 && VtableIs(p, kRowVtable) && ReadAt(p + kParent, &parent) && parent == list;
    };
    uintptr_t first = 0;
    for (const BootBox& b : g_bootBoxes) {
        if (b.list == list) first = b.row;
    }
    for (int i = 0; i < 32; ++i) {
        uintptr_t prev = 0;
        if (!ReadAt(first + kPrevSibling, &prev) || !isRow(prev)) break;
        first = prev;
    }
    std::vector<BootRowIn> in;
    std::vector<BootRowPlan> rows;
    for (uintptr_t p = first; isRow(p) && rows.size() < 32;) {
        BootRowPlan r;
        r.row = p;
        BootRowIn x;
        for (const BootBox& b : g_bootBoxes) {
            if (b.row == p) {
                r.box = b.box;
                r.label = b.label;
                x.seen = true;
                x.kind = b.kind;
            }
        }
        if (!ReadAt(p + kLocalX, &r.x0) || !ReadAt(p + kLocalY, &r.y0) || !Finite(r.x0) || !Finite(r.y0)) {
            return off("a row's place cannot be read");
        }
        r.x = r.x0;
        r.y = r.y0;
        x.y = r.y0;
        in.push_back(x);
        rows.push_back(r);
        uintptr_t next = 0;
        if (!ReadAt(p + kNextSibling, &next)) break;
        p = next;
    }
    const BootPlanOut plan = PlanBootRows(in, true);
    if (!plan.ok) return off(plan.why);
    std::string text;
    for (size_t i = 0; i < rows.size(); ++i) {
        BootRowPlan& r = rows[i];
        r.blanked = plan.blanked[i];
        r.start = static_cast<int>(i) == plan.start;
        r.y = plan.ys[i];
        if (r.blanked) r.x = r.x0 + kOffScreen;
        char b[200];
        std::snprintf(b, sizeof(b), "%s\"%s\"%s (%.0f, %.0f) -> (%.0f, %.0f)", text.empty() ? "" : "; ",
                      r.box ? r.label.c_str() : "?", r.start ? " (Start)" : r.blanked ? " (out)" : "", r.x0,
                      r.y0, r.x, r.y);
        text += b;
    }
    g_bootPlan.list = list;
    g_bootPlan.rows = rows;
    BOOT_LOG("mainmenu: boot: rows: %zu under list %p (%s): %s", rows.size(), reinterpret_cast<void*>(list),
             plan.why, text.c_str());
    if (plan.start < 0) BOOT_LOG("mainmenu: boot: rows: no \"%s\" row in it: no Start (B closes it)", g_boot.start.c_str());
    // The rows taken out lose their text at their next layout (the hook blanks them now).
    for (const BootRowPlan& r : g_bootPlan.rows) {
        if (r.blanked && r.box) {
            uint64_t tbid = 0;
            if (ReadAt(r.box + kBoxTbid, &tbid)) Redo(r.box, tbid);
        }
    }
}

// The places (g_mutex held), as the title's ApplyPlan: a row is written only while it is where
// the game or the mod put it; a game that keeps putting it back keeps it.
void BootApply(bool restore) {
    if (g_bootPlan.off) return;
    for (BootRowPlan& r : g_bootPlan.rows) {
        if (r.leftAlone) continue;
        const float wantX = restore ? r.x0 : r.x;
        const float wantY = restore ? r.y0 : r.y;
        float x = 0, y = 0;
        if (!ReadAt(r.row + kLocalX, &x) || !ReadAt(r.row + kLocalY, &y)) {
            r.leftAlone = true;
            continue;
        }
        if (x == wantX && y == wantY) continue;
        const bool atGame = x == r.x0 && y == r.y0;
        const bool atMod = x == r.x && y == r.y;
        if (!atGame && !atMod) {
            r.leftAlone = true;
            BOOT_LOG("mainmenu: boot: rows: \"%s\" was moved by the game to (%.0f, %.0f); left alone",
                     r.label.c_str(), x, y);
            continue;
        }
        if (!restore && atGame && g_bootPlan.moved && ++r.rewrites > kMaxRewrites) {
            BOOT_LOG("mainmenu: boot: rows: the game puts \"%s\" back each time; the rows are given back",
                     r.label.c_str());
            g_bootPlan.off = false;
            BootApply(true);
            g_bootPlan.off = true;
            return;
        }
        MenuRowRef row;  // remembered since the plan was made (REMEMBERED): through the gate
        if (!row.TakeRow(r.row)) {
            r.leftAlone = true;
            BOOT_LOG("mainmenu: boot: rows: \"%s\" is no longer a row (its memory another object's): left alone",
                     r.label.c_str());
            continue;
        }
        row.WriteValue<float>(kLocalX, wantX, "mainmenu: a pause-menu row's place");
        row.WriteValue<float>(kLocalY, wantY, "mainmenu: a pause-menu row's place");
    }
    if (!restore) g_bootPlan.moved = true;
}

// Every image while the boot menu is open (g_mutex held): the plan, the skip past the rows
// taken out, and Start (its A kept from the game; the close asked instead).
void BootRows(uint64_t now) {
    if (!g_boot.trim) return;
    if (!g_bootPlan.built) {
        if (g_bootBoxes.empty() || now - g_bootLastBox < kRowsSettleMs) return;
        BootBuildPlan();
    }
    if (g_bootPlan.off || g_bootPlan.rows.empty()) return;
    BootApply(false);
    std::vector<uint32_t> colours;
    std::vector<int> at;
    std::vector<bool> blanked;
    for (size_t i = 0; i < g_bootPlan.rows.size(); ++i) {
        const BootRowPlan& r = g_bootPlan.rows[i];
        blanked.push_back(r.blanked);
        uint32_t c = 0;
        if (!r.box || !ReadAt(r.box + kBoxColour, &c)) continue;
        colours.push_back(c);
        at.push_back(static_cast<int>(i));
    }
    const int h = HighlightOf(colours);
    const int high = h >= 0 ? at[static_cast<size_t>(h)] : -1;
    if (g_boot.probe && high != g_bootPlan.lastHigh) {
        std::string c;
        for (size_t i = 0; i < colours.size(); ++i) {
            char b[24];
            std::snprintf(b, sizeof(b), "%s%08X", i ? " " : "", colours[i]);
            c += b;
        }
        BOOT_LOG("mainmenu: boot: probe: highlight on %s (colours %s)",
                 high >= 0 ? g_bootPlan.rows[static_cast<size_t>(high)].label.c_str() : "no row seen", c.c_str());
        g_bootPlan.lastHigh = high;
    }
    const SkipTiming timing;
    const SkipOut out = g_bootPlan.skip.Tick(now, high, blanked, PlayerNavAt(now), true, timing);
    const bool onStart = high >= 0 && g_bootPlan.rows[static_cast<size_t>(high)].start;
    if (input::Active() && (out.onBlank || onStart)) input::HoldBackA(60);
    if (out.press != 0) PressStep(out.press, out.kind, static_cast<unsigned>(timing.holdMs));
    if (out.event == SkipEvent::Landed || out.event == SkipEvent::Arrived || out.event == SkipEvent::GaveUp) {
        const BootRowPlan& r = g_bootPlan.rows[static_cast<size_t>(out.row)];
        BOOT_LOG("mainmenu: boot: rows: %s \"%s\"%s",
                 out.event == SkipEvent::Landed  ? "the cursor came to the row taken out"
                 : out.event == SkipEvent::Arrived ? "the skip moved it to"
                                                   : "the skip's presses did not move it from",
                 r.label.c_str(), out.event == SkipEvent::Landed ? ": pressed on past it" : "");
    }
    // Start: the player's new A (VR) or confirm key (flat) while it is lit.
    uint64_t a = 0;
    bool flatNow = false;
    if (input::Active()) {
        a = input::LastPlayerA();
    } else {
        for (int vk : {VK_RETURN, VK_SPACE, static_cast<int>('E')}) {
            flatNow = flatNow || (GetAsyncKeyState(vk) & 0x8000) != 0;
        }
    }
    if (!g_bootPlan.aPrimed) {
        g_bootPlan.aSeen = a;
        g_bootPlan.flatWas = flatNow;
        g_bootPlan.aPrimed = true;
        return;
    }
    const bool pressed = input::Active() ? a > g_bootPlan.aSeen : flatNow && !g_bootPlan.flatWas;
    g_bootPlan.aSeen = a;
    g_bootPlan.flatWas = flatNow;
    if (pressed && onStart && !g_bootPlan.closeAsked) {
        g_bootPlan.closeAsked = true;
        BOOT_LOG("mainmenu: boot: Start picked (%s): the menu is closed, the game goes on",
                 input::Active() ? "A, kept from the game" : "the confirm key");
    }
}

// The boot menu's session is over (g_mutex held): the rows' places, the tabs' and the taken-out
// rows' labels given back (the hook no longer changes them: g_bootSession is false).
void BootEnd() {
    if (g_bootPlan.moved) {
        g_bootPlan.off = false;
        BootApply(true);
    }
    int redone = 0;
    for (const BootBox& b : g_tabBoxes) redone += Redo(b.box, b.tbid) ? 1 : 0;
    for (const BootRowPlan& r : g_bootPlan.rows) {
        uint64_t tbid = 0;
        if (r.box && ReadAt(r.box + kBoxTbid, &tbid)) redone += Redo(r.box, tbid) ? 1 : 0;
    }
    BOOT_LOG("mainmenu: boot: the pause menu is the game's again (%d labels given back; later pauses are "
             "untouched)",
             redone);
    g_bootPlan = BootPlan{};
    g_bootBoxes.clear();
}

void BootTick(uint64_t now, bool gameplay) {
    if (!g_bootOn.load(std::memory_order_relaxed)) {
        if (g_bootSession.exchange(false)) {
            std::lock_guard lock(g_mutex);
            BOOT_LOG("mainmenu: boot: boot_menu.txt is gone");
            BootEnd();
        }
        return;
    }
    bool known = false;
    bool title = TitleWorld(&known);
    if (!known) title = !g_gameplaySeen.load(std::memory_order_relaxed);
    const bool up = PauseMenuUp(now);
    std::lock_guard lock(g_mutex);
    if (g_bootMachine.Phase() == BootPhase::Done) return;
    if (g_bootSession.load(std::memory_order_relaxed)) BootRows(now);
    const BootOut o = g_bootMachine.Tick(g_boot, now, g_autoLoadTaken.load(std::memory_order_relaxed), gameplay,
                                         up, title, g_bootPlan.closeAsked);
    const char* how = "";
    bool sent = true;
    if (o.pressOpen || o.pressClose) sent = PressMenuKey(o.pressClose, o.tries, &how);
    switch (o.event) {
        case BootEvent::Armed:
            BOOT_LOG("mainmenu: boot: the first gameplay image after %s: the pause menu in %.1f s",
                     g_autoLoadTaken.load() ? "auto-continue's load" : "the start (after any)",
                     g_boot.delayMs / 1000.0);
            break;
        case BootEvent::NotArmed:
            BOOT_LOG("mainmenu: boot: gameplay came without auto-continue's load: no boot menu this launch "
                     "(\"after any\" opens it anyway)");
            break;
        case BootEvent::MenuBusy:
            BOOT_LOG("mainmenu: boot: a menu stayed up for 10 s from the first gameplay image: no press (START "
                     "would close it), no boot menu this launch");
            break;
        case BootEvent::PlayerOpened:
            BOOT_LOG("mainmenu: boot: the pause menu was up before the mod's press: the player's own, left alone");
            break;
        case BootEvent::Pressed:
            BOOT_LOG("mainmenu: boot: open: %s (try %d of %d)%s", how, o.tries, g_boot.tries,
                     sent ? "" : ": not sent");
            break;
        case BootEvent::Opened: {
            g_bootSession.store(true, std::memory_order_relaxed);
            const int n = OptionsPauses();
            BOOT_LOG("mainmenu: boot: the pause menu is open, %llu ms after the press (options pauses %d, the menu "
                     "camera %s): the boot menu (%s)",
                     static_cast<unsigned long long>(o.ms), n,
                     now - g_lastMenu.load() < kMenuCameraMs ? "up" : "not yet",
                     g_boot.trim ? "Start, Load Game, Options, Quit Game" : "trim 0: the game's rows");
            int redone = 0;
            for (const BootBox& b : g_tabBoxes) {
                if (g_boot.trim && g_boot.tabs) redone += Redo(b.box, b.tbid) ? 1 : 0;
                if (g_boot.probe) {
                    uint32_t c = 0;
                    ReadAt(b.box + kBoxColour, &c);
                    BOOT_LOG("mainmenu: boot: probe: tab \"%s\" (text id 0x%llX) box %p row %p list %p colour %08X",
                             b.label.c_str(), static_cast<unsigned long long>(b.tbid), reinterpret_cast<void*>(b.box),
                             reinterpret_cast<void*>(b.row), reinterpret_cast<void*>(b.list), c);
                }
            }
            if (g_boot.trim && g_boot.tabs) {
                BOOT_LOG("mainmenu: boot: %d of %zu tab labels blanked at their next layout", redone,
                         g_tabBoxes.size());
            }
            break;
        }
        case BootEvent::GaveUp:
            BOOT_LOG("mainmenu: boot: %d presses did not open the pause menu: no boot menu this launch", g_boot.tries);
            break;
        case BootEvent::ClosePressed:
            BOOT_LOG("mainmenu: boot: close: %s (try %d)%s", how, o.tries, sent ? "" : ": not sent");
            break;
        case BootEvent::Closed:
            BOOT_LOG("mainmenu: boot: closed %llu ms after Start: Jin plays on, no cut",
                     static_cast<unsigned long long>(o.ms));
            break;
        case BootEvent::ClosedByPlayer:
            BOOT_LOG("mainmenu: boot: the pause menu closed another way (B, START, or one of its rows)");
            break;
        case BootEvent::CloseGaveUp:
            BOOT_LOG("mainmenu: boot: the close did not take: the menu is the game's from here");
            break;
        case BootEvent::Cancelled:
            BOOT_LOG("mainmenu: boot: the title came back first: no boot menu");
            break;
        case BootEvent::None:
            break;
    }
    if (!o.session && g_bootSession.exchange(false)) BootEnd();
}

void OnLayout(safetyhook::Context& ctx) {
    // The act on the map card (story.txt; StoryHideGame.h ActCardText): any screen, the title's
    // included. Only this hook's own register r8 is changed (to our text, kept for good).
    if (storyhide::ActCardOn()) {
        uint64_t actId = ~0ull;
        Copy(static_cast<uintptr_t>(ctx.rdi) + kBoxTbid, &actId, sizeof(actId));
        std::string label, ours;
        // A label too long to read is still matched by its id.
        if (!ReadLabel(static_cast<uintptr_t>(ctx.r8), &label)) label.clear();
        if (storyhide::ActCardText(actId, label, &ours)) {
            std::lock_guard lock(g_mutex);
            ctx.r8 = reinterpret_cast<uintptr_t>(Keep(ours));
            return;
        }
    }
    const bool rules = g_on.load(std::memory_order_relaxed);
    const bool seamlessOn = seamless::On();
    const bool autoOn = g_autoOn.load(std::memory_order_relaxed) && !seamlessOn;
    const bool boot = g_bootOn.load(std::memory_order_relaxed);
    if (!rules && !autoOn && !boot && !seamlessOn) return;
    const uint64_t now = GetTickCount64();
    const uintptr_t box = static_cast<uintptr_t>(ctx.rdi);
    uint64_t tbid = ~0ull;
    Copy(box + kBoxTbid, &tbid, sizeof(tbid));
    bool known = false;
    const bool titleWorld = TitleWorld(&known);
    if (boot && IsPauseTab(tbid)) {
        // The pause menu's tabs are laid out once, at boot on the title (bout 188): their boxes
        // are kept so that the boot menu can blank them and give them back.
        std::string label;
        ReadLabel(static_cast<uintptr_t>(ctx.r8), &label);
        uintptr_t row = 0, list = 0;
        if (!Copy(box + kParent, &row, sizeof(row)) || row < 0x10000 || !VtableIs(row, kRowVtable)) row = 0;
        if (row && (!ReadAt(row + kParent, &list) || !VtableIs(list, kRowVtable))) list = 0;
        std::lock_guard lock(g_mutex);
        BootBox* seen = nullptr;
        for (BootBox& b : g_tabBoxes) {
            if (b.box == box) seen = &b;
        }
        if (!seen && g_tabBoxes.size() < 32) {
            g_tabBoxes.push_back(BootBox{});
            seen = &g_tabBoxes.back();
        }
        if (seen) {
            // The game's text, before the hook changes it below.
            if (!Key(label).empty()) seen->label = label;
            seen->tbid = tbid;
            seen->box = box;
            seen->row = row;
            seen->list = list;
        }
    }
    if (boot && g_bootSession.load(std::memory_order_relaxed) && !(known && titleWorld)) {
        std::string label;
        if (ReadLabel(static_cast<uintptr_t>(ctx.r8), &label) && !Key(label).empty()) {
            BootLayout(ctx, box, tbid, label, now);
        }
        return;
    }
    if (known && !titleWorld && IsTitleOnlyRow(tbid) && !g_gameplaySeen.load(std::memory_order_relaxed)) {
        // A title row outside the title world, before any gameplay: the world check is wrong
        // for this build; the menu camera decides from here on.
        g_worldTrusted.store(false, std::memory_order_relaxed);
        Log("mainmenu: a title row (text id 0x%llX) outside the title world: the world check is "
            "not used from here on (the menu camera instead)",
            static_cast<unsigned long long>(tbid));
    }
    if (!OnTitle(now)) return;
    std::string label;
    if (!ReadLabel(static_cast<uintptr_t>(ctx.r8), &label) || Key(label).empty()) return;
    if (seamlessOn && !g_gameplaySeen.load(std::memory_order_relaxed) &&
        (IsTitleRow(tbid) || Key(label) == "CONTINUE")) {
        seamless::NoteTitleRow(tbid == kTbidContinue || Key(label) == "CONTINUE");
    }
    std::lock_guard lock(g_mutex);
    if (autoOn && !g_autoState.continueAt && !g_autoState.finished &&
        (tbid == kTbidContinue || Key(label) == "CONTINUE")) {
        g_autoState.continueAt = now;
        Log("mainmenu: auto-continue: the title shows Continue (a save): confirming it in %.1f s "
            "unless the player uses the keyboard or mouse first",
            g_auto.delayMs / 1000.0);
    }
    if (rules && g_settings.probe && IsTitleRow(tbid)) ProbeRow(box, label, tbid);
    if (!rules) return;
    const Decision d = Decide(g_settings, label, g_seen);
    const std::string key = Key(label);
    bool seen = false;
    for (const std::string& k : g_seen) seen = seen || k == key;
    if (!seen && g_seen.size() < 256) g_seen.push_back(key);
    if (IsTitleRow(tbid)) {
        // The row for the rows' places and the cursor (RowsTick).
        // Only the title's list: row -> list -> the type 0x46 menu. The pause menu's Options is
        // laid out on the title too (bout 190), under other parents; it is not a title row.
        uintptr_t row = 0, list = 0, menu = 0;
        if (Copy(box + kParent, &row, sizeof(row)) && row >= 0x10000 && VtableIs(row, kRowVtable) &&
            ReadAt(row + kParent, &list) && VtableIs(list, kRowVtable) && ReadAt(list + kParent, &menu) &&
            VtableIs(menu, kMenuVtable)) {
            RowSeen* seenRow = nullptr;
            for (RowSeen& r : g_rowsSeen) {
                if (r.box == box || RowRank(r.tbid) == RowRank(tbid)) seenRow = &r;
            }
            if (seenRow && (seenRow->box != box || seenRow->row != row)) {
                g_rowsSeen.clear();  // a new title menu: built again
                g_plan = Plan{};
                seenRow = nullptr;
            }
            if (!seenRow && g_rowsSeen.size() < 8) {
                g_rowsSeen.push_back(RowSeen{});
                seenRow = &g_rowsSeen.back();
            }
            if (seenRow) {
                const bool changed = seenRow->blanked != (d.action == Action::Hide) || seenRow->box != box;
                seenRow->tbid = tbid;
                seenRow->box = box;
                seenRow->row = row;
                seenRow->blanked = d.action == Action::Hide;
                g_lastRowSeen = now;
                if (changed && g_plan.built) {
                    // The plan again, with this row (the old places given back first).
                    if (g_plan.moved && !g_plan.off) ApplyPlan(true);
                    g_plan = Plan{};
                }
            }
        }
    }
    switch (d.action) {
        case Action::Rename: ctx.r8 = reinterpret_cast<uintptr_t>(Keep(d.to)); break;
        case Action::Hide: ctx.r8 = reinterpret_cast<uintptr_t>(kBlank); break;
        case Action::Small: ctx.xmm6.f32[0] *= d.scale; break;
        case Action::Keep: break;
    }
    if (!g_settings.log && d.action == Action::Keep) return;
    const std::string mark = key + "|" + ActionText(d.action);
    for (const std::string& m : g_logged) {
        if (m == mark) return;
    }
    if (g_logged.size() >= 256) return;
    g_logged.push_back(mark);
    if (d.action == Action::Rename) {
        Log("mainmenu: label \"%s\" (text id 0x%llX, box %p) renamed \"%s\" (%s)", label.c_str(),
            static_cast<unsigned long long>(tbid), reinterpret_cast<void*>(box), d.to.c_str(), d.why);
    } else if (d.action == Action::Small) {
        Log("mainmenu: label \"%s\" (text id 0x%llX, box %p) made small: font x%.2f (%s)",
            label.c_str(), static_cast<unsigned long long>(tbid), reinterpret_cast<void*>(box),
            d.scale, d.why);
    } else {
        Log("mainmenu: label \"%s\" (text id 0x%llX, box %p) %s (%s)", label.c_str(),
            static_cast<unsigned long long>(tbid), reinterpret_cast<void*>(box),
            ActionText(d.action), d.why);
    }
}

void Install() {
    g_installed = true;
    // The title world check first (the hook reads it from its first call).
    int32_t rel = 0;
    uint8_t lea[3] = {};
    const bool isTitle = Same(kIsTitleAt, kIsTitleCode, sizeof(kIsTitleCode));
    const bool leaOk = Copy(Base() + kGameLeaAt, lea, sizeof(lea)) && lea[0] == 0x48 &&
                       lea[1] == 0x8D && lea[2] == 0x0D &&
                       Copy(Base() + kGameLeaAt + 3, &rel, sizeof(rel));
    uint8_t call = 0;
    int32_t callRel = 0;
    const bool callOk = Copy(Base() + kGameLeaAt + 7, &call, 1) && call == 0xE8 &&
                        Copy(Base() + kGameLeaAt + 8, &callRel, sizeof(callRel)) &&
                        kGameLeaAt + 12 + callRel == kIsTitleAt;
    if (isTitle && leaOk && callOk) {
        g_game.store(Base() + kGameLeaAt + 7 + rel, std::memory_order_relaxed);
        Log("mainmenu: the title world check is there (game object %s, world hash +0x%X)",
            RvaText(g_game.load(std::memory_order_relaxed)).c_str(), static_cast<unsigned>(kWorldHash));
    } else {
        Log("mainmenu: the title world check is NOT there (IsTitleWorld +0x%X %s, its caller +0x%X "
            "%s): the menu camera decides what the title is",
            static_cast<unsigned>(kIsTitleAt), isTitle ? "matches" : "DIFFERS",
            static_cast<unsigned>(kGameLeaAt), leaOk && callOk ? "matches" : "DIFFERS");
    }
    const bool layout = Same(kCheckFrom, kCheckCode, sizeof(kCheckCode));
    const bool tbid = Same(kTbidCheckAt, kTbidCode, sizeof(kTbidCode));
    if (!layout || !tbid) {
        Log("mainmenu: NOT available: the text boxes' layout at +0x%X %s, its text id read at "
            "+0x%X %s (another game build?); the menu is left as the game has it",
            static_cast<unsigned>(kCheckFrom), layout ? "matches" : "DIFFERS",
            static_cast<unsigned>(kTbidCheckAt), tbid ? "matches" : "DIFFERS");
        return;
    }
    g_hook = safetyhook::create_mid(reinterpret_cast<void*>(Base() + kHookAt), TSV_PERF_MID(OnLayout, "MainMenuGame: OnLayout"));
    g_ready.store(static_cast<bool>(g_hook), std::memory_order_relaxed);
    Log("mainmenu: hook on the text boxes' layout +0x%X %s",
        static_cast<unsigned>(kHookAt),
        g_hook ? "ready" : "NOT (the hook failed); the menu is left as the game has it");
    InstallLoad();
    InstallEarly();
    InstallPause();
}

std::string ReadFile(const std::wstring& path, bool* there) {
    switches::Stream file(path);
    *there = static_cast<bool>(file);
    return *there ? std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>())
                  : std::string();
}

}  // namespace

int FindNewestSave(std::string* name, std::string* folder, const char** why, int* players) {
    return NewestSave(name, folder, why, players);
}

uintptr_t GameObject() { return g_game.load(std::memory_order_relaxed); }

void NoteImage(bool gameplay, bool menu) {
    const uint64_t now = GetTickCount64();
    if (gameplay) g_gameplaySeen.store(true, std::memory_order_relaxed);
    if (g_ready.load(std::memory_order_relaxed)) {
        const bool title = OnTitle(now) && !g_gameplaySeen.load(std::memory_order_relaxed);
        // The probe's objects: the title's, or the boot menu's while it is open.
        if (g_on.load(std::memory_order_relaxed) || g_bootSession.load(std::memory_order_relaxed)) {
            WatchTick(now, OnTitle(now) || g_bootSession.load(std::memory_order_relaxed));
        }
        RowsTick(now, OnTitle(now));
        AutoTick(now, title);
        SeamlessLoad();
    }
    vrmainmenu::GameTick();  // the VR main menu's picks, on the game's thread
    if (menu) {
        const uint64_t last = g_lastMenu.exchange(now, std::memory_order_relaxed);
        if (last && now - last >= kMenuGapMs) {
            // A new menu: its labels are noted afresh (not at the first: the title's labels
            // are laid out before its camera's first image, and belong to it).
            std::lock_guard lock(g_mutex);
            g_seen.clear();
            g_logged.clear();
        }
    }
    // boot_menu.txt: the pause menu opened once after auto-continue's load, cut down.
    if (g_ready.load(std::memory_order_relaxed)) BootTick(now, gameplay);
}

// --- The VR main menu's picks (game/VrMainMenuGame.cpp), on the game's thread ----------------

bool MenuPickReady() {
    if (g_gameplaySeen.load(std::memory_order_relaxed)) return true;  // a world is up (B held over the load)
    bool known = false;
    const bool title = TitleWorld(&known);
    if (known) return title;
    const uint64_t last = g_lastMenu.load(std::memory_order_relaxed);
    return last && GetTickCount64() - last < kMenuGapMs;  // the title's menu camera
}

bool MenuQueueLoad(int slot, std::string* how, bool* lasting) {
    *lasting = false;
    bool known = false;
    const bool queued = LoadQueued(&known);
    std::lock_guard lock(g_mutex);
    if (!g_queueLoad) {
        *how = "the game's load: its checks failed at the start";
        *lasting = true;
        return false;
    }
    if (!known) {
        *how = "the game's queue cannot be read";
        *lasting = true;
        return false;
    }
    if (queued) {
        *how = "a load is queued already: try again in a moment";
        return false;
    }
    g_nativeTried = true;  // no auto-continue after this
    bool after = false;
    if (CallQueueLoad(slot) && LoadQueued(&after)) {
        g_autoLoadTaken.store(true, std::memory_order_relaxed);
        *how = "the game's own load of slot " + std::to_string(slot) + " (" + SaveNameOfSlot(slot) + ".sav)";
        return true;
    }
    *how = "the game's load did not show in its queue";
    return false;
}

// NewGame's path [static, docs/MAIN-MENU.md]: the native +0xD09060 -> +0x9933C0 ("lea rcx, [the
// flow]; jmp +0x525C40", which queues a request of kind 2, slot -1). The thunk is checked here
// (its lea names the flow the load uses, its jmp +0x525C40) and called with the flow it loads.
constexpr uintptr_t kNewGameQueue = 0x525C40;

bool CallNewGame() {
    using NewGameFn = void(__fastcall*)(void*, void*);
    g_ourLoad.store(true, std::memory_order_relaxed);
    bool ok = true;
    __try {
        reinterpret_cast<NewGameFn>(Base() + kNewGameThunk)(nullptr, nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    g_ourLoad.store(false, std::memory_order_relaxed);
    return ok;
}

bool MenuQueueNewGame(std::string* how, bool* lasting) {
    *lasting = false;
    bool known = false;
    const bool queued = LoadQueued(&known);
    uint8_t thunk[12] = {};
    uintptr_t flow = 0, target = 0;
    const bool thunkOk = Copy(Base() + kNewGameThunk, thunk, sizeof(thunk)) && thunk[0] == 0x48 &&
                         thunk[1] == 0x8D && thunk[2] == 0x0D && thunk[7] == 0xE9 &&
                         Rel32Target(kNewGameThunk, 3, 7, &flow) && Rel32Target(kNewGameThunk, 8, 12, &target) &&
                         target == kNewGameQueue;
    std::lock_guard lock(g_mutex);
    const uintptr_t flowAt = g_flow.load(std::memory_order_relaxed);
    if (!g_queueLoad || !flowAt || !thunkOk || Base() + flow != flowAt) {
        *how = thunkOk ? "the game's load: its checks failed at the start"
                       : "NewGame's thunk +0x9933C0 is not as expected";
        *lasting = true;
        return false;
    }
    if (!known) {
        *how = "the game's queue cannot be read";
        *lasting = true;
        return false;
    }
    if (queued) {
        *how = "a load is queued already: try again in a moment";
        return false;
    }
    g_nativeTried = true;
    const bool called = CallNewGame();
    bool after = false;
    if (called && LoadQueued(&after)) {
        g_autoLoadTaken.store(true, std::memory_order_relaxed);
        *how = "the game's own NewGame (+0x9933C0 -> +0x525C40, a request of kind 2)";
        return true;
    }
    *how = called ? "NewGame's request did not show in the game's queue" : "NewGame's call faulted";
    *lasting = !called;
    return false;
}

void ReadSwitch(const std::wstring& dir) {
    bool on = false;
    const std::string text = ReadFile(dir + L"main_menu.txt", &on);
    static std::string lastText = "?";
    if (on && text != lastText) {
        int bad = 0;
        Settings s = Parse(text, &bad);
        Log("mainmenu: rules (main_menu.txt): %zu, labels logged %s%s; %d lines not understood",
            s.rules.size(), s.log ? "all" : "only the changed ones",
            s.probe ? ", probe on (the title rows' memory)" : "", bad);
        Log("mainmenu: rows: blanked rows %s, the cursor %s, Options %s (%.0f, %.0f)",
            s.collapse ? "taken out (the rest moved up)" : "left in place",
            s.skip ? "steps past blanked rows" : "may land on blanked rows",
            s.corner ? (s.skip ? "in the corner (Up and Down pass it; Right goes to it, Left back) at pixel"
                               : "in the corner at pixel")
                     : "in its row, not at",
            s.cornerX, s.cornerY);
        for (const Rule& r : s.rules) {
            if (r.action == Action::Rename) {
                Log("mainmenu:   \"%s\" -> \"%s\"%s%s%s", r.label.c_str(), r.to.c_str(),
                    r.unless.empty() ? "" : " (blanked instead when \"",
                    r.unless.empty() ? "" : r.unless.c_str(),
                    r.unless.empty() ? "" : "\" is in the same menu)");
            } else if (r.action == Action::Small) {
                Log("mainmenu:   \"%s\" small: font x%.2f", r.label.c_str(), r.scale);
            } else {
                Log("mainmenu:   \"%s\" %s", r.label.c_str(), ActionText(r.action));
            }
        }
        std::lock_guard lock(g_mutex);
        g_settings = std::move(s);
        g_logged.clear();
    }
    lastText = on ? text : "?";

    bool autoOn = false;
    const std::string autoText = ReadFile(dir + L"auto_continue.txt", &autoOn);
    static std::string lastAuto = "?";
    if (autoOn && autoText != lastAuto) {
        int bad = 0;
        const AutoSettings a = ParseAuto(autoText, &bad);
        Log("mainmenu: auto-continue (auto_continue.txt): %.1f s after Continue shows, up to %d "
            "tr%s %.1f s apart, %s in flat (the pad's A in VR), how %s (the game's own load of "
            "the newest save first, unless input); %d lines not understood",
            a.delayMs / 1000.0, a.presses, a.presses == 1 ? "y" : "ies", a.gapMs / 1000.0,
            KeyText(a.key), HowText(a.how), bad);
        std::lock_guard lock(g_mutex);
        g_auto = a;
    }
    lastAuto = autoOn ? autoText : "?";

    // boot_menu.txt is retired (2026-12-07): no pause menu opens after the load, with the
    // seamless boot or without it. The file is only noted.
    bool bootThere = false;
    ReadFile(dir + L"boot_menu.txt", &bootThere);
    static bool bootNoted = false;
    if (bootThere && !bootNoted) {
        bootNoted = true;
        Log("mainmenu: boot menu: boot_menu.txt is retired and ignored (2026-12-07: the game pauses by itself "
            "when the focus goes); no pause menu opens after the load%s",
            seamless::On() ? ", and the seamless boot replaces it" : "");
    }

    if ((on || autoOn || seamless::On() || storyhide::ActCardOn()) && !g_installed) Install();
    if (on != g_on.load(std::memory_order_relaxed)) {
        g_on.store(on, std::memory_order_relaxed);
        Log("mainmenu: %s", on ? (g_ready.load(std::memory_order_relaxed)
                                      ? "ON (main_menu.txt): the title menu's labels, by its rules"
                                      : "ON (main_menu.txt) but NOT available: nothing is changed")
                               : "off: the menu's labels are the game's again from their next "
                                 "layout");
    }
    if (autoOn != g_autoOn.load(std::memory_order_relaxed)) {
        g_autoOn.store(autoOn, std::memory_order_relaxed);
        Log("mainmenu: auto-continue %s", autoOn ? (g_ready.load(std::memory_order_relaxed)
                                                        ? "ON (auto_continue.txt): once this launch"
                                                        : "ON but NOT available: nothing is pressed")
                                                 : "off");
    }
}

bool GameMenuUp(int* count, int* screen) {
    const int n = OptionsPauses();
    if (count) *count = n;
    int up = 0, first = -1;
    const bool read = gamemenu::MenuScreens(&up, &first);
    if (screen) *screen = read ? first : -1;
    return gamemenu::GameMenuDecision(read, up, n);
}

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "seamless+mainmenu"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        seamless::ReadSwitch(v.Dir());  // first: main_menu.txt's read uses it
        mainmenu::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        mainmenu::NoteImage(c.gameplay, c.menu);  // first: it takes the seamless boot's load
        seamless::NoteImage(c.gameplay, c.cutscene, c.menu);
    }
    // The image's body block, after Jin is read (P5): seamless_boot.txt "arrival" (S2), the
    // game's get-up started on Jin in the black, and followed while it plays.
    void OnBody(const feature::BodyCtx& c) override {
        seamless::GameTick(c.jin, c.onFoot);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::mainmenu
