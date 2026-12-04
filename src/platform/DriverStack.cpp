#include "platform/DriverStack.h"

#include <windows.h>
#include <intrin.h>

#include <atomic>

#include "common/Log.h"
#include "safetyhook.hpp"

namespace tsv::driverstack {
namespace {

safetyhook::InlineHook g_hook;
std::atomic<int> g_grown{0};
std::atomic<int> g_seen{0};  // every call through the hook, for the check in Install
constexpr int kLoggedMax = 8;  // the driver makes dozens: the first few say enough

// The module that holds `address`, by file name, and the address's offset in it.
bool FromDriver(uintptr_t address, wchar_t* name, size_t nameSize, uintptr_t* offset) {
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(address), &module) ||
        !module) {
        return false;
    }
    wchar_t path[MAX_PATH]{};
    if (!GetModuleFileNameW(module, path, MAX_PATH) || !IsNvidiaDriverModule(path)) {
        return false;
    }
    const wchar_t* slash = wcsrchr(path, L'\\');
    wcsncpy_s(name, nameSize, slash ? slash + 1 : path, _TRUNCATE);
    *offset = address - reinterpret_cast<uintptr_t>(module);
    return true;
}

// Hooked at kernel32's export, which the driver imports: the return address here is the
// caller's (for the driver's _beginthreadex, inside nvwgf2umx.dll).
HANDLE WINAPI OnCreateThread(LPSECURITY_ATTRIBUTES attributes, SIZE_T size,
                             LPTHREAD_START_ROUTINE start, LPVOID parameter, DWORD flags,
                             LPDWORD id) {
    g_seen.fetch_add(1, std::memory_order_relaxed);
    const auto caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
    const ThreadStack stack = Ensure(size, flags);
    if (stack.changed) {
        wchar_t name[MAX_PATH]{};
        uintptr_t offset = 0;
        if (FromDriver(caller, name, MAX_PATH, &offset)) {
            const int count = g_grown.fetch_add(1, std::memory_order_relaxed) + 1;
            if (count <= kLoggedMax) {
                Log("driverstack: %ls+0x%llX asked for a %zu KB stack: %zu KB given%s", name,
                    static_cast<unsigned long long>(offset), static_cast<size_t>(size) / 1024,
                    stack.size / 1024, count == kLoggedMax ? " (no more of these lines)" : "");
            }
            size = stack.size;
        }
    }
    // unsafe_call: no lock around thread creation, which may run under the loader lock.
    return g_hook.unsafe_call<HANDLE>(attributes, size, start, parameter, flags, id);
}

}  // namespace

void Install(const std::wstring& dir) {
    if (GetFileAttributesW((dir + kOffFile).c_str()) != INVALID_FILE_ATTRIBUTES) {
        Log("driverstack: off (no_driver_stack_fix.txt): the NVIDIA driver's threads keep "
            "the stacks it asks for");
        return;
    }
    // kernel32's own CreateThread, not KERNELBASE's: on Windows 11 (26300) kernel32's
    // (CreateThreadStub) calls CreateRemoteThreadEx directly, so a hook on KERNELBASE's
    // never saw the driver's threads (2026-12-04, the first try of this fix).
    HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
    void* target = kernel32 ? reinterpret_cast<void*>(GetProcAddress(kernel32, "CreateThread"))
                            : nullptr;
    if (!target) {
        Log("driverstack: kernel32!CreateThread not found: the driver's stacks stay as they are");
        return;
    }
    g_hook = safetyhook::create_inline(target, reinterpret_cast<void*>(&OnCreateThread));
    if (!g_hook) {
        Log("driverstack: CreateThread could not be hooked: the driver's stacks stay as "
            "they are");
        return;
    }
    // A thread of our own through kernel32's export, as the driver's go: the hook must see it.
    const int before = g_seen.load(std::memory_order_relaxed);
    const auto nothing = [](LPVOID) -> DWORD { return 0; };
    const auto create = reinterpret_cast<decltype(&CreateThread)>(target);
    if (HANDLE thread = create(nullptr, 0, nothing, nullptr, 0, nullptr)) {
        WaitForSingleObject(thread, 1000);
        CloseHandle(thread);
    }
    const bool seen = g_seen.load(std::memory_order_relaxed) > before;
    Log("driverstack: kernel32!CreateThread hooked (check: %s): a thread the NVIDIA driver "
        "starts with a stack under %zu KB gets %zu KB (no_driver_stack_fix.txt turns this off)",
        seen ? "a test thread went through it" : "FAILED, a test thread did not go through it",
        kMinimumReserve / 1024, kMinimumReserve / 1024);
}

void Remove() {
    g_hook = {};
}

}  // namespace tsv::driverstack
