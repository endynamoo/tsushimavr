#include <windows.h>

#include <string>

#include "common/Log.h"
#include "platform/CrashGuard.h"
#include "platform/DriverStack.h"
#include "platform/Probe.h"

namespace tsv::probe {
HMODULE g_selfModule = nullptr;
}

namespace {

bool g_installed = false;

std::wstring ModuleDir(HMODULE module) {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(module, path, MAX_PATH);
    std::wstring dir(path);
    const auto slash = dir.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        dir.resize(slash + 1);
    }
    return dir;
}

DWORD WINAPI MainThread(LPVOID) {
    tsv::LogInit(tsv::probe::g_selfModule);
    tsv::Log("loader: tsushimavr.asi attached");
    // First: a crash in anything after this is written to the log.
    tsv::crash::Install(ModuleDir(tsv::probe::g_selfModule));
    g_installed = true;
    // Before the game makes its D3D12 device: the driver starts its compiler threads then.
    tsv::driverstack::Install(ModuleDir(tsv::probe::g_selfModule));
    tsv::probe::Start();
    return 0;
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    switch (reason) {
        case DLL_PROCESS_ATTACH:
            tsv::probe::g_selfModule = module;
            DisableThreadLibraryCalls(module);
            if (HANDLE thread = CreateThread(nullptr, 0, MainThread, nullptr, 0, nullptr)) {
                CloseHandle(thread);
            }
            break;
        case DLL_PROCESS_DETACH:
            tsv::probe::Shutdown();
            tsv::driverstack::Remove();
            if (g_installed) {
                tsv::crash::MarkExited();
            }
            tsv::LogClose();
            break;
        default:
            break;
    }
    return TRUE;
}
