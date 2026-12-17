// Focus guard: the game pauses whenever its window loses its activation. In VR the player is in
// the headset, not at the desktop: a runtime's menu (Virtual Desktop's long menu press) or another
// app taking the desktop's foreground must not pause the game, open its map or slow it down.
//
// Three parts, all from the first game image in VR (Tick):
//  - the game's window procedure: the messages it reads its focus from are kept from it
//    (platform/FocusKeep.h; WM_NCACTIVATE with FALSE was the one let through until 2026-12-16);
//  - Windows' power throttling opted out (KeepPace): High QoS, and the game's timer resolution
//    honoured while its window is covered, minimised or silent;
//  - the desktop's foreground watched on a thread of its own (SetWinEventHook), every change
//    logged at once, and a cursor clip the game left behind let go while another app is in front.

#include "platform/FocusGuard.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <mutex>
#include <optional>
#include <thread>

#include "common/Log.h"
#include "platform/FocusKeep.h"
#include "safetyhook.hpp"

#ifndef PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION
#define PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION 0x4
#endif

namespace tsv::focus {
namespace {

HWND g_gameWindow = nullptr;               // Tick's (the presenting thread)
std::atomic<HWND> g_guarded{nullptr};      // the window whose procedure is guarded
WNDPROC g_originalProc = nullptr;
std::optional<safetyhook::InlineHook> g_getForeground;
std::optional<safetyhook::InlineHook> g_getActive;
std::optional<safetyhook::InlineHook> g_getFocus;

std::atomic<uint32_t> g_keptNc{0};        // WM_NCACTIVATE(FALSE) kept from the game
std::atomic<uint32_t> g_keptActivate{0};  // WM_ACTIVATE(WA_INACTIVE) kept from the game

std::mutex g_fgMutex;
Foreground g_fg;     // under g_fgMutex
DWORD g_fgPid = 0;   // under g_fgMutex
bool g_fgSeen = false;
std::atomic<bool> g_watchFailed{false};  // no event hook: the 250 ms check instead

// The cursor check (the watch's thread only).
bool g_cursorEpisode = false;
uint32_t g_cursorFreed = 0;

LRESULT CALLBACK HookWindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    const focuskeep::Verdict verdict = focuskeep::Decide(message, static_cast<uint64_t>(wparam));
    if (verdict != focuskeep::Verdict::Pass) {
        if (message == focuskeep::kNcActivate) {
            const uint32_t kept = g_keptNc.fetch_add(1, std::memory_order_relaxed) + 1;
            Log("focus: the game's window lost its activation (WM_NCACTIVATE, #%u): kept from the "
                "game, its focus holds (no pause, no map, no slow-down in the background)",
                kept);
        } else if (message == focuskeep::kActivate) {
            g_keptActivate.fetch_add(1, std::memory_order_relaxed);
        }
        if (verdict == focuskeep::Verdict::KeepPaint) {
            // The frame drawn inactive, TRUE to go on: Windows' side as usual, the game's not.
            return DefWindowProcW(window, message, wparam, lparam);
        }
        return 0;
    }
    if (g_originalProc) {
        return CallWindowProcW(g_originalProc, window, message, wparam, lparam);
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

BOOL CALLBACK FindWindowProc(HWND window, LPARAM param) {
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    if (processId != GetCurrentProcessId()) {
        return TRUE;
    }
    if (!IsWindowVisible(window)) {
        return TRUE;
    }
    char className[128]{};
    GetClassNameA(window, className, sizeof(className));
    char title[256]{};
    GetWindowTextA(window, title, sizeof(title));
    if (strstr(className, "Ghost") || strstr(title, "Ghost of Tsushima")) {
        *reinterpret_cast<HWND*>(param) = window;
        return FALSE;
    }
    if (!*reinterpret_cast<HWND*>(param)) {
        *reinterpret_cast<HWND*>(param) = window;
    }
    return TRUE;
}

HWND WINAPI HookGetForeground() {
    if (g_gameWindow && IsWindow(g_gameWindow)) {
        return g_gameWindow;
    }
    return g_getForeground ? g_getForeground->call<HWND>() : nullptr;
}

HWND WINAPI HookGetActive() {
    if (g_gameWindow && IsWindow(g_gameWindow)) {
        return g_gameWindow;
    }
    return g_getActive ? g_getActive->call<HWND>() : nullptr;
}

HWND WINAPI HookGetFocus() {
    if (g_gameWindow && IsWindow(g_gameWindow)) {
        return g_gameWindow;
    }
    return g_getFocus ? g_getFocus->call<HWND>() : nullptr;
}

HWND RealForeground() {
    return g_getForeground ? g_getForeground->call<HWND>() : GetForegroundWindow();
}

void ExeName(DWORD pid, char* exe, size_t size) {
    strncpy_s(exe, size, pid ? "?" : "nobody", _TRUNCATE);
    if (!pid) return;
    if (HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        DWORD length = MAX_PATH;
        char path[MAX_PATH];
        if (QueryFullProcessImageNameA(process, 0, path, &length)) {
            const char* name = strrchr(path, '\\');
            strncpy_s(exe, size, name ? name + 1 : path, _TRUNCATE);
        }
        CloseHandle(process);
    }
}

// A foreground window seen (the event, or the 250 ms check): logged when its process changed.
// The game opened its own pause menu 2-5 s after each long (1.2 s) press of the menu button
// (bout 356, 2026-12-16) with no START from the mod: the foreground had left the game's window.
void NoteForeground(HWND foreground) {
    DWORD pid = 0;
    if (foreground) {
        GetWindowThreadProcessId(foreground, &pid);
    }
    const bool game = pid != 0 && pid == GetCurrentProcessId();
    bool first = false;
    {
        std::lock_guard lock(g_fgMutex);
        if (g_fgSeen && pid == g_fgPid) {
            return;
        }
        first = !g_fgSeen;
        g_fgSeen = true;
        g_fgPid = pid;
    }
    char exe[64];
    ExeName(pid, exe, sizeof(exe));
    {
        std::lock_guard lock(g_fgMutex);
        ++g_fg.changes;
        g_fg.game = game;
        strncpy_s(g_fg.exe, exe, _TRUNCATE);
    }
    if (first && game) {
        return;  // the game's own at the start: nothing to say
    }
    char className[64] = "";
    if (foreground) {
        GetClassNameA(foreground, className, sizeof(className));
    }
    const bool guarded = g_guarded.load(std::memory_order_relaxed) != nullptr;
    Log("focus: the desktop's foreground is now %s (pid %lu, window class %s)%s", exe,
        static_cast<unsigned long>(pid), className[0] ? className : "none",
        game ? ": the game's own window again"
        : guarded
            ? ": NOT the game's window (the game keeps its focus: no pause, no map, no slow-down)"
            : ": NOT the game's window (the game may pause itself)");
}

// The fallback when the event hook could not start: checked every 250 ms from Tick.
void WatchForegroundPoll() {
    static ULONGLONG last = 0;
    const ULONGLONG now = GetTickCount64();
    if (now - last < 250) {
        return;
    }
    last = now;
    NoteForeground(RealForeground());
}

// Each second on the watch's thread, while another app has the foreground: the game keeps its
// focus there, so a cursor clip it set inside its window would hold the desktop's mouse.
void CheckCursor() {
    const HWND game = g_guarded.load(std::memory_order_relaxed);
    const Foreground foreground = CurrentForeground();
    if (!game || foreground.game) {
        g_cursorEpisode = false;
        return;
    }
    RECT clip{};
    RECT window{};
    if (!GetClipCursor(&clip) || !GetWindowRect(game, &window)) {
        return;
    }
    const RECT screen{GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                      GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
                      GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    const bool unclipped = clip.left <= screen.left && clip.top <= screen.top &&
                           clip.right >= screen.right && clip.bottom >= screen.bottom;
    const bool inGame = clip.left >= window.left && clip.top >= window.top &&
                        clip.right <= window.right && clip.bottom <= window.bottom;
    if (unclipped || !inGame) {
        return;
    }
    const BOOL released = ClipCursor(nullptr);
    ++g_cursorFreed;
    if (!g_cursorEpisode) {
        g_cursorEpisode = true;
        Log("focus: the cursor was held in the game's window while %s has the foreground: let go "
            "(%s; %u time%s so far)",
            foreground.exe, released ? "done" : "Windows refused", g_cursorFreed,
            g_cursorFreed == 1 ? "" : "s");
    }
}

void CALLBACK OnForegroundEvent(HWINEVENTHOOK, DWORD event, HWND window, LONG object, LONG,
                                DWORD, DWORD) {
    if (event == EVENT_SYSTEM_FOREGROUND && object == OBJID_WINDOW) {
        NoteForeground(window);
    }
}

// The foreground watch's thread: every change of the desktop's foreground at once (a short hop
// through another app's window too, which a 250 ms check misses), and the cursor check.
void WatchThread() {
    const HWINEVENTHOOK hook =
        SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                        &OnForegroundEvent, 0, 0, WINEVENT_OUTOFCONTEXT);
    if (!hook) {
        Log("focus: the foreground watch could not start (SetWinEventHook error %lu): checked every "
            "250 ms instead",
            GetLastError());
        g_watchFailed.store(true, std::memory_order_relaxed);
        return;
    }
    Log("focus: the foreground watch runs (each change of the desktop's foreground logged at once, "
        "on a thread of its own; the cursor checked each second while another app has it)");
    NoteForeground(RealForeground());
    const UINT_PTR timer = SetTimer(nullptr, 0, 1000, nullptr);
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (message.message == WM_TIMER && message.hwnd == nullptr) {
            CheckCursor();
            continue;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (timer) {
        KillTimer(nullptr, timer);
    }
    UnhookWinEvent(hook);
}

// Windows 11 slows a process whose window is covered, minimised or silent: Low QoS, and its
// timer resolution request ignored (learn.microsoft.com: "Quality of Service";
// SetProcessInformation, PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION; timeBeginPeriod). The
// game asks for 1 ms (timeBeginPeriod); with it ignored, its frames fell to 0.4-6/s and the XR
// loop (the runtime's xrWaitFrame and xrEndFrame run in this process) to 57-83/s while its pause
// stood behind another window on 2026-12-16. Opted out here: the game is the headset's picture.
void KeepPace() {
    PROCESS_POWER_THROTTLING_STATE state{};
    state.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    state.ControlMask =
        PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
    state.StateMask = 0;
    if (SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &state, sizeof(state))) {
        Log("focus: Windows' power throttling opted out for the game: High QoS, and its timer "
            "resolution honoured even with its window covered, minimised or silent");
        return;
    }
    const DWORD error = GetLastError();
    state.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;  // before Windows 11: no timer bit
    const BOOL speed =
        SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &state, sizeof(state));
    Log("focus: Windows' power throttling: the timer resolution part refused (error %lu); High QoS "
        "%s",
        error, speed ? "set" : "refused too");
}

}  // namespace

void Start() {
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
    PROCESS_POWER_THROTTLING_STATE throttling{};
    throttling.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    throttling.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    throttling.StateMask = 0;
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &throttling,
                          sizeof(throttling));
    Log("focus: priority and power throttling set");

    EnumWindows(&FindWindowProc, reinterpret_cast<LPARAM>(&g_gameWindow));
    if (!g_gameWindow) {
        Log("focus: game window not found yet; hooks installing, will retry");
    } else {
        Log("focus: guarding window %p", reinterpret_cast<void*>(g_gameWindow));
    }

    auto foreground = safetyhook::create_inline(
        reinterpret_cast<void*>(GetForegroundWindow), reinterpret_cast<void*>(&HookGetForeground));
    g_getForeground.emplace(std::move(foreground));
    auto active = safetyhook::create_inline(
        reinterpret_cast<void*>(GetActiveWindow), reinterpret_cast<void*>(&HookGetActive));
    g_getActive.emplace(std::move(active));
    auto focus = safetyhook::create_inline(
        reinterpret_cast<void*>(GetFocus), reinterpret_cast<void*>(&HookGetFocus));
    g_getFocus.emplace(std::move(focus));
    Log("focus: hooks foreground=%d active=%d focus=%d", g_getForeground ? 1 : 0,
        g_getActive ? 1 : 0, g_getFocus ? 1 : 0);
}

void Stop() {
    g_getForeground.reset();
    g_getActive.reset();
    g_getFocus.reset();
}

Foreground CurrentForeground() {
    std::lock_guard lock(g_fgMutex);
    return g_fg;
}

uint32_t DeactivationsKept() {
    return g_keptNc.load(std::memory_order_relaxed);
}

void Tick() {
    static bool started = false;
    if (!started) {
        started = true;
        KeepPace();
        std::thread(&WatchThread).detach();
    }
    if (g_watchFailed.load(std::memory_order_relaxed)) {
        WatchForegroundPoll();
    }
    if (g_gameWindow && IsWindow(g_gameWindow)) {
        return;
    }
    g_gameWindow = nullptr;
    EnumWindows(&FindWindowProc, reinterpret_cast<LPARAM>(&g_gameWindow));
    if (g_gameWindow) {
        Log("focus: game window found %p", reinterpret_cast<void*>(g_gameWindow));
        g_originalProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
            g_gameWindow, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&HookWindowProc)));
        g_guarded.store(g_originalProc ? g_gameWindow : nullptr, std::memory_order_relaxed);
        Log("focus: window proc hooked=%d: the game never reads a loss of its window's activation "
            "(WM_ACTIVATE inactive, WM_NCACTIVATE FALSE, WM_KILLFOCUS, WM_ACTIVATEAPP kept from it)",
            g_originalProc ? 1 : 0);
    }
}

}  // namespace tsv::focus
