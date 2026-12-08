// The game is closing: see ExitGuard.h.

#include "platform/ExitGuard.h"

#include <windows.h>

#include "common/Log.h"
#include "platform/CrashGuard.h"
#include "safetyhook.hpp"

namespace tsv::exitguard {
namespace {

safetyhook::InlineHook g_postQuit;
safetyhook::InlineHook g_exitUser;
bool g_fastExit = true;

void WINAPI OnPostQuitMessage(int code) {
    Begin(Reason::PostQuit);
    g_postQuit.unsafe_call<void>(code);
}

void NTAPI OnRtlExitUserProcess(LONG status) {
    Begin(Reason::ExitProcess);
    if (g_fastExit) {
        Log("exit: ExitProcess(%ld): the start is marked closed and the process ends here (no "
            "DLL detach; no_fast_exit.txt turns this off)",
            static_cast<long>(status));
        LogFlush();
        crash::MarkExited();
        TerminateProcess(GetCurrentProcess(), static_cast<UINT>(status));
    }
    g_exitUser.unsafe_call<void>(status);
}

}  // namespace

void Begin(Reason why) {
    if (Global().Begin(why)) {
        Log("exit: the game is closing (%s): the mod stops calling the game", ReasonName(why));
        LogFlush();
    }
}

void Install(const std::wstring& dir) {
    g_fastExit = GetFileAttributesW((dir + kNoFastExitFile).c_str()) == INVALID_FILE_ATTRIBUTES;
    if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        if (void* target = reinterpret_cast<void*>(GetProcAddress(user32, "PostQuitMessage"))) {
            g_postQuit = safetyhook::create_inline(target, reinterpret_cast<void*>(&OnPostQuitMessage));
        }
    }
    if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
        if (void* target = reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlExitUserProcess"))) {
            g_exitUser =
                safetyhook::create_inline(target, reinterpret_cast<void*>(&OnRtlExitUserProcess));
        }
    }
    Log("exit: watching for the close (PostQuitMessage %s, RtlExitUserProcess %s, fast exit %s)",
        g_postQuit ? "hooked" : "NOT hooked", g_exitUser ? "hooked" : "NOT hooked",
        g_fastExit ? "on" : "off (no_fast_exit.txt)");
}

}  // namespace tsv::exitguard
