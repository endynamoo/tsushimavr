#include <windows.h>

#include "common/Log.h"
#include "platform/Probe.h"

namespace tsv::probe {
HMODULE g_selfModule = nullptr;
}

namespace {

DWORD WINAPI MainThread(LPVOID) {
    tsv::LogInit(tsv::probe::g_selfModule);
    tsv::Log("loader: tsushimavr.asi attached");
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
            tsv::LogClose();
            break;
        default:
            break;
    }
    return TRUE;
}
