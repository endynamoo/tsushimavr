// Offline checks for the NVIDIA driver thread stack rule (src/platform/DriverStack.h).
//
//   build\bin\driver_stack_selftest.exe

#include <cstdio>

#include "platform/DriverStack.h"

using namespace tsv::driverstack;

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

void TestEnsure() {
    // The driver's call at nvwgf2umx.dll+0x719BF1 (617.42): 64 KB, a reservation.
    const ThreadStack driver = Ensure(0x10000, kReservationFlag);
    Check("64 KB reservation grows", driver.changed && driver.size == kMinimumReserve);
    Check("its flags are kept", driver.flags == kReservationFlag);

    // The same with CREATE_SUSPENDED (nvwgf2umx.dll+0x9367D2 passes 0x10004).
    const ThreadStack suspended = Ensure(0x10000, kReservationFlag | 0x4u);
    Check("suspended reservation grows", suspended.changed && suspended.size == kMinimumReserve);
    Check("CREATE_SUSPENDED is kept", suspended.flags == (kReservationFlag | 0x4u));

    const ThreadStack zero = Ensure(0, kReservationFlag);
    Check("0 takes the default", !zero.changed && zero.size == 0);

    const ThreadStack commit = Ensure(0x10000, 0);
    Check("a commit size is left alone", !commit.changed && commit.size == 0x10000);

    const ThreadStack big = Ensure(4u * 1024u * 1024u, kReservationFlag);
    Check("a bigger reservation is left alone", !big.changed && big.size == 4u * 1024u * 1024u);

    const ThreadStack exact = Ensure(kMinimumReserve, kReservationFlag);
    Check("the minimum itself is left alone", !exact.changed);

    const ThreadStack other = Ensure(0x8000, kReservationFlag, 0x20000);
    Check("another minimum", other.changed && other.size == 0x20000);
}

void TestModules() {
    Check("nvwgf2umx.dll",
          IsNvidiaDriverModule(L"C:\\Windows\\System32\\DriverStore\\FileRepository\\"
                               L"nv_dispi.inf_amd64_feedb8c0271ca811\\nvwgf2umx.dll"));
    Check("NVWGF2UMX.DLL", IsNvidiaDriverModule(L"NVWGF2UMX.DLL"));
    Check("nvwgf2umx_cfg.dll", IsNvidiaDriverModule(L"nvwgf2umx_cfg.dll"));
    Check("nvgpucomp64.dll", IsNvidiaDriverModule(L"D:/x/nvgpucomp64.dll"));
    Check("not nvapi64.dll", !IsNvidiaDriverModule(L"nvapi64.dll"));
    Check("not GhostOfTsushima.exe", !IsNvidiaDriverModule(L"GhostOfTsushima.exe"));
    Check("not kernel32.dll", !IsNvidiaDriverModule(L"C:\\Windows\\System32\\kernel32.dll"));
    Check("not a folder named like it", !IsNvidiaDriverModule(L"C:\\nvwgf2umx.dll\\other.dll"));
    Check("not empty", !IsNvidiaDriverModule(L""));
}

}  // namespace

int main() {
    TestEnsure();
    TestModules();
    std::printf("driver_stack_selftest: %d/%d passed\n", g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}
