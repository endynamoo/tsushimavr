// Camera hunt by memory scan.
//
// A view matrix is a 4x4 with an orthonormal 3x3 basis and an affine last
// row/column. We scan writable memory for those, write candidates to a text
// file, and let an offline diff (tools/diff_scans.py) find the one that turns
// with the camera.

#include "platform/MemoryScan.h"

#include <windows.h>
#include <share.h>
#include <tlhelp32.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "common/Log.h"

namespace tsv::scan {
namespace {

std::atomic<bool> g_running{false};
std::thread g_thread;
std::wstring g_dir;

struct ModuleRange {
    uintptr_t base = 0;
    uintptr_t end = 0;
    char name[80]{};
};

std::vector<ModuleRange> SnapshotModules() {
    std::vector<ModuleRange> modules;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32,
                                               GetCurrentProcessId());
    if (snapshot == INVALID_HANDLE_VALUE) {
        return modules;
    }
    MODULEENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (Module32FirstW(snapshot, &entry)) {
        do {
            ModuleRange range{};
            range.base = reinterpret_cast<uintptr_t>(entry.modBaseAddr);
            range.end = range.base + entry.modBaseSize;
            WideCharToMultiByte(CP_UTF8, 0, entry.szModule, -1, range.name, sizeof(range.name),
                                nullptr, nullptr);
            modules.push_back(range);
        } while (Module32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return modules;
}

const char* ModuleOf(const ModuleRange* modules, size_t count, uintptr_t address) {
    for (size_t i = 0; i < count; ++i) {
        if (address >= modules[i].base && address < modules[i].end) {
            return modules[i].name;
        }
    }
    return "?";
}

inline float Len3(const float* v) {
    return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

inline float Dot3(const float* a, const float* b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// Basis rows/columns occupy the same 12 floats in both layouts.
inline bool IsCandidate(const float* m) {
    // Cheapest discriminator first: affine matrices end in 1.
    if (std::fabs(m[15] - 1.0f) >= 0.02f) {
        return false;
    }
    for (int i = 0; i < 15; ++i) {
        if (!std::isfinite(m[i]) || std::fabs(m[i]) > 1.0e7f) {
            return false;
        }
    }

    const float n0 = Len3(m + 0);
    const float n1 = Len3(m + 4);
    const float n2 = Len3(m + 8);
    if (std::fabs(n0 - 1.0f) > 0.08f || std::fabs(n1 - 1.0f) > 0.08f ||
        std::fabs(n2 - 1.0f) > 0.08f) {
        return false;
    }
    if (std::fabs(Dot3(m + 0, m + 4)) > 0.08f || std::fabs(Dot3(m + 0, m + 8)) > 0.08f ||
        std::fabs(Dot3(m + 4, m + 8)) > 0.08f) {
        return false;
    }

    // Row-major affine: last row = 0,0,0,1. Translation = m[12..14].
    const bool rowAffine = std::fabs(m[12]) < 0.01f && std::fabs(m[13]) < 0.01f &&
                           std::fabs(m[14]) < 0.01f && std::fabs(m[15] - 1.0f) < 0.01f;
    // Column-major affine: last column = 0,0,0,1. Translation = m[3],m[7],m[11].
    const bool columnAffine = std::fabs(m[3]) < 0.01f && std::fabs(m[7]) < 0.01f &&
                              std::fabs(m[11]) < 0.01f && std::fabs(m[15] - 1.0f) < 0.01f;
    if (!rowAffine && !columnAffine) {
        return false;
    }

    const float sum = std::fabs(m[0]) + std::fabs(m[1]) + std::fabs(m[2]) + std::fabs(m[4]) +
                      std::fabs(m[5]) + std::fabs(m[6]);
    return sum > 0.05f;
}

// No C++ objects in this function: it uses SEH and must not need unwinding.
uint64_t ScanRegion(uintptr_t start, uintptr_t end, FILE* out, const ModuleRange* modules,
                    size_t moduleCount) {
    uint64_t count = 0;
    for (uintptr_t cursor = (start + 15u) & ~static_cast<uintptr_t>(15u); cursor + 64 <= end;
         cursor += 16) {
        __try {
            const float* m = reinterpret_cast<const float*>(cursor);
            if (IsCandidate(m)) {
                std::fprintf(out, "%p|%s", reinterpret_cast<void*>(cursor),
                             ModuleOf(modules, moduleCount, cursor));
                for (int i = 0; i < 16; ++i) {
                    std::fprintf(out, "|%.7g", m[i]);
                }
                std::fprintf(out, "\n");
                ++count;
                if ((count % 200) == 0) {
                    std::fflush(out);
                }
                if (count >= 5000) {
                    break;
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            break;
        }
    }
    return count;
}

void Scan() {
    const auto started = GetTickCount64();
    const auto modules = SnapshotModules();
    std::wstring path = g_dir + L"scan_" + std::to_wstring(started) + L".txt";
    char narrow[MAX_PATH * 4]{};
    WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, narrow, sizeof(narrow), nullptr, nullptr);
    FILE* out = _fsopen(narrow, "w", _SH_DENYNO);
    if (!out) {
        Log("scan: cannot open %ls", path.c_str());
        return;
    }

    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    uintptr_t address = reinterpret_cast<uintptr_t>(info.lpMinimumApplicationAddress);
    const uintptr_t maximum = reinterpret_cast<uintptr_t>(info.lpMaximumApplicationAddress);
    uint64_t count = 0;
    uint64_t regions = 0;
    uint64_t bytes = 0;
    const uint64_t deadline = started + 4000;

    while (address < maximum && count < 5000 && GetTickCount64() < deadline) {
        MEMORY_BASIC_INFORMATION region{};
        if (VirtualQuery(reinterpret_cast<LPCVOID>(address), &region, sizeof(region)) == 0) {
            address += info.dwPageSize;
            continue;
        }
        const uintptr_t base = reinterpret_cast<uintptr_t>(region.BaseAddress);
        const uintptr_t end = base + region.RegionSize;
        const DWORD protection = region.Protect;
        // Camera state lives in private heap memory; skip images, mappings and
        // GPU/streaming regions, which dominate the scan time.
        const bool writable = region.State == MEM_COMMIT && region.Type == MEM_PRIVATE &&
                              !(protection & PAGE_GUARD) &&
                              !(protection & PAGE_NOACCESS) &&
                              (protection & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE |
                                             PAGE_WRITECOPY));
        if (writable && region.RegionSize <= 64ull * 1024 * 1024) {
            ++regions;
            bytes += region.RegionSize;
            count += ScanRegion(base, end, out, modules.data(), modules.size());
        }
        if (end <= address) {
            break;
        }
        address = end;
    }

    std::fclose(out);
    const auto elapsed = GetTickCount64() - started;
    Log("scan: %llu candidates in %llu regions (%llu MB), %llu ms -> %ls",
        static_cast<unsigned long long>(count), static_cast<unsigned long long>(regions),
        static_cast<unsigned long long>(bytes / (1024 * 1024)),
        static_cast<unsigned long long>(elapsed), path.c_str());
}

void ThreadMain() {
    const std::wstring trigger = g_dir + L"scan.trigger";
    while (g_running.load(std::memory_order_relaxed)) {
        for (int i = 0; i < 10 && g_running.load(std::memory_order_relaxed); ++i) {
            Sleep(100);
        }
        if (GetFileAttributesW(trigger.c_str()) != INVALID_FILE_ATTRIBUTES) {
            DeleteFileW(trigger.c_str());
            Scan();
        }
    }
}

}  // namespace

void Start(const std::wstring& moduleDir) {
    if (g_running.exchange(true)) {
        return;
    }
    g_dir = moduleDir;
    g_thread = std::thread(ThreadMain);
    Log("scan: watching for scan.trigger in %ls", moduleDir.c_str());
}

void Stop() {
    if (!g_running.exchange(false)) {
        return;
    }
    if (g_thread.joinable()) {
        g_thread.join();
    }
}

}  // namespace tsv::scan
