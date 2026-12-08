// The game is closing: see ExitGuard.h.

#include "platform/ExitGuard.h"

#include <windows.h>

#include <cstdio>

#include "common/Log.h"
#include "platform/CrashGuard.h"
#include "safetyhook.hpp"

namespace tsv::exitguard {
namespace {

safetyhook::InlineHook g_postQuit;
safetyhook::InlineHook g_exitUser;
bool g_fastExit = true;
void* g_vectored = nullptr;
uint64_t g_exeBase = 0;
uint64_t g_exeEnd = 0;
std::atomic<uintptr_t> g_holder{0};
std::atomic<bool> g_ran{false};

// One line without the log's lock (LogRaw), then the progress says it closed, then the end.
// Nothing here waits on another thread.
[[noreturn]] void EndNow(const char* line, UINT exitCode) {
    LogRaw(line, std::strlen(line));
    crash::MarkExited();
    TerminateProcess(GetCurrentProcess(), exitCode);
    for (;;) {
        Sleep(INFINITE);
    }
}

void WINAPI OnPostQuitMessage(int code) {
    Begin(Reason::PostQuit);
    g_postQuit.unsafe_call<void>(code);
}

void NTAPI OnRtlExitUserProcess(LONG status) {
    // First the latch: from here every other thread's fault ends the process (OnVectored).
    const bool first = Global().Begin(Reason::ExitProcess);
    if (g_fastExit) {
        char line[160];
        std::snprintf(line, sizeof(line),
                      "exit: ExitProcess(%ld)%s: the start is marked closed and the process ends "
                      "here (no DLL detach; no_fast_exit.txt turns this off)\n",
                      static_cast<long>(status), first ? "" : " after the window closed");
        EndNow(line, static_cast<UINT>(status));
    }
    if (first) {
        Log("exit: the game is closing (%s): the mod stops calling the game",
            ReasonName(Reason::ExitProcess));
    }
    g_exitUser.unsafe_call<void>(status);
}

LONG CALLBACK OnVectored(EXCEPTION_POINTERS* pointers) {
    if (!pointers || !pointers->ExceptionRecord) return EXCEPTION_CONTINUE_SEARCH;
    const EXCEPTION_RECORD& record = *pointers->ExceptionRecord;
    if (!Fatal(record.ExceptionCode)) return EXCEPTION_CONTINUE_SEARCH;
    Fault f;
    f.code = record.ExceptionCode;
    const uint64_t at = reinterpret_cast<uint64_t>(record.ExceptionAddress);
    f.inGame = at >= g_exeBase && at < g_exeEnd;
    if (f.code == 0xC0000005u && record.NumberParameters >= 2) {
        f.readAddress = record.ExceptionInformation[1];
    }
    const uintptr_t holder = g_holder.load(std::memory_order_acquire);
    f.holderKnown = holder != 0;
    f.holderNull = holder && *reinterpret_cast<const volatile uintptr_t*>(holder) == 0;
    f.gameRan = g_ran.load(std::memory_order_relaxed);
    const bool ending = Global().Ending();
    if (!EndOnFault(f, ending)) return EXCEPTION_CONTINUE_SEARCH;
    Global().Begin(Reason::ExitProcess);
    char line[200];
    if (f.inGame) {
        std::snprintf(line, sizeof(line),
                      "exit: exception %08lX at GhostOfTsushima.exe+0x%llX (address 0x%llX) %s: "
                      "the process ends quietly\n",
                      record.ExceptionCode, static_cast<unsigned long long>(at - g_exeBase),
                      static_cast<unsigned long long>(f.readAddress),
                      ending ? "while the process was ending"
                             : "with the game's systems gone (it is closing)");
    } else {
        std::snprintf(line, sizeof(line),
                      "exit: exception %08lX at 0x%llX while the process was ending: the process "
                      "ends quietly\n",
                      record.ExceptionCode, static_cast<unsigned long long>(at));
    }
    EndNow(line, 0);
}

}  // namespace

void Begin(Reason why) {
    if (Global().Begin(why)) {
        Log("exit: the game is closing (%s): the mod stops calling the game", ReasonName(why));
        LogFlush();
    }
}

void WatchHolder(uintptr_t address) {
    g_holder.store(address, std::memory_order_release);
}

void NoteGameRan() {
    if (!g_ran.load(std::memory_order_relaxed)) g_ran.store(true, std::memory_order_relaxed);
}

void Install(const std::wstring& dir) {
    g_fastExit = GetFileAttributesW((dir + kNoFastExitFile).c_str()) == INVALID_FILE_ATTRIBUTES;
    if (HMODULE exe = GetModuleHandleW(nullptr)) {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(exe);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(
            reinterpret_cast<const uint8_t*>(exe) + dos->e_lfanew);
        g_exeBase = reinterpret_cast<uint64_t>(exe);
        g_exeEnd = g_exeBase + nt->OptionalHeader.SizeOfImage;
    }
    g_vectored = AddVectoredExceptionHandler(1, &OnVectored);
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
    Log("exit: watching for the close (PostQuitMessage %s, RtlExitUserProcess %s, fast exit %s, "
        "vectored handler %s)",
        g_postQuit ? "hooked" : "NOT hooked", g_exitUser ? "hooked" : "NOT hooked",
        g_fastExit ? "on" : "off (no_fast_exit.txt)", g_vectored ? "first" : "NOT added");
}

}  // namespace tsv::exitguard
