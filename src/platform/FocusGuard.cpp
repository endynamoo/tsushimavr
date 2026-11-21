// Focus guard: the game pauses whenever its window is not foreground. Hook the
// user32 queries the game uses for "am I focused?" and report the game's own
// window while the real desktop focus is elsewhere.

#include "platform/FocusGuard.h"

#include <windows.h>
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

void Tick() {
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

