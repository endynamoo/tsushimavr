// The CreateThread hook of src/platform/DriverStack.cpp, end to end: a fake NVIDIA driver
// DLL (nvwgf2umx_fake.dll, tests/driver_stack_fake_nv.cpp) starts a thread with a 64 KB
// stack, before and after Install. The first try of the fix hooked KERNELBASE!CreateThread,
// which kernel32's CreateThread does not go through, and this would have caught it.
//
//   build\bin\driver_stack_hook_selftest.exe

#include <windows.h>

#include <cstdio>
#include <string>

#include "platform/DriverStack.h"

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

std::wstring ExeDir() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring dir(path);
    dir.resize(dir.find_last_of(L"\\/") + 1);
    return dir;
}

}  // namespace

int main() {
    const std::wstring dir = ExeDir();
    HMODULE fake = LoadLibraryW((dir + L"nvwgf2umx_fake.dll").c_str());
    Check("the fake driver loads", fake != nullptr);
    if (!fake) {
        std::printf("driver_stack_hook_selftest: %d/%d passed\n", g_checks - g_failures, g_checks);
        return 1;
    }
    using StackFn = size_t (*)();
    const auto stack = reinterpret_cast<StackFn>(GetProcAddress(fake, "FakeDriverThreadStack"));
    Check("the fake driver's export", stack != nullptr);
    if (!stack) return 1;

    const size_t before = stack();
    Check("without the hook, the driver's thread has 64 KB", before == 0x10000);

    // The off file must not be next to the test.
    DeleteFileW((dir + tsv::driverstack::kOffFile).c_str());
    tsv::driverstack::Install(dir);
    const size_t after = stack();
    Check("with the hook, it has at least 1 MB", after >= tsv::driverstack::kMinimumReserve);

    // Our own threads are left as they are.
    const auto measure = [](LPVOID out) -> DWORD {
        ULONG_PTR low = 0, high = 0;
        GetCurrentThreadStackLimits(&low, &high);
        *static_cast<size_t*>(out) = static_cast<size_t>(high - low);
        return 0;
    };
    size_t own = 0;
    if (HANDLE thread = CreateThread(nullptr, 0x10000, measure, &own,
                                     STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr)) {
        WaitForSingleObject(thread, 5000);
        CloseHandle(thread);
    }
    Check("a thread that is not the driver's keeps 64 KB", own == 0x10000);

    tsv::driverstack::Remove();
    Check("after Remove, 64 KB again", stack() == 0x10000);

    std::printf("driver_stack_hook_selftest: %d/%d passed (stack before %zu KB, after %zu KB)\n",
                g_checks - g_failures, g_checks, before / 1024, after / 1024);
    return g_failures ? 1 : 0;
}
