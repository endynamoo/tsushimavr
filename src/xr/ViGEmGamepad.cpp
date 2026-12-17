// The game's buttons from the OpenXR controller actions: the game's own pad object (PadInject,
// xr/PadInject.h: the default from 2026-12-15, no driver), or the legacy virtual Xbox 360 pad
// (ViGEm: vr_input.txt `vigem`, or when the game's pad object is not found at all; never a
// fallback for a stall; xr/InputPath.h). Every 10 s a line counts the presses per way.

#include "xr/ViGEmGamepad.h"
#include "core/SwitchFiles.h"

#include <windows.h>

#include <ViGEm/Client.h>
#include <ViGEm/Common.h>

#include <cmath>
#include <atomic>
#include <string>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/CombatFxProbeGame.h"
#include "game/DirectAsk.h"
#include "game/DirectBlock.h"
#include "game/MushinGame.h"
#include "game/OccupationGame.h"
#include "game/PadInjectGame.h"
#include "xr/IntentLayer.h"
#include "game/SneakNotice.h"
#include "game/StandoffProbe.h"
#include "game/ThumbPress.h"
#include "render/HudSplit.h"
#include "xr/InputPath.h"
#include "xr/PadHold.h"
#include "xr/PadInject.h"

namespace tsv::input {
namespace {

std::atomic<unsigned long long> g_guardPress{0};  // LB or B went down
std::atomic<unsigned long long> g_dpadDownPress{0};  // the heal (Mushin's Resolve probe)
std::atomic<bool> g_guardWasB{false};             // and it was B, a dodge
std::atomic<bool> g_lbDown{false};                // LB as last sent to the game
std::atomic<unsigned long long> g_lbUp{0};        // when LB last went up

PVIGEM_CLIENT g_client = nullptr;
PVIGEM_TARGET g_pad = nullptr;
HWND g_gameWindow = nullptr;
long g_gameWindowArea = 0;
std::atomic<bool> g_attackPulse{false};

BOOL CALLBACK FindGameWindow(HWND window, LPARAM) {
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    if (processId != GetCurrentProcessId() || !IsWindowVisible(window)) {
        return TRUE;
    }
    wchar_t title[256]{};
    GetWindowTextW(window, title, 256);
    RECT rect{};
    GetWindowRect(window, &rect);
    const long area = (rect.right - rect.left) * (rect.bottom - rect.top);
    const bool named = wcsstr(title, L"Ghost of Tsushima") != nullptr;
    if (named || area > g_gameWindowArea) {
        g_gameWindow = window;
        g_gameWindowArea = area;
        Log("input: game window candidate handle=%p area=%ld title=%ls",
            static_cast<void*>(window), area, title);
    }
    return TRUE;
}

void EnsureGameFocus() {
    static uint64_t last = 0;
    const uint64_t now = GetTickCount64();
    if (now - last < 1000) {
        return;
    }
    last = now;

    wchar_t exePath[MAX_PATH]{};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH)) {
        std::wstring path = exePath;
        const size_t slash = path.find_last_of(L"\\/");
        if (slash != std::wstring::npos) {
            path.resize(slash + 1);
        }
        path += L"focus_game.txt";
        if (!switches::SwitchOnAt(path)) {
            return;
        }
    }

    if (!g_gameWindow || !IsWindow(g_gameWindow)) {
        g_gameWindow = nullptr;
        g_gameWindowArea = 0;
        EnumWindows(&FindGameWindow, 0);
    }
    if (!g_gameWindow) {
        Log("input: no game window found for focus");
        return;
    }
    if (GetForegroundWindow() == g_gameWindow) {
        return;
    }

    const HWND foreground = GetForegroundWindow();
    DWORD foregroundProcess = 0;
    const DWORD foregroundThread =
        foreground ? GetWindowThreadProcessId(foreground, &foregroundProcess) : 0;
    const DWORD currentThread = GetCurrentThreadId();
    const bool attached =
        foregroundThread && foregroundThread != currentThread &&
        AttachThreadInput(currentThread, foregroundThread, TRUE);

    ShowWindow(g_gameWindow, SW_RESTORE);
    BringWindowToTop(g_gameWindow);
    SetWindowPos(g_gameWindow, HWND_TOP, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SwitchToThisWindow(g_gameWindow, TRUE);
    const BOOL focused = SetForegroundWindow(g_gameWindow);
    SetFocus(g_gameWindow);

    if (attached) {
        AttachThreadInput(currentThread, foregroundThread, FALSE);
    }
    Log("input: focus attempt handle=%p ok=%d", static_cast<void*>(g_gameWindow),
        focused ? 1 : 0);
}

short Axis(float value) {
    if (value > 1.0f) value = 1.0f;
    if (value < -1.0f) value = -1.0f;
    return static_cast<short>(value * 32767.0f);
}

BYTE Trigger(float value) {
    if (value < 0.0f) value = 0.0f;
    if (value > 1.0f) value = 1.0f;
    return static_cast<BYTE>(value * 255.0f);
}

// The mod's own folder (the game's), for vr_input.txt and input_probe.txt.
std::wstring ModDir() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&ModDir), &self);
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(self, path, MAX_PATH);
    std::wstring dir = path;
    const size_t slash = dir.find_last_of(L"\\/");
    dir.resize(slash == std::wstring::npos ? 0 : slash + 1);
    return dir;
}

bool ConnectVigem();
void DisconnectVigem();

// The way the pad goes now (inputpath::Path::PadInject or Vigem), for the 10 s line.
std::atomic<inputpath::Path> g_live{inputpath::Path::PadInject};

}  // namespace

bool Start() {
    if (g_client || padinject::Full()) {
        return true;
    }
    // The game's own pad object (xr/PadInject.h): found and hooked once. The right stick
    // click's crouch goes that way whichever way the rest goes.
    static bool installed = false;
    if (!installed) {
        installed = true;
        padinject::Install(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)), ModDir());
    }
    // From 2026-12-15 the game's own pad object is the default (ViGEmBus deprecated): the virtual
    // pad only with `vigem` in vr_input.txt (legacy, one release), or when the game's pad object
    // is not found and ViGEmBus is there.
    const padinject::Settings settings = padinject::CurrentSettings();
    const bool directReady = padinject::FullReady();
    const bool vigem = padinject::TryVigem(settings, directReady) && ConnectVigem();
    padinject::Backend backend = padinject::Choose(settings, vigem, directReady);
    if (backend == padinject::Backend::Direct && !padinject::SetFull(true)) {
        backend = vigem ? padinject::Backend::Vigem : padinject::Backend::None;
    }
    if (backend == padinject::Backend::Direct && g_client) {
        // Connected only to be the fallback; not used now.
        DisconnectVigem();
    }
    g_live.store(backend == padinject::Backend::Direct ? inputpath::Path::PadInject
                                                       : inputpath::Path::Vigem,
                 std::memory_order_relaxed);
    if (backend == padinject::Backend::Direct) {
        Log("input path: PadInject: the VR controllers go into the game's own pad object (buttons, "
            "triggers and sticks), no virtual pad, no driver%s; moves the game takes by key go "
            "direct",
            settings.vigem ? " (vr_input.txt asks vigem, but the virtual pad did not connect)" : "");
    } else if (backend == padinject::Backend::Vigem) {
        Log("input path: ViGEm: the VR controllers press the game's buttons through %s (%s); moves "
            "the game takes by key go direct",
            padinject::BackendName(backend),
            settings.vigem ? "vr_input.txt vigem" : "the game's pad object NOT found: the fallback");
    } else {
        Log("input path: NONE: the game's pad object %s, and no virtual pad%s; only the moves the "
            "game takes by key reach it",
            directReady ? "could not be used" : "NOT found",
            settings.vigem || !directReady ? " (ViGEmBus missing or not opened)" : "");
    }
    return backend != padinject::Backend::None;
}

namespace {

bool ConnectVigem() {
    g_client = vigem_alloc();
    if (!g_client) {
        Log("input: vigem_alloc failed");
        return false;
    }
    const VIGEM_ERROR connect = vigem_connect(g_client);
    if (!VIGEM_SUCCESS(connect)) {
        if (connect == VIGEM_ERROR_BUS_NOT_FOUND) {
            Log("input: ViGEmBus not installed: no virtual pad (it is legacy: the game's own pad "
                "object needs no driver) (vigem_connect 0x%08X)",
                static_cast<unsigned>(connect));
        } else if (connect == VIGEM_ERROR_BUS_VERSION_MISMATCH) {
            Log("input: ViGEmBus is too old: no virtual pad (legacy; the game's own pad object "
                "needs no driver) (vigem_connect 0x%08X)",
                static_cast<unsigned>(connect));
        } else {
            Log("input: ViGEmBus could not be opened: no virtual pad (legacy; the game's own pad "
                "object needs no driver) (vigem_connect 0x%08X)",
                static_cast<unsigned>(connect));
        }
        vigem_free(g_client);
        g_client = nullptr;
        return false;
    }
    g_pad = vigem_target_x360_alloc();
    if (!g_pad) {
        Log("input: vigem_target_x360_alloc failed");
        vigem_disconnect(g_client);
        vigem_free(g_client);
        g_client = nullptr;
        return false;
    }
    const VIGEM_ERROR added = vigem_target_add(g_client, g_pad);
    if (!VIGEM_SUCCESS(added)) {
        Log("input: vigem_target_add failed (0x%08X)", static_cast<unsigned>(added));
        vigem_target_free(g_pad);
        g_pad = nullptr;
        vigem_disconnect(g_client);
        vigem_free(g_client);
        g_client = nullptr;
        return false;
    }
    Log("input: virtual Xbox 360 pad connected");
    EnsureGameFocus();
    return true;
}

void DisconnectVigem() {
    if (g_client && g_pad) {
        vigem_target_remove(g_client, g_pad);
        vigem_target_free(g_pad);
        g_pad = nullptr;
    }
    if (g_client) {
        vigem_disconnect(g_client);
        vigem_free(g_client);
        g_client = nullptr;
    }
}

}  // namespace

void Stop() {
    padinject::SetFull(false);
    padinject::Uninstall();
    DisconnectVigem();
}

namespace {
std::atomic<uint64_t> g_pressAUntil{0};
std::atomic<uint64_t> g_pressBUntil{0};
std::atomic<uint64_t> g_standButton{0};  // LastStandButton
std::atomic<uint64_t> g_crouchButton{0};  // LastCrouchButton
std::atomic<uint64_t> g_pressStartUntil{0};
std::atomic<uint64_t> g_pressBackUntil{0};  // the game's Focus (PressBack)
std::atomic<uint64_t> g_holdLbUntil{0};
std::atomic<uint64_t> g_pressXUntil{0};
std::atomic<uint64_t> g_pressXFrom{0};  // X not before this (LB let go first)
std::atomic<uint64_t> g_releaseLbUntil{0};
std::atomic<uint64_t> g_holdYUntil{0};
std::atomic<uint64_t> g_releaseYUntil{0};
std::atomic<uint64_t> g_pressUpUntil{0};
std::atomic<uint64_t> g_pressDownUntil{0};
std::atomic<uint64_t> g_pressRightUntil{0};
std::atomic<uint64_t> g_pressRtUntil{0};
std::atomic<bool> g_noGameBlock{false};  // no_katana.txt: LB never to the game
std::atomic<uint64_t> g_stickRightFrom{0};  // the sheathe gesture's right stick
std::atomic<uint64_t> g_stickRightUntil{0};
std::atomic<uint64_t> g_leftPushUntil{0};  // the title menu's stick push (PushLeftStick)
std::atomic<int> g_leftPushX{0};           // its x and y, times 1000
std::atomic<int> g_leftPushY{0};
std::atomic<uint64_t> g_playerNav{0};      // the player's stick or D-pad last pushed
std::atomic<uint64_t> g_holdBackAUntil{0};
std::atomic<uint64_t> g_playerPush[4]{};     // the player's new pushes: up, down, left, right
std::atomic<uint64_t> g_playerA{0};          // the player's A last went down
std::atomic<uint64_t> g_holdSidesUntil{0};   // HoldBackNav: Left and Right
std::atomic<uint64_t> g_holdNavAllUntil{0};  // HoldBackNav: every way
}  // namespace

// The mod's one-shot presses, watched for two parts pressing in the same window
// (feature/PadPressArbiter.h). An observer: it logs, and never holds a press back.
namespace {
feature::padpress::Observer g_pressWatch;

void WatchPress(PressWho who, feature::padpress::Button button, unsigned holdMs) {
    namespace pp = feature::padpress;
    const uint64_t now = GetTickCount64();
    const pp::Overlap o = g_pressWatch.Note(who, button, now, holdMs);
    if (!o.log) return;
    Log("pad press: OVERLAP: %s pressed %s (%u ms) while %s's %s, pressed %llu ms ago, was still on "
        "(%llu ms more); both sent (an observer: nothing is held back; an arbiter would %s it)%s",
        pp::WhoName(who), pp::ButtonName(button), holdMs, pp::WhoName(o.other), pp::ButtonName(o.otherButton),
        static_cast<unsigned long long>(now - o.otherAt),
        static_cast<unsigned long long>(o.otherUntil > now ? o.otherUntil - now : 0),
        o.wouldRefuse ? "refuse" : "let through", o.quiet ? " (and more of this pair, not logged)" : "");
}
}  // namespace

unsigned long long LastPlayerPush(int way) {
    return way >= 0 && way < 4 ? g_playerPush[way].load(std::memory_order_relaxed) : 0;
}

unsigned long long LastPlayerA() { return g_playerA.load(std::memory_order_relaxed); }

void HoldBackNav(unsigned ms, bool all) {
    const uint64_t until = GetTickCount64() + ms;
    g_holdSidesUntil.store(until, std::memory_order_relaxed);
    if (all) g_holdNavAllUntil.store(until, std::memory_order_relaxed);
}

void PushLeftStick(float x, float y, unsigned ms) {
    g_leftPushX.store(static_cast<int>(x * 1000.0f), std::memory_order_relaxed);
    g_leftPushY.store(static_cast<int>(y * 1000.0f), std::memory_order_relaxed);
    g_leftPushUntil.store(GetTickCount64() + ms, std::memory_order_relaxed);
}

unsigned long long LastPlayerNav() { return g_playerNav.load(std::memory_order_relaxed); }

void HoldBackA(unsigned ms) {
    g_holdBackAUntil.store(GetTickCount64() + ms, std::memory_order_relaxed);
}

void PressDpadUp(unsigned ms, PressWho who) {
    WatchPress(who, feature::padpress::Button::DpadUp, ms);
    g_pressUpUntil.store(GetTickCount64() + ms, std::memory_order_relaxed);
}

void PressDpadDown(unsigned ms, PressWho who) {
    WatchPress(who, feature::padpress::Button::DpadDown, ms);
    g_pressDownUntil.store(GetTickCount64() + ms, std::memory_order_relaxed);
}

void PressDpadRight(unsigned ms, PressWho who) {
    WatchPress(who, feature::padpress::Button::DpadRight, ms);
    g_pressRightUntil.store(GetTickCount64() + ms, std::memory_order_relaxed);
}

void SheatheGesture(unsigned holdMs, unsigned stickFromMs) {
    const uint64_t now = GetTickCount64();
    g_stickRightFrom.store(now + stickFromMs, std::memory_order_relaxed);
    g_stickRightUntil.store(now + holdMs, std::memory_order_relaxed);
    g_pressRightUntil.store(now + holdMs, std::memory_order_relaxed);
}

void PressRightTrigger(unsigned ms, PressWho who) {
    WatchPress(who, feature::padpress::Button::RT, ms);
    g_pressRtUntil.store(GetTickCount64() + ms, std::memory_order_relaxed);
}

void HoldY(unsigned ms, PressWho who) {
    WatchPress(who, feature::padpress::Button::Y, ms);
    g_releaseYUntil.store(0, std::memory_order_relaxed);
    g_holdYUntil.store(GetTickCount64() + ms, std::memory_order_relaxed);
}

void ReleaseY(unsigned ms) {
    g_holdYUntil.store(0, std::memory_order_relaxed);
    g_releaseYUntil.store(GetTickCount64() + ms, std::memory_order_relaxed);
}

void SetNoGameBlock(bool on) { g_noGameBlock.store(on, std::memory_order_relaxed); }

bool NoGameBlock() { return g_noGameBlock.load(std::memory_order_relaxed); }

void PressAttack(unsigned ms, PressWho who) {
    WatchPress(who, feature::padpress::Button::X, ms);
    g_pressXFrom.store(0, std::memory_order_relaxed);
    g_pressXUntil.store(GetTickCount64() + ms, std::memory_order_relaxed);
}

void ReleaseAttack() {
    g_pressXFrom.store(0, std::memory_order_relaxed);
    g_pressXUntil.store(0, std::memory_order_relaxed);
}

void LetGoOfLbThenPressAttack(unsigned gapMs, unsigned ms, unsigned letGoMs, PressWho who) {
    WatchPress(who, feature::padpress::Button::X, gapMs + ms);
    const uint64_t now = GetTickCount64();
    g_holdLbUntil.store(0, std::memory_order_relaxed);
    g_releaseLbUntil.store(now + letGoMs, std::memory_order_relaxed);
    g_pressXFrom.store(now + gapMs, std::memory_order_relaxed);
    g_pressXUntil.store(now + gapMs + ms, std::memory_order_relaxed);
}

void ReleaseThenHoldLeftShoulder(unsigned gapMs, unsigned ms, bool keepLonger, PressWho who) {
    WatchPress(who, feature::padpress::Button::LB, gapMs + ms);
    const uint64_t now = GetTickCount64();
    const hold::Repress repress = hold::ReleaseThenHold(
        g_holdLbUntil.load(std::memory_order_relaxed), now, gapMs, ms, keepLonger);
    g_releaseLbUntil.store(repress.releaseUntil, std::memory_order_relaxed);
    g_holdLbUntil.store(repress.holdUntil, std::memory_order_relaxed);
}

void HoldLeftShoulder(unsigned ms, PressWho who) {
    WatchPress(who, feature::padpress::Button::LB, ms);
    const uint64_t now = GetTickCount64();
    uint64_t until = g_holdLbUntil.load(std::memory_order_relaxed);
    while (!g_holdLbUntil.compare_exchange_weak(until, hold::Extend(until, now, ms),
                                                std::memory_order_relaxed)) {
    }
}

void LetGoOfLeftShoulder(unsigned ms) {
    const uint64_t until = GetTickCount64() + ms;
    g_holdLbUntil.store(0, std::memory_order_relaxed);
    uint64_t was = g_releaseLbUntil.load(std::memory_order_relaxed);
    while (was < until && !g_releaseLbUntil.compare_exchange_weak(was, until, std::memory_order_relaxed)) {
    }
}

unsigned long long LeftShoulderHoldLeft() {
    const uint64_t now = GetTickCount64();
    const unsigned long long pad = hold::Left(g_holdLbUntil.load(std::memory_order_relaxed),
                                              g_releaseLbUntil.load(std::memory_order_relaxed), now);
    const unsigned long long asked = directblock::Held().Left(now);
    return pad > asked ? pad : asked;
}

void NoteDirectGuard() {
    g_guardPress.store(GetTickCount64(), std::memory_order_relaxed);
    g_guardWasB.store(false, std::memory_order_relaxed);
}

void PressA(PressWho who) {
    WatchPress(who, feature::padpress::Button::A, 120);
    g_pressAUntil.store(GetTickCount64() + 120, std::memory_order_relaxed);
}

void PressB(PressWho who) {
    WatchPress(who, feature::padpress::Button::B, 120);
    g_pressBUntil.store(GetTickCount64() + 120, std::memory_order_relaxed);
}

void PressStart(PressWho who) {
    WatchPress(who, feature::padpress::Button::Start, 120);
    g_pressStartUntil.store(GetTickCount64() + 120, std::memory_order_relaxed);
}

void PressBack(PressWho who) {
    WatchPress(who, feature::padpress::Button::Back, 120);
    g_pressBackUntil.store(GetTickCount64() + 120, std::memory_order_relaxed);
}

namespace {
const char* g_ltSource = nullptr;  // the input thread only (NoteSources, then Update)
const char* g_lbSource = nullptr;
}  // namespace

void NoteSources(const char* lt, const char* lb) {
    g_ltSource = lt;
    g_lbSource = lb;
}

void Update(const GamepadState& state) {
    const bool direct = padinject::Full();
    if (!direct && (!g_client || !g_pad)) {
        return;
    }
    GamepadState effective = state;
    {
        // The player's own stick and D-pad (not the mod's presses): the title menu's skip
        // waits until they are let go (MainMenu.h SkipMachine).
        const float sx = state.leftStickX, sy = state.leftStickY;
        if (sx * sx + sy * sy > 0.04f || state.dpadUp || state.dpadDown || state.dpadLeft ||
            state.dpadRight) {
            g_playerNav.store(GetTickCount64(), std::memory_order_relaxed);
        }
        // Each way's new push (the stick past 0.5 along its main axis, let go below 0.3, or the
        // D-pad): the title menu's corner reads Right, and Left, Up, Down on Options.
        static bool wasWay[4] = {};
        const float ax = std::fabs(sx), ay = std::fabs(sy);
        auto along = [](float v, bool was) { return v > (was ? 0.3f : 0.5f); };
        const bool way[4] = {
            state.dpadUp || (sy > 0 && ay >= ax && along(ay, wasWay[0])),
            state.dpadDown || (sy < 0 && ay >= ax && along(ay, wasWay[1])),
            state.dpadLeft || (sx < 0 && ax > ay && along(ax, wasWay[2])),
            state.dpadRight || (sx > 0 && ax > ay && along(ax, wasWay[3])),
        };
        for (int i = 0; i < 4; ++i) {
            if (way[i] && !wasWay[i]) g_playerPush[i].store(GetTickCount64(), std::memory_order_relaxed);
            wasWay[i] = way[i];
        }
        static bool aWas = false;
        if (state.a && !aWas) g_playerA.store(GetTickCount64(), std::memory_order_relaxed);
        aWas = state.a;
    }
    {
        // The title menu's corner (main_menu.txt, MainMenu.h CornerMachine): the player's Left
        // and Right, or every way while the mod moves the cursor to Options and back, kept from
        // the game. A push that was down then stays from it until it is let go, so that the
        // game never sees it start when the hold ends. The mod's own presses come after this.
        const uint64_t now = GetTickCount64();
        const float sx = state.leftStickX, sy = state.leftStickY;
        const bool anyNav = sx * sx + sy * sy > 0.04f || state.dpadUp || state.dpadDown ||
                            state.dpadLeft || state.dpadRight;
        const bool sideNav = state.dpadLeft || state.dpadRight ||
                             (std::fabs(sx) > 0.2f && std::fabs(sx) > std::fabs(sy));
        static bool latchAll = false, latchSides = false, loggedAll = false, loggedSides = false;
        if (now < g_holdNavAllUntil.load(std::memory_order_relaxed)) {
            latchAll = anyNav;
        } else if (latchAll && !anyNav) {
            latchAll = false;
        }
        if (latchAll) {
            effective.leftStickX = effective.leftStickY = 0.0f;
            effective.dpadUp = effective.dpadDown = effective.dpadLeft = effective.dpadRight = false;
            if (!loggedAll) {
                Log("input: the player's stick and D-pad kept from the game (the title menu's cursor "
                    "goes to or from Options)");
            }
        }
        loggedAll = latchAll;
        if (now < g_holdSidesUntil.load(std::memory_order_relaxed)) {
            latchSides = sideNav;
        } else if (latchSides && !sideNav) {
            latchSides = false;
        }
        if (latchSides) {
            if (std::fabs(sx) > std::fabs(sy)) effective.leftStickX = effective.leftStickY = 0.0f;
            effective.dpadLeft = effective.dpadRight = false;
            if (!loggedSides) {
                Log("input: the player's %s kept from the game (the title menu: the mod moves the cursor)",
                    (state.dpadRight || (!state.dpadLeft && sx > 0)) ? "Right" : "Left");
            }
        }
        loggedSides = latchSides;
    }
    if (g_attackPulse.exchange(false, std::memory_order_relaxed) ||
        (GetTickCount64() < g_pressXUntil.load(std::memory_order_relaxed) &&
         GetTickCount64() >= g_pressXFrom.load(std::memory_order_relaxed))) {
        effective.x = true;
    }
    if (GetTickCount64() < g_pressAUntil.load(std::memory_order_relaxed)) {
        effective.a = true;
    }
    if (GetTickCount64() < g_pressBUntil.load(std::memory_order_relaxed)) {
        effective.b = true;
    }
    {
        // The title menu's cursor on a removed row: A held back (main_menu.txt). An A that
        // went down then stays up for the game until it is let go, so it never picks the row
        // the cursor goes on to.
        static bool aHeldBack = false;
        if (GetTickCount64() < g_holdBackAUntil.load(std::memory_order_relaxed)) {
            if (effective.a && !aHeldBack) Log("input: A held back (the title menu's cursor is on a removed row)");
            aHeldBack = aHeldBack || effective.a;
            effective.a = false;
        } else if (aHeldBack) {
            if (effective.a) {
                effective.a = false;
            } else {
                aHeldBack = false;
            }
        }
    }
    if (GetTickCount64() < g_leftPushUntil.load(std::memory_order_relaxed)) {
        effective.leftStickX = static_cast<float>(g_leftPushX.load(std::memory_order_relaxed)) / 1000.0f;
        effective.leftStickY = static_cast<float>(g_leftPushY.load(std::memory_order_relaxed)) / 1000.0f;
    }
    if (GetTickCount64() < g_pressStartUntil.load(std::memory_order_relaxed)) {
        effective.start = true;  // the pause menu (PressStart, skip_candidate.txt)
    }
    if (GetTickCount64() < g_pressBackUntil.load(std::memory_order_relaxed)) {
        effective.back = true;  // the game's Focus (PressBack, the focus grip)
    }
    // A standoff's Y (HoldY), after SwordButtons, which keeps the player's Y from the game
    // while the sword is put away: the standoff's is meant for the game.
    if (GetTickCount64() < g_pressUpUntil.load(std::memory_order_relaxed)) {
        effective.dpadUp = true;
    }
    if (GetTickCount64() < g_pressDownUntil.load(std::memory_order_relaxed)) {
        effective.dpadDown = true;  // the title menu's row skip (MainMenu.h)
    }
    if (GetTickCount64() < g_pressRightUntil.load(std::memory_order_relaxed)) {
        effective.dpadRight = true;  // the blade wipe's clean (BladeWipe.h)
    }
    {
        // The sheathe gesture's right stick, pushed right while D-pad right is held.
        const uint64_t now = GetTickCount64();
        if (now >= g_stickRightFrom.load(std::memory_order_relaxed) &&
            now < g_stickRightUntil.load(std::memory_order_relaxed)) {
            effective.rightStickX = 1.0f;
            effective.rightStickY = 0.0f;
        }
    }
    if (GetTickCount64() < g_pressRtUntil.load(std::memory_order_relaxed)) {
        effective.rightTrigger = 1.0f;  // the tanto's assassination (Tanto.h)
    }
    const bool modY = GetTickCount64() < g_holdYUntil.load(std::memory_order_relaxed);
    if (GetTickCount64() < g_releaseYUntil.load(std::memory_order_relaxed)) {
        effective.y = false;
    } else if (modY) {
        effective.y = true;
    }
    const char* lbSource = state.leftShoulder ? g_lbSource : nullptr;
    if (GetTickCount64() < g_releaseLbUntil.load(std::memory_order_relaxed)) {
        effective.leftShoulder = false;
        lbSource = nullptr;
    } else if (GetTickCount64() < g_holdLbUntil.load(std::memory_order_relaxed)) {
        if (!state.leftShoulder) {
            lbSource = "the mod's held LB (a physical block, parry or deflect)";
        }
        effective.leftShoulder = true;
    }
    if (effective.leftShoulder && g_noGameBlock.load(std::memory_order_relaxed)) {
        effective.leftShoulder = false;  // no_katana.txt: the game's block would draw the katana
        lbSource = nullptr;
    }
    {
        // Once a second while LT or LB is down for the game: who put it down (bout 167).
        static uint64_t sourceLogged = 0;
        const uint64_t now = GetTickCount64();
        const bool lt = effective.leftTrigger > 0.1f;
        if ((lt || effective.leftShoulder) && now - sourceLogged >= 1000) {
            sourceLogged = now;
            const char* ltBy = g_ltSource != nullptr ? g_ltSource : "not known";
            const char* lbBy = lbSource != nullptr ? lbSource : "not known";
            Log("input: for the game LT %.2f%s%s, LB %s%s", effective.leftTrigger,
                lt ? " from " : "", lt ? ltBy : "", effective.leftShoulder ? "down from " : "up",
                effective.leftShoulder ? lbBy : "");
        }
    }
    // The buttons that may stand Jin up from his crouch, down for the game now (sneak: the
    // keeper leaves a crouch alone that one of them ended; game/Sneak.h).
    if (effective.a || effective.b || effective.x || effective.y || effective.leftShoulder ||
        effective.rightShoulder || effective.leftThumb || effective.leftTrigger > 0.5f ||
        effective.rightTrigger > 0.5f) {
        g_standButton.store(GetTickCount64(), std::memory_order_relaxed);
    }
    static GamepadState previous{};
    if (effective.a && !previous.a) Log("input: A pressed");
    if (effective.b && !previous.b) {
        Log("input: B pressed");
        g_crouchButton.store(GetTickCount64(), std::memory_order_relaxed);
    }
    if ((effective.b && !previous.b) || (effective.leftShoulder && !previous.leftShoulder)) {
        g_guardPress.store(GetTickCount64(), std::memory_order_relaxed);
        g_guardWasB.store(effective.b && !previous.b, std::memory_order_relaxed);
    }
    if (effective.x && !previous.x) Log("input: X pressed");
    if (effective.y && !previous.y) Log("input: Y pressed");
    // standoff_probe.txt: Y and D-pad up going up too (docs/STANDOFF-PLAN.md).
    const bool standoffProbe = standoff::On();
    static bool modYWas = false;
    if ((standoffProbe || modYWas) && !effective.y && previous.y) Log("input: Y released");
    modYWas = modY;
    if (effective.start && !previous.start) Log("input: START pressed");
    if (effective.back && !previous.back) Log("input: BACK (the touch pad's press: the game's Focus, the focused hearing) pressed");
    if (effective.leftShoulder && !previous.leftShoulder) Log("input: LB pressed");
    if (!effective.leftShoulder && previous.leftShoulder) {
        g_lbUp.store(GetTickCount64(), std::memory_order_relaxed);
    }
    g_lbDown.store(effective.leftShoulder, std::memory_order_relaxed);
    occupation::NotePad(effective.leftThumb, effective.rightThumb);  // occupation_dump.txt: L3+R3
    if (effective.leftThumb && !previous.leftThumb) {
        Log("input: L3 pressed");
        hudsplit::OnTraceButton();  // hud_trace.txt (src/render/HudSplit.h)
        combatfxprobe::OnL3();      // combat_fx_probe.txt (src/game/CombatFxProbe.h)
        // Through the weapon system's one arbitration point for L3 (game/ThumbPress.h). The
        // standoff's kick is retired with the scripted standoff (2026-12-08): never claimed.
        tsv::weapon::L3Claims claims;
        claims.down = true;
        claims.mushinKick = mushin::KickTakesL3();
        const tsv::weapon::L3Route route = tsv::weapon::RouteL3(claims);
        if (route.taker == tsv::weapon::L3User::StandoffKick) {
            Log("input: L3 is the standoff's kick: no miss mark");
        } else if (route.taker == tsv::weapon::L3User::MushinKick) {
            Log("input: L3 is Mushin's kick: no miss mark");
        }
        if (route.missMark) {
            debugtools::OnMissButton();  // miss_mark.txt (src/debug/DebugTools.h)
        }
    }
    if (effective.dpadUp && !previous.dpadUp) Log("input: D-pad up pressed");
    if (standoffProbe && !effective.dpadUp && previous.dpadUp) Log("input: D-pad up released");
    if (effective.dpadDown && !previous.dpadDown) {
        Log("input: D-pad down pressed");
        g_dpadDownPress.store(GetTickCount64(), std::memory_order_relaxed);
    }
    if (effective.dpadLeft && !previous.dpadLeft) Log("input: D-pad left pressed");
    if (effective.dpadRight && !previous.dpadRight) Log("input: D-pad right pressed");
    const bool activity = effective.dpadUp || effective.dpadDown || effective.dpadLeft ||
                          effective.dpadRight || effective.leftThumb || effective.a || effective.b || effective.x || effective.y ||
                          effective.start ||
                          std::fabs(effective.leftTrigger) > 0.2f ||
                          std::fabs(effective.rightTrigger) > 0.2f ||
                          std::fabs(effective.leftStickX) > 0.2f ||
                          std::fabs(effective.leftStickY) > 0.2f ||
                          std::fabs(effective.rightStickX) > 0.2f ||
                          std::fabs(effective.rightStickY) > 0.2f;
    if (activity) {
        EnsureGameFocus();
    }
    previous = effective;
    {
        // input_probe.txt: what the mod just put down, for the lag to the game's frame.
        static padinject::TriggerBits triggers;
        static uint64_t sent = 0;
        const uint64_t bits = padinject::ButtonBits(effective) |
                              triggers.Update(effective.leftTrigger, effective.rightTrigger);
        padinject::NoteSent(bits & ~sent);
        // The presses per way (xr/InputPath.h), for the line every 10 s.
        inputpath::Presses().Note(direct ? inputpath::Path::PadInject : inputpath::Path::Vigem,
                                  inputpath::Rises(sent, bits));
        sent = bits;
    }
    {
        static inputpath::Every every(10000);
        const uint64_t now = GetTickCount64();
        if (every.Due(now)) {
            inputpath::PadSeen seen;
            seen.steps = padinject::PrimarySteps();
            seen.stickSteps = padinject::StickSteps();
            const uint32_t sticks = padinject::StickBytesNow();
            for (int i = 0; i < 4; ++i) seen.sticks[i] = padinject::StickByte(sticks, i);
            seen.connectedYes = padinject::ConnectedYes();
            Log("input path: %s",
                inputpath::ReportText(g_live.load(std::memory_order_relaxed),
                                      inputpath::Presses().Take(), seen)
                    .c_str());
        }
    }
    if (direct) {
        // The game's own pad object no longer stepping for the primary user: the game gets
        // nothing from the mod. Logged only, never a fallback (the owner, 2026-12-15).
        static inputpath::StallWatch stall;
        const inputpath::Stall st = stall.Update(GetTickCount64(), padinject::PrimarySteps(),
                                                 padinject::AnySteps(), padinject::UserKnown());
        if (st == inputpath::Stall::Resumed) {
            Log("input path: PadInject steps again (%llu primary pad steps)",
                static_cast<unsigned long long>(padinject::PrimarySteps()));
        } else if (st != inputpath::Stall::None) {
            Log("input path: PadInject STALLED (%s; %llu primary pad steps, %llu in all): the VR "
                "controllers' buttons and sticks do not reach the game (no fallback)",
                inputpath::StallName(st), static_cast<unsigned long long>(padinject::PrimarySteps()),
                static_cast<unsigned long long>(padinject::AnySteps()));
        }
        padinject::Submit(effective);  // the game's own pad object, on its next frame
        return;
    }
    XUSB_REPORT report{};
    if (effective.a) report.wButtons |= XUSB_GAMEPAD_A;
    if (effective.b) report.wButtons |= XUSB_GAMEPAD_B;
    if (effective.x) report.wButtons |= XUSB_GAMEPAD_X;
    if (effective.y) report.wButtons |= XUSB_GAMEPAD_Y;
    if (effective.start) report.wButtons |= XUSB_GAMEPAD_START;
    if (effective.back) report.wButtons |= XUSB_GAMEPAD_BACK;
    if (effective.leftShoulder) report.wButtons |= XUSB_GAMEPAD_LEFT_SHOULDER;
    if (effective.rightShoulder) report.wButtons |= XUSB_GAMEPAD_RIGHT_SHOULDER;
    if (effective.leftThumb) report.wButtons |= XUSB_GAMEPAD_LEFT_THUMB;
    if (effective.rightThumb) report.wButtons |= XUSB_GAMEPAD_RIGHT_THUMB;
    if (effective.dpadUp) report.wButtons |= XUSB_GAMEPAD_DPAD_UP;
    if (effective.dpadDown) report.wButtons |= XUSB_GAMEPAD_DPAD_DOWN;
    if (effective.dpadLeft) report.wButtons |= XUSB_GAMEPAD_DPAD_LEFT;
    if (effective.dpadRight) report.wButtons |= XUSB_GAMEPAD_DPAD_RIGHT;
    report.bLeftTrigger = Trigger(effective.leftTrigger);
    report.bRightTrigger = Trigger(effective.rightTrigger);
    report.sThumbLX = Axis(effective.leftStickX);
    report.sThumbLY = Axis(effective.leftStickY);
    report.sThumbRX = Axis(effective.rightStickX);
    report.sThumbRY = Axis(effective.rightStickY);
    const VIGEM_ERROR error = vigem_target_x360_update(g_client, g_pad, report);
    static bool warned = false;
    if (!VIGEM_SUCCESS(error) && !warned) {
        warned = true;
        Log("input: vigem update failed (0x%08X)", static_cast<unsigned>(error));
    }
}

bool Active() { return (g_client && g_pad) || padinject::Full(); }

void ToggleCrouch(const char* to) {
    // The crouch's own press (game/Crouch.h): never counted as the player's button, so the
    // decision does not take its own press for the player's choice. `to`: what the decision
    // wants of it (the game's toggle itself has no direction).
    if (!to) to = "either way";
    namespace il = xr::intentlayer;
    using xr::intents::Intent;
    using xr::intents::Result;
    // A press with no intent open is the crouch's own (the player's body, a put-back): its line too.
    il::BeginIfNone(Intent::Crouch, "the crouch's own decision (the player's body, or a put-back)");
    // vr_input.txt crouch_direct (on with no word): the game's own crouch toggle, asked directly.
    if (directask::OnCrouch() && padinject::AskCrouchDirect()) {
        Log("crouch: the game's toggle asked, to %s (crouch_direct: its own crouch toggle answered "
            "yes once, no button; hips %.0f cm up)",
            to, sneak::HipsRead());
        il::Step(Intent::Crouch, "crouch_direct asked (the game's own toggle, once)");
        return;
    }
    if (padinject::PressCrouch()) {
        Log("crouch: the game's toggle pressed, to %s (the game's own pad object, no virtual pad; "
            "hips %.0f cm up)",
            to, sneak::HipsRead());
        il::End(Intent::Crouch, Result::Pressed,
                directask::OnCrouch() ? "the crouch key in the game's pad object (crouch_direct's "
                                        "read not hooked)"
                                      : "the crouch key in the game's pad object (crouch_direct off)");
        return;
    }
    PressB(PressWho::Sneak);
    Log("crouch: the game's toggle pressed, to %s: THE GAME'S PAD OBJECT WAS NOT FOUND at start "
        "(see the \"input: direct\" lines), so it is a B press on the virtual pad",
        to);
    il::End(Intent::Crouch, Result::Pressed, "B on the virtual pad (the game's pad object not found)");
}

void FocusGame() {
    EnsureGameFocus();
}

void FocusOnInput(bool edge, const char* what) {
    static inputpath::FocusAsk ask;
    if (!edge) return;
    if (!g_gameWindow || !IsWindow(g_gameWindow)) {
        g_gameWindow = nullptr;
        g_gameWindowArea = 0;
        EnumWindows(&FindGameWindow, 0);
        if (!g_gameWindow) return;
    }
    const HWND before = GetForegroundWindow();
    const uint64_t now = GetTickCount64();
    if (!ask.Due(now, xr::intentlayer::Current().focusOnInput, edge, before == g_gameWindow)) return;
    wchar_t title[128]{};
    DWORD pid = 0;
    DWORD foregroundThread = 0;
    if (before) {
        GetWindowTextW(before, title, 128);
        foregroundThread = GetWindowThreadProcessId(before, &pid);
    }
    // A background process may not take the foreground (SetForegroundWindow's rules); joined to
    // the foreground window's input for the moment, it may (AttachThreadInput).
    const DWORD self = GetCurrentThreadId();
    const bool attached =
        foregroundThread != 0 && foregroundThread != self && AttachThreadInput(self, foregroundThread, TRUE);
    if (IsIconic(g_gameWindow)) ShowWindow(g_gameWindow, SW_RESTORE);
    BringWindowToTop(g_gameWindow);
    const BOOL set = SetForegroundWindow(g_gameWindow);
    SetFocus(g_gameWindow);
    SetActiveWindow(g_gameWindow);
    if (attached) AttachThreadInput(self, foregroundThread, FALSE);
    const bool now2 = GetForegroundWindow() == g_gameWindow;
    Log("focus: controller input (%s) while another window had the focus (\"%ls\", process %lu): "
        "the game's window brought to the front: %s (SetForegroundWindow %d, joined input %d; "
        "vr_input.txt focus_on_input; at most once per 2 s)",
        what ? what : "?", before ? title : L"none", static_cast<unsigned long>(pid),
        now2 ? "it has the focus now" : "WINDOWS REFUSED: it still does not", set ? 1 : 0,
        attached ? 1 : 0);
}

void PulseAttack() {
    g_attackPulse.store(true, std::memory_order_relaxed);
}

unsigned long long LastGuardPress() { return g_guardPress.load(std::memory_order_relaxed); }
unsigned long long LastStandButton() { return g_standButton.load(std::memory_order_relaxed); }
unsigned long long LastCrouchButton() { return g_crouchButton.load(std::memory_order_relaxed); }
unsigned long long LastDpadDownPress() { return g_dpadDownPress.load(std::memory_order_relaxed); }
bool LastGuardWasDodge() { return g_guardWasB.load(std::memory_order_relaxed); }

bool LeftShoulderDown() {
    // A hold asked for and not sent yet counts as down: the game will see it first.
    const uint64_t now = GetTickCount64();
    const bool held = now >= g_releaseLbUntil.load(std::memory_order_relaxed) &&
                      now < g_holdLbUntil.load(std::memory_order_relaxed);
    return held || g_lbDown.load(std::memory_order_relaxed) || directblock::Held().Holding(now);
}

unsigned long long LastLeftShoulderUp() { return g_lbUp.load(std::memory_order_relaxed); }

}  // namespace tsv::input
