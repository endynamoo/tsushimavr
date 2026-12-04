#pragma once

// What the launcher finds out about the PC (GPU, driver, Windows, OpenXR runtime, programs
// known to clash with the mod), and how it is shown and put in a report. The finding is in
// Launcher.cpp; the rules are here, without Windows code, so diagnostics_selftest can
// check them.

#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <string>
#include <vector>

namespace tsv::sysinfo {

enum class Vendor { Unknown, Nvidia, Amd, Intel, Microsoft };

inline Vendor VendorFromId(uint32_t id) {
    switch (id) {
        case 0x10DE: return Vendor::Nvidia;
        case 0x1002:
        case 0x1022: return Vendor::Amd;
        case 0x8086: return Vendor::Intel;
        case 0x1414: return Vendor::Microsoft;  // the Basic Render Driver
        default: return Vendor::Unknown;
    }
}

inline const wchar_t* VendorName(Vendor vendor) {
    switch (vendor) {
        case Vendor::Nvidia: return L"NVIDIA";
        case Vendor::Amd: return L"AMD";
        case Vendor::Intel: return L"Intel";
        case Vendor::Microsoft: return L"Microsoft";
        default: return L"unknown";
    }
}

// The four parts of a Windows driver version (IDXGIAdapter::CheckInterfaceSupport gives
// them as one 64-bit number, 16 bits each), e.g. 32.0.15.6614.
struct DriverVersion {
    uint16_t part[4] = {};
};

inline DriverVersion DriverVersionFrom(uint64_t packed) {
    DriverVersion v;
    v.part[0] = static_cast<uint16_t>(packed >> 48);
    v.part[1] = static_cast<uint16_t>(packed >> 32);
    v.part[2] = static_cast<uint16_t>(packed >> 16);
    v.part[3] = static_cast<uint16_t>(packed);
    return v;
}

inline std::wstring DriverText(const DriverVersion& v) {
    wchar_t text[48];
    std::swprintf(text, 48, L"%u.%u.%u.%u", v.part[0], v.part[1], v.part[2], v.part[3]);
    return text;
}

// NVIDIA's own number: the last digit of the third part and the four of the fourth.
// 32.0.15.6614 is 566.14; 31.0.15.3623 is 536.23.
inline std::wstring NvidiaVersion(const DriverVersion& v) {
    const unsigned number = (v.part[2] % 10u) * 10000u + v.part[3] % 10000u;
    wchar_t text[24];
    std::swprintf(text, 24, L"%u.%02u", number / 100u, number % 100u);
    return text;
}

struct Gpu {
    std::wstring name;
    uint32_t vendorId = 0;
    uint32_t deviceId = 0;
    uint64_t vramBytes = 0;
    DriverVersion driver;
    bool haveDriver = false;
};

// DXGI lists one adapter more than once on some PCs (Virtual Desktop's and other virtual
// displays), and the Basic Render Driver without its software flag. One of each real GPU.
inline std::vector<Gpu> Distinct(const std::vector<Gpu>& gpus) {
    std::vector<Gpu> out;
    for (const Gpu& gpu : gpus) {
        if (VendorFromId(gpu.vendorId) == Vendor::Microsoft) continue;
        bool seen = false;
        for (const Gpu& kept : out) {
            seen = seen || (kept.vendorId == gpu.vendorId && kept.deviceId == gpu.deviceId &&
                            kept.vramBytes == gpu.vramBytes && kept.name == gpu.name);
        }
        if (!seen) out.push_back(gpu);
    }
    return out;
}

// The GPU that the game will use: the one with the most video memory, as the game picks
// the first high-performance adapter and that is it on nearly every PC. Basic Render and
// other software adapters do not count. -1 if there is none.
inline int MainGpu(const std::vector<Gpu>& gpus) {
    int best = -1;
    for (size_t i = 0; i < gpus.size(); ++i) {
        if (VendorFromId(gpus[i].vendorId) == Vendor::Microsoft) continue;
        if (best < 0 || gpus[i].vramBytes > gpus[static_cast<size_t>(best)].vramBytes) {
            best = static_cast<int>(i);
        }
    }
    return best;
}

inline std::wstring GpuLine(const Gpu& gpu) {
    const Vendor vendor = VendorFromId(gpu.vendorId);
    wchar_t text[256];
    std::swprintf(text, 256, L"%ls (%ls, %04X:%04X), %llu MB", gpu.name.c_str(), VendorName(vendor),
                  gpu.vendorId, gpu.deviceId,
                  static_cast<unsigned long long>(gpu.vramBytes / (1024 * 1024)));
    std::wstring line = text;
    if (gpu.haveDriver) {
        line += L", driver " + DriverText(gpu.driver);
        if (vendor == Vendor::Nvidia) line += L" (" + NvidiaVersion(gpu.driver) + L")";
    }
    return line;
}

// --- Programs that are known to clash ------------------------------------------------------

enum class Clash {
    Close,  // hooks the game's Present: close it before playing
    Maybe,  // draws an overlay in games: close it if the game crashes
};

struct Known {
    const wchar_t* exe;   // lower case
    const wchar_t* name;  // for the player
    Clash clash;
};

inline const std::vector<Known>& KnownSoftware() {
    static const std::vector<Known> all = {
        {L"rtss.exe", L"RivaTuner Statistics Server", Clash::Close},
        {L"rtsshooksloader64.exe", L"RivaTuner Statistics Server", Clash::Close},
        {L"msiafterburner.exe", L"MSI Afterburner", Clash::Close},
        {L"precisionx_x64.exe", L"EVGA Precision X1", Clash::Close},
        {L"precisionx1.exe", L"EVGA Precision X1", Clash::Close},
        {L"razercortex.exe", L"Razer Cortex", Clash::Close},
        {L"fpsmonitor.exe", L"FPS Monitor", Clash::Close},
        {L"overwolf.exe", L"Overwolf", Clash::Maybe},
        {L"frameview.exe", L"NVIDIA FrameView", Clash::Maybe},
        {L"capframex.exe", L"CapFrameX", Clash::Maybe},
        {L"medal.exe", L"Medal", Clash::Maybe},
        {L"xsplit.core.exe", L"XSplit", Clash::Maybe},
        {L"playclaw.exe", L"PlayClaw", Clash::Maybe},
        {L"bandicam.exe", L"Bandicam", Clash::Maybe},
        {L"action_x64.exe", L"Mirillis Action!", Clash::Maybe},
        {L"dxtory.exe", L"Dxtory", Clash::Maybe},
    };
    return all;
}

inline std::wstring LowerName(std::wstring s) {
    for (wchar_t& c : s) c = static_cast<wchar_t>(c >= L'A' && c <= L'Z' ? c - L'A' + L'a' : c);
    return s;
}

struct Found {
    std::wstring name;
    Clash clash;
};

// The known programs among the running ones (each name once, in the table's order).
inline std::vector<Found> FindClashes(const std::vector<std::wstring>& running) {
    std::vector<std::wstring> lower;
    lower.reserve(running.size());
    for (const std::wstring& exe : running) lower.push_back(LowerName(exe));
    std::vector<Found> found;
    for (const Known& known : KnownSoftware()) {
        bool there = false;
        for (const std::wstring& exe : lower) there = there || exe == known.exe;
        if (!there) continue;
        bool listed = false;
        for (const Found& f : found) listed = listed || f.name == known.name;
        if (!listed) found.push_back({known.name, known.clash});
    }
    return found;
}

inline bool MustClose(const std::vector<Found>& found) {
    for (const Found& f : found) {
        if (f.clash == Clash::Close) return true;
    }
    return false;
}

// "close RivaTuner Statistics Server and MSI Afterburner before playing", or empty.
inline std::wstring CloseWarning(const std::vector<Found>& found) {
    std::vector<std::wstring> names;
    for (const Found& f : found) {
        if (f.clash == Clash::Close) names.push_back(f.name);
    }
    if (names.empty()) return {};
    std::wstring list;
    for (size_t i = 0; i < names.size(); ++i) {
        if (i) list += i + 1 == names.size() ? L" and " : L", ";
        list += names[i];
    }
    return L"Close " + list + L" before playing: " + (names.size() > 1 ? L"they hook" : L"it hooks") +
           L" the game's picture as the mod does, and can crash the game at start.";
}

// --- Windows ---------------------------------------------------------------------------------

inline std::wstring WindowsLine(uint32_t major, uint32_t minor, uint32_t build, uint32_t ubr,
                                const std::wstring& displayVersion) {
    const wchar_t* name = (major == 10 && build >= 22000) ? L"Windows 11" : L"Windows 10";
    if (major != 10) name = L"Windows";
    wchar_t text[128];
    std::swprintf(text, 128, L"%ls %ls(build %u.%u, %u.%u)", name,
                  displayVersion.empty() ? L"" : (displayVersion + L" ").c_str(), build, ubr, major,
                  minor);
    return text;
}

}  // namespace tsv::sysinfo
