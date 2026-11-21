// Page-guard probe: find the code that touches a camera address.
//
// PAGE_GUARD makes the first read or write of the page raise
// STATUS_GUARD_PAGE_VIOLATION. The VEH logs RIP, access type and the faulting
// address, removes the guard, and lets the instruction continue.

#include "platform/PageGuard.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>
#include <vector>
#include <tlhelp32.h>

#include "common/Log.h"

namespace tsv::guard {
namespace {

std::atomic<bool> g_running{false};
std::thread g_thread;
std::wstring g_dir;

std::atomic<bool> g_armed{false};
std::atomic<bool> g_rearm{false};
std::atomic<bool> g_seenWrite{false};
std::atomic<uintptr_t> g_page{0};
std::atomic<DWORD> g_oldProtect{0};
std::atomic<uint64_t> g_hits{0};
void* g_veh = nullptr;
uintptr_t g_selfBase = 0;
uintptr_t g_selfEnd = 0;
std::atomic<bool> g_hwActive{false};
std::atomic<uintptr_t> g_hwAddress{0};
std::vector<uintptr_t> g_hwRips;

uintptr_t PageOf(uintptr_t address) {
    return address & ~static_cast<uintptr_t>(0xFFF);
}

uintptr_t MainModuleBase() {
    return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
}

size_t MainModuleSize() {
    HMODULE module = GetModuleHandleW(nullptr);
    if (!module) {
        return 0;
    }
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(module);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return 0;
    }
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(reinterpret_cast<uint8_t*>(module) +
                                                   dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return 0;
    }
    return nt->OptionalHeader.SizeOfImage;
}

LONG CALLBACK VehHandler(EXCEPTION_POINTERS* info) {
    if (!info || !info->ExceptionRecord || !info->ContextRecord) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (info->ExceptionRecord->ExceptionCode == STATUS_SINGLE_STEP) {
        if (g_rearm.load(std::memory_order_relaxed)) {
            const uintptr_t page = g_page.load(std::memory_order_relaxed);
            const DWORD old = g_oldProtect.load(std::memory_order_relaxed);
            if (page) {
                DWORD ignored = 0;
                VirtualProtect(reinterpret_cast<void*>(page), 0x1000,
                               PAGE_READWRITE | PAGE_GUARD, &ignored);
            }
            g_rearm.store(false, std::memory_order_relaxed);
            info->ContextRecord->EFlags &= ~0x100;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        if (!g_hwActive.load(std::memory_order_relaxed)) {
            return EXCEPTION_CONTINUE_SEARCH;
        }
        const uintptr_t hwRip = static_cast<uintptr_t>(info->ContextRecord->Rip);
        if (!(g_selfBase && hwRip >= g_selfBase && hwRip < g_selfEnd)) {
            const uintptr_t base = MainModuleBase();
            bool seen = false;
            for (uintptr_t previous : g_hwRips) {
                if (previous == hwRip) {
                    seen = true;
                    break;
                }
            }
            if (!seen && g_hwRips.size() < 64) {
                g_hwRips.push_back(hwRip);
                if (base && hwRip >= base && hwRip < base + MainModuleSize()) {
                    Log("hw: access rip=%p (module+0x%llX) thread=%lu",
                        reinterpret_cast<void*>(hwRip),
                        static_cast<unsigned long long>(hwRip - base),
                        GetCurrentThreadId());
                } else {
                    Log("hw: access rip=%p thread=%lu", reinterpret_cast<void*>(hwRip),
                        GetCurrentThreadId());
                }
            }
        }
        info->ContextRecord->Dr6 = 0;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (info->ExceptionRecord->ExceptionCode != STATUS_GUARD_PAGE_VIOLATION) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (!g_armed.load(std::memory_order_relaxed)) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    const uintptr_t rip = static_cast<uintptr_t>(info->ContextRecord->Rip);
    if (g_selfBase && rip >= g_selfBase && rip < g_selfEnd) {
        const uintptr_t page = g_page.load(std::memory_order_relaxed);
        if (page) {
            DWORD ignored = 0;
            VirtualProtect(reinterpret_cast<void*>(page), 0x1000,
                           PAGE_READWRITE | PAGE_GUARD, &ignored);
        }
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    const ULONG_PTR access = info->ExceptionRecord->ExceptionInformation[0];
    const uintptr_t fault = static_cast<uintptr_t>(
        info->ExceptionRecord->ExceptionInformation[1]);
    const DWORD threadId = GetCurrentThreadId();
    const uintptr_t base = MainModuleBase();
    const size_t size = MainModuleSize();

    const char* kind = access == 0 ? "read" : access == 1 ? "write" : "execute";
    if (base && rip >= base && rip < base + size) {
        Log("guard: %s rip=%p (module+0x%llX) fault=%p thread=%lu", kind,
            reinterpret_cast<void*>(rip),
            static_cast<unsigned long long>(rip - base),
            reinterpret_cast<void*>(fault), threadId);
    } else {
        Log("guard: %s rip=%p fault=%p thread=%lu", kind, reinterpret_cast<void*>(rip),
            reinterpret_cast<void*>(fault), threadId);
    }

    const CONTEXT* ctx = info->ContextRecord;
    Log("guard: rax=%p rbx=%p rcx=%p rdx=%p rsi=%p rdi=%p rbp=%p rsp=%p",
        reinterpret_cast<void*>(ctx->Rax), reinterpret_cast<void*>(ctx->Rbx),
        reinterpret_cast<void*>(ctx->Rcx), reinterpret_cast<void*>(ctx->Rdx),
        reinterpret_cast<void*>(ctx->Rsi), reinterpret_cast<void*>(ctx->Rdi),
        reinterpret_cast<void*>(ctx->Rbp), reinterpret_cast<void*>(ctx->Rsp));
    Log("guard: r8=%p r9=%p r10=%p r11=%p r12=%p r13=%p r14=%p r15=%p",
        reinterpret_cast<void*>(ctx->R8), reinterpret_cast<void*>(ctx->R9),
        reinterpret_cast<void*>(ctx->R10), reinterpret_cast<void*>(ctx->R11),
        reinterpret_cast<void*>(ctx->R12), reinterpret_cast<void*>(ctx->R13),
        reinterpret_cast<void*>(ctx->R14), reinterpret_cast<void*>(ctx->R15));

    // Call stack (best effort; the VEH context may not unwind perfectly).
    using PFN_CaptureStackBackTrace = USHORT(WINAPI*)(ULONG, ULONG, PVOID*, PULONG);
    static PFN_CaptureStackBackTrace capture = []() -> PFN_CaptureStackBackTrace {
        HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        return ntdll ? reinterpret_cast<PFN_CaptureStackBackTrace>(
                           GetProcAddress(ntdll, "RtlCaptureStackBackTrace"))
                     : nullptr;
    }();
    if (capture) {
        void* frames[20]{};
        const USHORT count = capture(0, 20, frames, nullptr);
        for (USHORT i = 0; i < count; ++i) {
            const uintptr_t frame = reinterpret_cast<uintptr_t>(frames[i]);
            if (base && frame >= base && frame < base + size) {
                Log("guard: frame[%u]=%p (module+0x%llX)", i, frames[i],
                    static_cast<unsigned long long>(frame - base));
            } else {
                Log("guard: frame[%u]=%p", i, frames[i]);
            }
        }
    }

    // After the first write, single-step and re-arm so the next access (the
    // renderer read) is captured instead of being lost behind the write.
    if (access == 1 && !g_seenWrite.exchange(true, std::memory_order_relaxed)) {
        const uintptr_t page = g_page.load(std::memory_order_relaxed);
        const DWORD old = g_oldProtect.load(std::memory_order_relaxed);
        if (page) {
            DWORD ignored = 0;
            VirtualProtect(reinterpret_cast<void*>(page), 0x1000, old, &ignored);
        }
        g_rearm.store(true, std::memory_order_relaxed);
        info->ContextRecord->EFlags |= 0x100;
        return EXCEPTION_CONTINUE_EXECUTION;
    }

    // Disarm: remove the guard so the faulting instruction can proceed.
    const uintptr_t page = g_page.load(std::memory_order_relaxed);
    const DWORD old = g_oldProtect.load(std::memory_order_relaxed);
    if (page) {
        DWORD ignored = 0;
        VirtualProtect(reinterpret_cast<void*>(page), 0x1000, old, &ignored);
    }
    g_armed.store(false, std::memory_order_relaxed);
    ++g_hits;
    return EXCEPTION_CONTINUE_EXECUTION;
}

bool ReadTrigger(const std::wstring& path, uintptr_t& address) {
    std::ifstream file(path);
    if (!file) {
        return false;
    }
    std::string text;
    std::getline(file, text);
    if (text.empty()) {
        return false;
    }
    char* end = nullptr;
    const unsigned long long value = std::strtoull(text.c_str(), &end, 0);
    if (!value) {
        return false;
    }
    address = static_cast<uintptr_t>(value);
    return true;
}

void Arm(uintptr_t address) {
    if (g_armed.load(std::memory_order_relaxed)) {
        Log("guard: already armed; ignoring new address");
        return;
    }
    g_seenWrite.store(false, std::memory_order_relaxed);
    const uintptr_t page = PageOf(address);
    DWORD old = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(page), 0x1000,
                        PAGE_READWRITE | PAGE_GUARD, &old)) {
        Log("guard: VirtualProtect failed at %p (err=%lu)", reinterpret_cast<void*>(page),
            GetLastError());
        return;
    }
    g_page.store(page, std::memory_order_relaxed);
    g_oldProtect.store(old, std::memory_order_relaxed);
    g_armed.store(true, std::memory_order_relaxed);
    Log("guard: armed at page %p (address %p, oldProtect=0x%X)",
        reinterpret_cast<void*>(page), reinterpret_cast<void*>(address), old);
}

void SetThreadHardware(DWORD threadId, uintptr_t address, bool enable) {
    HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT,
                              FALSE, threadId);
    if (!thread) {
        return;
    }
    SuspendThread(thread);
    CONTEXT context{};
    context.ContextFlags = CONTEXT_DEBUG_REGISTERS;
    if (GetThreadContext(thread, &context)) {
        if (enable) {
            context.Dr0 = address;
            context.Dr1 = address + 8;
            context.Dr2 = address + 16;
            context.Dr3 = address + 24;
            context.Dr6 = 0;
            context.Dr7 = 0xFFFF000F;
        } else {
            context.Dr0 = 0;
            context.Dr1 = 0;
            context.Dr2 = 0;
            context.Dr3 = 0;
            context.Dr6 = 0;
            context.Dr7 = 0;
        }
        SetThreadContext(thread, &context);
    }
    ResumeThread(thread);
    CloseHandle(thread);
}

void ArmHardware(uintptr_t address) {
    if (g_hwActive.exchange(true)) {
        Log("hw: already armed");
        return;
    }
    g_hwAddress.store(address, std::memory_order_relaxed);
    g_hwRips.clear();
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        Log("hw: thread snapshot failed");
        return;
    }
    THREADENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    const DWORD processId = GetCurrentProcessId();
    int count = 0;
    if (Thread32First(snapshot, &entry)) {
        do {
            if (entry.th32OwnerProcessID == processId) {
                SetThreadHardware(entry.th32ThreadID, address, true);
                ++count;
            }
            entry.dwSize = sizeof(entry);
        } while (Thread32Next(snapshot, &entry));
    }
    CloseHandle(snapshot);
    Log("hw: armed at %p on %d threads", reinterpret_cast<void*>(address), count);
}

void DisarmHardware() {
    if (!g_hwActive.exchange(false)) {
        return;
    }
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot != INVALID_HANDLE_VALUE) {
        THREADENTRY32 entry{};
        entry.dwSize = sizeof(entry);
        const DWORD processId = GetCurrentProcessId();
        if (Thread32First(snapshot, &entry)) {
            do {
                if (entry.th32OwnerProcessID == processId) {
                    SetThreadHardware(entry.th32ThreadID, 0, false);
                }
                entry.dwSize = sizeof(entry);
            } while (Thread32Next(snapshot, &entry));
        }
        CloseHandle(snapshot);
    }
    Log("hw: disarmed");
}

void ThreadMain() {
    const std::wstring trigger = g_dir + L"guard.trigger";
    const std::wstring hardwareTrigger = g_dir + L"hw.trigger";
    while (g_running.load(std::memory_order_relaxed)) {
        for (int i = 0; i < 10 && g_running.load(std::memory_order_relaxed); ++i) {
            Sleep(100);
        }
        if (GetFileAttributesW(hardwareTrigger.c_str()) != INVALID_FILE_ATTRIBUTES) {
            uintptr_t address = 0;
            if (ReadTrigger(hardwareTrigger, address)) {
                ArmHardware(address);
            }
            DeleteFileW(hardwareTrigger.c_str());
        }
        if (GetFileAttributesW(trigger.c_str()) == INVALID_FILE_ATTRIBUTES) {
            continue;
        }
        uintptr_t address = 0;
        if (ReadTrigger(trigger, address)) {
            Arm(address);
        }
        DeleteFileW(trigger.c_str());
    }
}

}  // namespace

void Start(const std::wstring& moduleDir) {
    if (g_running.exchange(true)) {
        return;
    }
    HMODULE self = GetModuleHandleW(L"tsushimavr.asi");
    if (self) {
        g_selfBase = reinterpret_cast<uintptr_t>(self);
        auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(self);
        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(reinterpret_cast<uint8_t*>(self) +
                                                       dos->e_lfanew);
        g_selfEnd = g_selfBase + nt->OptionalHeader.SizeOfImage;
    }
    g_dir = moduleDir;
    g_veh = AddVectoredExceptionHandler(1, &VehHandler);
    if (!g_veh) {
        Log("guard: AddVectoredExceptionHandler failed (err=%lu)", GetLastError());
    }
    g_thread = std::thread(ThreadMain);
    Log("guard: watching for guard.trigger in %ls", moduleDir.c_str());
}

void Stop() {
    if (!g_running.exchange(false)) {
        return;
    }
    if (g_thread.joinable()) {
        g_thread.join();
    }
    if (g_veh) {
        RemoveVectoredExceptionHandler(g_veh);
        g_veh = nullptr;
    }
    Log("guard: stopped (%llu hits)", static_cast<unsigned long long>(g_hits.load()));
}

}  // namespace tsv::guard
