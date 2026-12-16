// Focus guard: the game pauses whenever its window is not foreground. Hook the
// user32 queries the game uses for "am I focused?" and report the game's own
// window while the real desktop focus is elsewhere.

#include "platform/FocusGuard.h"

#include <windows.h>
#include <cstring>
#include <optional>

#include "common/Log.h"
#include "safetyhook.hpp"

namespace tsv::focus {
namespace {

HWND g_gameWindow = nullptr;
WNDPROC g_originalProc = nullptr;
std::optional<safetyhook::InlineHook> g_getForeground;
std::optional<safetyhook::InlineHook> g_getActive;
std::optional<safetyhook::InlineHook> g_getFocus;

LRESULT CALLBACK HookWindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_KILLFOCUS || message == WM_ACTIVATEAPP ||
        (message == WM_ACTIVATE && LOWORD(wparam) == WA_INACTIVE)) {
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

// Which process has the desktop's foreground, logged when it changes (checked every 250 ms). The
// game opened its own pause menu 2-5 s after each long (1.2 s) press of the menu button in
// bout 356 with no START from the mod (no PadInject press, the VR menu's KEPT): this line says
// whether the game's window lost the foreground then (another app, the streamer's window).
void WatchForeground() {
    static ULONGLONG last = 0;
    static DWORD lastPid = 0;
    const ULONGLONG now = GetTickCount64();
    if (now - last < 250) {
        return;
    }
    last = now;
    const HWND foreground = g_getForeground ? g_getForeground->call<HWND>() : GetForegroundWindow();
    DWORD pid = 0;
    if (foreground) {
        GetWindowThreadProcessId(foreground, &pid);
    }
    static bool seen = false;
    if (seen && pid == lastPid) {
        return;
    }
    const bool first = !seen;
    seen = true;
    lastPid = pid;
    if (first && pid == GetCurrentProcessId()) {
        return;  // the game's own at the start: nothing to say
    }
    char exe[MAX_PATH] = "?";
    if (pid != 0) {
        if (HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
            DWORD size = MAX_PATH;
            char path[MAX_PATH];
            if (QueryFullProcessImageNameA(process, 0, path, &size)) {
                const char* name = strrchr(path, '\\');
                strncpy_s(exe, name ? name + 1 : path, _TRUNCATE);
            }
            CloseHandle(process);
        }
    }
    Log("focus: the desktop's foreground is now %s (pid %lu)%s", pid ? exe : "nobody",
        static_cast<unsigned long>(pid),
        pid == GetCurrentProcessId() ? ": the game's own window again"
                                     : ": NOT the game's window (the game may pause itself)");
}

void Tick() {
    WatchForeground();
    if (g_gameWindow && IsWindow(g_gameWindow)) {
        return;
    }
    g_gameWindow = nullptr;
    EnumWindows(&FindWindowProc, reinterpret_cast<LPARAM>(&g_gameWindow));
    if (g_gameWindow) {
        Log("focus: game window found %p", reinterpret_cast<void*>(g_gameWindow));
        g_originalProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
            g_gameWindow, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&HookWindowProc)));
        Log("focus: window proc hooked=%d", g_originalProc ? 1 : 0);
    }
}

}  // namespace tsv::focus

