// A stand-in for NVIDIA's nvwgf2umx.dll in driver_stack_hook_selftest: built as
// nvwgf2umx_fake.dll, so the mod's rule takes it for the driver. It starts a thread the way
// nvwgf2umx.dll+0x719BF1 does (617.42): 64 KB, STACK_SIZE_PARAM_IS_A_RESERVATION, through
// kernel32's CreateThread, and says how much stack the thread got.

#include <windows.h>

namespace {

DWORD WINAPI Measure(LPVOID out) {
    ULONG_PTR low = 0, high = 0;
    GetCurrentThreadStackLimits(&low, &high);
    *static_cast<size_t*>(out) = static_cast<size_t>(high - low);
    return 0;
}

}  // namespace

extern "C" __declspec(dllexport) size_t FakeDriverThreadStack() {
    size_t reserved = 0;
    HANDLE thread = CreateThread(nullptr, 0x10000, &Measure, &reserved,
                                 STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (!thread) {
        return 0;
    }
    WaitForSingleObject(thread, 5000);
    CloseHandle(thread);
    return reserved;
}
