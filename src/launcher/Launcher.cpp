// TsushimaVR.exe: the launcher. It finds the game, shows whether everything the mod needs
// is there (with a way to fix each thing that is not), offers preset cards, changes the mod's settings (the files in the game folder), the headset's
// OpenXR runtime, VR or flat, and the game's own graphics settings for each, and then
// starts the game through Steam. It can also run the uninstall script.
//
// What it decides is in LauncherCore.h, which launcher_selftest checks.

#include <windows.h>
#include <bcrypt.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <dxgi1_4.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <tlhelp32.h>
#include <uxtheme.h>
#include <objidl.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

// GDI+ for the Controls page's clips. Its headers use min and max, which NOMINMAX takes away.
namespace Gdiplus {
using std::max;
using std::min;
}  // namespace Gdiplus
#include <gdiplus.h>
#include <knownfolders.h>
#include <shlobj.h>

#include "core/ModSwitches.h"
#include "core/LaunchProgress.h"
#include "core/RunOverride.h"
#include "core/ShippedDefaults.h"
#include "game/VrMainMenu.h"
#include "xr/InputPath.h"
#include "launcher/Installer.h"
#include "launcher/ControlArt.h"
#include "launcher/ControlClips.h"
#include "launcher/ControlsTable.h"
#include "launcher/LauncherArt.h"
#include "launcher/InstallerWin.h"
#include "launcher/LauncherCore.h"
#include "launcher/PreGameCalibration.h"
#include "launcher/HeadsetPresets.h"
#include "launcher/Preflight.h"
#include "launcher/SystemInfo.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "msimg32.lib")  // AlphaBlend: the ink look's pictures and strokes
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

int WriteTested(const std::wstring& folder);  // below the window code

namespace {

using namespace tsv::launcher;
namespace controlart = tsv::controlart;
namespace controlleroverlay = tsv::controlleroverlay;
namespace clips = tsv::clips;
namespace controls = tsv::controls;
namespace syncstereo = tsv::syncstereo;
namespace modswitch = tsv::modswitch;
namespace modsave = tsv::modsave;
namespace progress = tsv::progress;
namespace sysinfo = tsv::sysinfo;
namespace runoverride = tsv::runoverride;
namespace shipped = tsv::shipped;
namespace preflight = tsv::preflight;
namespace installer = tsv::installer;

constexpr const wchar_t* kGameGraphicsKey =
    L"Software\\Sucker Punch Productions\\Ghost of Tsushima DIRECTOR'S CUT\\Graphics";

// The game's, or for tests another (TSUSHIMAVR_TEST_GRAPHICS_KEY, under HKCU), so that the
// player's own settings are not changed by a test.
std::wstring GraphicsKey() {
    wchar_t other[512]{};
    const DWORD size = GetEnvironmentVariableW(L"TSUSHIMAVR_TEST_GRAPHICS_KEY", other, 512);
    return size > 0 && size < 512 ? std::wstring(other) : std::wstring(kGameGraphicsKey);
}
constexpr const wchar_t* kStateFile = L"tsushimavr_launcher.ini";
constexpr const wchar_t* kUninstallScript = L"TsushimaVR-uninstall.ps1";
constexpr const wchar_t* kUninstallBat = L"TsushimaVR-uninstall.bat";
constexpr UINT kHashed = WM_APP + 1;
constexpr UINT kUpdateChecked = WM_APP + 2;   // lParam: a new installer::CheckResult
constexpr UINT kInstallProgress = WM_APP + 3; // wParam: bytes so far, lParam: the total (0 unknown)
constexpr UINT kInstallDone = WM_APP + 4;     // lParam: a new InstallOutcome
constexpr UINT_PTR kSkipTimer = 1;            // Skip launcher's countdown, once a second
constexpr UINT_PTR kStereoTimer = 3;          // once, after the window shows: OfferStereoOff

enum : int {
    kIdPlay = 100,
    kIdSave,
    kIdUninstall,
    kIdBrowse,
    kIdRecheck,
    kIdOpenLog,
    kIdOpenFolder,
    kIdGuide,
    kIdCopyReport,
    kIdHeadset,
    kIdProfileVr,
    kIdProfileFlat,
    kIdOwn,
    kIdDisplay,
    kIdResolution,
    kIdUpscaler,
    kIdUpscale,
    kIdAa,
    kIdQuality,
    kIdVsync,
    kIdFrameGen,
    kIdLens,
    kIdHeadsetTable,  // Graphics: the experimental Headset (HeadsetPresets.h, writes resolution.txt)
    kIdResolutionScale,  // Graphics: the experimental Scale, 50% to 200% (HeadsetPresets.h)
    kIdRestore,
    kIdCalibrate,
    kIdGetViGEmBus,
    kIdOpenXrHelp,
    kIdSettings,      // home: open Settings
    kIdBack,          // Settings: back to the home screen (saves, as Play does)
    kIdHomeFix,       // home: the one fix under the status line
    kIdBanner,        // home: Install / Update
    kIdCheckUpdates,  // Help and logs
    kIdSkipHome,      // home: Skip launcher
    kIdSkipSettings,  // Settings' bottom bar: the same
    kIdCancelSkip,    // home: stop the countdown and open the launcher
    kIdAutoUpdate,    // home: Auto update
    kIdSafeStart,     // home, in safe mode (--safe): play once with the extras off
    kIdPlayFlat,      // home, in safe mode: play flat
    kIdControls,      // home: open the Controls page
    kIdGotIt,         // Controls, the first view only: home
    kIdDontShow,      // Controls, the first view only: Don't show again (controls_seen)
    kIdSystemDetails, // System: show or hide the three cards (the summary by default)
    kIdSaveChoice,    // home: Your save (save.txt, docs/MOD-SAVE.md), read only
    kIdOpenSaves,     // home: open the save folder in use
    kIdDeveloper,     // Help: Developer (the Mod page's read-only list), in tsushimavr_launcher.ini
    kIdSwitchList,    // Mod: the list of the mod's switch files
    kIdOpenSwitch,    // Mod: open the picked file in Notepad
    kIdThumbRest,     // Controls: the Thumb rest pick (thumb_rest.txt, a player's pick)
    kIdThumbWarn,     // home: "Check Thumb Rest Settings" under Play (LauncherCore.h ThumbRestWarning)
    kIdNativeStereo,  // Graphics: the experimental Native stereo pick (native_stereo.txt, a player's pick)
    kIdVrAa,          // Graphics, VR: the VR upscaling pick (vr_aa.txt, a player's pick; 2026-12-14)
    kIdBloodPick,     // home, under Play for the beta: the Blood pick (blood.txt, a player's pick; 2026-12-18)
    kIdNavBase = 300,     // the side bar's pages
    kIdCardBase = 320,    // the preset cards
    kIdContextBase = 400, // the Controls page's tabs (controls::Context)
};

// --- Text and files ------------------------------------------------------------------

std::string Utf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, out.data(), size, nullptr, nullptr);
    out.resize(static_cast<size_t>(size) - 1);
    return out;
}

std::wstring Wide(const std::string& text) {
    if (text.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    std::wstring out(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, out.data(), size);
    out.resize(static_cast<size_t>(size) - 1);
    return out;
}

bool Exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::string ReadText(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    return file ? std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>())
                : std::string{};
}

// vr_input.txt asks for the legacy virtual pad (`vigem`, xr/InputPath.h). Read only.
bool VigemAsked(const std::wstring& game) {
    return tsv::inputpath::VigemAsked(ReadText(game + L"vr_input.txt"));
}

// Writes a file. Never one of the mod's switch files (LauncherCore.h LauncherMayWrite, the
// owner 2026-12-10: "the launcher should not have any access to any of the mod settings"):
// such a write is refused, logged, and false.
void RefusedWrite(const std::wstring& path);  // logs it, below
bool WriteText(const std::wstring& path, const std::string& text) {
    if (!LauncherMayWrite(path)) {
        RefusedWrite(path);
        return false;
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << text;
    return static_cast<bool>(file);
}

// Removes a file (true if it is gone). Never one of the mod's switch files, as WriteText.
bool Remove(const std::wstring& path) {
    if (!LauncherMayWrite(path)) {
        RefusedWrite(path);
        return false;
    }
    return !Exists(path) || DeleteFileW(path.c_str()) != 0;
}

std::wstring ExeDir() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring dir = path;
    dir.resize(dir.find_last_of(L"\\/") + 1);
    return dir;
}

std::wstring WithSlash(std::wstring dir) {
    if (!dir.empty() && dir.back() != L'\\' && dir.back() != L'/') dir += L'\\';
    return dir;
}

// --- Finding things --------------------------------------------------------------------

// TsushimaVR.exe --game <folder>: that folder instead of the search (for tests with a fake
// game folder; GhostOfTsushima.exe must be in it).
std::wstring g_gameOverride;

std::wstring FindGame() {
    if (!g_gameOverride.empty()) return Exists(g_gameOverride + kGameExe) ? g_gameOverride : std::wstring{};
    const std::wstring here = ExeDir();
    if (Exists(here + kGameExe)) return here;
    wchar_t steam[MAX_PATH]{};
    DWORD size = sizeof(steam);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ,
                     nullptr, steam, &size) != ERROR_SUCCESS) {
        return {};
    }
    std::wstring root = steam;
    std::replace(root.begin(), root.end(), L'/', L'\\');
    std::vector<std::wstring> libraries = {WithSlash(root)};
    for (const std::string& path :
         VdfValues(ReadText(WithSlash(root) + L"steamapps\\libraryfolders.vdf"), "path")) {
        libraries.push_back(WithSlash(Wide(path)));
    }
    for (const std::wstring& library : libraries) {
        const std::string manifest = ReadText(library + L"steamapps\\appmanifest_" + kAppId + L".acf");
        for (const std::string& dir : VdfValues(manifest, "installdir")) {
            const std::wstring game = library + L"steamapps\\common\\" + Wide(dir) + L"\\";
            if (Exists(game + kGameExe)) return game;
        }
    }
    return {};
}

bool GameRunning() {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W entry{sizeof(entry)};
    bool found = false;
    for (BOOL more = Process32FirstW(snapshot, &entry); more && !found;
         more = Process32NextW(snapshot, &entry)) {
        found = _wcsicmp(entry.szExeFile, kGameExe) == 0;
    }
    CloseHandle(snapshot);
    return found;
}

// The game's own crash-report video helper (crs-video.exe, started by the game beside itself and
// watching its process) sometimes outlives the game: then Steam still counts the game as running
// and refuses Play ("already running"; the owner, 2026-12-16 12:46 and 13:26). With the game gone,
// such a helper is stale: closed before Play. Returns how many were closed.
int CloseStaleCrashVideo() {
    if (GameRunning()) return 0;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W entry{sizeof(entry)};
    int closed = 0;
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
        if (_wcsicmp(entry.szExeFile, L"crs-video.exe") != 0) continue;
        HANDLE process = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, entry.th32ProcessID);
        if (!process) continue;
        if (TerminateProcess(process, 0)) {
            WaitForSingleObject(process, 2000);
            ++closed;
        }
        CloseHandle(process);
    }
    CloseHandle(snapshot);
    return closed;
}

std::string Sha256(const std::wstring& path) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE) return {};
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::string hex;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
        BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) == 0) {
        std::vector<unsigned char> buffer(1 << 20);
        DWORD read = 0;
        bool ok = true;
        while (ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr) && read) {
            ok = ok && BCryptHashData(hash, buffer.data(), read, 0) == 0;
        }
        unsigned char digest[32];
        if (ok && BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0) {
            char text[65];
            for (int i = 0; i < 32; ++i) std::snprintf(text + i * 2, 3, "%02x", digest[i]);
            hex = text;
        }
    }
    if (hash) BCryptDestroyHash(hash);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    CloseHandle(file);
    return hex;
}

std::wstring ProductName(const std::wstring& path) {
    DWORD handle = 0;
    const DWORD size = GetFileVersionInfoSizeW(path.c_str(), &handle);
    if (!size) return {};
    std::vector<unsigned char> data(size);
    if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data())) return {};
    struct Translation { WORD language, codepage; } *translations = nullptr;
    UINT length = 0;
    if (!VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation",
                        reinterpret_cast<void**>(&translations), &length) || length < sizeof(Translation)) {
        return {};
    }
    wchar_t query[64];
    std::swprintf(query, 64, L"\\StringFileInfo\\%04x%04x\\ProductName", translations[0].language,
                  translations[0].codepage);
    wchar_t* name = nullptr;
    return VerQueryValueW(data.data(), query, reinterpret_cast<void**>(&name), &length) && name
               ? std::wstring(name)
               : std::wstring{};
}

// The file name of an ASI loader in the game folder, or empty.
std::wstring AsiLoader(const std::wstring& game) {
    for (const wchar_t* name : {L"d3d12.dll", L"dinput8.dll", L"winmm.dll", L"version.dll",
                                L"dsound.dll", L"dxgi.dll"}) {
        const std::wstring product = Lower(ProductName(game + name));
        if (product.find(L"asi") != std::wstring::npos && product.find(L"loader") != std::wstring::npos) {
            return name;
        }
    }
    return {};
}

bool ServiceInstalled(const wchar_t* name) {
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!manager) return false;
    SC_HANDLE service = OpenServiceW(manager, name, SERVICE_QUERY_STATUS);
    if (service) CloseServiceHandle(service);
    CloseServiceHandle(manager);
    return service != nullptr;
}

bool VcRuntimeInstalled() {
    wchar_t system[MAX_PATH]{};
    GetSystemDirectoryW(system, MAX_PATH);
    const std::wstring dir = WithSlash(system);
    return Exists(dir + L"vcruntime140.dll") && Exists(dir + L"msvcp140.dll") &&
           Exists(dir + L"vcruntime140_1.dll");
}

struct Runtimes {
    std::wstring active;              // Windows' choice
    std::vector<std::wstring> paths;  // every one that is installed
};

Runtimes FindRuntimes() {
    Runtimes found;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Khronos\\OpenXR\\1", 0, KEY_READ, &key) == ERROR_SUCCESS) {
        wchar_t path[MAX_PATH * 2]{};
        DWORD size = sizeof(path);
        if (RegGetValueW(key, nullptr, L"ActiveRuntime", RRF_RT_REG_SZ, nullptr, path, &size) == ERROR_SUCCESS) {
            found.active = path;
        }
        HKEY available = nullptr;
        if (RegOpenKeyExW(key, L"AvailableRuntimes", 0, KEY_READ, &available) == ERROR_SUCCESS) {
            for (DWORD i = 0;; ++i) {
                wchar_t name[MAX_PATH * 2];
                DWORD nameSize = MAX_PATH * 2, type = 0, value = 0, valueSize = sizeof(value);
                if (RegEnumValueW(available, i, name, &nameSize, nullptr, &type,
                                  reinterpret_cast<BYTE*>(&value), &valueSize) != ERROR_SUCCESS) {
                    break;
                }
                if (type == REG_DWORD && value == 0 && Exists(name)) found.paths.push_back(name);
            }
            RegCloseKey(available);
        }
        RegCloseKey(key);
    }
    if (!found.active.empty() &&
        std::find(found.paths.begin(), found.paths.end(), found.active) == found.paths.end()) {
        found.paths.insert(found.paths.begin(), found.active);
    }
    return found;
}

// From main's launcher (2026-12-03 port): services, the folder, this PC, the last start, safe mode.

bool ServiceRunning(const wchar_t* name) {
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!manager) return false;
    SC_HANDLE service = OpenServiceW(manager, name, SERVICE_QUERY_STATUS);
    SERVICE_STATUS status{};
    const bool running = service && QueryServiceStatus(service, &status) && status.dwCurrentState == SERVICE_RUNNING;
    if (service) CloseServiceHandle(service);
    CloseServiceHandle(manager);
    return running;
}

// Whether the launcher and the mod can write in the game folder (settings, logs). The test
// file is deleted when its handle closes.
bool FolderWritable(const std::wstring& game) {
    HANDLE file = CreateFileW((game + L"tsushimavr_write_test.tmp").c_str(), GENERIC_WRITE, 0, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    CloseHandle(file);
    return true;
}

// --- This PC ---------------------------------------------------------------------------

struct System {
    std::vector<sysinfo::Gpu> gpus;
    int main = -1;
    std::wstring windows;
    std::vector<sysinfo::Found> clashes;
    std::vector<std::wstring> proxies;  // other DLLs in the game folder that hook D3D

    bool Nvidia() const {
        return main >= 0 &&
               sysinfo::VendorFromId(gpus[static_cast<size_t>(main)].vendorId) == sysinfo::Vendor::Nvidia;
    }

    // The main GPU for the VR anti-aliasing's choice (LauncherCore.h ChooseVrAa).
    GpuKind Kind() const {
        if (main < 0) return GpuKind::Other;
        const sysinfo::Gpu& gpu = gpus[static_cast<size_t>(main)];
        return GpuKindOf(gpu.vendorId, gpu.name);
    }
};

std::vector<sysinfo::Gpu> FindGpus() {
    std::vector<sysinfo::Gpu> gpus;
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) || !factory) return gpus;
    IDXGIAdapter1* adapter = nullptr;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        if (SUCCEEDED(adapter->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
            sysinfo::Gpu gpu;
            gpu.name = desc.Description;
            gpu.vendorId = desc.VendorId;
            gpu.deviceId = desc.DeviceId;
            gpu.vramBytes = desc.DedicatedVideoMemory;
            // The user-mode driver's version: asking for IDXGIDevice is the documented way.
            LARGE_INTEGER umd{};
            if (SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &umd))) {
                gpu.driver = sysinfo::DriverVersionFrom(static_cast<uint64_t>(umd.QuadPart));
                gpu.haveDriver = true;
            }
            gpus.push_back(gpu);
        }
        adapter->Release();
    }
    factory->Release();
    return gpus;
}

std::wstring FindWindowsVersion() {
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW version{sizeof(version)};
    if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
        if (auto get = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"))) {
            get(&version);
        }
    }
    constexpr const wchar_t* kKey = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    DWORD ubr = 0, size = sizeof(ubr);
    RegGetValueW(HKEY_LOCAL_MACHINE, kKey, L"UBR", RRF_RT_REG_DWORD, nullptr, &ubr, &size);
    wchar_t display[64]{};
    size = sizeof(display);
    RegGetValueW(HKEY_LOCAL_MACHINE, kKey, L"DisplayVersion", RRF_RT_REG_SZ, nullptr, display, &size);
    return sysinfo::WindowsLine(version.dwMajorVersion, version.dwMinorVersion, version.dwBuildNumber, ubr,
                                display);
}

std::vector<std::wstring> RunningPrograms() {
    std::vector<std::wstring> names;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return names;
    PROCESSENTRY32W entry{sizeof(entry)};
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
        names.push_back(entry.szExeFile);
    }
    CloseHandle(snapshot);
    return names;
}

// ReShade, Special K and the like as the game's dxgi.dll or d3d12.dll: they hook what the
// mod hooks. The ASI loader is not one of them.
std::vector<std::wstring> FindProxies(const std::wstring& game) {
    std::vector<std::wstring> found;
    if (game.empty()) return found;
    for (const wchar_t* name : {L"dxgi.dll", L"d3d12.dll", L"d3d11.dll", L"ReShade64.dll"}) {
        if (!Exists(game + name)) continue;
        const std::wstring product = ProductName(game + name);
        const std::wstring lower = Lower(product);
        if (lower.find(L"asi") != std::wstring::npos && lower.find(L"loader") != std::wstring::npos) continue;
        found.push_back(std::wstring(name) + (product.empty() ? L"" : L" (" + product + L")"));
    }
    return found;
}

System FindSystem(const std::wstring& game) {
    System s;
    s.gpus = sysinfo::Distinct(FindGpus());
    s.main = sysinfo::MainGpu(s.gpus);
    s.windows = FindWindowsVersion();
    s.clashes = sysinfo::FindClashes(RunningPrograms());
    s.proxies = FindProxies(game);
    return s;
}

// --- The last start, and safe mode ----------------------------------------------------

progress::Progress LastStart(const std::wstring& game, bool* found) {
    *found = false;
    if (game.empty()) return {};
    return progress::Parse(ReadText(game + progress::kProgressFile), found);
}

// Removes safe_mode.txt when the launcher opens (not while the game runs). A launcher before
// 2026-12-10 set the switches aside as <name>.off for the start: those are put back here, the
// player's own files as they were (the one rename of a mod file left, for those folders only).
void EndSafeMode(const std::wstring& game) {
    const std::wstring marker = game + progress::kSafeModeFile;
    if (game.empty() || !Exists(marker) || GameRunning()) return;
    Remove(game + runoverride::kRunFile);  // a safe start that never reached the mod
    for (const std::wstring& file : SafeModeList(ReadText(marker))) {
        const std::wstring path = game + file;
        if (!Exists(path) && Exists(path + L".off")) MoveFileExW((path + L".off").c_str(), path.c_str(), 0);
    }
    DeleteFileW(marker.c_str());
}

// For one start: every extra switch off for this run only, in launcher_run.txt (the mod reads
// it through core/SwitchFiles.h and takes it away), and safe_mode.txt as the marker. The
// switch files themselves are never touched (2026-12-10).
bool BeginSafeMode(const std::wstring& game) {
    std::vector<runoverride::Line> lines;
    for (const std::wstring& file : SafeModeAside()) {
        std::string name;
        for (const wchar_t c : file) name += static_cast<char>(c);  // the names are ASCII
        lines.push_back({name, runoverride::Say::Off});
    }
    return WriteText(game + runoverride::kRunFile, runoverride::Text(lines)) &&
           WriteText(game + progress::kSafeModeFile, SafeModeText({}));
}


// --- The launcher's own file -----------------------------------------------------------

struct State {
    std::wstring game;
    bool flat = false;
    std::wstring runtime;  // empty: Windows' active one
    Profile vr = VrProfile();
    Profile flatProfile = FlatProfile();
    std::vector<std::pair<std::wstring, uint32_t>> originals;  // the game's, before any change
    // What the last Play left in the game's registry, and its pick (LauncherCore.h PlanGraphics):
    // a value the player changes in the game after that is kept while the pick stays the same.
    std::vector<std::pair<std::wstring, uint32_t>> written;
    std::wstring writtenProfile;
    bool advanced = false;
    bool skipLauncher = false;  // Skip launcher: play after a 3 s countdown (LauncherCore.h DecideSkip)
    std::wstring updateSeen;    // the last release the launcher showed (an update is shown once)
    bool controlsSeen = false;  // Don't show again was ticked on the Controls page (ControlsTable.h ShowOnStart)
    bool autoUpdate = false;    // Auto update: install a newer release by itself (Installer.h DecideAuto)
    int savesWarned = 0;        // the save-breaking warning shown and accepted (kSavesWarning)
    bool developer = false;     // Developer (Help): the Mod page's read-only list of the mod's switch files
    // The `known=` line of a launcher before 2026-12-10 (the settings it offered), kept as it was:
    // the mod's ShippedDefaults.h reads it so that a default the player removed stays removed.
    std::string knownLine;
};

// The owner (2026-12-05): from 0.2 on the mod changes the game's progress and keeps its own save,
// so saves can break. Shown once before a VR Play; raise it to show it again after a bigger change.
constexpr int kSavesWarning = 1;

void LoadState(State* s) {
    s->flat = Exists(s->game + modswitch::kFlatFile);
    s->runtime = Wide(modswitch::RuntimePath(ReadText(s->game + modswitch::kRuntimeFile)));
    s->originals.clear();
    s->written.clear();
    s->writtenProfile.clear();
    s->knownLine.clear();
    std::string text = ReadText(s->game + kStateFile);
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (installer::AutoUpdateFromLine(line, &s->autoUpdate)) continue;
        const size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        const std::string key = line.substr(0, equals);
        const std::wstring value = Wide(line.substr(equals + 1));
        if (key == "vr_profile") s->vr = ProfileFrom(value, VrProfile());
        else if (key == "flat_profile") s->flatProfile = ProfileFrom(value, FlatProfile());
        else if (key == "advanced") s->advanced = value == L"1";
        else if (key == "skip_launcher") s->skipLauncher = value == L"1";
        else if (key == "saves_warning") s->savesWarned = _wtoi(value.c_str());
        else if (key == "developer") s->developer = value == L"1";
        else if (key == "known") s->knownLine = line + "\n";
        else if (key == "update_seen") s->updateSeen = value;
        else if (key == controls::kSeenKey) s->controlsSeen = controls::SeenFromLine(line.c_str());
        else if (key.rfind("original.", 0) == 0) {
            s->originals.push_back({Wide(key.substr(9)), static_cast<uint32_t>(_wtoi64(value.c_str()))});
        } else if (key == "written_profile") {
            s->writtenProfile = value;
        } else if (key.rfind("written.", 0) == 0) {
            s->written.push_back({Wide(key.substr(8)), static_cast<uint32_t>(_wtoi64(value.c_str()))});
        }
    }
}

bool SaveState(const State& s) {
    std::string text = "# TsushimaVR launcher. The uninstall script uses the original.* values.\n";
    text += "vr_profile=" + Utf8(ProfileText(s.vr)) + "\n";
    text += "flat_profile=" + Utf8(ProfileText(s.flatProfile)) + "\n";
    text += std::string("advanced=") + (s.advanced ? "1" : "0") + "\n";
    text += std::string("skip_launcher=") + (s.skipLauncher ? "1" : "0") + "\n";
    if (s.savesWarned > 0) text += "saves_warning=" + std::to_string(s.savesWarned) + "\n";
    text += installer::AutoUpdateLine(s.autoUpdate);
    if (!s.updateSeen.empty()) text += "update_seen=" + Utf8(s.updateSeen) + "\n";
    text += controls::SeenLine(s.controlsSeen);
    if (s.developer) text += "developer=1\n";
    text += s.knownLine;
    for (const auto& [name, value] : s.originals) {
        text += "original." + Utf8(name) + "=" + std::to_string(value) + "\n";
    }
    if (!s.writtenProfile.empty()) text += "written_profile=" + Utf8(s.writtenProfile) + "\n";
    for (const auto& [name, value] : s.written) {
        text += "written." + Utf8(name) + "=" + std::to_string(value) + "\n";
    }
    return WriteText(s.game + kStateFile, text);
}

// --- The game's graphics settings -----------------------------------------------------

// Writes a profile, after keeping the player's own values the first time. False, with
// `error` set, if nothing could be written.
System g_system;  // this PC: its GPUs, clashing programs, other D3D hooks in the game folder

// launcher_dev.txt next to the launcher: the Mod page (the read-only list of the mod's switch
// files) is shown, as with the Developer box on Help. Without either (players), it is not
// (the owner, 2026-12-03: "I don't want users to access mod settings right now"). LauncherCore.h PageShown.
bool DevLauncher() {
    return Exists(ExeDir() + L"launcher_dev.txt");
}

// No first-start settings and no new defaults from the launcher (2026-12-10): the mod writes
// its own shipped defaults, once each (core/ShippedDefaults.h).

extern installer::FileLog* g_log;  // below

// The per-eye upscalers the last game run said failed (LauncherCore.h PerEyeFailedInLog), read
// from tsushimavr.log once each time it changes (it can be tens of MB).
PerEyeFailures LastRunFailures(const std::wstring& game) {
    static std::wstring cachedFor;
    static FILETIME cachedStamp{};
    static PerEyeFailures cached;
    if (game.empty()) return {};
    const std::wstring path = game + L"tsushimavr.log";
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return {};
    if (cachedFor == path && CompareFileTime(&cachedStamp, &data.ftLastWriteTime) == 0) return cached;
    cachedFor = path;
    cachedStamp = data.ftLastWriteTime;
    cached = PerEyeFailedInLog(ReadText(path));
    if (g_log && (cached.xess || cached.dlss)) {
        g_log->Line(std::string("vr upscaling: the last run's log says per eye failed for") + (cached.xess ? " XeSS" : "") +
                    (cached.dlss ? " DLSS" : "") + ": Automatic uses FSR per eye for it");
    }
    return cached;
}

// The automatic VR anti-aliasing's per-eye upscaler for the VR upscaling pick `forced` (Automatic:
// by the card, ChooseVrAa), for upscale.txt (NativeUpscaleText).
PerEyeKind PerEyeKindFor(VrAa forced, const std::wstring& game) {
    if (forced != VrAa::Keep) return PerEyeKindOf(forced);
    return PerEyeKindOf(ChooseVrAa(true, false, g_system.Kind(), false, VrAa::Keep, false, LastRunFailures(game)).aa);
}

// upscale.txt for native stereo (LauncherCore.h NativeUpscaleText): the chosen upscaler per eye
// (FSR, XeSS or DLSS) with it, back to the shipped sharpening without it. One line in the
// launcher's log.
void SyncNativeUpscale(const std::wstring& game, bool native, PerEyeKind kind) {
    if (game.empty()) return;
    const std::wstring path = game + L"upscale.txt";
    const std::string current = Exists(path) ? ReadText(path) : std::string();
    const std::string text = NativeUpscaleText(native, kind, current);
    if (text.empty()) return;
    const bool ok = WriteText(path, text);
    if (g_log) {
        std::string line = text;
        while (!line.empty() && line.back() == '\n') line.pop_back();
        g_log->Line(std::string("upscale.txt for native stereo ") + (native ? "on" : "off") + ": " + line +
                    (ok ? "" : " (not written)"));
    }
}

// `force`: the pick wins over what was changed in the game (the Default button). Every value,
// what it is and where it came from, goes in the launcher's log (LauncherCore.h PlanGraphics).
bool ApplyGraphics(State* s, bool flat, bool nvidia, std::wstring* error, bool force = false) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, GraphicsKey().c_str(), 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &key) !=
        ERROR_SUCCESS) {
        *error = L"The game's settings were not found. Start the game once first.";
        if (g_log) g_log->Line("graphics: the game's settings key was not found: nothing written");
        return false;
    }
    const auto read = [&](const wchar_t* name, uint32_t* value) {
        DWORD size = sizeof(*value);
        return RegGetValueW(key, nullptr, name, RRF_RT_REG_DWORD, nullptr, value, &size) == ERROR_SUCCESS;
    };
    if (s->originals.empty()) {
        for (const wchar_t* name : GraphicsKeys()) {
            uint32_t value = 0;
            if (read(name, &value)) s->originals.push_back({name, value});
        }
        if (!SaveState(*s)) {
            RegCloseKey(key);
            *error = L"Could not write " + std::wstring(kStateFile) + L" in the game folder.";
            return false;
        }
    }
    const Profile& profile = flat ? s->flatProfile : s->vr;
    // The VR anti-aliasing (LauncherCore.h ChooseVrAa): with native stereo the game's FSR native
    // AA, each eye its own FSR history (2026-12-14); SMAA with alternating eyes (the game keeps
    // one history for both), the profile's own in mono, vr_aa.txt over all.
    const bool nativeOn = !flat && NativeStereoOn(ReadText(s->game + L"native_stereo.txt"));
    const VrAa vrAa =
        flat ? VrAa::Keep
             : ChooseVrAa(nativeOn, Exists(s->game + L"stereo_on.txt"), g_system.Kind(),
                          HighPixels(ReadText(s->game + L"resolution.txt"), profile.height),
                          ParseVrAa(ReadText(s->game + L"vr_aa.txt")),
                          UpscalePerEye(ReadText(s->game + L"upscale.txt")), LastRunFailures(s->game))
                   .aa;
    if (nativeOn) SyncNativeUpscale(s->game, true, PerEyeKindOf(vrAa));
    // game-fg: the game's frame generation in VR only where the mod runs it per eye.
    // Not offered for v0.3.3 (owner, 2026-12-14: "don't offer Frame Gen"; the made frames don't reach
    // the headset above its rate yet): the game's FrameGen stays off in VR.
    const bool gameFgPerEye = FsrFrameGenAvailable(nativeOn, vrAa);  // VR: the game's own menu picks frame generation (owner, 2026-12-15)
    GraphicsInputs in;
    in.flat = flat;
    in.nvidia = nvidia;
    in.vrAa = vrAa;
    in.force = force;
    in.profile = profile;
    in.gameFgPerEye = gameFgPerEye;
    if (!profile.own) {
        // The window inside the monitor's work area: Windows would clamp a bigger one. The
        // headset's size is resolution.txt's, not the window's (HeadsetResolutionGame.cpp).
        RECT work{};
        RECT frame{0, 0, 0, 0};
        if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0) &&
            AdjustWindowRectEx(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0)) {
            const auto [w, h] = WindowFit(profile.width, profile.height, static_cast<uint32_t>(work.right - work.left),
                                          static_cast<uint32_t>(work.bottom - work.top),
                                          static_cast<uint32_t>(frame.right - frame.left),
                                          static_cast<uint32_t>(frame.bottom - frame.top));
            in.profile.width = w;
            in.profile.height = h;
        }
    }
    for (const wchar_t* name : GraphicsKeys()) {
        uint32_t value = 0;
        if (read(name, &value)) in.current.push_back({name, value});
    }
    const auto known = [](const std::vector<std::pair<std::wstring, uint32_t>>& list) {
        Values values;
        for (const auto& [name, value] : list) {
            if (const wchar_t* k = GraphicsKeyOf(name)) values.push_back({k, value});
        }
        return values;
    };
    in.originals = known(s->originals);
    in.lastWritten = known(s->written);
    in.lastProfile = s->writtenProfile;
    // The signature is the pick as the player made it (not the window fitted to this monitor).
    const std::wstring signature = GraphicsSignature(profile, flat);
    in.pick = signature;
    const bool samePick = !force && !s->written.empty() && s->writtenProfile == signature;
    const std::vector<PlannedValue> plan = PlanGraphics(in);
    // VR with no resolution.txt: Auto, the headset's own eye size (HeadsetPresets.h).
    if (!flat && !s->game.empty() && !Exists(s->game + L"resolution.txt")) {
        WriteText(s->game + L"resolution.txt", headsetpick::FileText(headsetpick::Pick{}));
    }
    int written = 0, failed = 0, kept = 0;
    for (const PlannedValue& p : plan) {
        if (p.source == GraphicsSource::SetInGame) ++kept;
        if (!p.Write()) continue;
        const DWORD value = p.value;
        if (RegSetValueExW(key, p.key, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value)) ==
            ERROR_SUCCESS) {
            ++written;
        } else {
            ++failed;
        }
    }
    RegCloseKey(key);
    if (g_log) {
        static const char* const kQualityNames[] = {"Keep", "Very High", "Lighter"};
        g_log->Line("graphics at Play: " + std::string(flat ? "Flat" : "VR") + " profile \"" + Utf8(ProfileText(profile)) +
                    "\" (Quality " + kQualityNames[static_cast<int>(profile.quality)] + ", Keep my graphics " +
                    (profile.own ? "ticked" : "unticked") + ", VR upscaling " + Utf8(VrAaName(vrAa)) + "), " +
                    (force ? "forced" : samePick ? "same pick as the last Play" : "a new pick: it wins everywhere") +
                    ", key HKCU\\" + Utf8(GraphicsKey()) +
                    ": " + std::to_string(written) + " written, " + std::to_string(kept) +
                    " kept as changed in the game, " + std::to_string(failed) + " failed, " +
                    std::to_string(plan.size()) + " planned");
        for (const PlannedValue& p : plan) g_log->Line("graphics: " + PlannedLine(p));
    }
    // What this Play left: the next one keeps what the player changes in the game after it.
    s->written.clear();
    for (const PlannedValue& p : plan) {
        if (p.present) s->written.push_back({p.key, p.value});
    }
    s->writtenProfile = signature;
    SaveState(*s);
    return true;
}

// --- The window ------------------------------------------------------------------------
//
// The VR menu's ink look (the owner, 2026-12-18: "updating our launcher with the same art style";
// game/MenuInk.h, launcher/LauncherArt.h): dark warm ink pages, light ink, a vermilion accent, a gold
// brush rule; each page a seal, a title in spaced serif capitals and a painting; each button an ink
// stroke (lacquer red, lit vermilion with a gold line) with its icon and one word. Controls are the
// system's, drawn by the launcher through custom draw, so that keyboard use and screen readers still
// work (docs/LAUNCHER-DESIGN.md).

namespace color {
constexpr COLORREF kInk = RGB(24, 16, 14);        // the pages (MenuInk.h kInkTop..kInkBottom)
constexpr COLORREF kSide = RGB(13, 9, 8);         // the side and bottom bars
constexpr COLORREF kField = RGB(40, 28, 24);      // boxes, cards, fields
constexpr COLORREF kFieldHot = RGB(56, 39, 33);
constexpr COLORREF kLine = RGB(84, 62, 52);
constexpr COLORREF kPaper = RGB(244, 236, 220);   // text (bannerart::kPaper)
constexpr COLORREF kDim = RGB(170, 148, 134);
constexpr COLORREF kAccent = RGB(196, 58, 40);    // vermilion (a lit stroke)
constexpr COLORREF kAccentHot = RGB(214, 74, 52);
constexpr COLORREF kGold = RGB(221, 174, 84);     // the brush rule (bannerart::kGold)
constexpr COLORREF kOk = RGB(152, 180, 128);
constexpr COLORREF kNote = RGB(226, 176, 86);
constexpr COLORREF kProblem = RGB(234, 112, 92);
}  // namespace color

// The window, in pixels at 100%.
constexpr int kWidth = 960, kHeight = 640, kSideWidth = 184, kBarHeight = 56;
constexpr int kPageCount = static_cast<int>(Page::Count);
constexpr int kPlayPage = static_cast<int>(Page::Play);
constexpr int kGraphicsPage = static_cast<int>(Page::Graphics);
constexpr int kModPage = static_cast<int>(Page::Mod);
constexpr int kHelpPage = static_cast<int>(Page::Help);
constexpr int kSystemPage = static_cast<int>(Page::System);
constexpr int kControlsPage = static_cast<int>(Page::Controls);
constexpr int kBeforeRows = 6;
// Home: Play, and the row of buttons under its status line.
constexpr int kHomeNoBannerLift = 56;
// The Blood pick's row right under Play (2026-12-18, for the beta): the mode line, the status line
// and the buttons under them sit this much lower.
constexpr int kHomeBloodRow = 34;
constexpr int kHomePlayTop = 232, kHomePlayHeight = 64,
              kHomeButtonsTop = kHomePlayTop + kHomePlayHeight + 92 + kHomeBloodRow;  // the System page's "Before Play" card

HINSTANCE g_instance = nullptr;
HWND g_window = nullptr;
HFONT g_font = nullptr, g_bold = nullptr, g_title = nullptr, g_small = nullptr, g_huge = nullptr;
// The ink look's letters (MenuInk.h: the title's serif, Palatino Linotype): a button's one word, a
// page's title in spaced capitals, the home screen's name, Play.
HFONT g_serif = nullptr, g_serifTitle = nullptr, g_serifName = nullptr, g_serifPlay = nullptr;
HBRUSH g_inkBrush = nullptr, g_sideBrush = nullptr, g_fieldBrush = nullptr;
int g_dpi = 96;
int g_page = 0;
bool g_dev = false;  // launcher_dev.txt: the Mod page is shown (as with Developer ticked)
State g_state;
Runtimes g_runtimes;
Build g_build = Build::Checking;
std::vector<StatusCheck> g_checks;
Preset g_preset = Preset::Recommended;
std::vector<HWND> g_pages, g_nav, g_cards;
std::vector<HWND> g_settingsChrome;  // the side bar and bottom bar of Settings (hidden at home)
// Home: the one status line and its fix, the mode line, the Install/Update banner.
HWND g_homeStatus = nullptr, g_homeFix = nullptr, g_homeRecheck = nullptr, g_modeLine = nullptr;
HWND g_banner = nullptr, g_bannerText = nullptr, g_bannerButton = nullptr, g_versionText = nullptr;
Fix g_homeAction = Fix::None;
HWND g_playButton = nullptr;
HWND g_thumbWarn = nullptr;  // home: "Check Thumb Rest Settings", only on a mismatch
HWND g_bloodPick = nullptr, g_bloodLabel = nullptr;  // the Blood pick (BuildBloodPick), under Play for the beta
int g_homeShift = 0;  // Play and what is under it move up when there is no banner
HWND g_autoUpdate = nullptr;  // home: Auto update (Installer.h DecideAuto)
HWND g_saveChoice = nullptr;  // home: Your save (save.txt)
HWND g_skipHome = nullptr, g_skipSettings = nullptr, g_cancelSkip = nullptr, g_safeStart = nullptr, g_playFlat = nullptr;
int g_countdown = -1;     // Skip launcher: seconds left, or -1 when not counting down
int g_countdownWaits = 0; // seconds waited for the checks after the countdown
StartMode g_startMode;    // --safe or Shift (LauncherCore.h StartModeFrom)
std::wstring g_skipNote;  // why the launcher opened after all (SkipText)

// The update check and the installer (Installer.h). The check runs once a start, in a thread.
struct UpdateInfo {
    installer::UpdateState state = installer::UpdateState::Off;
    installer::CheckResult result;
    installer::Local local;
};
UpdateInfo g_update;
bool g_installing = false;
std::wstring g_installProgress;
bool g_autoRun = false;     // the install running now was started by Auto update
std::string g_autoTried;    // the release Auto update tried in this run (once a release)
std::wstring g_autoNote;    // Auto update's line: why it waits, or why it failed (empty: none)
std::wstring g_updatedNote; // "Updated to <tag>": this start came from a self-update (--updated)
installer::FileLog* g_log = nullptr;

void RefusedWrite(const std::wstring& path) {
    if (g_log) g_log->Line("refused: " + Utf8(path) + " is the mod's switch file; the launcher writes none but the player's picks");
}

// The Mod page and its nav button: with Developer ticked or launcher_dev.txt.
bool DevView() { return g_dev || g_state.developer; }
std::vector<std::pair<uint32_t, uint32_t>> g_resolutions;
std::map<HWND, COLORREF> g_textColors;  // statics that are not in the paper color
bool g_editingFlat = false;  // which profile the Graphics page shows
HWND g_gamePath, g_headset, g_report;
HWND g_developer = nullptr;  // Help: Developer (the Mod page's read-only list)
HWND g_switchList = nullptr, g_switchNote = nullptr;  // the Mod page: the mod's switch files
HWND g_headsetTable = nullptr, g_headsetInfo = nullptr, g_guardNote = nullptr;
HWND g_resolutionScale = nullptr;  // the experimental Scale (HeadsetPresets.h)
HWND g_nativeStereo = nullptr;     // the experimental Native stereo pick (native_stereo.txt)
// The VR profile's rows (the owner, 2026-12-14): the VR upscaling pick (vr_aa.txt) in place of
// the game's Upscaler and Anti-aliasing, which VR's automatic choice is over anyway.
HWND g_vrAa = nullptr, g_vrAaLabel = nullptr;
// The Graphics page's row of boxes (VSync, Frame gen, No lens effects), where ShowProfile moves
// the Frame gen box between Flat's place and VR's.
constexpr int kToggleRowY = 512;
HWND g_upscalerLabel = nullptr, g_upscaleLabel = nullptr, g_aaLabel = nullptr;
HWND g_profileVr, g_profileFlat, g_own, g_display, g_resolution, g_upscaler, g_upscale, g_aa,
    g_quality, g_vsync, g_frameGen, g_lens;

int S(int value) { return MulDiv(value, g_dpi, 96); }

HWND Make(HWND parent, const wchar_t* type, const wchar_t* text, DWORD style, int x, int y, int w,
          int h, int id, HFONT font = nullptr) {
    HWND control = CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h),
                                   parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_instance,
                                   nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font ? font : g_font), TRUE);
    return control;
}

HWND Text(HWND parent, const wchar_t* text, int x, int y, int w, int h = 20, HFONT font = nullptr,
          COLORREF color = color::kPaper) {
    HWND control = Make(parent, L"STATIC", text, SS_LEFT | SS_NOPREFIX, x, y, w, h, 0, font);
    if (color != color::kPaper) g_textColors[control] = color;
    return control;
}

HWND Button(HWND parent, const wchar_t* text, int x, int y, int w, int h, int id) {
    return Make(parent, L"BUTTON", text, BS_PUSHBUTTON | WS_TABSTOP, x, y, w, h, id);
}

// Labels are a word or three (the owner, bout 133: "simple, concise and understandable"); what
// needs more says it on hover.
HWND g_tips = nullptr;

HWND Tip(HWND control, const wchar_t* text) {
    if (!control || !g_window) return control;
    if (!g_tips) {
        g_tips = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                                 CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, g_window, nullptr,
                                 g_instance, nullptr);
        SendMessageW(g_tips, TTM_SETMAXTIPWIDTH, 0, S(420));
        SendMessageW(g_tips, TTM_SETDELAYTIME, TTDT_AUTOPOP, 20000);
    }
    wchar_t type[16]{};
    GetClassNameW(control, type, 16);
    if (_wcsicmp(type, L"Static") == 0) {
        SetWindowLongW(control, GWL_STYLE, GetWindowLongW(control, GWL_STYLE) | SS_NOTIFY);
    }
    TTTOOLINFOW info{};
    info.cbSize = sizeof(info);
    info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    info.hwnd = GetParent(control);
    info.uId = reinterpret_cast<UINT_PTR>(control);
    info.lpszText = const_cast<wchar_t*>(text);
    SendMessageW(g_tips, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
    return control;
}

HWND Combo(HWND parent, int id, int x, int y, int w, std::initializer_list<const wchar_t*> items) {
    HWND combo = Make(parent, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x, y, w, 300, id);
    SetWindowTheme(combo, L"DarkMode_CFD", nullptr);
    for (const wchar_t* item : items) SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item));
    return combo;
}

void Check(HWND box, bool on) { SendMessageW(box, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0); }
bool Checked(HWND box) { return SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED; }
void Pick(HWND combo, int index) { SendMessageW(combo, CB_SETCURSEL, index, 0); }
int Picked(HWND combo) { return static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0)); }

std::wstring WindowString(HWND window) {
    std::wstring text(static_cast<size_t>(GetWindowTextLengthW(window)) + 1, L'\0');
    GetWindowTextW(window, text.data(), static_cast<int>(text.size()));
    text.resize(text.size() - 1);
    return text;
}

void SetText(HWND control, const std::wstring& text, COLORREF color = color::kPaper) {
    if (color == color::kPaper) g_textColors.erase(control);
    else g_textColors[control] = color;
    SetWindowTextW(control, text.c_str());
    InvalidateRect(control, nullptr, TRUE);
}

// --- Drawing -----------------------------------------------------------------------------

void Fill(HDC dc, const RECT& rect, COLORREF fill) {
    SetDCBrushColor(dc, fill);
    FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void Box(HDC dc, const RECT& rect, COLORREF fill, COLORREF line, int width = 1, int round = 4, bool ellipse = false) {
    HPEN pen = CreatePen(PS_SOLID, S(width), line);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(DC_BRUSH));
    if (fill == CLR_NONE) SelectObject(dc, GetStockObject(NULL_BRUSH));
    else SetDCBrushColor(dc, fill);
    if (ellipse) Ellipse(dc, rect.left, rect.top, rect.right, rect.bottom);
    else RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, S(round), S(round));
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

void Write(HDC dc, const std::wstring& text, RECT rect, COLORREF color, UINT format, HFONT font = nullptr) {
    HGDIOBJ old = font ? SelectObject(dc, font) : nullptr;
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, text.c_str(), -1, &rect, format | DT_NOPREFIX);
    if (old) SelectObject(dc, old);
}

// --- The ink look (LauncherArt.h) --------------------------------------------------------
//
// Pictures and strokes are made once at the size they are drawn (the Windows scale included) and
// kept as DIBs, then blended (AlphaBlend, premultiplied).

namespace art = tsv::launcherart;

struct ArtBitmap {
    HBITMAP bitmap = nullptr;
    int w = 0, h = 0;
};
std::map<std::string, ArtBitmap> g_artCache;

ArtBitmap MakeBitmap(const art::Image& image) {
    ArtBitmap out;
    if (image.Empty()) return out;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = image.w;
    info.bmiHeader.biHeight = -image.h;  // top down
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    out.bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!out.bitmap || !bits) {
        if (out.bitmap) DeleteObject(out.bitmap);
        return ArtBitmap{};
    }
    std::memcpy(bits, image.px.data(), image.px.size() * sizeof(uint32_t));
    out.w = image.w;
    out.h = image.h;
    return out;
}

template <typename Make>
const ArtBitmap& Cached(const std::string& key, Make make) {
    const auto found = g_artCache.find(key);
    if (found != g_artCache.end()) return found->second;
    if (g_artCache.size() > 400) {  // a scale change or many sizes: start again
        for (auto& [k, b] : g_artCache) {
            if (b.bitmap) DeleteObject(b.bitmap);
        }
        g_artCache.clear();
    }
    return g_artCache[key] = MakeBitmap(make());
}

void Blend(HDC dc, const ArtBitmap& b, int x, int y) {
    if (!b.bitmap) return;
    HDC source = CreateCompatibleDC(dc);
    HGDIOBJ old = SelectObject(source, b.bitmap);
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    AlphaBlend(dc, x, y, b.w, b.h, source, 0, 0, b.w, b.h, blend);
    SelectObject(source, old);
    DeleteDC(source);
}

art::Rgb Rgb(COLORREF c) {
    return art::Rgb{GetRValue(c), GetGValue(c), GetBValue(c)};
}

// The picture `name` fitted into `box` (its shape kept), placed by `align` (0 left, 1 middle,
// 2 right; vertically in the middle), its ink and accent in these colours.
enum class Align { Left, Middle, Right };
void DrawPicture(HDC dc, const char* name, const RECT& box, COLORREF ink = color::kPaper,
                 COLORREF accent = RGB(206, 64, 44), float alpha = 1.0f, Align align = Align::Middle) {
    const int w = box.right - box.left, h = box.bottom - box.top;
    if (!name || !*name || w <= 0 || h <= 0) return;
    const std::string key = std::string("pic:") + name + ":" + std::to_string(w) + "x" + std::to_string(h) + ":" +
                            std::to_string(ink) + ":" + std::to_string(accent) + ":" + std::to_string(std::lround(alpha * 100));
    const ArtBitmap& b = Cached(key, [&] { return art::Render(name, w, h, Rgb(ink), Rgb(accent), alpha); });
    const int x = align == Align::Left ? box.left : align == Align::Right ? box.right - b.w : box.left + (w - b.w) / 2;
    Blend(dc, b, x, box.top + (h - b.h) / 2);
}

// A button's ink stroke over `r` (LauncherArt.h Stroke), its fibres seeded by `seed`.
void DrawStroke(HDC dc, const RECT& r, art::State state, uint32_t seed = 0) {
    const int w = r.right - r.left, h = r.bottom - r.top;
    const std::string key = "stroke:" + std::to_string(w) + "x" + std::to_string(h) + ":" +
                            std::to_string(static_cast<int>(state)) + ":" + std::to_string(seed % 4);
    Blend(dc, Cached(key, [&] { return art::Stroke(w, h, state, g_dpi / 96.0f, seed % 4); }), r.left, r.top);
}

// The gold brush rule, `w` long from (x, y), `thick` pixels.
void DrawRule(HDC dc, int x, int y, int w, int thick, COLORREF colour = color::kGold) {
    const std::string key = "rule:" + std::to_string(w) + "x" + std::to_string(thick) + ":" + std::to_string(colour);
    Blend(dc, Cached(key, [&] { return art::Rule(w, thick + 2, Rgb(colour)); }), x, y - (thick + 2) / 2);
}

// A seal: the kanji in a vermilion square with a paper line inside its edge (MenuInk.h's headers).
std::map<int, HFONT> g_sealFonts;
void DrawSeal(HDC dc, int x, int y, int size, const wchar_t* kanji) {
    const RECT r{x, y, x + size, y + size};
    Box(dc, r, RGB(206, 64, 44), RGB(206, 64, 44), 1, 3);
    RECT inner = r;
    InflateRect(&inner, -std::max(2, size / 11), -std::max(2, size / 11));
    Box(dc, inner, CLR_NONE, RGB(236, 196, 180), 1, 2);
    HFONT& font = g_sealFonts[size];
    if (!font) {
        LOGFONTW f{};
        f.lfHeight = -size * 62 / 100;
        f.lfWeight = FW_BOLD;
        f.lfCharSet = DEFAULT_CHARSET;
        f.lfQuality = CLEARTYPE_QUALITY;
        wcscpy_s(f.lfFaceName, L"Yu Mincho");
        font = CreateFontIndirectW(&f);
    }
    Write(dc, kanji, r, color::kPaper, DT_SINGLELINE | DT_CENTER | DT_VCENTER, font);
}

// A title as the VR menu's headers show it: capitals, ": " a middle dot, a little space between the
// letters (MenuInk.h TitleText).
std::wstring TitleText(const std::wstring& title) {
    std::wstring t;
    for (size_t i = 0; i < title.size(); ++i) {
        if (title[i] == L':' && i + 1 < title.size() && title[i + 1] == L' ') {
            t += L" \u00B7";
            continue;
        }
        t += title[i];
    }
    if (!t.empty()) CharUpperBuffW(t.data(), static_cast<DWORD>(t.size()));
    return t;
}

// The title from `x`, its middle at `middle`; returns where it ends.
int DrawTitle(HDC dc, const std::wstring& title, int x, int middle, HFONT font, COLORREF colour = color::kPaper) {
    const std::wstring t = TitleText(title);
    HGDIOBJ old = SelectObject(dc, font);
    const int extra = std::max(1, S(2));
    SetTextCharacterExtra(dc, extra);
    SIZE size{};
    GetTextExtentPoint32W(dc, t.c_str(), static_cast<int>(t.size()), &size);
    RECT r{x, middle - size.cy, x + size.cx + S(4), middle + size.cy};
    SetTextColor(dc, colour);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, t.c_str(), -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    SetTextCharacterExtra(dc, 0);
    SelectObject(dc, old);
    return x + size.cx;
}

bool IsNav(int id) { return id >= kIdNavBase && id < kIdNavBase + kPageCount; }
bool IsCard(int id) { return id >= kIdCardBase && id < kIdCardBase + static_cast<int>(Preset::Count); }
constexpr int kContextCount = static_cast<int>(controls::Context::Count);
int g_context = 0;  // the Controls page's tab
bool IsContextTab(int id) { return id >= kIdContextBase && id < kIdContextBase + kContextCount; }

// A button's icon (LauncherArt.h, the baked pictures), by its id; none for the plain ones.
const char* IconOf(int id) {
    switch (id) {
        case kIdPlay: return "resume";
        case kIdControls: return "controls";
        case kIdSettings: return "settings";
        case kIdBack: return "previous";
        case kIdSave: return "learn";
        case kIdRecheck: return "reset";
        case kIdBanner: return "equip";
        case kIdCheckUpdates: return "equip";
        case kIdOpenLog: return "map";
        case kIdCopyReport: return "tales";
        case kIdOpenFolder: return "satchel";
        case kIdOpenSaves: return "satchel";
        case kIdBrowse: return "satchel";
        case kIdGuide: return "guide";
        case kIdCalibrate: return "dummy";
        case kIdUninstall: return "drop";
        case kIdSystemDetails: return "more";
        case kIdOpenXrHelp: return "reigan";
        case kIdCancelSkip: return "quit";
        case kIdSafeStart: return "charm";
        case kIdPlayFlat: return "game";
        case kIdGotIt: return "done";
        case kIdRestore: return "reset";
        case kIdHomeFix: return "more";
        case kIdThumbWarn: return "controls";
        case kIdOpenSwitch: return "map";
        default: return nullptr;
    }
}

// The icon (when there is room) and the word, centred in `r` together.
void IconAndWord(HDC dc, const RECT& r, const char* icon, const std::wstring& text, HFONT font, COLORREF ink,
                 COLORREF accent, int iconSize, bool centred = true) {
    HGDIOBJ old = SelectObject(dc, font);
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    SelectObject(dc, old);
    const int gap = S(8);
    const int width = r.right - r.left;
    const bool withIcon = icon && art::Has(icon) && size.cx + iconSize + gap <= width - S(14);
    const int total = size.cx + (withIcon ? iconSize + gap : 0);
    int x = centred ? r.left + (width - total) / 2 : r.left;
    if (withIcon) {
        const int middle = (r.top + r.bottom) / 2;
        DrawPicture(dc, icon, RECT{x, middle - iconSize / 2, x + iconSize, middle - iconSize / 2 + iconSize}, ink, accent);
        x += iconSize + gap;
    }
    RECT t{x, r.top, std::max(x, static_cast<int>(r.right)), r.bottom};
    Write(dc, text, t, ink, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS, font);
}

// Every button, check box and radio button, through NM_CUSTOMDRAW: in the ink look, over what the
// parent paints under it (its page's painting, its card, the side bar).
LRESULT DrawButton(const NMCUSTOMDRAW* cd) {
    if (cd->dwDrawStage != CDDS_PREPAINT) return CDRF_DODEFAULT;
    HWND button = cd->hdr.hwndFrom;
    const int id = static_cast<int>(cd->hdr.idFrom);
    HDC dc = cd->hdc;
    RECT r = cd->rc;
    const bool hot = (cd->uItemState & CDIS_HOT) != 0;
    const bool down = (cd->uItemState & CDIS_SELECTED) != 0;
    const bool focus = (cd->uItemState & CDIS_FOCUS) != 0;
    const bool enabled = IsWindowEnabled(button) != FALSE;
    const std::wstring text = WindowString(button);
    const LONG type = GetWindowLongW(button, GWL_STYLE) & BS_TYPEMASK;
    SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(button, WM_GETFONT, 0, 0)));
    wchar_t parentClass[32]{};
    GetClassNameW(GetParent(button), parentClass, 32);
    Fill(dc, r, GetParent(button) == g_window ? color::kSide
                : std::wcscmp(parentClass, L"TsvCard") == 0 ? color::kField : color::kInk);
    DrawThemeParentBackground(button, dc, &r);  // the painting or the card under it
    const uint32_t seed = static_cast<uint32_t>(id) * 7u;

    if (IsNav(id)) {
        // The side bar: the page shown a lit stroke, the one pointed at a plain one; the icon and the word.
        const int page = id - kIdNavBase;
        const bool chosen = page == g_page;
        RECT stroke{r.left + S(6), r.top + S(3), r.right - S(4), r.bottom - S(3)};
        if (chosen || hot) DrawStroke(dc, stroke, chosen ? art::State::Lit : art::State::Plain, seed);
        RECT t = r;
        t.left += S(SystemChild(static_cast<Page>(page)) ? 40 : 20);
        const COLORREF ink = chosen || hot ? color::kPaper : color::kDim;
        IconAndWord(dc, t, art::PageIcon(page), text, g_serif, ink, chosen ? color::kGold : RGB(206, 64, 44),
                    S(24), false);
        if (focus) DrawRule(dc, r.left + S(20), r.bottom - S(5), r.right - r.left - S(40), S(2));
    } else if (IsContextTab(id)) {
        // The Controls page's tabs: the chosen one lit, the one pointed at plain; the icon and the word.
        const int context = id - kIdContextBase;
        const bool chosen = context == g_context;
        if (chosen || hot) DrawStroke(dc, RECT{r.left, r.top + S(2), r.right, r.bottom - S(2)},
                                      chosen ? art::State::Lit : art::State::Plain, seed);
        IconAndWord(dc, r, art::TabIcon(context), text, g_serif, chosen || hot ? color::kPaper : color::kDim,
                    chosen ? color::kGold : RGB(206, 64, 44), S(22));
        if (chosen) DrawRule(dc, r.left + S(12), r.bottom - S(4), r.right - r.left - S(30), S(2));
        if (focus && !chosen) DrawRule(dc, r.left + S(12), r.bottom - S(4), r.right - r.left - S(30), S(2), color::kDim);
    } else if (IsCard(id)) {
        const Preset preset = static_cast<Preset>(id - kIdCardBase);
        const bool chosen = preset == g_preset;
        const PresetInfo info = PresetText(preset);
        InflateRect(&r, -S(1), -S(1));
        const COLORREF cardFill = hot ? color::kFieldHot : color::kField;
        Box(dc, r, cardFill, chosen ? color::kAccent : cardFill, chosen ? 2 : 1, 12);
        if (chosen) DrawRule(dc, r.left + S(12), r.top + S(33), r.right - r.left - S(30), S(2));
        RECT t{r.left + S(12), r.top + S(8), r.right - S(10), r.top + S(30)};
        Write(dc, info.name, t, color::kPaper, DT_SINGLELINE | DT_END_ELLIPSIS, g_bold);
        t = RECT{r.left + S(12), r.top + S(36), r.right - S(10), r.bottom - S(22)};
        Write(dc, info.line, t, color::kDim, DT_WORDBREAK | DT_END_ELLIPSIS, g_small);
        t = RECT{r.left + S(12), r.bottom - S(22), r.right - S(10), r.bottom - S(6)};
        const bool own = preset == Preset::Custom;
        Write(dc, own ? L"Set below" : info.tested ? L"Tested" : L"Untested", t,
              own ? color::kDim : info.tested ? color::kOk : color::kNote, DT_SINGLELINE, g_small);
        if (focus) {
            RECT f = r;
            InflateRect(&f, -S(4), -S(4));
            Box(dc, f, CLR_NONE, color::kDim, 1, 6);
        }
    } else if (type == BS_AUTOCHECKBOX || type == BS_AUTORADIOBUTTON) {
        const bool radio = type == BS_AUTORADIOBUTTON;
        const bool on = Checked(button);
        const int size = S(16);
        const int top = r.top + (r.bottom - r.top - size) / 2;
        RECT b{r.left + S(1), top, r.left + S(1) + size, top + size};
        const COLORREF line = focus ? color::kGold : hot ? color::kDim : color::kLine;
        Box(dc, b, on && enabled ? color::kAccent : color::kField, on && enabled ? color::kAccent : line, 1, 4, radio);
        if (focus && on) Box(dc, b, CLR_NONE, color::kGold, 1, 4, radio);
        if (on && radio) {
            RECT dot = b;
            InflateRect(&dot, -S(5), -S(5));
            Box(dc, dot, color::kPaper, color::kPaper, 1, 4, true);
        } else if (on) {
            HPEN pen = CreatePen(PS_SOLID, S(2), enabled ? color::kPaper : color::kDim);
            HGDIOBJ old = SelectObject(dc, pen);
            const POINT mark[] = {{b.left + S(4), b.top + S(8)}, {b.left + S(7), b.top + S(11)},
                                  {b.left + S(12), b.top + S(5)}};
            Polyline(dc, mark, 3);
            SelectObject(dc, old);
            DeleteObject(pen);
        }
        RECT t = r;
        t.left = b.right + S(8);
        Write(dc, text, t, enabled ? color::kPaper : color::kDim, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    } else {
        // An ink stroke: lacquer red, lit vermilion with a gold line when pointed at (Play and Install /
        // Update always lit), deeper red while pressed, a dull brown when it cannot be used; its icon
        // and its one word in the title's serif.
        const bool play = id == kIdPlay;
        const bool accent = play || id == kIdBanner;
        const art::State state = !enabled ? art::State::Grey
                                 : down   ? art::State::Chosen
                                 : accent || hot ? art::State::Lit
                                                 : art::State::Plain;
        RECT stroke{r.left, r.top + S(2), r.right, r.bottom - S(2)};
        DrawStroke(dc, stroke, state, seed);
        if (enabled && (hot || play || focus)) {
            DrawRule(dc, r.left + S(10), r.bottom - S(play ? 9 : 6), r.right - r.left - S(play ? 40 : 30), S(play ? 3 : 2));
        }
        const int h = r.bottom - r.top;
        const int iconSize = play ? h * 56 / 100 : std::min(S(24), h * 62 / 100);
        RECT t{r.left + S(6), r.top, r.right - S(10), r.bottom - S(1)};
        IconAndWord(dc, t, IconOf(id), text, play ? g_serifPlay : g_serif, enabled ? color::kPaper : color::kDim,
                    color::kGold, iconSize);
    }
    return CDRF_SKIPDEFAULT;
}

// What a control sits on: a page, the window's own bars, or a card (the System page).
enum class Surface { Page, Side, Card };

// The colors of statics and edit boxes, for what they sit on.
LRESULT ControlColor(UINT message, HDC dc, HWND control, Surface surface) {
    if (message == WM_CTLCOLOREDIT || message == WM_CTLCOLORLISTBOX || control == g_report) {
        SetTextColor(dc, color::kPaper);
        SetBkColor(dc, color::kField);
        return reinterpret_cast<LRESULT>(g_fieldBrush);
    }
    const auto found = g_textColors.find(control);
    SetTextColor(dc, !IsWindowEnabled(control) ? color::kDim
                     : found != g_textColors.end() ? found->second : color::kPaper);
    switch (surface) {
        case Surface::Side:
            SetBkColor(dc, color::kSide);
            return reinterpret_cast<LRESULT>(g_sideBrush);
        case Surface::Card:
            SetBkColor(dc, color::kField);
            return reinterpret_cast<LRESULT>(g_fieldBrush);
        default:
            SetBkColor(dc, color::kInk);
            return reinterpret_cast<LRESULT>(g_inkBrush);
    }
}

// A card: a rounded box in the field color, with its own lines on it (the System page).
LRESULT CALLBACK CardProc(HWND window, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
        case WM_COMMAND:
            return SendMessageW(g_window, message, w, l);
        case WM_NOTIFY: {
            const auto* note = reinterpret_cast<NMHDR*>(l);
            if (note->code == NM_CUSTOMDRAW) return DrawButton(reinterpret_cast<NMCUSTOMDRAW*>(l));
            return 0;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
            return ControlColor(message, reinterpret_cast<HDC>(w), reinterpret_cast<HWND>(l), Surface::Card);
        case WM_ERASEBKGND: {
            HDC dc = reinterpret_cast<HDC>(w);
            RECT rect;
            GetClientRect(window, &rect);
            Fill(dc, rect, color::kInk);
            Box(dc, rect, color::kField, color::kField, 1, 14);
            return 1;
        }
        default:
            return DefWindowProcW(window, message, w, l);
    }
}

// A page's background: the ink, and its header (the seal, the title in spaced capitals, the gold
// rule, the painting at the right) or, at home, the name and the two paintings.
void PaintHome(HDC dc, const RECT& client) {
    const int seal = S(44);
    DrawSeal(dc, S(40), S(26), seal, art::kHomeSeal);
    DrawTitle(dc, kProductName, S(40) + seal + S(16), S(26) + seal / 2, g_serifName);
    DrawRule(dc, S(40), S(104), client.right - S(80), S(3));
    DrawPicture(dc, art::kHomeLeft, RECT{S(26), S(122), S(256), S(422)}, color::kPaper, RGB(206, 64, 44), 0.9f, Align::Left);
    DrawPicture(dc, art::kHomeRight, RECT{S(652), S(146), S(932), S(616)}, color::kPaper, RGB(206, 64, 44), 0.95f,
                Align::Right);
}

void PaintPage(HWND window, HDC dc) {
    RECT client;
    GetClientRect(window, &client);
    Fill(dc, client, color::kInk);
    const auto found = std::find(g_pages.begin(), g_pages.end(), window);
    if (found == g_pages.end()) return;
    const int index = static_cast<int>(found - g_pages.begin());
    if (index == kPlayPage) {
        PaintHome(dc, client);
        return;
    }
    const art::Header h = art::HeaderOf(index);
    if (!*h.title) return;
    DrawPicture(dc, h.painting, RECT{client.right - S(408), S(-1), client.right - S(8), S(63)}, color::kPaper,
                RGB(206, 64, 44), 0.9f, Align::Right);
    const int seal = S(34);
    DrawSeal(dc, S(32), S(16), seal, h.seal);
    DrawTitle(dc, h.title, S(32) + seal + S(14), S(16) + seal / 2, g_serifTitle);
    DrawRule(dc, S(32), S(58), client.right - S(64), S(3));
}

LRESULT CALLBACK PageProc(HWND window, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
        case WM_COMMAND:
            return SendMessageW(g_window, message, w, l);
        case WM_NOTIFY: {
            const auto* note = reinterpret_cast<NMHDR*>(l);
            if (note->code == NM_CUSTOMDRAW) return DrawButton(reinterpret_cast<NMCUSTOMDRAW*>(l));
            return 0;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX:
            return ControlColor(message, reinterpret_cast<HDC>(w), reinterpret_cast<HWND>(l), Surface::Page);
        case WM_ERASEBKGND:
            PaintPage(window, reinterpret_cast<HDC>(w));
            return 1;
        default:
            return DefWindowProcW(window, message, w, l);
    }
}

// --- Status ----------------------------------------------------------------------------

const wchar_t* Mark(Level level) {
    switch (level) {
        case Level::Ok: return L"✓";
        case Level::Note: return L"!";
        case Level::Problem: return L"✗";
        default: return L"…";
    }
}

COLORREF LevelColor(Level level) {
    switch (level) {
        case Level::Ok: return color::kOk;
        case Level::Note: return color::kNote;
        case Level::Problem: return color::kProblem;
        default: return color::kDim;
    }
}

// --- Your save (save.txt, docs/MOD-SAVE.md) --------------------------------------------------

void Message(const std::wstring& text, UINT icon);  // below

// The game's own save folder: Documents (OneDrive's when it moves Documents) \ the game's
// folder, ending in '\'.
std::wstring DocumentsSaveFolder() {
    PWSTR docs = nullptr;
    std::wstring folder;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs)) && docs) {
        folder = std::wstring(docs) + L"\\" + modsave::kGameFolderName + L"\\";
    }
    if (docs) CoTaskMemFree(docs);
    return folder;
}

// save.txt's choice in the game folder (SaveChoices()); carry with no file or no folder.
int SaveChoiceNow() {
    if (g_state.game.empty()) return 0;
    const std::wstring path = g_state.game + kSaveFile;
    return SaveChoiceIndex(Exists(path), ReadText(path));
}

// The folder the game's saves are in with save.txt as it is now.
std::wstring SaveFolder() {
    return SaveFolderFor(SaveChoiceNow(), g_state.game, DocumentsSaveFolder());
}

// Your save shows what save.txt holds, read only: save.txt is the mod's (a shipped default,
// core/ShippedDefaults.h), changed by editing it (docs/MOD-SAVE.md), never by the launcher (2026-12-10).
void ShowSaveChoice() {
    if (!g_saveChoice) return;
    Pick(g_saveChoice, SaveChoiceNow());
    EnableWindow(g_saveChoice, FALSE);
}

void OpenSaveFolder() {
    const std::wstring folder = SaveFolder();
    if (folder.empty()) return;
    if (!Exists(folder)) {
        Message(L"The save folder is not there yet:\n" + folder +
                    L"\n\nThe mod makes it the first time the game starts with the mod.",
                MB_ICONINFORMATION);
        return;
    }
    ShellExecuteW(g_window, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void ShowBloodPick();  // below

void ShowStatus() {
    ShowSaveChoice();
    ShowBloodPick();
    const std::wstring& game = g_state.game;
    Facts f;
    f.gameFound = !game.empty();
    f.build = g_build;
    f.buildLabel = Wide(modswitch::kPinnedLabel);
    if (f.gameFound) {
        f.mod = Exists(game + L"tsushimavr.asi");
        f.loader = AsiLoader(game);
        f.running = GameRunning();
    }
    f.vigem = ServiceInstalled(L"ViGEmBus");
    f.vigemAsked = f.gameFound && VigemAsked(game);
    f.vcRuntime = VcRuntimeInstalled();
    f.runtimes = g_runtimes.paths.size();
    f.activeRuntime = g_runtimes.active.empty() ? L"" : RuntimeName(g_runtimes.active);
    // The update check's row, and its button (Install / Update) when the launcher can install.
    using installer::UpdateState;
    const UpdateState us = g_update.state;
    if (f.gameFound && us != UpdateState::Off) {
        f.updateShown = true;
        f.updateText = g_installing           ? g_installProgress
                       : !g_autoNote.empty() ? g_autoNote
                                              : installer::UpdateLine(us, g_update.local, g_update.result.latest.tag,
                                                                      g_update.result.error);
        f.updateLevel = us == UpdateState::UpToDate || us == UpdateState::Newer ? Level::Ok
                        : us == UpdateState::Checking                           ? Level::Waiting
                                                                                : Level::Note;
        const std::wstring offer = installer::OfferLabel(us, g_dev);
        f.updateFix = g_installing || offer.empty() ? Fix::None
                      : us == UpdateState::Available ? Fix::Update
                                                     : Fix::Install;
    }
    g_checks = Checks(f);

    // Home: one line, one fix.
    const bool flat = g_preset == Preset::Flat;
    const HomeStatus home = Home(g_checks, flat);
    g_homeAction = home.fix;
    SetText(g_homeStatus, home.line,
            home.level == Level::Waiting ? color::kDim : home.level == Level::Ok ? color::kOk : color::kProblem);
    ShowWindow(g_homeFix, home.fix != Fix::None ? SW_SHOW : SW_HIDE);
    ShowWindow(g_homeRecheck, home.level == Level::Problem ? SW_SHOW : SW_HIDE);
    if (home.fix != Fix::None) SetWindowTextW(g_homeFix, FixLabel(home.fix));
    // One button is centred; two sit side by side.
    const int buttonsTop = kHomeButtonsTop + g_homeShift;
    if (home.fix != Fix::None) {
        SetWindowPos(g_homeFix, nullptr, S(kWidth / 2 - 176), S(buttonsTop), 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        SetWindowPos(g_homeRecheck, nullptr, S(kWidth / 2 + 36), S(buttonsTop), 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    } else {
        SetWindowPos(g_homeRecheck, nullptr, S(kWidth / 2 - 70), S(buttonsTop), 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    }
    const std::wstring mode = flat ? std::wstring(L"Flat")
                                   : L"VR  ·  " + std::wstring(PresetText(g_preset).name);
    if (g_startMode.safe) {
        SetText(g_modeLine, SafeModeLine(g_startMode) + L"  \u00B7  " + mode, color::kNote);
    } else if (!g_skipNote.empty()) {
        SetText(g_modeLine, g_skipNote, color::kNote);
    } else if (!g_updatedNote.empty()) {
        SetText(g_modeLine, g_updatedNote + L"  ·  " + mode, color::kOk);
    } else {
        SetText(g_modeLine, mode, color::kDim);
    }
    // Skip launcher's countdown: the line counts, and one button stops it.
    const bool counting = g_countdown >= 0;
    if (counting) {
        SetText(g_homeStatus, g_countdown > 0 ? L"Starting in " + std::to_wstring(g_countdown) + L"..."
                                              : std::wstring(L"Starting..."),
                color::kOk);
        ShowWindow(g_homeFix, SW_HIDE);
        ShowWindow(g_homeRecheck, SW_HIDE);
    }
    ShowWindow(g_cancelSkip, counting ? SW_SHOW : SW_HIDE);
    for (HWND b : {g_safeStart, g_playFlat}) ShowWindow(b, g_startMode.safe && !counting ? SW_SHOW : SW_HIDE);
    Check(g_skipHome, g_state.skipLauncher);
    Check(g_autoUpdate, g_state.autoUpdate);
    Check(g_skipSettings, g_state.skipLauncher);

    // "Check Thumb Rest Settings" (LauncherCore.h ThumbRestWarning): the Thumb rest pick against
    // what the controller reported on the last run. Under Play, below whatever buttons show.
    {
        bool warn = false;
        if (!g_state.game.empty()) {
            const std::wstring pickPath = g_state.game + L"thumb_rest.txt";
            const bool pickThere = Exists(pickPath);
            warn = ThumbRestWarning(pickThere, pickThere ? ReadText(pickPath) : std::string(),
                                    ReadText(g_state.game + L"tsushimavr_state.txt"));
        }
        int row = kHomeButtonsTop + g_homeShift;
        if (counting || home.fix != Fix::None || home.level == Level::Problem) row += 52;
        if (g_startMode.safe && !counting) row += 52;
        SetWindowPos(g_thumbWarn, nullptr, S(kWidth / 2 - 140), S(row), 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        static int saidWarn = -1;
        if (saidWarn != (warn ? 1 : 0)) {
            saidWarn = warn ? 1 : 0;
            if (g_log) g_log->Line(warn ? "thumb rest: the pick disagrees with the controller's last report: warning shown"
                                        : "thumb rest: no warning (the pick agrees, or no report yet)");
        }
        ShowWindow(g_thumbWarn, warn ? SW_SHOW : SW_HIDE);
    }

    // The banner: only when there is something to install, or an install is running.
    const bool offer = f.updateFix == Fix::Install || f.updateFix == Fix::Update;
    const bool banner = f.gameFound && (offer || g_installing);
    ShowWindow(g_banner, banner ? SW_SHOW : SW_HIDE);
    const int shift = banner ? 0 : -kHomeNoBannerLift;
    if (shift != g_homeShift) {
        for (HWND control : {g_playButton, g_bloodLabel, g_bloodPick, g_modeLine, g_homeStatus, g_cancelSkip, g_safeStart,
                             g_playFlat}) {
            if (!control || GetParent(control) != GetParent(g_playButton)) continue;  // the Blood pick: home only
            RECT r;
            GetWindowRect(control, &r);
            MapWindowPoints(nullptr, GetParent(control), reinterpret_cast<POINT*>(&r), 2);
            SetWindowPos(control, nullptr, r.left, r.top + S(shift - g_homeShift), 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        }
        g_homeShift = shift;
        InvalidateRect(GetParent(g_playButton), nullptr, TRUE);
        ShowStatus();  // once more, with the fix buttons where the line now is
        return;
    }
    if (banner) {
        SetText(g_bannerText, f.updateText);
        ShowWindow(g_bannerButton, offer ? SW_SHOW : SW_HIDE);
        if (offer) SetWindowTextW(g_bannerButton, installer::OfferLabel(us, g_dev));
        // Shown once: Skip launcher stops for a release the player has not seen.
        const std::wstring tag = Wide(g_update.result.latest.tag);
        if (offer && !counting && !tag.empty() && g_state.updateSeen != tag) {
            g_state.updateSeen = tag;
            SaveState(g_state);
        }
    }
    if (g_versionText) {
        SetText(g_versionText, f.updateShown ? f.updateText
                              : f.gameFound ? std::wstring(L"Not checked")
                                            : std::wstring(L"No game"),
                f.updateLevel == Level::Ok ? color::kOk : color::kPaper);
    }
}

DWORD WINAPI HashThread(LPVOID) {
    const std::string hash = Sha256(g_state.game + kGameExe);
    const Build build = hash.empty() ? Build::Unreadable
                        : hash == modswitch::kPinnedSha256 ? Build::Supported
                                                           : Build::Other;
    PostMessageW(g_window, kHashed, static_cast<WPARAM>(build), 0);
    return 0;
}

void ShowSystem();  // the System page, below

void CheckGame() {
    g_build = Build::Checking;
    if (!g_state.game.empty()) {
        if (HANDLE thread = CreateThread(nullptr, 0, HashThread, nullptr, 0, nullptr)) CloseHandle(thread);
    }
    SetWindowTextW(g_gamePath, g_state.game.empty() ? L"(not found)" : g_state.game.c_str());
    g_system.proxies = FindProxies(g_state.game);  // this game folder's
    ShowStatus();
    ShowSystem();
}

// --- The Mod page: the mod's switch files, read only (developers) ------------------------------
//
// The owner (2026-12-10): "The launcher should not have any access to any of the mod settings.
// That should be more of a developer toggle thing, or we tell them where to find it." With
// Developer ticked (Help) or launcher_dev.txt, this page lists every switch file of the mod
// (LauncherCore.h Settings()): what it does and what its file says now. Nothing here writes:
// its buttons open the game folder, or a file in Notepad (docs/MOD-SETTINGS.md).
std::vector<size_t> g_switchRows;  // the list's lines: an index in Settings() each

void BuildModPage(HWND page) {
    // The title, its seal and painting: PaintPage (LauncherArt.h HeaderOf).
    Text(page,
         L"The mod's settings are the .txt files in the game folder. The launcher never changes them: "
         L"edit a file to change it, and the mod reads it again (docs/MOD-SETTINGS.md).",
         32, 68, 720, 40, nullptr, color::kDim);
    Tip(Button(page, L"Folder", 32, 112, 150, 34, kIdOpenFolder), L"Open the game folder, where the mod's switch files are.");
    Tip(Button(page, L"Open", 192, 112, 130, 34, kIdOpenSwitch),
        L"The picked file in Notepad. Saving it there changes the setting; the launcher does not.");
    g_switchNote = Text(page, L"", 336, 118, 416, 22, nullptr, color::kDim);
    g_switchList = Make(page, L"LISTBOX", L"",
                        WS_VSCROLL | WS_BORDER | WS_TABSTOP | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_USETABSTOPS,
                        32, 156, 720, 420, kIdSwitchList, g_small);
    SetWindowTheme(g_switchList, L"DarkMode_Explorer", nullptr);
    int stops[2] = {44, 140};  // dialog units: the state, the file, then what it does
    SendMessageW(g_switchList, LB_SETTABSTOPS, 2, reinterpret_cast<LPARAM>(stops));
}

// The list as the files are now (each time the page shows).
void ShowSwitches() {
    if (!g_switchList) return;
    const int top = static_cast<int>(SendMessageW(g_switchList, LB_GETTOPINDEX, 0, 0));
    SendMessageW(g_switchList, LB_RESETCONTENT, 0, 0);
    g_switchRows.clear();
    const auto& all = Settings();
    int there = 0;
    for (int t = 0; t < static_cast<int>(Tab::Count); ++t) {
        for (size_t i = 0; i < all.size(); ++i) {
            const Setting& s = all[i];
            if (static_cast<int>(s.tab) != t) continue;
            const std::wstring path = g_state.game + s.file;
            const bool exists = !g_state.game.empty() && Exists(path);
            there += exists ? 1 : 0;
            const std::wstring line = SwitchState(s, exists, exists ? ReadText(path) : std::string()) + L"\t" +
                                      s.file + L"\t" + TabName(s.tab) + L": " + s.label;
            SendMessageW(g_switchList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
            g_switchRows.push_back(i);
        }
    }
    SendMessageW(g_switchList, LB_SETTOPINDEX, std::max(0, top), 0);
    SetText(g_switchNote,
            std::to_wstring(all.size()) + L" switches, " + std::to_wstring(there) + L" files in the game folder.",
            color::kDim);
}

// Opens the picked switch file in Notepad, or says how to make it.
void OpenSwitch() {
    const int picked = static_cast<int>(SendMessageW(g_switchList, LB_GETCURSEL, 0, 0));
    if (picked < 0 || picked >= static_cast<int>(g_switchRows.size())) {
        Message(L"Pick a file in the list first.", MB_ICONINFORMATION);
        return;
    }
    if (g_state.game.empty()) return;
    const Setting& s = Settings()[g_switchRows[static_cast<size_t>(picked)]];
    const std::wstring path = g_state.game + s.file;
    if (!Exists(path)) {
        Message(std::wstring(s.file) + L" is not in the game folder, so it is " +
                SwitchState(s, false, std::string()) +
                L".\n\nTo change it, make the file in the game folder (Open the game folder): docs/MOD-SETTINGS.md "
                L"says what it can hold. The launcher does not make it for you.",
                MB_ICONINFORMATION);
        return;
    }
    ShellExecuteW(g_window, L"open", L"notepad.exe", (L"\"" + path + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
}

// --- Controls page ---------------------------------------------------------------------------
//
// Every control (ControlsTable.h, docs/CONTROLS.md) under five tabs by where the player is
// (controls::Context), as a grid of cards like the README's clips: a short looping clip of the
// action on top, the name in bold and the gesture in the dim color under it (the owner,
// 2026-12-04). Under the clip, or in its place when there is none, the recordings' controller
// overlay (ControlArt.h): both controllers, L and R, the parts it uses lit, tags for where and
// what; a figure for a motion of the body. The clip is drawn at its own size. Marks: a filled amber
// dot, untested; an amber ring, changing; "Off", off until turned on; named once at the
// bottom. The cards are painted, not controls, and scroll in the panel.
//
// The clips (ControlClips.h) are GIFs played with GDI+: decoded only when their card is first
// painted, advanced by one timer for the visible cards of the shown tab, and freed when the tab
// changes or the page is left. It opens by itself at the start until its first view's "Don't
// show again" is ticked (State::controlsSeen).
HWND g_controlsPanel = nullptr;
std::vector<HWND> g_contextTabs;
// The first view only (controls::FirstView): the start line, Understood, Don't show again.
HWND g_startLine = nullptr, g_gotIt = nullptr, g_dontShow = nullptr;
HWND g_controlsIntro = nullptr;  // the intro line under the title (hidden on the first view: the start line is there)
HWND g_thumbRest = nullptr;  // the Controls page's Thumb rest pick (ControlsTable.h kThumbRestNote)
bool g_controlsByItself = false;  // the Controls page was opened by itself at the start

constexpr int kControlsHeading = 34, kControlsLegend = 28, kControlsCardMin = 200, kControlsCardGap = 16,
              kControlsCardText = 58, kControlsArtStrip = 84;
constexpr UINT_PTR kClipTimer = 2;  // on the panel: the clips' frames
constexpr UINT kClipTick = 20;      // ms; GIF delays are in 10 ms steps, the clips' 66 ms
// GDI+'s FrameDimensionTime: a GIF's frames in time.
constexpr GUID kFrameTime = {0x6aedbd6d, 0x3fb5, 0x418a, {0x83, 0xa6, 0x7f, 0x45, 0x22, 0x9d, 0xc8, 0x72}};

struct Clip {
    std::unique_ptr<Gdiplus::Image> image;
    std::vector<int> delays;  // ms, one per frame
    clips::Playback play;
};
std::map<const controls::Control*, Clip> g_clips;  // the shown tab's, by card; tried once each
std::vector<std::wstring> g_clipFolders;
int g_controlsScroll = 0;   // pixels
int g_controlsHeight = 0;   // the cards' content, pixels

// The tab's items in order (a heading before each group when there is more than one) and their
// places in the content, which scrolls by g_controlsScroll.
struct ControlsLayout {
    std::vector<const controls::Control*> items;  // nullptr: a heading
    std::vector<controls::Group> groups;
    std::vector<clips::Place> places;
    clips::Grid grid;
    int height = 0;
    bool untested = false, changing = false, off = false, letGo = false;
};

ControlsLayout LayOutControls(int width) {
    using namespace controls;
    ControlsLayout l;
    const Context context = static_cast<Context>(g_context);
    std::set<int> groups;
    for (const Control& c : kControls) {
        if (ContextOf(c.group) == context) groups.insert(static_cast<int>(c.group));
    }
    Group last = Group::Count;
    std::vector<bool> heading;
    for (const Control& c : kControls) {
        if (ContextOf(c.group) != context) continue;
        if (c.group != last && groups.size() > 1) {
            l.items.push_back(nullptr);
            l.groups.push_back(c.group);
            heading.push_back(true);
        }
        last = c.group;
        l.items.push_back(&c);
        l.groups.push_back(c.group);
        heading.push_back(false);
        l.untested = l.untested || c.status == Status::New;
        l.changing = l.changing || c.status == Status::Changing;
        l.off = l.off || c.def == Default::Option;
        l.letGo = l.letGo || controlart::ArtOf(c).letGo;
    }
    l.grid = clips::CardGrid(width, S(kControlsCardMin), S(kControlsCardGap), S(kControlsCardText), S(kControlsArtStrip));
    l.places = clips::PlaceItems(l.grid, heading, S(kControlsHeading), &l.height);
    return l;
}

// The height the cards scroll in: the panel without the legend.
int ControlsView(HWND window) {
    RECT client;
    GetClientRect(window, &client);
    return std::max(0, static_cast<int>(client.bottom) - S(kControlsLegend));
}

void ScrollControls(int to) {
    if (!g_controlsPanel) return;
    RECT client;
    GetClientRect(g_controlsPanel, &client);
    g_controlsHeight = LayOutControls(client.right).height + S(8);
    const int view = ControlsView(g_controlsPanel);
    g_controlsScroll = std::clamp(to, 0, std::max(0, g_controlsHeight - view));
    SCROLLINFO info{sizeof(info), SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL};
    info.nMin = 0;
    info.nMax = std::max(0, g_controlsHeight - 1);
    info.nPage = static_cast<UINT>(view);
    info.nPos = g_controlsScroll;
    SetScrollInfo(g_controlsPanel, SB_VERT, &info, TRUE);
    InvalidateRect(g_controlsPanel, nullptr, FALSE);
}

// The clip of a card: decoded the first time the card is painted (nullptr when the control has
// none, or its file is in none of the folders or is not a picture).
Clip* ClipOf(const controls::Control& c) {
    const auto found = g_clips.find(&c);
    if (found != g_clips.end()) return found->second.image ? &found->second : nullptr;
    Clip& clip = g_clips[&c];
    if (!c.clip || !clips::ClipNameOk(c.clip)) return nullptr;
    for (const std::wstring& folder : g_clipFolders) {
        const std::wstring path = folder + c.clip;
        if (!Exists(path)) continue;
        auto image = std::make_unique<Gdiplus::Image>(path.c_str());
        if (image->GetLastStatus() != Gdiplus::Ok || image->GetWidth() == 0) continue;
        const UINT frames = image->GetFrameCount(&kFrameTime);
        std::vector<uint8_t> bytes;
        const UINT size = frames > 1 ? image->GetPropertyItemSize(PropertyTagFrameDelay) : 0;
        if (size >= sizeof(Gdiplus::PropertyItem)) {
            std::vector<uint8_t> item(size);
            auto* p = reinterpret_cast<Gdiplus::PropertyItem*>(item.data());
            if (image->GetPropertyItem(PropertyTagFrameDelay, size, p) == Gdiplus::Ok && p->value) {
                const auto* v = static_cast<const uint8_t*>(p->value);
                bytes.assign(v, v + p->length);
            }
        }
        clip.delays = clips::FrameDelaysMs(bytes.data(), bytes.size(), static_cast<int>(frames));
        clip.image = std::move(image);
        return &clip;
    }
    return nullptr;
}

void FreeArts();
void FreeClips() {
    g_clips.clear();
    FreeArts();
}

// The controller picture of a card (ControlArt.h): the recordings' overlay, both controllers,
// the parts the control uses lit; a figure for a motion of the body. Rasterized on the CPU the
// first time a card is painted at a size, then kept until the tab changes.
struct ArtImage {
    int w = 0, h = 0;
    HBITMAP bitmap = nullptr;
    controlart::ArtPlace place;
};
std::map<const controls::Control*, ArtImage> g_arts;

void FreeArts() {
    for (auto& [c, art] : g_arts) {
        if (art.bitmap) DeleteObject(art.bitmap);
    }
    g_arts.clear();
}

constexpr int kArtLetter = 14, kArtTag = 18, kArtTagWidth = 96;

const ArtImage& ArtOfCard(const controls::Control& c, int w, int h) {
    ArtImage& art = g_arts[&c];
    if (art.bitmap && art.w == w && art.h == h) return art;
    if (art.bitmap) DeleteObject(art.bitmap);
    art = ArtImage{};
    art.w = w;
    art.h = h;
    if (w <= 0 || h <= 0) return art;
    const controlart::Art a = controlart::ArtOf(c);
    art.place = controlart::PlaceArt(a.body, {0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h)},
                                     static_cast<float>(S(kArtLetter)), static_cast<float>(S(kArtTag)),
                                     static_cast<float>(S(kArtTagWidth)));
    controlleroverlay::Shape shapes[controlart::kMaxShapes];
    const int n = controlart::BuildArt(a, art.place, shapes);
    const float under[3] = {GetRValue(color::kField) / 255.0f, GetGValue(color::kField) / 255.0f,
                            GetBValue(color::kField) / 255.0f};
    std::vector<float> rgb(static_cast<size_t>(w) * h * 3);
    controlart::Rasterize(shapes, n, w, h, under, rgb.data());
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;  // top down
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    art.bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!art.bitmap || !bits) return art;
    auto* px = static_cast<uint8_t*>(bits);
    for (size_t i = 0; i < static_cast<size_t>(w) * h; ++i) {
        for (int k = 0; k < 3; ++k) {
            const float v = std::clamp(rgb[i * 3 + (2 - k)], 0.0f, 1.0f);  // BGR
            px[i * 4 + k] = static_cast<uint8_t>(std::lround(v * 255.0f));
        }
        px[i * 4 + 3] = 255;
    }
    return art;
}

// The picture in `box`: the bitmap, the L and R letters under the controllers, and the tags
// (where on the body, what to do) as small pills.
void DrawArt(HDC dc, const RECT& box, const controls::Control& c) {
    const int w = box.right - box.left, h = box.bottom - box.top;
    const ArtImage& art = ArtOfCard(c, w, h);
    if (!art.bitmap) return;
    HDC source = CreateCompatibleDC(dc);
    HGDIOBJ old = SelectObject(source, art.bitmap);
    BitBlt(dc, box.left, box.top, w, h, source, 0, 0, SRCCOPY);
    SelectObject(source, old);
    DeleteDC(source);
    const controlart::Art a = controlart::ArtOf(c);
    const controlart::ArtPlace& p = art.place;
    const auto R = [&](const controlart::Rect& r) {
        return RECT{box.left + static_cast<int>(r.x), box.top + static_cast<int>(r.y),
                    box.left + static_cast<int>(r.right()), box.top + static_cast<int>(r.bottom())};
    };
    if (!a.body) {
        for (int s = 0; s < 2; ++s) {
            // The hand it uses in the text's colour, the other dim.
            Write(dc, s == 0 ? L"L" : L"R", R(p.letters[s]), a.hands[s].used ? color::kPaper : color::kDim,
                  DT_SINGLELINE | DT_CENTER | DT_VCENTER, g_small);
        }
    }
    // The tags: beside the picture one per line, or under it side by side, centred.
    std::vector<const wchar_t*> tags;
    if (a.body) tags.push_back(L"body, no button");
    if (a.spotTag) tags.push_back(a.spotTag);
    if (a.actionTag && !(a.body && a.motion == controls::Motion::None)) tags.push_back(a.actionTag);
    HGDIOBJ oldFont = SelectObject(dc, g_small);
    std::vector<int> widths;
    int total = 0;
    for (const wchar_t* t : tags) {
        SIZE size{};
        GetTextExtentPoint32W(dc, t, static_cast<int>(std::wcslen(t)), &size);
        widths.push_back(size.cx + S(14));
        total += size.cx + S(14) + S(6);
    }
    SelectObject(dc, oldFont);
    const RECT area = R(p.tags);
    const int tagH = S(kArtTag);
    int x = p.beside ? area.left : area.left + std::max(0, static_cast<int>(area.right - area.left - total + S(6)) / 2);
    int y = p.beside ? area.top + std::max(0, static_cast<int>(area.bottom - area.top) - static_cast<int>(tags.size()) * (tagH + S(4))) / 2
                     : area.top;
    for (size_t i = 0; i < tags.size(); ++i) {
        const RECT pill{x, y, std::min(static_cast<int>(area.right), x + widths[i]), y + tagH};
        const bool spot = tags[i] == a.spotTag;
        Box(dc, pill, color::kInk, spot ? color::kNote : color::kLine, 1, tagH);
        Write(dc, tags[i], pill, spot ? color::kNote : color::kDim, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS,
              g_small);
        if (p.beside) {
            y += tagH + S(4);
        } else {
            x += widths[i] + S(6);
        }
    }
}

// Paints the part of the panel in `dirty` (client pixels). The cards are drawn into a bitmap of
// their own, the panel without the legend, so nothing of them can run into the legend (GDI+
// resets the DC's clip when it draws a clip).
void PaintControls(HWND window, HDC dc, const RECT& dirty) {
    using namespace controls;
    RECT client;
    GetClientRect(window, &client);
    Fill(dc, dirty, color::kInk);
    const ControlsLayout l = LayOutControls(client.right);
    if (l.items.empty()) return;
    const int view = ControlsView(window);
    const int dot = S(7);
    if (view > 0 && client.right > 0) {
        HDC cards = CreateCompatibleDC(dc);
        HBITMAP bitmap = CreateCompatibleBitmap(dc, client.right, view);
        HGDIOBJ oldBitmap = SelectObject(cards, bitmap);
        HGDIOBJ oldFont = SelectObject(cards, g_font);
        Fill(cards, RECT{0, 0, client.right, view}, color::kInk);
        Gdiplus::Graphics graphics(cards);
        graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        for (size_t i = 0; i < l.items.size(); ++i) {
            const clips::Place& p = l.places[i];
            const RECT card{p.x, p.y - g_controlsScroll, p.x + p.w, p.y - g_controlsScroll + p.h};
            RECT overlap;
            if (card.bottom <= 0 || card.top >= view || !IntersectRect(&overlap, &card, &dirty)) continue;
            if (!l.items[i]) {
                RECT t{card.left, card.top + S(8), card.right, card.bottom - S(4)};
                Write(cards, TitleText(GroupName(l.groups[i])), t, color::kGold, DT_SINGLELINE | DT_BOTTOM, g_small);
                Fill(cards, RECT{card.left, card.bottom - S(4) - 1, card.right, card.bottom - S(4)}, color::kLine);
                continue;
            }
            const Control& c = *l.items[i];
            const RECT mediaBox{card.left, card.top, card.right, card.top + l.grid.mediaHeight()};
            Box(cards, mediaBox, color::kField, color::kField, 1, 10);
            Clip* clip = ClipOf(c);
            const clips::Media media = clips::LayOutMedia(
                {mediaBox.left, mediaBox.top, mediaBox.right - mediaBox.left, mediaBox.bottom - mediaBox.top},
                l.grid.clipHeight, clip ? static_cast<int>(clip->image->GetWidth()) : 0,
                clip ? static_cast<int>(clip->image->GetHeight()) : 0, std::max(1, (g_dpi + 48) / 96));  // 175%: 2
            if (clip) {
                if (clip->delays.size() > 1) {
                    clip->image->SelectActiveFrame(&kFrameTime, static_cast<UINT>(clip->play.frame));
                }
                // Whole screen pixels per GIF pixel: nearest, sharp; made smaller: smooth.
                const int gifW = static_cast<int>(clip->image->GetWidth());
                const bool native = media.clipAt.w >= gifW && media.clipAt.w % gifW == 0;
                graphics.SetInterpolationMode(native ? Gdiplus::InterpolationModeNearestNeighbor
                                                     : Gdiplus::InterpolationModeHighQualityBicubic);
                graphics.DrawImage(clip->image.get(), media.clipAt.x, media.clipAt.y, media.clipAt.w, media.clipAt.h);
            }
            DrawArt(cards, RECT{media.art.x, media.art.y, media.art.x + media.art.w, media.art.y + media.art.h}, c);
            // The name (with its mark and "Off") and the gesture under the picture.
            const int nameTop = mediaBox.bottom + S(8);
            int nameLeft = card.left + S(2);
            const int middle = nameTop + S(11);
            const RECT mark{nameLeft, middle - dot / 2, nameLeft + dot, middle - dot / 2 + dot};
            if (c.status == Status::New) Box(cards, mark, color::kNote, color::kNote, 1, 4, true);
            if (c.status == Status::Changing) Box(cards, mark, color::kInk, color::kNote, 2, 4, true);
            if (c.status != Status::Tested) nameLeft += dot + S(7);
            const int offWidth = c.def == Default::Option ? S(30) : 0;
            RECT name{nameLeft, nameTop, card.right - offWidth, nameTop + S(22)};
            Write(cards, c.label, name, color::kPaper, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS, g_bold);
            if (offWidth) {
                RECT t{card.right - offWidth, nameTop, card.right, nameTop + S(22)};
                Write(cards, L"Off", t, color::kDim, DT_SINGLELINE | DT_VCENTER | DT_RIGHT, g_small);
            }
            RECT how{card.left + S(2), name.bottom + S(2), card.right, name.bottom + S(24)};
            Write(cards, c.how, how, color::kDim, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        }
        BitBlt(dc, 0, 0, client.right, view, cards, 0, 0, SRCCOPY);
        SelectObject(cards, oldFont);
        SelectObject(cards, oldBitmap);
        DeleteObject(bitmap);
        DeleteDC(cards);
    }

    // The marks this tab uses and how to read the pictures, named once, under the cards.
    int x = 0;
    const int top = view;
    Fill(dc, RECT{0, top, client.right, client.bottom}, color::kInk);
    Fill(dc, RECT{0, top, client.right, top + 1}, color::kLine);
    const int middle = top + S(kControlsLegend) / 2;
    const auto legend = [&](int kind, const wchar_t* text) {
        const RECT mark{x + S(2), middle - dot / 2, x + S(2) + dot, middle - dot / 2 + dot};
        int textLeft = x + S(16);
        if (kind == 0) Box(dc, mark, color::kNote, color::kNote, 1, 4, true);
        if (kind == 1) Box(dc, mark, color::kInk, color::kNote, 2, 4, true);
        if (kind == 2) textLeft = x;
        if (kind == 3) {  // pressed: white in an amber ring
            Box(dc, RECT{x, middle - S(6), x + S(12), middle + S(6)}, color::kInk, RGB(255, 184, 51), 2, 12, true);
            Box(dc, RECT{x + S(3), middle - S(3), x + S(9), middle + S(3)}, color::kPaper, color::kPaper, 1, 6, true);
        }
        if (kind == 4) {  // let go: an amber arrow up
            HPEN pen = CreatePen(PS_SOLID, S(2), RGB(255, 184, 51));
            HGDIOBJ old = SelectObject(dc, pen);
            const int ax = x + S(6);
            MoveToEx(dc, ax, middle + S(6), nullptr);
            LineTo(dc, ax, middle - S(6));
            MoveToEx(dc, ax - S(4), middle - S(2), nullptr);
            LineTo(dc, ax, middle - S(6));
            LineTo(dc, ax + S(5), middle - S(1));
            SelectObject(dc, old);
            DeleteObject(pen);
        }
        RECT t{textLeft, top, textLeft + S(260), client.bottom};
        Write(dc, text, t, color::kDim, DT_SINGLELINE | DT_VCENTER, g_small);
        HGDIOBJ old = SelectObject(dc, g_small);
        SIZE size{};
        GetTextExtentPoint32W(dc, text, static_cast<int>(std::wcslen(text)), &size);
        SelectObject(dc, old);
        x = textLeft + size.cx + S(22);
    };
    legend(3, L"Press, hold");
    if (l.letGo) legend(4, L"Let go");
    if (l.untested) legend(0, L"Not tested yet");
    if (l.changing) legend(1, L"Changing soon");
    if (l.off) legend(2, L"Off by default");
}

// One timer for the shown tab: each visible card whose clip has a frame due is repainted.
void TickClips(HWND window) {
    if (g_page != kControlsPage || !IsWindowVisible(window) || IsIconic(g_window)) return;
    RECT client;
    GetClientRect(window, &client);
    const ControlsLayout l = LayOutControls(client.right);
    const int view = ControlsView(window);
    const uint64_t now = GetTickCount64();
    for (size_t i = 0; i < l.items.size(); ++i) {
        if (!l.items[i]) continue;
        const auto found = g_clips.find(l.items[i]);
        if (found == g_clips.end() || !found->second.image) continue;  // not painted yet, or none
        const clips::Place& p = l.places[i];
        const int top = p.y - g_controlsScroll;
        if (top + l.grid.clipHeight <= 0 || top >= view) continue;
        if (clips::Step(found->second.play, found->second.delays, now)) {
            RECT r{p.x, std::max(0, top), p.x + p.w, std::min(view, top + l.grid.clipHeight)};
            InvalidateRect(window, &r, FALSE);
        }
    }
}

LRESULT CALLBACK ControlsProc(HWND window, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT paint;
            HDC dc = BeginPaint(window, &paint);
            RECT client;
            GetClientRect(window, &client);
            // Drawn off screen, then copied: no flicker when a frame or the tab changes.
            HDC memory = CreateCompatibleDC(dc);
            HBITMAP bitmap = CreateCompatibleBitmap(dc, client.right, client.bottom);
            HGDIOBJ oldBitmap = SelectObject(memory, bitmap);
            HGDIOBJ oldFont = SelectObject(memory, g_font);
            PaintControls(window, memory, paint.rcPaint);
            const RECT& r = paint.rcPaint;
            BitBlt(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, memory, r.left, r.top, SRCCOPY);
            SelectObject(memory, oldFont);
            SelectObject(memory, oldBitmap);
            DeleteObject(bitmap);
            DeleteDC(memory);
            EndPaint(window, &paint);
            return 0;
        }
        case WM_TIMER:
            if (w == kClipTimer) TickClips(window);
            return 0;
        case WM_VSCROLL: {
            SCROLLINFO info{sizeof(info), SIF_ALL};
            GetScrollInfo(window, SB_VERT, &info);
            int to = g_controlsScroll;
            switch (LOWORD(w)) {
                case SB_LINEUP: to -= S(48); break;
                case SB_LINEDOWN: to += S(48); break;
                case SB_PAGEUP: to -= static_cast<int>(info.nPage); break;
                case SB_PAGEDOWN: to += static_cast<int>(info.nPage); break;
                case SB_THUMBTRACK:
                case SB_THUMBPOSITION: to = info.nTrackPos; break;
                case SB_TOP: to = 0; break;
                case SB_BOTTOM: to = g_controlsHeight; break;
                default: break;
            }
            ScrollControls(to);
            return 0;
        }
        case WM_MOUSEWHEEL:
            ScrollControls(g_controlsScroll - GET_WHEEL_DELTA_WPARAM(w) * S(96) / WHEEL_DELTA);
            return 0;
        default:
            return DefWindowProcW(window, message, w, l);
    }
}

// The clips play while the page is shown, and are freed when it is left.
void ShowControlsClips(bool shown) {
    if (!g_controlsPanel) return;
    if (shown) {
        g_clipFolders = clips::ClipFolders(ExeDir(), g_state.game.empty() ? std::wstring() : WithSlash(g_state.game));
        SetTimer(g_controlsPanel, kClipTimer, kClipTick, nullptr);
        ScrollControls(g_controlsScroll);
    } else {
        KillTimer(g_controlsPanel, kClipTimer);
        FreeClips();
    }
}

void ShowContext(int context) {
    const int was = g_context;
    g_context = std::clamp(context, 0, kContextCount - 1);
    for (HWND tab : g_contextTabs) InvalidateRect(tab, nullptr, FALSE);
    if (g_context != was) {
        FreeClips();  // only the shown tab's clips are kept
        g_controlsScroll = 0;
    }
    ScrollControls(g_controlsScroll);
}

// Settings, Controls: the tabs and the cards under them.
// The Thumb rest pick (Controls page): what thumb_rest.txt holds, as the mod reads it.
void ShowThumbRest() {
    if (!g_thumbRest) return;
    const bool exists = !g_state.game.empty() && Exists(g_state.game + L"thumb_rest.txt");
    Pick(g_thumbRest, ThumbRestIndex(exists, exists ? ReadText(g_state.game + L"thumb_rest.txt") : std::string()));
    EnableWindow(g_thumbRest, !g_state.game.empty());
}

// The player changed the Thumb rest pick: thumb_rest.txt (a player's pick, LauncherCore.h
// PlayerPickFiles). Yes takes the file away (no file is Yes).
void ApplyThumbRest() {
    const int index = Picked(g_thumbRest);
    const std::vector<Choice>& choices = ThumbRestChoices();
    if (index < 0 || index >= static_cast<int>(choices.size())) return;
    if (g_state.game.empty()) {
        Message(L"Find the game folder first (System page).", MB_ICONINFORMATION);
        ShowThumbRest();
        return;
    }
    const std::wstring path = g_state.game + L"thumb_rest.txt";
    const char* text = choices[static_cast<size_t>(index)].text;
    const bool ok = text ? WriteText(path, text) : Remove(path);
    if (g_log) g_log->Line(std::string("thumb rest pick: ") + Utf8Of(choices[static_cast<size_t>(index)].label) + (ok ? "" : " (not written)"));
    if (!ok) Message(L"Could not write thumb_rest.txt in the game folder.", MB_ICONERROR);
    ShowThumbRest();
    ShowStatus();  // the warning under Play follows the pick
}

void BuildControlsPage(HWND page) {
    // The title, its seal and painting: PaintPage (LauncherArt.h HeaderOf).
    // The first view's header: the start line under the title, Understood at the right and Don't
    // show again beside it, hidden until ShowPage shows them (docs/FIRST-RUN-PLAN.md step 1).
    g_startLine = Text(page, controls::kStartLine, 32, 66, 396, 40);
    g_gotIt = Button(page, controls::kGotIt, kWidth - kSideWidth - 32 - 140, 66, 140, 36, kIdGotIt);
    g_dontShow = Make(page, L"BUTTON", controls::kDontShow, BS_AUTOCHECKBOX | WS_TABSTOP,
                      kWidth - kSideWidth - 32 - 140 - 166, 72, 160, 24, kIdDontShow);
    ShowWindow(g_startLine, SW_HIDE);
    ShowWindow(g_gotIt, SW_HIDE);
    ShowWindow(g_dontShow, SW_HIDE);
    g_controlsIntro = Text(page, controls::kIntroLine, 32, 68, 720, 40, nullptr, color::kDim);
    for (int i = 0; i < kContextCount; ++i) {
        g_contextTabs.push_back(Button(page, controls::ContextName(static_cast<controls::Context>(i)), 32 + i * 146,
                                       110, 136, 38, kIdContextBase + i));
    }
    // Controllers without a thumb rest (game/ThumbSense.h): the pick and what it means.
    Tip(Text(page, controls::kThumbRestLabel, 32, 162, 112, 22), controls::kThumbRestTip);
    g_thumbRest = Make(page, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 148, 158, 184, 300,
                       kIdThumbRest);
    SetWindowTheme(g_thumbRest, L"DarkMode_CFD", nullptr);
    for (const Choice& c : ThumbRestChoices()) {
        SendMessageW(g_thumbRest, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(c.label));
    }
    Tip(g_thumbRest, controls::kThumbRestTip);
    Text(page, controls::kThumbRestNote, 340, 154, 420, 40, nullptr, color::kDim);
    g_controlsPanel = CreateWindowExW(0, L"TsvControls", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL, S(32), S(200),
                                      S(728), S(380), page, nullptr, g_instance, nullptr);
    SetWindowTheme(g_controlsPanel, L"DarkMode_Explorer", nullptr);
    ScrollControls(0);
}

// --- Play and Graphics pages -----------------------------------------------------------

// The Headset list: plain names (LauncherCore.h HeadsetList); the player's choice or Windows'
// active one shown, without a word about which.
std::vector<HeadsetEntry> g_headsets;

void FillHeadsets() {
    SendMessageW(g_headset, CB_RESETCONTENT, 0, 0);
    g_headsets = HeadsetList(g_runtimes.paths, g_runtimes.active);
    for (const HeadsetEntry& e : g_headsets) {
        SendMessageW(g_headset, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(e.name.c_str()));
    }
    Pick(g_headset, HeadsetPick(g_headsets, g_state.runtime, g_runtimes.active));
}
void ShowCards() {
    for (HWND card : g_cards) InvalidateRect(card, nullptr, FALSE);
    EnableWindow(g_headset, g_preset != Preset::Flat);
    ShowStatus();
}

// The Blood pick (LauncherCore.h BloodChoices: Normal, Max, None), blood.txt. The one place that makes
// the control: under Play on the home screen for the beta; after it, this call moves to the Settings
// page that should hold it (the owner, 2026-12-18), and nothing else changes.
void BuildBloodPick(HWND page, int x, int y, int width) {
    g_bloodLabel = Text(page, kBloodLabel, x, y + 4, 56, 22, nullptr, color::kDim);
    Tip(g_bloodLabel, kBloodTip);
    g_bloodPick = Make(page, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x + 60, y, width - 60, 300,
                       kIdBloodPick);
    SetWindowTheme(g_bloodPick, L"DarkMode_CFD", nullptr);
    for (const Choice& c : BloodChoices()) {
        SendMessageW(g_bloodPick, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(c.label));
    }
    Tip(g_bloodPick, kBloodTip);
}

// The pick as blood.txt holds it now (no file or no game folder: Normal). Not while its list is open.
void ShowBloodPick() {
    if (!g_bloodPick || SendMessageW(g_bloodPick, CB_GETDROPPEDSTATE, 0, 0)) return;
    const std::wstring path = g_state.game.empty() ? std::wstring() : g_state.game + L"blood.txt";
    const bool exists = !path.empty() && Exists(path);
    Pick(g_bloodPick, BloodIndex(exists, exists ? ReadText(path) : std::string()));
    EnableWindow(g_bloodPick, !g_state.game.empty());
}

// The player changed the Blood pick: blood.txt (a player's pick, LauncherCore.h PlayerPickFiles), its
// level word only; Normal with nothing else in the file takes the file away (no file is Normal).
void ApplyBloodPick() {
    const int index = Picked(g_bloodPick);
    const std::vector<Choice>& choices = BloodChoices();
    if (index < 0 || index >= static_cast<int>(choices.size())) return;
    if (g_state.game.empty()) {
        Message(L"Find the game folder first (System page).", MB_ICONINFORMATION);
        ShowBloodPick();
        return;
    }
    const std::wstring path = g_state.game + L"blood.txt";
    const bool exists = Exists(path);
    const std::string text = BloodFileText(exists, exists ? ReadText(path) : std::string(), index);
    const bool ok = !text.empty() ? WriteText(path, text) : (!exists || Remove(path));
    if (g_log) g_log->Line(std::string("blood pick: ") + Utf8Of(choices[static_cast<size_t>(index)].label) + (ok ? "" : " (not written)"));
    if (!ok) Message(L"Could not write blood.txt in the game folder.", MB_ICONERROR);
    ShowBloodPick();
}

HWND g_homeRelease = nullptr;  // the version, under the name on the home screen

#ifndef TSUSHIMAVR_VERSION
#define TSUSHIMAVR_VERSION "0.1.0"
#endif
#ifndef TSUSHIMAVR_COMMIT
#define TSUSHIMAVR_COMMIT ""
#endif

// "Alpha 0.1.0 RC1  ·  build 4f29bcb": the release in the game folder, or this launcher's own
// build (LauncherCore.h VersionLine).
std::wstring HomeVersion() {
    const std::wstring& game = g_state.game;
    if (!game.empty()) {
        const installer::Local local = installer::ReadLocal(Exists(game + L"tsushimavr.asi"), ReadText(game + kManifest),
                                                            ReadText(game + installer::kInstalledPath));
        if (local.manifest) return VersionLine(local.tag, local.commit, TSUSHIMAVR_VERSION);
    }
    return VersionLine("", TSUSHIMAVR_COMMIT, TSUSHIMAVR_VERSION);
}

// The home screen: the name, Controls and Settings, the Install/Update banner when there is
// one, the big Play button with one line under it (and one fix when something stops VR), and
// the headset's software, small. Everything else is in Settings.
void BuildHomePage(HWND page) {
    // The name (the seal 元, the title in spaced capitals, the gold rule) and the two paintings are
    // PaintHome's (the ink look); the version under the name, left of Controls and Settings.
    g_homeRelease = Make(page, L"STATIC", L"", SS_LEFT | SS_NOPREFIX, 100, 76, 460, 22, 0, g_small);
    g_textColors[g_homeRelease] = color::kDim;
    Button(page, L"Controls", kWidth - 40 - 140 - 10 - 140, 34, 140, 42, kIdControls);
    Button(page, L"Settings", kWidth - 40 - 140, 34, 140, 42, kIdSettings);

    g_banner = CreateWindowExW(WS_EX_CONTROLPARENT, L"TsvCard", L"", WS_CHILD | WS_CLIPSIBLINGS, S(48), S(128),
                               S(kWidth - 96), S(64), page, nullptr, g_instance, nullptr);
    g_bannerText = Make(g_banner, L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS | SS_NOPREFIX, 24, 22, kWidth - 96 - 230, 22, 0);
    g_bannerButton = Button(g_banner, L"Update", kWidth - 96 - 24 - 170, 12, 170, 40, kIdBanner);

    // Play: the primary button, but not a shout (the owner, bout 132: "a little smaller").
    const int playTop = kHomePlayTop, playHeight = kHomePlayHeight, playWidth = 232;
    g_playButton = Make(page, L"BUTTON", L"Play", BS_DEFPUSHBUTTON | WS_TABSTOP, (kWidth - playWidth) / 2, playTop,
                        playWidth, playHeight, kIdPlay, g_huge);
    // The Blood pick, right under Play and as wide (the owner, 2026-12-18: "under the play button
    // for the beta"); then the mode line and the status line.
    BuildBloodPick(page, (kWidth - playWidth) / 2, playTop + playHeight + 10, playWidth);
    // Between the two paintings (PaintHome: the left one ends at 256, the right one starts at 652).
    g_modeLine = Make(page, L"STATIC", L"", SS_CENTER | SS_NOPREFIX, 266, playTop + playHeight + 18 + kHomeBloodRow,
                      kWidth - 532, 22, 0);
    g_homeStatus = Make(page, L"STATIC", L"Checking...", SS_CENTER | SS_ENDELLIPSIS | SS_NOPREFIX, 266,
                        playTop + playHeight + 48 + kHomeBloodRow, kWidth - 532, 26, 0, g_bold);
    g_homeFix = Button(page, L"", kWidth / 2 - 176, kHomeButtonsTop, 200, 40, kIdHomeFix);
    g_homeRecheck = Button(page, L"Recheck", kWidth / 2 + 36, kHomeButtonsTop, 140, 40, kIdRecheck);
    g_thumbWarn = Button(page, kThumbRestWarning, kWidth / 2 - 140, kHomeButtonsTop, 280, 40, kIdThumbWarn);
    Tip(g_thumbWarn, L"Your Thumb rest pick does not match what your controllers reported in the last game. "
                     L"Opens Controls, where the Thumb rest pick is.");
    ShowWindow(g_thumbWarn, SW_HIDE);

    g_cancelSkip = Button(page, L"Stop", kWidth / 2 - 100, kHomeButtonsTop, 200, 40, kIdCancelSkip);
    ShowWindow(g_cancelSkip, SW_HIDE);
    // The safe mode launcher (--safe, or Shift): the mod's safe mode start, and Flat.
    g_safeStart = Button(page, L"Safe", kWidth / 2 - 210, kHomeButtonsTop + 52, 200, 40, kIdSafeStart);
    g_playFlat = Button(page, L"Flat", kWidth / 2 + 10, kHomeButtonsTop + 52, 200, 40, kIdPlayFlat);
    Tip(g_playFlat, L"Play flat, on the screen: the mod does nothing.");
    // The footer: a quiet card with the headset's software and Skip launcher.
    // As wide as Play, under it (the owner, bout 135).
    const int footerWidth = 232;
    HWND footer = CreateWindowExW(WS_EX_CONTROLPARENT, L"TsvCard", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                                  S((kWidth - footerWidth) / 2), S(kHeight - 160), S(footerWidth), S(158), page, nullptr,
                                  g_instance, nullptr);
    Tip(Text(footer, L"Headset", 16, 12, footerWidth - 32, 22, nullptr, color::kDim),
        L"The PC software your headset connects through: Virtual Desktop, SteamVR or Meta Quest Link. Quest Touch controllers.");
    g_headset = Make(footer, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 16, 38, footerWidth - 32, 300,
                     kIdHeadset);
    g_skipHome = Make(footer, L"BUTTON", L"Skip launcher",
                      BS_AUTOCHECKBOX | WS_TABSTOP, 16, 76, footerWidth - 24, 24, kIdSkipHome);
    g_autoUpdate = Make(footer, L"BUTTON", L"Auto update (recommended)",
                        BS_AUTOCHECKBOX | WS_TABSTOP, 16, 102, footerWidth - 24, 24, kIdAutoUpdate);
    SetWindowTheme(g_headset, L"DarkMode_CFD", nullptr);
    Tip(g_skipHome, L"Next time, start the game right away after a 3 s countdown. Hold Shift while opening to see the launcher.");
    Tip(g_autoUpdate, L"Join the rolling beta: get the newest bug fixes and features as they ship. A newer release is "
                      L"downloaded, checked and installed by itself, and the launcher starts again.");
    Tip(g_safeStart, L"Safe start: play once with the mod's extras off.");

    // Your save (save.txt, docs/MOD-SAVE.md): a quiet card left of the footer, as wide.
    HWND saves = CreateWindowExW(WS_EX_CONTROLPARENT, L"TsvCard", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                                 S(48), S(kHeight - 160), S(footerWidth + 24), S(150), page, nullptr, g_instance,
                                 nullptr);
    Tip(Text(saves, L"Your save", 16, 12, footerWidth - 8, 22, nullptr, color::kDim),
        L"Where the game saves while you play Genkō: Fallen Tsushima. The mod's saves are kept in the game folder, in "
        L"TsushimaVR Save, so your original saves in Documents are never written.");
    std::vector<const wchar_t*> labels;
    for (const Choice& c : SaveChoices()) labels.push_back(c.label);
    g_saveChoice = Make(saves, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 16, 38, footerWidth - 8,
                        300, kIdSaveChoice);
    SetWindowTheme(g_saveChoice, L"DarkMode_CFD", nullptr);
    for (const wchar_t* label : labels) SendMessageW(g_saveChoice, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
    Tip(g_saveChoice,
        L"Carry my save over: play from TsushimaVR Save in the game folder; the first time, your saves are copied "
        L"into it (the originals are only read).\nStart fresh: the same folder, empty the first time: a new game.\n"
        L"Use my original save: the game's own save folder in Documents (the mod can change it).\n"
        L"Read only: save.txt in the game folder holds it (carry, fresh or original); edit it to change it "
        L"(docs/MOD-SAVE.md).");
    Tip(Button(saves, L"Saves", 16, 84, footerWidth - 8, 34, kIdOpenSaves),
        L"Open the folder your saves are in with this choice.");
    Tip(g_cancelSkip, L"Stop the countdown and stay in the launcher.");
}

void ShowHeadset();  // below

void ShowProfile() {
    const Profile& p = g_editingFlat ? g_state.flatProfile : g_state.vr;
    Check(g_profileVr, !g_editingFlat);
    Check(g_profileFlat, g_editingFlat);
    Check(g_own, p.own);
    Pick(g_display, 0);  // Window only
    int resolution = -1;
    for (size_t i = 0; i < g_resolutions.size(); ++i) {
        if (g_resolutions[i] == std::make_pair(p.width, p.height)) resolution = static_cast<int>(i);
    }
    if (resolution < 0) {
        g_resolutions.push_back({p.width, p.height});
        wchar_t text[40];
        std::swprintf(text, 40, L"%u x %u", p.width, p.height);
        SendMessageW(g_resolution, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text));
        resolution = static_cast<int>(g_resolutions.size()) - 1;
    }
    Pick(g_resolution, resolution);
    Pick(g_upscaler, static_cast<int>(p.upscaler));
    Pick(g_upscale, static_cast<int>(p.upscale));
    Pick(g_aa, static_cast<int>(p.aa));
    Pick(g_quality, static_cast<int>(p.quality));
    Check(g_vsync, p.vsync);
    Check(g_lens, p.lensOff);
    for (HWND control : {g_resolution, g_upscaler, g_upscale, g_aa, g_quality, g_vsync,
                         g_frameGen, g_lens}) {
        EnableWindow(control, !p.own);
    }
    EnableWindow(g_upscale, !p.own && p.upscaler != 0);
    // The owner (2026-12-14): VSync means nothing in VR (the headset paces the frames), so the
    // VR profile hides it; its Frame gen box is the game's frame generation per eye (game-fg, set
    // in ShowHeadset), and its VR upscaling pick stands in for the game's
    // Upscaler and Anti-aliasing. Flat keeps all of them as they were.
    const bool flat = g_editingFlat;
    for (HWND control : {g_vsync, g_upscaler, g_upscale, g_aa, g_upscalerLabel, g_upscaleLabel, g_aaLabel}) {
        if (control) ShowWindow(control, flat ? SW_SHOW : SW_HIDE);
    }
    for (HWND control : {g_vrAa, g_vrAaLabel}) {
        if (control) ShowWindow(control, flat ? SW_HIDE : SW_SHOW);
    }
    SetWindowTextW(g_frameGen, flat ? kFrameGenFlatLabel : kFrameGenVrLabel);
    SetWindowPos(g_frameGen, nullptr, S(flat ? 160 : 32), S(kToggleRowY), S(flat ? 140 : 300), S(24),
                 SWP_NOZORDER | SWP_NOACTIVATE);
    ShowWindow(g_frameGen, flat ? SW_SHOW : SW_HIDE);  // VR: no box; frame generation is picked in the game's own menu
    if (flat) {
        Check(g_frameGen, p.frameGen);
        EnableWindow(g_vsync, !p.own);
        EnableWindow(g_frameGen, !p.own);
    }
    for (HWND box : {g_profileVr, g_profileFlat, g_own, g_vsync, g_frameGen, g_lens}) {
        InvalidateRect(box, nullptr, TRUE);
    }
    ShowHeadset();
}

// A mod file's text as it is on disk, with a space after it (so that an empty file that is
// there is not empty); empty when there is no file. Only read: the launcher never writes it.
std::string SettingText(const wchar_t* file) {
    return g_state.game.empty() || !Exists(g_state.game + file) ? std::string()
                                                                : ReadText(g_state.game + file) + " ";
}

// The experimental Headset and Scale (Graphics page, HeadsetPresets.h): what resolution.txt
// holds, the size per eye it gives, and the anti-aliasing note. Auto is `eye`, the runtime's own
// eye size (tsushimavr_headset.txt, written by the mod at each start with the headset).
constexpr const wchar_t* kResolutionFile = L"resolution.txt";

// Writes the player's pick to resolution.txt. Only from a change of the Headset or the Scale, or
// when an older launcher's Auto (`size` from the 16:9 size) is turned into `eye <pct>`.
bool WriteHeadsetPick(const headsetpick::Pick& pick) {
    if (g_state.game.empty()) return false;
    const std::wstring path = g_state.game + kResolutionFile;
    const std::string text = headsetpick::FileText(pick);
    const bool ok = !text.empty() && WriteText(path, text);
    if (g_log) {
        g_log->Line(std::string("headset pick: ") + headsetpick::kPresets[pick.preset].key + " " +
                    std::to_string(pick.percent) + "%" + (ok ? "" : " (not written)"));
    }
    return ok;
}

void ShowHeadset() {
    if (!g_headsetTable) return;
    const Profile& vr = g_state.vr;
    const bool exists = !g_state.game.empty() && Exists(g_state.game + kResolutionFile);
    const headsetpick::Read read =
        headsetpick::ReadFile(exists, exists ? ReadText(g_state.game + kResolutionFile) : std::string());
    // The runtime's own eye size at the last start (the mod writes it), for Auto.
    const tsv::headsetres::Known known = g_state.game.empty()
                                        ? tsv::headsetres::Known{}
                                        : tsv::headsetres::ParseKnown(ReadText(g_state.game + L"tsushimavr_headset.txt"));
    const uint32_t eyeW = known.eyes[0].width, eyeH = known.eyes[0].height;
    if (read.stale) WriteHeadsetPick(read.pick);
    SendMessageW(g_headsetTable, CB_RESETCONTENT, 0, 0);
    for (const headsetpick::Preset& p : headsetpick::kPresets) {
        SendMessageW(g_headsetTable, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(p.label));
    }
    std::wstring readout;
    if (read.other) {
        const std::wstring words(read.words.begin(), read.words.end());
        const std::wstring line = L"As in resolution.txt: " + words;
        SendMessageW(g_headsetTable, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
        Pick(g_headsetTable, headsetpick::kPresetCount);
        readout = words == L"off"
                      ? L"resolution.txt holds \"off\": the game's own 16:9 size, not the headset's. Pick Auto or a "
                        L"headset to replace it."
                      : L"resolution.txt holds \"" + words + L"\" (set by hand). Pick a headset or a scale to replace it.";
    } else {
        Pick(g_headsetTable, read.pick.preset);
        readout = headsetpick::Readout(read.pick, eyeW, eyeH);
        if (read.missing) readout += L" Written at Play.";
    }
    Pick(g_resolutionScale, std::max(0, headsetpick::ScaleIndex(read.pick.percent)));
    SetText(g_headsetInfo, readout, color::kDim);
    const bool native = NativeStereoOn(SettingText(L"native_stereo.txt"));
    if (g_nativeStereo) {
        const std::string text = SettingText(L"native_stereo.txt");
        Pick(g_nativeStereo, NativeStereoIndex(!text.empty(), text));
        EnableWindow(g_nativeStereo, !g_state.game.empty());
    }
    const bool pairs = !SettingText(L"stereo_on.txt").empty();
    const bool perEyeFsr = UpscalePerEye(SettingText(L"upscale.txt"));
    const VrAaPick vrAa = ChooseVrAa(native, pairs, g_system.Kind(),
                                     HighPixels(SettingText(kResolutionFile), vr.height),
                                     ParseVrAa(SettingText(L"vr_aa.txt")), perEyeFsr, LastRunFailures(g_state.game));
    SetText(g_guardNote, VrAaNote(vrAa, native, pairs, g_system.Kind(), perEyeFsr, LastRunFailures(g_state.game)),
            color::kNote);
    // The VR upscaling pick (vr_aa.txt) as the file is, and the VR Frame generation box (game-fg: the
    // VR profile's game Frame Generation), only with native stereo and an FSR (FsrFrameGenAvailable).
    if (g_vrAa) {
        const std::string text = SettingText(L"vr_aa.txt");
        Pick(g_vrAa, VrAaIndex(!text.empty(), text));
        EnableWindow(g_vrAa, !g_state.game.empty());
    }
    if (g_frameGen && !g_editingFlat) {
        Check(g_frameGen, g_state.vr.frameGen);
        EnableWindow(g_frameGen, FALSE);  // VR: picked in the game's own menu (the launcher leaves FrameGen alone)
        InvalidateRect(g_frameGen, nullptr, TRUE);
    }
}

// The player changed the Headset (`fromHeadset`) or the Scale: the pick goes to resolution.txt.
void ApplyHeadsetPick(bool fromHeadset) {
    headsetpick::Pick pick;
    const int preset = Picked(g_headsetTable);
    if (preset < 0 || preset >= headsetpick::kPresetCount) {
        // "As in resolution.txt" picked again: nothing to change. A new scale with it: Auto.
        if (fromHeadset) return;
        pick.preset = headsetpick::kAuto;
    } else {
        pick.preset = preset;
    }
    pick.percent = headsetpick::ScalePercent(Picked(g_resolutionScale));
    if (g_state.game.empty()) {
        Message(L"Find the game folder first (System page).", MB_ICONINFORMATION);
    } else if (!WriteHeadsetPick(pick)) {
        Message(L"Could not write resolution.txt in the game folder.", MB_ICONERROR);
    }
    ShowHeadset();
}

// The player changed the Native stereo pick: native_stereo.txt (a player's pick, LauncherCore.h
// PlayerPickFiles). Off takes the file away.
void ApplyNativeStereo() {
    const int index = Picked(g_nativeStereo);
    const std::vector<Choice>& choices = NativeStereoChoices();
    if (index < 0 || index >= static_cast<int>(choices.size())) return;
    if (g_state.game.empty()) {
        Message(L"Find the game folder first (System page).", MB_ICONINFORMATION);
        ShowHeadset();
        return;
    }
    const std::wstring path = g_state.game + L"native_stereo.txt";
    const char* text = choices[static_cast<size_t>(index)].text;
    const bool ok = text ? WriteText(path, text) : Remove(path);
    if (g_log) g_log->Line(std::string("native stereo pick: ") + Utf8Of(choices[static_cast<size_t>(index)].label) + (ok ? "" : " (not written)"));
    if (!ok) Message(L"Could not write native_stereo.txt in the game folder.", MB_ICONERROR);
    // Sharpness follows: FSR per eye with native stereo when the VR anti-aliasing leaves the game
    // an FSR (Automatic, or an FSR pick), the shipped sharpening without it.
    if (ok) {
        const VrAa forced = ParseVrAa(SettingText(L"vr_aa.txt"));
        SyncNativeUpscale(g_state.game, text != nullptr && NativeStereoOn(text), PerEyeKindFor(forced, g_state.game));
    }
    ShowHeadset();
}

// The player changed the VR upscaling pick (Graphics, VR; the owner, 2026-12-14: FSR is the
// recommended one): vr_aa.txt, a player's pick (PlayerPickFiles). Automatic takes the file away.
// Sharpness follows as at the native stereo pick.
void ApplyVrUpscalingPick() {
    const int index = Picked(g_vrAa);
    const std::vector<Choice>& choices = VrAaChoices();
    if (index < 0 || index >= static_cast<int>(choices.size())) return;
    if (g_state.game.empty()) {
        Message(L"Find the game folder first (System page).", MB_ICONINFORMATION);
        ShowHeadset();
        return;
    }
    const std::wstring path = g_state.game + L"vr_aa.txt";
    const char* text = choices[static_cast<size_t>(index)].text;
    const bool ok = text ? WriteText(path, text) : Remove(path);
    if (g_log) g_log->Line(std::string("vr upscaling pick: ") + Utf8Of(choices[static_cast<size_t>(index)].label) + (ok ? "" : " (not written)"));
    if (!ok) Message(L"Could not write vr_aa.txt in the game folder.", MB_ICONERROR);
    if (ok) {
        const VrAa forced = ParseVrAa(text ? text : "");
        SyncNativeUpscale(g_state.game, NativeStereoOn(SettingText(L"native_stereo.txt")),
                          PerEyeKindFor(forced, g_state.game));
    }
    ShowHeadset();
}

// game-fg: the player ticked the VR profile's Frame generation box: the game's own Frame Generation
// for VR (written at Play, GraphicsValues), which the mod runs per eye (game_fg.txt).
void ApplyVrFrameGen() {
    g_state.vr.frameGen = Checked(g_frameGen);
    if (!g_state.game.empty()) SaveState(g_state);
    if (g_log) g_log->Line(std::string("vr frame generation (the game's, per eye) pick: ") + (g_state.vr.frameGen ? "ticked" : "unticked"));
    ShowHeadset();
}

void ReadProfile() {
    Profile& p = g_editingFlat ? g_state.flatProfile : g_state.vr;
    p.own = Checked(g_own);
    p.display = Display::Windowed;  // Window only
    const int resolution = Picked(g_resolution);
    if (resolution >= 0 && resolution < static_cast<int>(g_resolutions.size())) {
        p.width = g_resolutions[static_cast<size_t>(resolution)].first;
        p.height = g_resolutions[static_cast<size_t>(resolution)].second;
    }
    p.upscaler = static_cast<uint32_t>(std::max(0, Picked(g_upscaler)));
    p.upscale = static_cast<uint32_t>(std::max(0, Picked(g_upscale)));
    p.aa = static_cast<uint32_t>(std::max(0, Picked(g_aa)));
    p.quality = static_cast<Quality>(std::max(0, Picked(g_quality)));
    // VSync is Flat's; the VR Frame gen box is set by ApplyVrFrameGen (game-fg).
    if (g_editingFlat) {
        p.vsync = Checked(g_vsync);
        p.frameGen = Checked(g_frameGen);
    }
    p.lensOff = Checked(g_lens);
}

// Settings, Graphics. The owner (2026-12-14): the Headset and Scale are the main graphics control,
// so they come first, with what they do, native stereo and the upscaling recommendation (FSR 4,
// tested); then the preset cards, and the game's own graphics settings for VR and for flat.
void BuildGraphicsPage(HWND page) {
    // The title, its seal and painting: PaintPage (LauncherArt.h HeaderOf).
    Text(page, kHeadsetScaleIntro, 32, 62, 720, 36);
    int y = 102;
    const auto label = [&](int x, const wchar_t* text) {
        return Text(page, text, x, y + 4, 130, 22, nullptr, color::kDim);
    };
    // EXPERIMENTAL (the owner, 2026-12-12; HeadsetPresets.h, docs/UPSCALE.md): the headset's
    // panel per eye, or the game's own size, at a scale; written to resolution.txt only when the
    // player changes one. U+1F9EA is the test tube that marks them.
    label(32, L"\U0001F9EA Headset");
    g_headsetTable = Combo(page, kIdHeadsetTable, 160, y, 220, {});
    SendMessageW(g_headsetTable, CB_SETDROPPEDWIDTH, S(300), 0);
    label(404, L"\U0001F9EA Scale");
    g_resolutionScale = Combo(page, kIdResolutionScale, 532, y, 220, {});
    for (int i = 0; i < headsetpick::kScaleCount; ++i) {
        const std::wstring text = std::to_wstring(headsetpick::ScalePercent(i)) + L"%";
        SendMessageW(g_resolutionScale, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
    }
    y += 32;
    g_headsetInfo = Text(page, L"", 32, y, 720, 20, nullptr, color::kDim);
    y += 22;
    // EXPERIMENTAL (the owner, 2026-12-12; docs/NATIVE-STEREO.md): both eyes in each frame, a
    // player's pick (native_stereo.txt), with the anti-aliasing to use under it.
    label(32, kNativeStereoLabel);
    g_nativeStereo = Combo(page, kIdNativeStereo, 160, y, 592, {});
    for (const Choice& c : NativeStereoChoices()) {
        SendMessageW(g_nativeStereo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(c.label));
    }
    Tip(g_nativeStereo, L"Experimental: both eyes rendered in each frame, instead of one eye per frame (alternate eye "
                        L"rendering). Heavier; lower the Scale for more speed. Its anti-aliasing is the game's FSR per "
                        L"eye (FSR 4 on a Radeon RX 9000), set at Play; SMAA stays selectable (VR upscaling, below).");
    y += 32;
    Text(page, kNativeStereoNote, 32, y, 720, 20, nullptr, color::kNote);
    y += 20;
    g_guardNote = Text(page, L"", 32, y, 720, 36, nullptr, color::kNote);
    y += 38;
    Text(page, kUpscaleRecommendation, 32, y, 720, 36, nullptr, color::kOk);
    y += 42;
    // The preset cards, shorter than before (the Headset and Scale went above them).
    for (int i = 0; i < static_cast<int>(Preset::Count); ++i) {
        g_cards.push_back(Button(page, PresetText(static_cast<Preset>(i)).name, 32 + i * 146, y, 136, 74,
                                 kIdCardBase + i));
    }
    y += 86;
    Text(page, L"Settings for", 32, y + 2, 110, 22, g_bold);
    g_profileVr = Make(page, L"BUTTON", L"VR", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 150, y, 70, 24,
                       kIdProfileVr);
    g_profileFlat = Make(page, L"BUTTON", L"Flat", BS_AUTORADIOBUTTON, 228, y, 70, 24, kIdProfileFlat);
    g_own = Make(page, L"BUTTON", L"Keep my graphics",
                 BS_AUTOCHECKBOX | WS_TABSTOP | WS_GROUP, 340, y, 412, 24, kIdOwn);
    y += 32;
    label(32, L"Display");
    // Window only (the owner, 2026-12-12; LauncherCore.h Display): the headset's size is the
    // Headset and Scale above, never the monitor's.
    g_display = Combo(page, kIdDisplay, 160, y, 220, {kDisplayLabel});
    EnableWindow(g_display, FALSE);
    label(404, L"Resolution");
    g_resolution = Combo(page, kIdResolution, 532, y, 220, {});
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    std::set<std::pair<uint32_t, uint32_t>, std::greater<>> sizes;
    for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &mode); ++i) {
        if (mode.dmPelsWidth >= 1280 && mode.dmPelsHeight >= 720) sizes.insert({mode.dmPelsWidth, mode.dmPelsHeight});
    }
    for (const auto& size : sizes) {
        g_resolutions.push_back(size);
        wchar_t text[40];
        std::swprintf(text, 40, L"%u x %u", size.first, size.second);
        SendMessageW(g_resolution, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text));
    }
    y += 34;
    // Flat: the game's Upscaler and Upscale. VR: the VR upscaling pick (vr_aa.txt) in the same
    // row, FSR first among the recommended (ShowProfile shows one or the other).
    g_upscalerLabel = label(32, L"Upscaler");
    g_upscaler = Combo(page, kIdUpscaler, 160, y, 220, {kUpscalers[0], kUpscalers[1], kUpscalers[2], kUpscalers[3]});
    g_upscaleLabel = label(404, L"Upscale");
    g_upscale = Combo(page, kIdUpscale, 532, y, 220,
                      {kUpscaleQualities[0], kUpscaleQualities[1], kUpscaleQualities[2],
                       kUpscaleQualities[3], kUpscaleQualities[4]});
    g_vrAaLabel = label(32, L"VR upscaling");
    g_vrAa = Combo(page, kIdVrAa, 160, y, 592, {});
    for (const Choice& c : VrAaChoices()) SendMessageW(g_vrAa, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(c.label));
    Tip(g_vrAa, L"The game's anti-aliasing and upscaler in VR (vr_aa.txt). Automatic is recommended: with native "
                L"stereo, the game's FSR native AA with each eye its own FSR history (FSR 4 on a Radeon RX 9000, "
                L"tested). On an NVIDIA RTX card Automatic is DLAA with DLSS per eye, on an Intel Arc card XeAA with "
                L"XeSS per eye (both \U0001F9EA untested; if the log says one failed, the next start uses FSR per eye). "
                L"FSR Quality upscaling gives the most frame rate.");
    y += 34;
    g_aaLabel = label(32, L"Anti-aliasing");
    g_aa = Combo(page, kIdAa, 160, y, 220,
                 {kAntiAliasing[0], kAntiAliasing[1], kAntiAliasing[2], kAntiAliasing[3],
                  kAntiAliasing[4], kAntiAliasing[5], kAntiAliasing[6]});
    label(404, L"Quality");
    g_quality = Combo(page, kIdQuality, 532, y, 220,
                      {L"Keep", L"Very High", L"Lighter"});
    // One row: VSync (Flat only), Frame gen (Flat: the game's; VR: the mod's FSR per eye; moved by
    // ShowProfile), No lens effects.
    y = kToggleRowY;
    g_vsync = Make(page, L"BUTTON", L"V-Sync", BS_AUTOCHECKBOX | WS_TABSTOP, 32, y, 120, 24, kIdVsync);
    g_frameGen = Make(page, L"BUTTON", kFrameGenFlatLabel, BS_AUTOCHECKBOX | WS_TABSTOP, 160, y,
                      140, 24, kIdFrameGen);
    g_lens = Make(page, L"BUTTON", L"No lens effects",
                  BS_AUTOCHECKBOX | WS_TABSTOP, 344, y, 200, 24, kIdLens);
    Tip(Button(page, L"Default", 592, y - 6, 160, 34, kIdRestore), L"Put back the graphics you had before the mod.");
    Tip(g_headsetTable, L"Experimental: the game draws each eye at this headset's panel size. Auto is the size your "
                        L"headset's runtime asks for (the eye's own size).");
    Tip(g_resolutionScale, L"Experimental: the size per side on top of the headset (or Auto). 100% is the panel, or "
                           L"the eye's own size; higher is sharper but slower.");
    Tip(g_display, L"The game always runs in a window: the headset gets its own size (Headset and Scale), not the "
                   L"monitor's.");
    Tip(g_own, L"VR: the game's graphics as you set them in the game (VR still needs Window, no V-Sync, no frame "
               L"generation and the VR upscaling). Flat: the graphics you had before the mod.\nWithout it, what you "
               L"change in the game's own menu is still kept, until you change the pick here.");
    Tip(g_vsync, L"Flat only: in VR the headset paces the frames.");
    static const std::wstring frameGenTip = std::wstring(L"Flat: the game's own frame generation.\nVR: ") + kFrameGenVrTip;
    Tip(g_frameGen, frameGenTip.c_str());
    Tip(g_lens, L"No depth of field, motion blur, film grain, vignette or lens flares.");
    Tip(g_resolution, L"The game's window on the desktop. The headset's size is the Headset and Scale above. Dynamic "
                      L"resolution is off in VR.");
}

// --- System page ---------------------------------------------------------------------------
//
// This PC (graphics cards, Windows, the headset's runtime), what the mod needs before Play
// (Preflight.h), and what else runs or hooks the game, with the last start. Players see it.
// The same lines go in the report (MakeReport), so that there is one report.

std::wstring BuildText() {
    const std::wstring label = Wide(modswitch::kPinnedLabel);
    switch (g_build) {
        case Build::Supported: return L"Supported, " + label;
        case Build::Other: return L"Not " + label + L": mod off";
        case Build::Unreadable: return L"Unreadable";
        default: return L"Checking...";
    }
}

// The runtime picked under Headset software, or empty for Windows' active one.
std::wstring ChosenRuntime() {
    return g_headset ? HeadsetRuntime(g_headsets, Picked(g_headset), g_runtimes.active) : std::wstring{};
}

std::vector<preflight::Item> Preflight() {
    preflight::Input in;
    const std::wstring& game = g_state.game;
    in.flat = g_preset == Preset::Flat;
    in.gameFound = !game.empty();
    in.buildText = BuildText();
    in.buildSupported = g_build == Build::Supported;
    in.modInstalled = in.gameFound && Exists(game + L"tsushimavr.asi");
    in.loader = in.gameFound ? AsiLoader(game) : std::wstring{};
    in.vigemInstalled = ServiceInstalled(L"ViGEmBus");
    in.vigemRunning = ServiceRunning(L"ViGEmBus");
    in.vigemAsked = in.gameFound && VigemAsked(game);
    const std::wstring chosen = ChosenRuntime();
    const std::wstring json = chosen.empty() ? g_runtimes.active : chosen;
    if (!json.empty()) {
        in.runtimeName = RuntimeName(json);
        in.runtimeJson = Exists(json);
        const std::wstring library = preflight::LibraryFile(json, preflight::LibraryPath(Wide(ReadText(json))));
        in.runtimeLibrary = !library.empty() && Exists(library);
    }
    in.folderWritable = in.gameFound && FolderWritable(game);
    in.proxies = g_system.proxies;
    {
        // The game's frame generation as its settings have it now (Play turns it off for VR).
        DWORD frameGen = 0, dlssg = 0, size = sizeof(DWORD);
        RegGetValueW(HKEY_CURRENT_USER, GraphicsKey().c_str(), L"FrameGen", RRF_RT_REG_DWORD, nullptr, &frameGen, &size);
        size = sizeof(DWORD);
        RegGetValueW(HKEY_CURRENT_USER, GraphicsKey().c_str(), L"DLSSG", RRF_RT_REG_DWORD, nullptr, &dlssg, &size);
        in.gameFrameGen = frameGen != 0 || dlssg != 0;
        // game-fg: FSR frame generation (not DLSS's) where the mod runs it per eye.
        const bool native = NativeStereoOn(SettingText(L"native_stereo.txt"));
        const VrAa vrAa = ChooseVrAa(native, !SettingText(L"stereo_on.txt").empty(), g_system.Kind(),
                                     HighPixels(SettingText(kResolutionFile), g_state.vr.height),
                                     ParseVrAa(SettingText(L"vr_aa.txt")), UpscalePerEye(SettingText(L"upscale.txt")),
                                     LastRunFailures(game))
                              .aa;
        in.gameFgPerEye = dlssg == 0 && FsrFrameGenAvailable(native, vrAa);
    }
    return preflight::Check(in);
}

Level LevelOf(preflight::Level level) {
    switch (level) {
        case preflight::Level::Ok: return Level::Ok;
        case preflight::Level::Warn: return Level::Note;
        default: return Level::Problem;
    }
}

std::vector<InfoLine> BeforePlay(const std::vector<preflight::Item>& items) {
    std::vector<InfoLine> lines;
    for (const preflight::Item& item : items) lines.push_back({LevelOf(item.level), L"", item.text});
    return lines;
}

// "120 KB, 2026-12-03 21:04", or "none".
std::wstring FileLine(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return L"none";
    FILETIME local{};
    SYSTEMTIME time{};
    FileTimeToLocalFileTime(&data.ftLastWriteTime, &local);
    FileTimeToSystemTime(&local, &time);
    wchar_t text[96];
    std::swprintf(text, 96, L"%llu KB, %04u-%02u-%02u %02u:%02u",
                  ((static_cast<unsigned long long>(data.nFileSizeHigh) << 32) | data.nFileSizeLow) / 1024,
                  time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute);
    return text;
}

// The "This PC" card.
std::vector<InfoLine> PcLines() {
    std::vector<InfoLine> lines;
    const bool gpu = g_system.main >= 0;
    lines.push_back({gpu ? Level::Ok : Level::Note, L"GPU",
                     gpu ? sysinfo::GpuLine(g_system.gpus[static_cast<size_t>(g_system.main)]) : L"not found"});
    std::wstring others;
    for (size_t i = 0; i < g_system.gpus.size(); ++i) {
        if (static_cast<int>(i) != g_system.main) {
            others += (others.empty() ? L"" : L"; ") + sysinfo::GpuLine(g_system.gpus[i]);
        }
    }
    lines.push_back({Level::Ok, L"Other GPUs", others.empty() ? std::wstring(L"none") : others});
    lines.push_back({Level::Ok, L"Windows", g_system.windows});
    const std::wstring& active = g_runtimes.active;
    const std::wstring chosen = ChosenRuntime();
    std::wstring runtime = active.empty() ? std::wstring(L"None set")
                                          : RuntimeName(active) + L", Windows default";
    if (!chosen.empty() && _wcsicmp(chosen.c_str(), active.c_str()) != 0) {
        runtime += L"; mod uses " + RuntimeName(chosen);
    }
    lines.push_back({active.empty() && chosen.empty() ? Level::Problem : Level::Ok, L"OpenXR", runtime});
    return lines;
}

// The "Other programs and the last start" card.
syncstereo::Failure StereoFailure();  // below

std::vector<InfoLine> HistoryLines() {
    std::vector<InfoLine> lines;
    std::wstring clashes;
    bool maybe = false;
    for (const sysinfo::Found& f : g_system.clashes) {
        clashes += (clashes.empty() ? L"" : L", ") + f.name +
                   (f.clash == sysinfo::Clash::Close ? L": close it" : L": overlay");
        maybe = maybe || f.clash == sysinfo::Clash::Maybe;
    }
    lines.push_back({sysinfo::MustClose(g_system.clashes) ? Level::Problem : maybe ? Level::Note : Level::Ok,
                     L"Programs", clashes.empty() ? std::wstring(L"None clash") : clashes});
    std::wstring proxies;
    for (const std::wstring& p : g_system.proxies) proxies += (proxies.empty() ? L"" : L", ") + p;
    lines.push_back({proxies.empty() ? Level::Ok : Level::Note, L"Hooks",
                     proxies.empty() ? std::wstring(L"None") : proxies});
    bool found = false;
    const progress::Progress last = LastStart(g_state.game, &found);
    if (found) {
        std::wstring text = Wide(last.started) + L", reached \"" + Wide(progress::StageName(last.stage)) + L"\"" +
                            (last.exited ? L", closed normally" : L", did not close normally") +
                            (last.safeMode ? L", in safe mode" : L"");
        if (!last.crash.empty()) text += L". Crash: " + Wide(last.crash);
        if (!last.pipeline.empty()) text += L". Making the pipeline: " + Wide(last.pipeline);
        lines.push_back({last.exited && last.crash.empty() ? Level::Ok : Level::Note, L"Last start", text});
    } else {
        lines.push_back({Level::Ok, L"Last start", L"no record"});
    }
    {
        const syncstereo::Failure failure = StereoFailure();
        lines.push_back({failure.there ? Level::Note : Level::Ok, L"Native stereo", StereoFailureLine(failure)});
    }
    if (!g_state.game.empty()) {
        const std::wstring dump = g_state.game + progress::kCrashDumpFile;
        lines.push_back({Exists(dump) ? Level::Note : Level::Ok, L"Crashes",
                         std::wstring(progress::kCrashDumpFile) + L": " + FileLine(dump) + L";  " + kLogFile + L": " +
                             FileLine(g_state.game + kLogFile)});
    }
    return lines;
}

struct InfoRow {
    HWND mark = nullptr, what = nullptr, text = nullptr;
};
std::vector<InfoRow> g_pcRows, g_beforeRows, g_historyRows, g_summaryRows;
HWND g_getViGEmBus = nullptr;
// The owner (2026-12-04): "The system section is too busy. All that stuff needs to be
// collapsed on default, and you can expand it." One summary card; Details shows the three.
HWND g_summaryCard = nullptr, g_detailsButton = nullptr;
std::vector<HWND> g_detailCards;
bool g_systemDetails = false;

// A card with a title and `count` rows; `marks`: a mark before each row instead of a name.
HWND Card(HWND page, const wchar_t* title, int x, int y, int w, int count, bool marks, std::vector<InfoRow>* rows) {
    HWND card = CreateWindowExW(0, L"TsvCard", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, S(x), S(y), S(w),
                                S(34 + count * 21 + 6), page, nullptr, g_instance, nullptr);
    Text(card, title, 16, 9, w - 32, 22, g_bold);
    for (int i = 0; i < count; ++i) {
        const int top = 34 + i * 21;
        InfoRow row;
        row.mark = Text(card, L"", 16, top, 18, 20, g_bold);
        if (!marks) row.what = Text(card, L"", 36, top, 118, 20, nullptr, color::kDim);
        const int left = marks ? 36 : 156;
        row.text = Make(card, L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS | SS_NOPREFIX, left, top, w - left - 14, 20, 0);
        rows->push_back(row);
    }
    return card;
}

void ShowLines(std::vector<InfoRow>& rows, const std::vector<InfoLine>& lines) {
    for (size_t i = 0; i < rows.size(); ++i) {
        InfoRow& row = rows[i];
        const bool shown = i < lines.size();
        for (HWND control : {row.mark, row.what, row.text}) {
            if (control) ShowWindow(control, shown ? SW_SHOW : SW_HIDE);
        }
        if (!shown) continue;
        InfoLine line = lines[i];
        // The last row says how many more there are (the report has them all).
        if (i + 1 == rows.size() && lines.size() > rows.size()) {
            line = {Level::Note, line.what,
                    L"and " + std::to_wstring(lines.size() - rows.size() + 1) + L" more: Copy report lists them all"};
        }
        SetText(row.mark, Mark(line.level), LevelColor(line.level));
        if (row.what) SetText(row.what, line.what, color::kDim);
        SetText(row.text, line.text, line.level == Level::Problem ? color::kProblem : color::kPaper);
    }
}

// The worst of some lines, and how many are at it.
Level Worst(const std::vector<InfoLine>& lines, int* count) {
    Level worst = Level::Ok;
    *count = 0;
    for (const InfoLine& l : lines) {
        if (l.level == worst) ++*count;
        if ((l.level == Level::Problem && worst != Level::Problem) ||
            (l.level == Level::Note && worst == Level::Ok)) {
            worst = l.level;
            *count = 1;
        }
    }
    return worst;
}

// One line a card: its worst mark and a few words.
std::vector<InfoLine> SummaryLines(const std::vector<InfoLine>& pc, const std::vector<InfoLine>& before,
                                   const std::vector<InfoLine>& history) {
    std::vector<InfoLine> lines;
    int n = 0;
    const Level pcLevel = Worst(pc, &n);
    lines.push_back({pcLevel, L"This PC", pc.empty() ? std::wstring(L"not read") : pc[0].text});
    const Level checks = Worst(before, &n);
    lines.push_back({checks, L"Checks",
                     checks == Level::Ok ? L"All " + std::to_wstring(before.size()) + L" passed"
                                         : std::to_wstring(n) + (checks == Level::Problem ? L" to fix" : L" to look at")});
    const Level other = Worst(history, &n);
    lines.push_back({other, L"Other", other == Level::Ok ? std::wstring(L"Nothing in the way")
                                                         : std::to_wstring(n) + L" to look at"});
    return lines;
}

void ShowSystemCards() {
    ShowWindow(g_summaryCard, g_systemDetails ? SW_HIDE : SW_SHOW);
    for (HWND card : g_detailCards) ShowWindow(card, g_systemDetails ? SW_SHOW : SW_HIDE);
    SetWindowTextW(g_detailsButton, g_systemDetails ? L"Less" : L"Details");
}

void ShowSystem() {
    if (g_pcRows.empty()) return;
    const std::vector<preflight::Item> items = Preflight();
    const std::vector<InfoLine> pc = PcLines(), before = BeforePlay(items), history = HistoryLines();
    ShowLines(g_pcRows, pc);
    ShowLines(g_beforeRows, before);
    ShowLines(g_historyRows, history);
    ShowLines(g_summaryRows, SummaryLines(pc, before, history));
    ShowSystemCards();
    bool vigem = false;
    for (const preflight::Item& item : items) {
        // Only when vr_input.txt asks for the legacy virtual pad and ViGEmBus is not there.
        vigem = vigem || (item.level != preflight::Level::Ok && item.fix == preflight::Fix::GetViGEmBus);
    }
    EnableWindow(g_getViGEmBus, vigem);
    ShowWindow(g_getViGEmBus, vigem ? SW_SHOW : SW_HIDE);  // legacy: hidden unless the old pad is asked for
    InvalidateRect(g_getViGEmBus, nullptr, TRUE);
}

void BuildSystemPage(HWND page) {
    // The title, its seal and painting: PaintPage (LauncherArt.h HeaderOf).
    Text(page, L"Game", 32, 70, 100, 22, nullptr, color::kDim);
    g_gamePath = Make(page, L"STATIC", L"", SS_LEFT | SS_PATHELLIPSIS | SS_NOPREFIX, 134, 70, 618, 22, 0);
    g_summaryCard = Card(page, L"Status", 32, 104, 720, 3, false, &g_summaryRows);
    g_detailCards = {Card(page, L"This PC", 32, 104, 720, 4, false, &g_pcRows),
                     Card(page, L"Checks", 32, 236, 720, kBeforeRows, true, &g_beforeRows),
                     Card(page, L"Other", 32, 410, 720, 4, false, &g_historyRows)};
    // Every button in one row (the owner: "put them all in one place, all in one way").
    constexpr int kW = 114, kGap = 7, kY = 540, kH = 34;
    int x = 32;
    const auto next = [&]() { const int at = x; x += kW + kGap; return at; };
    g_detailsButton = Button(page, L"Details", next(), kY, kW, kH, kIdSystemDetails);
    Button(page, L"Recheck", next(), kY, kW, kH, kIdRecheck);
    Tip(Button(page, L"Browse", next(), kY, kW, kH, kIdBrowse), L"Find the game folder by hand.");
    Tip(Button(page, L"Report", next(), kY, kW, kH, kIdCopyReport), L"Copy the report (the Help page's), for a bug report.");
    Tip(Button(page, L"OpenXR", next(), kY, kW, kH, kIdOpenXrHelp), L"How to set your headset's software as the OpenXR runtime.");
    // ViGEmBus is legacy (2026-12-15: the controls come from OpenXR, no driver): its button, last, shows
    // only when vr_input.txt asks for the old virtual pad and the driver is missing (ShowSystemCards).
    g_getViGEmBus = Button(page, L"ViGEmBus", next(), kY, kW, kH, kIdGetViGEmBus);
    Tip(g_getViGEmBus, L"Legacy: only for vr_input.txt vigem. The mod needs no gamepad driver.");
    ShowSystemCards();
}

// --- Help page ---------------------------------------------------------------------------

std::wstring ReleaseText() {
    // The game folder's first: that is the release the game loads.
    for (const std::wstring& dir : {g_state.game, ExeDir()}) {
        if (dir.empty()) continue;
        const installer::Local local =
            installer::ReadLocal(true, ReadText(dir + kManifest), ReadText(dir + installer::kInstalledPath));
        if (!local.tag.empty()) return Wide(local.tag);
        const std::string commit = ReleaseCommit(ReadText(dir + kManifest));
        if (!commit.empty()) return Wide(commit.substr(0, 7));
    }
    return {};
}

// The end of a file that may be large and still being written.
std::string ReadEnd(const std::wstring& path, LONGLONG bytes) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return {};
    LARGE_INTEGER size{};
    GetFileSizeEx(file, &size);
    LARGE_INTEGER start{};
    start.QuadPart = std::max<LONGLONG>(0, size.QuadPart - bytes);
    SetFilePointerEx(file, start, nullptr, FILE_BEGIN);
    std::string text(static_cast<size_t>(size.QuadPart - start.QuadPart), '\0');
    DWORD read = 0;
    if (!text.empty() && ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &read, nullptr)) {
        text.resize(read);
    } else {
        text.clear();
    }
    CloseHandle(file);
    return text;
}

std::wstring MakeReport() {
    ReportInput in;
    in.release = ReleaseText();
    in.checks = g_checks;
    in.flat = g_preset == Preset::Flat;
    in.runtime = ChosenRuntime();
    in.vr = g_state.vr;
    // The System page's lines: one report for both pages.
    in.beforePlay = BeforePlay(Preflight());
    in.system = PcLines();
    for (const InfoLine& line : HistoryLines()) in.system.push_back(line);
    if (g_system.Nvidia()) {
        in.system.push_back({Level::Ok, L"NVIDIA", L"the VR graphics turn off Reflex and frame generation (DLSS FG)"});
    }
    if (g_update.state != installer::UpdateState::Off) {
        in.system.push_back({Level::Ok, L"Updates",
                             installer::UpdateLine(g_update.state, g_update.local, g_update.result.latest.tag,
                                                   g_update.result.error)});
    }
    if (g_log) in.system.push_back({Level::Ok, L"Launcher log", g_log->Path()});
    if (!g_state.game.empty()) {
        for (const Setting& s : Settings()) {
            if (Exists(g_state.game + s.file)) in.files.push_back(s.file);
        }
        for (const wchar_t* own : {modswitch::kFlatFile, modswitch::kRuntimeFile}) {
            if (Exists(g_state.game + own)) in.files.push_back(own);
        }
        std::wstring tail = Wide(LastLines(ReadEnd(g_state.game + kLogFile, 64 * 1024), 40));
        // An edit box needs CR LF.
        std::wstring crlf;
        for (wchar_t c : tail) {
            if (c == L'\n' && (crlf.empty() || crlf.back() != L'\r')) crlf += L'\r';
            crlf += c;
        }
        in.logTail = crlf;
    }
    return Report(in);
}

void BuildHelpPage(HWND page) {
    // The title, its seal and painting: PaintPage (LauncherArt.h HeaderOf).
    Text(page, L"Version", 32, 72, 90, 22, nullptr, color::kDim);
    g_versionText = Make(page, L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS | SS_NOPREFIX, 124, 72, 470, 22, 0);
    Tip(Button(page, L"Updates", 602, 66, 150, 34, kIdCheckUpdates), L"Check for a newer release now.");
    struct Line { const wchar_t* button; int id; const wchar_t* text; };
    const Line lines[] = {
        {L"Log", kIdOpenLog, L"Open tsushimavr.log, from the last game."},
        {L"Report", kIdCopyReport, L"Copy the text below, for a bug report."},
        {L"Folder", kIdOpenFolder, L"Open the game folder: where the mod, its settings and logs are."},
        {L"Guide", kIdGuide, L"What the mod needs, how to install and update."},
        {L"Calibrate", kIdCalibrate, L"Show the T-pose panel in the game again."},
    };
    int x = 32;
    const int y = 114;
    for (const Line& line : lines) {
        Tip(Button(page, line.button, x, y, 136, 36, line.id), line.text);
        x += 146;
    }
    g_report = Make(page, L"EDIT", L"", WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                    32, y + 52, 720, 528 - y - 52, 0, g_small);
    SetWindowTheme(g_report, L"DarkMode_Explorer", nullptr);
    Tip(Button(page, L"Uninstall", 32, 540, 150, 34, kIdUninstall), L"Remove the mod and put back your own graphics.");
    g_developer = Make(page, L"BUTTON", L"Developer: list the mod's switch files (read only)",
                       BS_AUTOCHECKBOX | WS_TABSTOP, 200, 545, 420, 24, kIdDeveloper);
    Tip(g_developer, L"Adds the Mod page: every .txt switch the mod reads, what it does and what its file says, with "
                     L"buttons that open the game folder or a file. The launcher never changes them: the mod owns its "
                     L"settings (docs/MOD-SETTINGS.md).");
}

// --- Actions ---------------------------------------------------------------------------

void Message(const std::wstring& text, UINT icon = MB_ICONINFORMATION) {
    MessageBoxW(g_window, text.c_str(), kProductName, MB_OK | icon);
}

void Open(const std::wstring& what) {
    ShellExecuteW(g_window, L"open", what.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// Writes the launcher's own choices: its settings file, Play flat or VR, the headset software,
// and the game's graphics. Never a mod switch file (2026-12-10: the mod owns its settings; before,
// this wrote every setting's file at each Save and Play). False if something could not be.
bool Save(bool quiet) {
    if (g_state.game.empty()) {
        Message(L"Choose the game folder first.", MB_ICONWARNING);
        return false;
    }
    ReadProfile();
    g_state.flat = g_preset == Preset::Flat;
    g_state.runtime = ChosenRuntime();

    std::wstring failed;
    const std::wstring flatPath = g_state.game + modswitch::kFlatFile;
    if (!(g_state.flat ? WriteText(flatPath, "") : Remove(flatPath))) failed += L"• flat_mode.txt\n";
    const std::wstring runtimePath = g_state.game + modswitch::kRuntimeFile;
    if (!(g_state.runtime.empty() ? Remove(runtimePath) : WriteText(runtimePath, Utf8(g_state.runtime) + "\n"))) {
        failed += L"• xr_runtime.txt\n";
    }
    if (!SaveState(g_state)) failed += std::wstring(L"• ") + kStateFile + L"\n";
    if (!failed.empty()) {
        Message(L"These could not be written in the game folder:\n\n" + failed, MB_ICONERROR);
        return false;
    }
    std::wstring graphics;
    if (GameRunning()) {
        graphics = L"The game is running, so its graphics settings were not changed.";
    } else {
        std::wstring error;
        graphics = ApplyGraphics(&g_state, g_state.flat, g_system.Nvidia(), &error) ? L"" : error;
    }
    if (!graphics.empty()) Message(L"Saved. " + graphics, MB_ICONWARNING);
    else if (!quiet) Message(L"Saved.");
    ShowStatus();
    return true;
}

// forceSafe: the safe mode launcher's Safe mode start (the extras off for this one start).
// Once (per kSavesWarning), before a VR start: the mod can break saves from here on. True: play.
bool AcceptSavesWarning() {
    if (g_state.savesWarned >= kSavesWarning) return true;
    const std::wstring folder = SaveFolder();
    const bool own = SaveChoiceNow() != static_cast<int>(modsave::Choice::Original);
    for (;;) {
        const std::wstring text =
            std::wstring(L"From here on, the mod can break your saves.\n\n"
                         L"The coming updates change the game's own progress (they complete story tasks, "
                         L"free and retake villages).\n\n") +
            (own ? std::wstring(L"The mod plays from its own save folder (Your save, on the home screen): your "
                                L"original saves in Documents are only read, never written.\n\n")
                 : std::wstring(L"Your save is set to your original save: back up your save folder first, and "
                                L"play the mod on a fresh save slot, not your main playthrough.\n\n")) +
            (folder.empty() ? std::wstring() : L"Your saves: " + folder + L"\n\n") +
            L"Yes: I've backed up, play.\nNo: open the save folder.\nCancel: not now.";
        const int answer = MessageBoxW(g_window, text.c_str(), (std::wstring(kProductName) + L": your saves").c_str(),
                                       MB_YESNOCANCEL | MB_ICONWARNING | MB_DEFBUTTON2);
        if (answer == IDYES) {
            g_state.savesWarned = kSavesWarning;
            if (!g_state.game.empty()) SaveState(g_state);
            return true;
        }
        if (answer == IDNO && !folder.empty()) {
            ShellExecuteW(g_window, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            continue;  // ask again once they have looked
        }
        return false;
    }
}

void Play(bool forceSafe = false) {
    if (GameRunning()) {
        Message(L"The game is already running.");
        return;
    }
    CloseStaleCrashVideo();  // a crash-report helper left from the last run keeps Steam from starting it
    if (g_preset != Preset::Flat && !AcceptSavesWarning()) return;
    ShowStatus();
    // RivaTuner and the like hook the game's Present as the mod does.
    g_system.clashes = sysinfo::FindClashes(RunningPrograms());
    if (sysinfo::MustClose(g_system.clashes) &&
        MessageBoxW(g_window, (sysinfo::CloseWarning(g_system.clashes) + L"\n\nPlay anyway?").c_str(),
                    kProductName, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    const bool flat = g_preset == Preset::Flat;
    if (!flat && Blockers(g_checks, false) > 0) {
        std::wstring list;
        for (const StatusCheck& c : g_checks) {
            if (c.level == Level::Problem && c.needed) list += std::wstring(L"• ") + c.what + L": " + c.detail + L"\n";
        }
        if (MessageBoxW(g_window, (L"VR will not work yet:\n\n" + list + L"\nStart the game anyway?").c_str(),
                        kProductName, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
            return;
        }
    }
    // The last start never showed the headset a frame: offer the core of the mod only.
    bool safe = forceSafe && !flat;
    bool found = false;
    const progress::Progress last = LastStart(g_state.game, &found);
    if (!safe && found && !flat && progress::OfferSafeMode(last, false)) {
        std::wstring text = progress::StartFailed(last, false)
                                ? L"The last start stopped before the headset showed anything"
                                : L"The last start crashed in the NVIDIA driver's shader compiler";
        text += last.crash.empty() ? L"." : L":\n" + Wide(last.crash);
        text += L"\n\nStart in safe mode? The mod's extras (combat, hands, bow, gadgets, room scale, "
                L"stereo, sparks) are off for this start; the view in the headset stays. Your settings "
                L"come back when you open the launcher again.\n\nYes: safe mode.   No: as set.";
        const int answer = MessageBoxW(g_window, text.c_str(), kProductName, MB_YESNOCANCEL | MB_ICONQUESTION);
        if (answer == IDCANCEL) return;
        safe = answer == IDYES;
    }
    if (!Save(true)) return;
    // No choices for the run (2026-12-10): the mod's own files, unless safe mode turns the
    // extras off for this one start (BeginSafeMode). A stale run file never carries over.
    Remove(g_state.game + runoverride::kRunFile);
    if (safe && !BeginSafeMode(g_state.game)) {
        Message(L"Safe mode could not be written in the game folder; the game starts as set.", MB_ICONWARNING);
    }
    // The calibration in the headset before the game (docs/AUTO-CALIBRATION.md); never blocks Play.
    tsv::pregame::BeforeGame(g_window, g_state.game, g_state.runtime, flat, safe);
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(g_window, L"open", L"steam://rungameid/2215430", nullptr,
                                                nullptr, SW_SHOWNORMAL)) <= 32) {
        tsv::pregame::HandOver(g_window, false);
        Message(L"Steam could not be started. Start the game from Steam.", MB_ICONERROR);
        return;
    }
    tsv::pregame::HandOver(g_window, true);  // black in the headset until the game has it
    DestroyWindow(g_window);
}

// docs/AUTO-CALIBRATION.md: the mod picks the file up in the game (now, or when it starts).
void AskCalibration() {
    if (g_state.game.empty()) return;
    if (!WriteText(g_state.game + kCalibrateFile, "")) {
        Message(L"calibrate_now.txt could not be written in the game folder.", MB_ICONERROR);
        return;
    }
    Message(L"A panel in the headset asks for it when you press Play (or in the game). It runs by itself only on the "
            L"first start; after that, Recalibrate on the VR main menu asks again. With the headset on: stand up "
            L"straight, hold your arms out in a T with your hands open, and look ahead. Hold until both "
            L"controllers buzz long (about 3 seconds; a short tick each second). A small wobble only pauses it.\n\n"
            L"Your reach and the view's fallback are written as your own settings. Anything you had "
            L"set by hand is kept next to it as <file>.before_calibration.");
}

void Uninstall() {
    if (g_state.game.empty()) return;
    std::wstring script = ExeDir() + kUninstallScript;
    if (!Exists(script)) script = g_state.game + kUninstallScript;
    if (!Exists(script)) {
        Message(std::wstring(kUninstallScript) + L" was not found next to the launcher or in the game folder.",
                MB_ICONERROR);
        return;
    }
    if (GameRunning()) {
        Message(L"Close the game first.", MB_ICONWARNING);
        return;
    }
    if (MessageBoxW(g_window,
                    L"Remove the mod from the game folder, and put back your own graphics settings?\n\n"
                    L"The launcher closes, and a window shows what was removed.",
                    kProductName, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    std::wstring game = g_state.game;
    if (!game.empty() && game.back() == L'\\') game.pop_back();  // or it escapes the quote
    // The same TsushimaVR-uninstall.bat that players can double-click, next to the script: it starts
    // PowerShell by its full path in System32 (audit 2026-12-07) and passes these arguments on. The
    // launcher itself holds no PowerShell command line, which antivirus heuristics flag (2026-12-21).
    const std::wstring bat = script.substr(0, script.size() - wcslen(kUninstallScript)) + kUninstallBat;
    if (!Exists(bat)) {
        Message(std::wstring(kUninstallBat) + L" was not found next to " + kUninstallScript + L".", MB_ICONERROR);
        return;
    }
    const std::wstring args = L"-GameDir \"" + game + L"\" -Yes -WaitFor " + std::to_wstring(GetCurrentProcessId());
    if (reinterpret_cast<INT_PTR>(
            ShellExecuteW(nullptr, L"open", bat.c_str(), args.c_str(), game.c_str(), SW_SHOWNORMAL)) <= 32) {
        Message(L"The uninstaller could not be started.", MB_ICONERROR);
        return;
    }
    DestroyWindow(g_window);
}

void ShowPage(int index);

void LoadGame() {
    EndSafeMode(g_state.game);
    LoadState(&g_state);
    Check(g_developer, g_state.developer);
    ShowSwitches();
    g_preset = MatchPreset(g_state.vr, g_state.flat);
    FillHeadsets();
    g_editingFlat = g_state.flat;
    ShowProfile();
    ShowCards();
}

// --- Install and update (Installer.h) ------------------------------------------------------
//
// The update check runs once a start (and from Help's "Check for updates"), in a thread. An
// install only ever starts from the player's button, after the dependency check and a Yes.

installer::Local LocalNow(const std::wstring& game) {
    return installer::ReadLocal(Exists(game + L"tsushimavr.asi"), ReadText(game + kManifest),
                                ReadText(game + installer::kInstalledPath));
}

std::string Stamp() {
    SYSTEMTIME t{};
    GetLocalTime(&t);
    char text[32];
    std::snprintf(text, sizeof(text), "%04u%02u%02u-%02u%02u%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
                  t.wSecond);
    return text;
}

// What an install may set aside (the development switches of older builds) and what it must
// never touch (the player's settings and the launcher's own files).
installer::Request MakeRequest(const std::wstring& game, const installer::Release& release, const std::string& sha,
                               bool onlyNewer = false) {
    installer::Request req;
    req.game = WithSlash(game);
    req.expectSha256 = sha;
    req.onlyNewer = onlyNewer;
    req.tag = release.tag;
    req.asset = release.zip.name;
    req.stamp = Stamp();
    // The mod's switch files are never moved, written or set aside by an install or update
    // (2026-12-10): every setting, every shipped default and every development switch is kept.
    for (const Setting& s : Settings()) req.keep.push_back(s.file);
    for (const shipped::Default& d : shipped::All()) req.keep.push_back(d.file);
    for (const wchar_t* dev : DevSwitches()) req.keep.push_back(dev);
    for (const wchar_t* own : {modswitch::kFlatFile, modswitch::kRuntimeFile, kStateFile, L"launcher_dev.txt",
                               shipped::kKnownFile, L"tsushimavr_migrated.txt" /* core/SwitchMigrate.h */}) {
        req.keep.push_back(own);
    }
    req.keep.push_back(progress::kSafeModeFile);
    return req;
}

DWORD WINAPI UpdateCheckThread(LPVOID param) {
    auto* local = static_cast<installer::Local*>(param);
    installer::WinHttp http;
    auto* result = new installer::CheckResult(installer::CheckForUpdate(http, *g_log, *local));
    delete local;
    if (!PostMessageW(g_window, kUpdateChecked, 0, reinterpret_cast<LPARAM>(result))) delete result;
    return 0;
}

void StartUpdateCheck() {
    if (g_state.game.empty() || g_installing) {
        g_update.state = installer::UpdateState::Off;
        return;
    }
    g_update.local = LocalNow(g_state.game);
    g_update.state = installer::UpdateState::Checking;
    auto* local = new installer::Local(g_update.local);
    if (HANDLE thread = CreateThread(nullptr, 0, UpdateCheckThread, local, 0, nullptr)) {
        CloseHandle(thread);
    } else {
        delete local;
        g_update.state = installer::UpdateState::Failed;
    }
}

void WindowsNumbers(unsigned* major, unsigned* build) {
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW version{sizeof(version)};
    if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
        if (auto get = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"))) get(&version);
    }
    *major = version.dwMajorVersion;
    *build = version.dwBuildNumber;
}

std::vector<installer::DepItem> InstallDeps(const installer::Release& release, bool* writable) {
    installer::Deps d;
    WindowsNumbers(&d.windowsMajor, &d.windowsBuild);
    d.gpu = g_system.main >= 0;
    if (d.gpu) d.gpuName = g_system.gpus[static_cast<size_t>(g_system.main)].name;
    d.gameFound = !g_state.game.empty();
    d.build = g_build == Build::Supported ? 1 : g_build == Build::Other ? 2 : g_build == Build::Unreadable ? 3 : 0;
    d.buildLabel = Wide(modswitch::kPinnedLabel);
    d.gameRunning = GameRunning();
    d.vigem = ServiceInstalled(L"ViGEmBus");
    d.runtimes = g_runtimes.paths.size();
    d.writable = d.gameFound && FolderWritable(g_state.game);
    ULARGE_INTEGER free{};
    if (d.gameFound && GetDiskFreeSpaceExW(g_state.game.c_str(), &free, nullptr, nullptr)) d.freeBytes = free.QuadPart;
    d.neededBytes = installer::NeededBytes(release.zip.size);
    *writable = d.writable;
    return installer::DependencyCheck(d);
}

struct InstallOutcome {
    bool ok = false;
    std::string error;
    std::vector<std::string> warnings;
    std::wstring backup;
    bool exeReplaced = false;
    bool elevated = false;
};

struct InstallJob {
    std::wstring game;
    installer::Release release;
    bool writable = true;
    bool onlyNewer = false;  // an update: InstallZip refuses a release not newer than the folder's
};

void PostProgress(void*, size_t done, size_t total) {
    PostMessageW(g_window, kInstallProgress, static_cast<WPARAM>(done), static_cast<LPARAM>(total));
}

// The copy with administrator rights: this exe again, with --install-zip, for that only.
bool InstallElevated(const InstallJob& job, const std::string& zip, InstallOutcome* out) {
    const std::wstring logDir = installer::ParentOf(g_log->Path());
    const std::wstring downloads = logDir + L"download\\";
    CreateDirectoryW(downloads.c_str(), nullptr);
    const std::wstring file = downloads + Wide(job.release.zip.name);
    if (!WriteText(file, zip)) {
        out->error = "the download could not be kept for the copy";
        return false;
    }
    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    std::wstring game = job.game;
    if (!game.empty() && game.back() == L'\\') game.pop_back();
    const std::wstring args = L"--install-zip \"" + file + L"\" --sha256 " + Wide(job.release.zip.sha256) + L" --tag " +
                              Wide(job.release.tag) + L" --game \"" + game + L"\" --log \"" + g_log->Path() + L"\"";
    SHELLEXECUTEINFOW info{sizeof(info)};
    info.fMask = SEE_MASK_NOCLOSEPROCESS;
    info.lpVerb = L"runas";
    info.lpFile = self;
    info.lpParameters = args.c_str();
    info.nShow = SW_HIDE;
    g_log->Line("install: the game folder needs administrator rights: asking Windows for the copy only");
    if (!ShellExecuteExW(&info) || !info.hProcess) {
        out->error = GetLastError() == ERROR_CANCELLED ? "administrator rights were declined, so nothing was changed"
                                                       : "the copy with administrator rights could not start";
        DeleteFileW(file.c_str());
        return false;
    }
    WaitForSingleObject(info.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(info.hProcess, &code);
    CloseHandle(info.hProcess);
    DeleteFileW(file.c_str());
    out->elevated = true;
    if (code != 0) {
        out->error = "the copy with administrator rights failed (the launcher log says why)";
        return false;
    }
    return true;
}

DWORD WINAPI InstallThread(LPVOID param) {
    std::unique_ptr<InstallJob> job(static_cast<InstallJob*>(param));
    auto* out = new InstallOutcome;
    installer::WinHttp http;
    std::string zip, error;
    if (!installer::DownloadRelease(http, *g_log, job->release, &zip, &error, PostProgress, nullptr)) {
        out->error = error;
    } else if (job->writable) {
        HANDLE lock = CreateMutexW(nullptr, FALSE, L"TsushimaVR-install");
        WaitForSingleObject(lock, INFINITE);
        installer::WinFiles files;
        const installer::Result r =
            installer::InstallZip(files, *g_log, zip, MakeRequest(job->game, job->release, job->release.zip.sha256, job->onlyNewer));
        ReleaseMutex(lock);
        CloseHandle(lock);
        out->ok = r.ok;
        out->error = r.error;
        out->warnings = r.warnings;
        out->backup = r.backup;
        out->exeReplaced = r.exeReplaced;
    } else {
        out->ok = InstallElevated(*job, zip, out);
        out->exeReplaced = out->ok;
    }
    if (!PostMessageW(g_window, kInstallDone, 0, reinterpret_cast<LPARAM>(out))) delete out;
    return 0;
}

std::wstring DepText(const std::vector<installer::DepItem>& items) {
    std::wstring text;
    for (const installer::DepItem& i : items) {
        text += (i.level == installer::DepLevel::Ok ? L"✓  " : i.level == installer::DepLevel::Warn ? L"!  " : L"✗  ") +
                i.text + L"\n";
    }
    return text;
}

// The download, the checks and the install, in a thread. `autoRun`: started by Auto update.
void BeginInstall(const installer::Release& release, bool writable, bool onlyNewer, bool autoRun) {
    auto* job = new InstallJob{g_state.game, release, writable, onlyNewer};
    g_installing = true;
    g_autoRun = autoRun;
    g_autoNote.clear();
    g_installProgress = std::wstring(autoRun ? L"Auto update: downloading " : L"Downloading ") + Wide(release.tag) + L"...";
    if (HANDLE thread = CreateThread(nullptr, 0, InstallThread, job, 0, nullptr)) {
        CloseHandle(thread);
    } else {
        delete job;
        g_installing = false;
        g_autoRun = false;
    }
    ShowStatus();
}

void StartInstall() {
    using installer::UpdateState;
    if (g_installing) return;
    if (!g_update.result.hasLatest) {
        Message(L"No release to install was found on GitHub. Press Check for updates on Help and logs.");
        return;
    }
    const installer::Release& release = g_update.result.latest;
    bool writable = true;
    const std::vector<installer::DepItem> deps = InstallDeps(release, &writable);
    const std::wstring tag = Wide(release.tag);
    if (installer::DepsBlock(deps)) {
        Message(std::wstring(kProductName) + L" " + tag + L" cannot be installed yet:\n\n" + DepText(deps), MB_ICONWARNING);
        return;
    }
    const bool update = g_update.state == UpdateState::Available;
    wchar_t size[32];
    std::swprintf(size, 32, L"%.1f MB", static_cast<double>(release.zip.size) / (1024.0 * 1024.0));
    std::wstring text = (update ? L"Update " + std::wstring(kProductName) + L" to " : L"Install " + std::wstring(kProductName) + L" ") + tag + L" in\n" +
                        g_state.game + L"?\n\n" + L"It downloads " + Wide(release.zip.name) + L" (" + size +
                        L") from github.com/endynamoo/tsushimavr, checks it, and puts it in the game folder. "
                        L"Your settings are kept; the files it replaces go to TsushimaVR\\backup-<date>.\n\n" +
                        DepText(deps);
    if (g_update.state == UpdateState::DevBuild || g_update.state == UpdateState::Unknown) {
        text += L"\nThe build in the folder now is not a release: it is replaced (and kept in the backup).\n";
    }
    if (MessageBoxW(g_window, text.c_str(), kProductName, MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    g_log->Line("install: the player chose " + release.tag + " for " + installer::Utf8Of(g_state.game));
    BeginInstall(release, writable, update, false);
}

// A developer's folder: launcher_dev.txt next to the launcher or in the game folder.
bool DevFolder() {
    return g_dev || (!g_state.game.empty() && Exists(WithSlash(g_state.game) + L"launcher_dev.txt"));
}

// Auto update (the home tick): after each update check, when the countdown ends or stops,
// and when the tick is turned on. Installs only a newer release over a release install,
// never a dev setup, never while the game runs or Skip launcher counts down, never with
// administrator rights, and each release once a run. No question: the line says each step.
void MaybeAutoUpdate() {
    if (!g_update.result.hasLatest) {
        g_autoNote.clear();
        return;
    }
    const installer::Release& release = g_update.result.latest;
    installer::AutoInput in;
    in.ticked = g_state.autoUpdate;
    in.state = g_update.state;
    in.dev = DevFolder();
    in.counting = g_countdown >= 0;
    in.installing = g_installing;
    in.triedThisTag = g_autoTried == release.tag;
    in.gameRunning = in.ticked && in.state == installer::UpdateState::Available && GameRunning();
    std::vector<installer::DepItem> deps;
    if (installer::DecideAuto(in) == installer::AutoWhy::Install) {
        deps = InstallDeps(release, &in.writable);
    }
    const installer::AutoWhy why = installer::DecideAuto(in);
    if (why == installer::AutoWhy::Busy) return;  // keep the line as it is (the failure, or the progress)
    g_autoNote = installer::AutoNote(why, release.tag);
    if (why != installer::AutoWhy::Install) {
        if (!g_autoNote.empty()) g_log->Line("auto update: " + installer::Utf8Of(g_autoNote));
        ShowStatus();
        return;
    }
    g_autoTried = release.tag;
    if (installer::DepsBlock(deps)) {
        g_autoNote = L"Auto update " + Wide(release.tag) + L" stopped: ";
        for (const installer::DepItem& d : deps) {
            if (d.level == installer::DepLevel::Block) {
                g_autoNote += d.text;
                break;
            }
        }
        g_log->Line("auto update: " + installer::Utf8Of(g_autoNote));
        ShowStatus();
        return;
    }
    g_log->Line("auto update: installing " + release.tag + " into " + installer::Utf8Of(g_state.game));
    BeginInstall(release, in.writable, true, true);
}

// The launcher as the new version: only the game folder's TsushimaVR.exe, and only if it is
// the one the installed manifest names (the installer checked the zip's copy before moving it
// in; this checks what is on disk now). False: not started.
bool RestartAsNew(const std::string& tag) {
    const std::wstring game = WithSlash(g_state.game);
    const std::wstring exe = game + L"TsushimaVR.exe";
    const installer::Manifest m = installer::ParseManifest(ReadText(game + installer::kManifestPath));
    const std::string want = m.ok ? installer::ManifestSha(m, L"TsushimaVR.exe") : std::string{};
    const std::string data = ReadText(exe);
    if (want.empty() || data.empty() || tsv::archive::Sha256Hex(data) != want) {
        g_log->Line("restart: TsushimaVR.exe does not match the installed manifest: not started");
        return false;
    }
    g_log->Line("restart: TsushimaVR.exe matches the manifest (sha256 " + want + "): starting it with --updated " + tag);
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    std::wstring command = L"\"" + exe + L"\" " + installer::kUpdatedArg + L" " + Wide(tag);
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, game.c_str(), &si, &pi)) {
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    DestroyWindow(g_window);
    return true;
}

void InstallDone(std::unique_ptr<InstallOutcome> out) {
    g_installing = false;
    const bool autoRun = g_autoRun;
    g_autoRun = false;
    const std::string tagA = g_update.result.latest.tag;
    const std::wstring tag = Wide(tagA);
    if (!out->ok) {
        if (autoRun) {
            // No box: the line says why, the old install is as it was, and this release is not
            // tried again in this run (the Update button still is there).
            g_autoNote = L"Auto update " + tag + L" failed: " + Wide(out->error);
            g_log->Line("auto update: failed: " + out->error);
        } else {
            Message(std::wstring(kProductName) + L" " + tag + L" was not installed: " + Wide(out->error) +
                        L".\n\nNothing in the game folder was changed (or it was put back). The launcher log has each "
                        L"step:\n" + g_log->Path(),
                    MB_ICONERROR);
        }
        StartUpdateCheck();
        ShowStatus();
        return;
    }
    LoadGame();  // the tested settings in a folder that has none, as on a first start
    CheckGame();
    g_update.local = LocalNow(g_state.game);
    g_update.state = installer::Decide(g_update.local, &g_update.result.latest, g_update.result.latestCommit);
    const std::wstring release = ReleaseText();
    SetWindowTextW(g_homeRelease, HomeVersion().c_str());
    std::wstring text = std::wstring(kProductName) + L" " + tag + L" is installed.";
    for (const std::string& w : out->warnings) text += L"\n\n! " + Wide(w);
    if (!out->backup.empty()) text += L"\n\nThe files it replaced are in " + out->backup;
    const bool here = _wcsicmp(ExeDir().c_str(), WithSlash(g_state.game).c_str()) == 0;
    if (autoRun) {
        g_log->Line("auto update: " + tagA + " installed");
        if (out->exeReplaced && here && RestartAsNew(tagA)) return;
        g_autoNote = L"Updated to " + tag;
        ShowStatus();
        return;
    }
    if (out->exeReplaced && here) {
        text += L"\n\nThe launcher starts again now, as the new version.";
        Message(text);
        if (RestartAsNew(tagA)) return;
    } else if (!here) {
        text += L"\n\nThe launcher is in the game folder too (TsushimaVR.exe): you can use that one from now on, "
                L"or keep this one.";
        Message(text);
    } else {
        Message(text);
    }
    ShowStatus();
}

void Browse() {
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        return;
    }
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS);
    dialog->SetTitle(L"The game's folder (with GhostOfTsushima.exe)");
    IShellItem* item = nullptr;
    PWSTR path = nullptr;
    if (SUCCEEDED(dialog->Show(g_window)) && SUCCEEDED(dialog->GetResult(&item)) &&
        SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        const std::wstring game = WithSlash(path);
        if (Exists(game + kGameExe)) {
            g_state.game = game;
            LoadGame();
            StartUpdateCheck();
            CheckGame();
        } else {
            Message(L"GhostOfTsushima.exe is not in that folder.", MB_ICONWARNING);
        }
    }
    if (path) CoTaskMemFree(path);
    if (item) item->Release();
    dialog->Release();
}

void RunFix(Fix fix) {
    switch (fix) {
        case Fix::Browse: Browse(); break;
        case Fix::OpenFolder:
            if (!g_state.game.empty()) Open(g_state.game);
            break;
        case Fix::InstallGuide: {
            const std::wstring guide = g_state.game + L"TsushimaVR-INSTALL.md";
            if (!g_state.game.empty() && Exists(guide)) {
                ShellExecuteW(g_window, L"open", L"notepad.exe", (L"\"" + guide + L"\"").c_str(), nullptr,
                              SW_SHOWNORMAL);
            } else {
                Message(L"Press Install on the launcher's home screen: it downloads the latest release from "
                        L"GitHub, checks it and puts it in the game folder. Or unzip the release's zip into the "
                        L"game folder, next to GhostOfTsushima.exe.");
            }
            break;
        }
        case Fix::Install:
        case Fix::Update: StartInstall(); break;
        default:
            if (FixUrl(fix)[0]) Open(FixUrl(fix));
            break;
    }
}

// A graphics pick on the Graphics page: kept at once in the launcher's file, so that a Play
// (the button, or a posted "play" to a launcher started later) and a launcher closed before
// Play both keep it. Before (2026-12-14), a pick lived only in the window until Play or Save:
// a launcher closed with the window's X lost it, and the next start wrote the old profile.
void KeepGraphicsPick() {
    ReadProfile();
    if (g_preset != Preset::Flat) g_preset = MatchPreset(g_state.vr, false);
    ShowProfile();
    ShowCards();
    const bool ok = !g_state.game.empty() && SaveState(g_state);
    if (g_log) {
        g_log->Line(std::string("graphics pick: ") + (g_editingFlat ? "flat" : "vr") + " profile \"" +
                    Utf8(ProfileText(g_editingFlat ? g_state.flatProfile : g_state.vr)) + "\", card " +
                    Utf8(PresetText(g_preset).name) + (ok ? ", kept" : ", not kept (no game folder or file)"));
    }
}

void ChoosePreset(Preset preset) {
    if (preset == Preset::Flat) {
        g_preset = preset;
    } else if (preset == Preset::Custom) {
        if (g_editingFlat) {
            ReadProfile();
            g_editingFlat = false;
            ShowProfile();
        }
        g_preset = MatchPreset(g_state.vr, false);
        ShowPage(1);
    } else {
        g_state.vr = PresetProfile(preset);
        g_preset = preset;
        if (!g_editingFlat) ShowProfile();
    }
    ShowCards();
    // Kept at once, as every graphics pick (KeepGraphicsPick). Flat is flat_mode.txt, at Play.
    if (preset != Preset::Custom && preset != Preset::Flat) {
        const bool ok = !g_state.game.empty() && SaveState(g_state);
        if (g_log) {
            g_log->Line(std::string("graphics pick: card ") + Utf8(PresetText(preset).name) + ", vr profile \"" +
                        Utf8(ProfileText(g_state.vr)) + "\"" + (ok ? ", kept" : ", not kept"));
        }
    }
}

// One report, from Help and logs or System: the checks, the System page's lines, the setting
// files and the end of the log, to the clipboard.
void CopyReport() {
    g_system = FindSystem(g_state.game);  // what runs now
    ShowSystem();
    const std::wstring report = MakeReport();
    SetWindowTextW(g_report, report.c_str());
    bool copied = false;
    if (OpenClipboard(g_window)) {
        EmptyClipboard();
        const size_t bytes = (report.size() + 1) * sizeof(wchar_t);
        if (HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
            if (void* to = GlobalLock(memory)) {
                std::memcpy(to, report.c_str(), bytes);
                GlobalUnlock(memory);
                copied = SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
            }
            if (!copied) GlobalFree(memory);
        }
        CloseClipboard();
    }
    if (copied) {
        Message(L"The report is copied. Paste it into your bug report, with what you did and what went wrong.");
    } else {
        Message(L"The clipboard could not be used. The report is on the Help and logs page: select it there and "
                L"copy it with Ctrl+C.",
                MB_ICONWARNING);
    }
}

// No driver is installed without the player: the button opens ViGEmBus's release page.
void GetViGEmBus() {
    if (MessageBoxW(g_window,
                    L"ViGEmBus is not needed any more: the VR controllers go into the game's own pad. It is only "
                    L"used when vr_input.txt says vigem (the legacy virtual game controller).\n\n"
                    L"Its official release page opens in your browser. Download the .exe of the latest "
                    L"release, run it, and accept its driver. Then press Check again.",
                    kProductName, MB_OKCANCEL | MB_ICONINFORMATION) == IDOK) {
        Open(preflight::kViGEmBusUrl);
    }
}

// native_stereo_failed.txt (game/NativeStereoFailure.h), as it is now.
syncstereo::Failure StereoFailure() {
    if (g_state.game.empty()) return {};
    const std::wstring path = g_state.game + syncstereo::kFailedFile;
    return syncstereo::ParseFailure(Exists(path), ReadText(path));
}

// Native stereo failed at the last start and the player was not told here yet: the reason
// once, and Native stereo off on Yes (native_stereo.txt set aside as native_stereo.txt.off).
void OfferStereoOff() {
    syncstereo::Failure f = StereoFailure();
    if (!ShowStereoFailure(f)) return;
    g_log->Line("native stereo failed at the last start (" + f.when + "): " + f.reason);
    f.seen = true;
    WriteText(g_state.game + syncstereo::kFailedFile, syncstereo::FailureText(f));
    const int answer = MessageBoxW(g_window, StereoFailureBox(f).c_str(), kProductName, MB_YESNO | MB_ICONWARNING);
    // The launcher never changes the mod's files (2026-12-10): Yes opens the game folder, where
    // the player renames native_stereo.txt.
    if (answer == IDYES) {
        g_log->Line("native stereo: the game folder opened (native_stereo.txt is the player's to rename)");
        Open(g_state.game);
    } else {
        g_log->Line("native stereo: left as it is (the next start tries again)");
    }
}

// What Skip launcher decides from (LauncherCore.h DecideSkip).
SkipInput SkipNow() {
    SkipInput in;
    in.enabled = g_state.skipLauncher;
    in.shift = g_startMode.safe;
    in.gameFound = !g_state.game.empty();
    in.gameRunning = in.gameFound && GameRunning();
    in.flat = g_preset == Preset::Flat;
    const progress::Progress last = LastStart(g_state.game, &in.lastFound);
    in.lastStage = static_cast<int>(last.stage);
    in.lastFailed = progress::OfferSafeMode(last, false);
    in.lastSafeMode = last.safeMode;
    in.stereoFailed = ShowStereoFailure(StereoFailure());
    in.checking = g_build == Build::Checking || g_update.state == installer::UpdateState::Checking;
    if (installer::OfferLabel(g_update.state, g_dev)[0] != 0 && g_update.result.hasLatest) {
        in.offeredTag = Wide(g_update.result.latest.tag);
    }
    in.seenTag = g_state.updateSeen;
    in.checks = g_checks;
    return in;
}

void Play(bool forceSafe);

// Once a second while Skip launcher counts down; after it, plays, or says why not.
void SkipTick() {
    if (g_countdown < 0) return;
    if (g_countdown > 0) --g_countdown;
    if (g_countdown > 0) {
        ShowStatus();
        return;
    }
    const SkipWhy why = DecideSkip(SkipNow());
    if (why == SkipWhy::Wait && ++g_countdownWaits < 15) {
        ShowStatus();
        return;
    }
    KillTimer(g_window, kSkipTimer);
    g_countdown = -1;
    if (why == SkipWhy::Skip) {
        g_log->Line("skip launcher: playing as last set");
        ShowStatus();
        Play(false);
        return;
    }
    g_skipNote = why == SkipWhy::Wait ? L"Skip launcher: the checks took too long, so here is the launcher." : SkipText(why);
    g_log->Line("skip launcher: not skipped (" + std::to_string(static_cast<int>(why)) + ")");
    ShowStatus();
    MaybeAutoUpdate();  // the launcher stays open: an update may go in now
}

void CancelSkip() {
    KillTimer(g_window, kSkipTimer);
    g_countdown = -1;
    g_skipNote = L"Skip launcher is on: the countdown was stopped.";
    ShowStatus();
    MaybeAutoUpdate();
}

// Play is the home screen, on the whole window; every other page is a section of Settings,
// with the side bar (Back, the sections) and the bottom bar (Save).
void ShowPage(int index) {
    index = std::clamp(index, 0, kPageCount - 1);
    if (!PageShown(static_cast<Page>(index), DevView())) index = kPlayPage;  // players: never the Mod page
    if (g_page == kGraphicsPage && index != kGraphicsPage) {
        ReadProfile();
        if (g_preset != Preset::Flat) g_preset = MatchPreset(g_state.vr, false);
    }
    g_page = index;
    const bool home = index == kPlayPage;
    for (HWND control : g_settingsChrome) ShowWindow(control, home ? SW_HIDE : SW_SHOW);
    for (size_t i = 0; i < g_nav.size(); ++i) {  // System's children only under an open System
        if (g_nav[i] && !home) {
            const Page item = static_cast<Page>(i);
            ShowWindow(g_nav[i], PageShown(item, DevView()) && NavShown(item, static_cast<Page>(index)) ? SW_SHOW : SW_HIDE);
        }
    }
    for (size_t i = 0; i < g_pages.size(); ++i) {
        ShowWindow(g_pages[i], static_cast<int>(i) == index ? SW_SHOW : SW_HIDE);
    }
    if (index == kModPage) ShowSwitches();
    for (HWND nav : g_nav) {
        if (nav) InvalidateRect(nav, nullptr, FALSE);
    }
    InvalidateRect(g_window, nullptr, TRUE);
    if (home || index == kGraphicsPage) ShowCards();
    if (index == kSystemPage) ShowSystem();
    if (index == kGraphicsPage) ShowHeadset();
    if (index == kHelpPage) SetWindowTextW(g_report, MakeReport().c_str());
    ShowControlsClips(index == kControlsPage);  // the clips play only while it is shown
    if (index == kControlsPage) ShowThumbRest();
    // The first view's start line, Understood and Don't show again; gone once the page is left.
    // Only the tick sets controls_seen (ControlsTable.h): unticked, it opens first next start.
    g_controlsByItself = g_controlsByItself && index == kControlsPage;
    const bool firstView = index == kControlsPage && controls::FirstView(g_state.controlsSeen, g_controlsByItself);
    for (HWND control : {g_startLine, g_gotIt, g_dontShow}) {
        if (control) ShowWindow(control, firstView ? SW_SHOW : SW_HIDE);
    }
    if (g_controlsIntro) ShowWindow(g_controlsIntro, firstView ? SW_HIDE : SW_SHOW);
}

void BuildWindow(HWND window) {
    g_window = window;
    BOOL dark = TRUE;
    DwmSetWindowAttribute(window, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    g_dev = DevLauncher();

    // Settings' side bar: Back, the title, and the sections (SettingsPages; Mod, the developer's
    // read-only list, is made for everyone and shown with DevView). g_nav is by page number.
    g_settingsChrome.push_back(Button(window, L"Back", 8, 18, kSideWidth - 16, 40, kIdBack));
    // The side bar's seal and title (設 Settings): WindowProc's WM_PAINT.
    g_nav.assign(kPageCount, nullptr);
    int y = 128;
    for (Page page : SettingsPages(true)) {
        const size_t i = static_cast<size_t>(page);
        g_nav[i] = Button(window, PageName(page), 0, y, kSideWidth, 40, kIdNavBase + static_cast<int>(i));
        g_settingsChrome.push_back(g_nav[i]);
        y += 42;
    }

    for (int i = 0; i < kPageCount; ++i) {
        const bool home = i == kPlayPage;
        HWND page = CreateWindowExW(WS_EX_CONTROLPARENT, L"TsvPage", L"", WS_CHILD | WS_CLIPSIBLINGS,
                                    home ? 0 : S(kSideWidth), 0, S(home ? kWidth : kWidth - kSideWidth),
                                    S(home ? kHeight : kHeight - kBarHeight), window, nullptr, g_instance, nullptr);
        g_pages.push_back(page);
    }
    BuildHomePage(g_pages[kPlayPage]);
    BuildGraphicsPage(g_pages[kGraphicsPage]);
    BuildModPage(g_pages[kModPage]);
    BuildHelpPage(g_pages[kHelpPage]);
    BuildSystemPage(g_pages[kSystemPage]);
    BuildControlsPage(g_pages[kControlsPage]);  // players see it, and once by itself

    // Settings' bottom bar.
    const int bar = kHeight - kBarHeight + 10;
    g_skipSettings = Make(window, L"BUTTON", L"Skip launcher", BS_AUTOCHECKBOX | WS_TABSTOP, kSideWidth + 320, bar + 6,
                          200, 24, kIdSkipSettings);
    g_settingsChrome.push_back(g_skipSettings);
    g_settingsChrome.push_back(Button(window, L"Save", kWidth - 214, bar, 90, 36, kIdSave));
    g_settingsChrome.push_back(Button(window, L"Done", kWidth - 114, bar, 90, 36, kIdBack));

    g_runtimes = FindRuntimes();
    g_state.game = FindGame();
    EndSafeMode(g_state.game);
    if (!g_state.game.empty()) {
        LoadState(&g_state);
        installer::WinFiles files;  // what an interrupted install left (never anything else)
        files.RemoveTree(g_state.game + installer::kStagingDir);
    }
    g_system = FindSystem(g_state.game);
    Check(g_developer, g_state.developer);
    g_preset = MatchPreset(g_state.vr, g_state.flat);
    FillHeadsets();
    g_editingFlat = g_state.flat;
    ShowProfile();
    const std::wstring release = ReleaseText();
    SetWindowTextW(g_homeRelease, HomeVersion().c_str());
    // The update check: not with --no-update-check (pictures and tests offline).
    bool check = true;
    int first = 0;
    bool asked = false;  // --page given: that page, not the Controls page
    int count = 0;
    if (wchar_t** args = CommandLineToArgvW(GetCommandLineW(), &count)) {
        for (int i = 1; i < count; ++i) {
            if (std::wcscmp(args[i], L"--page") == 0 && i + 1 < count) {
                first = _wtoi(args[i + 1]);
                asked = true;
            }
            if (std::wcscmp(args[i], L"--no-update-check") == 0) check = false;
            if (std::wcscmp(args[i], L"--controls-tab") == 0 && i + 1 < count) ShowContext(_wtoi(args[i + 1]));
        }
        LocalFree(args);
    }
    // The safe mode launcher turns Skip launcher off, for good (saved).
    if (g_startMode.safe && g_state.skipLauncher) {
        g_state.skipLauncher = false;
        if (!g_state.game.empty()) SaveState(g_state);
        g_log->Line("safe mode launcher: Skip launcher is off");
    }
    if (check) StartUpdateCheck();
    CheckGame();
    // Skip launcher: count down, unless something says not to before it starts.
    if (g_state.skipLauncher) {
        const SkipWhy why = DecideSkip(SkipNow());
        if (why == SkipWhy::Skip || why == SkipWhy::Wait) {
            g_countdown = 3;
            SetTimer(window, kSkipTimer, 1000, nullptr);
        } else {
            g_skipNote = SkipText(why);
            g_log->Line("skip launcher: not skipped (" + std::to_string(static_cast<int>(why)) + ")");
        }
        ShowStatus();
    }
    // TsushimaVR.exe --page N opens on that page (0 home, 1 Graphics, 2 Mod switches, 3 Help,
    // 4 System, 7 Controls), as for pictures of each (--controls-tab N picks the Controls page's
    // tab). Home for 2 without Developer, and for 5 and 6 (Debug and Comfort are gone). Without
    // --page, the Controls page the first time (ControlsTable.h ShowOnStart): before the first
    // Play, not while Skip launcher counts down.
    int open = static_cast<int>(OpenPage(first, DevView()));
    if (!asked && controls::ShowOnStart(g_state.controlsSeen, false, g_countdown >= 0)) {
        open = kControlsPage;
        g_controlsByItself = true;
    }
    ShowPage(open);
    // Native stereo's failure, once the window is up (Skip launcher does not count down while
    // it is unseen: DecideSkip).
    if (ShowStereoFailure(StereoFailure())) SetTimer(window, kStereoTimer, 400, nullptr);
}
LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
        case WM_CREATE:
            BuildWindow(window);
            return 0;
        case WM_NOTIFY: {
            const auto* note = reinterpret_cast<NMHDR*>(l);
            if (note->code == NM_CUSTOMDRAW) return DrawButton(reinterpret_cast<NMCUSTOMDRAW*>(l));
            return 0;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
            return ControlColor(message, reinterpret_cast<HDC>(w), reinterpret_cast<HWND>(l), Surface::Side);
        case WM_PAINT: {
            PAINTSTRUCT paint;
            HDC dc = BeginPaint(window, &paint);
            RECT client;
            GetClientRect(window, &client);
            Fill(dc, client, color::kSide);
            // Settings' side bar: the seal 設 and the title, a gold rule under them; the bottom bar's
            // rule (hidden at home, whose page covers the window).
            const int seal = S(30);
            DrawSeal(dc, S(20), S(78), seal, L"\u8A2D");
            DrawTitle(dc, L"Settings", S(20) + seal + S(10), S(78) + seal / 2, g_serif);
            DrawRule(dc, S(20), S(118), S(kSideWidth - 36), S(2));
            DrawRule(dc, S(kSideWidth + 24), client.bottom - S(kBarHeight) + S(1), client.right - S(kSideWidth + 48), S(2),
                     color::kLine);
            EndPaint(window, &paint);
            return 0;
        }
        case WM_COMMAND: {
            const int id = LOWORD(w);
            const int code = HIWORD(w);
            if (IsNav(id)) {
                ShowPage(id - kIdNavBase);
                return 0;
            }
            if (IsCard(id)) {
                ChoosePreset(static_cast<Preset>(id - kIdCardBase));
                return 0;
            }
            if (IsContextTab(id)) {
                ShowContext(id - kIdContextBase);
                return 0;
            }
            switch (id) {
                case kIdPlay: Play(); break;
                case kIdSettings: ShowPage(kGraphicsPage); break;
                case kIdControls: ShowPage(kControlsPage); break;
                case kIdThumbWarn:
                    ShowPage(kControlsPage);
                    if (g_thumbRest) SetFocus(g_thumbRest);
                    break;
                case kIdGotIt: ShowPage(kPlayPage); break;
                case kIdDontShow:
                    if (code == BN_CLICKED) {
                        g_state.controlsSeen = controls::SeenAfterFirstView(Checked(reinterpret_cast<HWND>(l)));
                        if (!g_state.game.empty()) SaveState(g_state);
                        g_log->Line(std::string("controls: don't show again ") +
                                    (g_state.controlsSeen ? "ticked" : "unticked"));
                    }
                    break;
                case kIdBack: ShowPage(kPlayPage); break;
                case kIdHomeFix: RunFix(g_homeAction); break;
                case kIdBanner: StartInstall(); break;
                case kIdCancelSkip: CancelSkip(); break;
                case kIdSafeStart: Play(true); break;
                case kIdPlayFlat:
                    ChoosePreset(Preset::Flat);
                    Play(false);
                    break;
                case kIdSkipHome:
                case kIdSkipSettings:
                    if (code == BN_CLICKED) {
                        g_state.skipLauncher = Checked(reinterpret_cast<HWND>(l));
                        if (!g_state.game.empty()) SaveState(g_state);
                        ShowStatus();
                    }
                    break;
                case kIdAutoUpdate:
                    if (code == BN_CLICKED) {
                        g_state.autoUpdate = Checked(reinterpret_cast<HWND>(l));
                        if (!g_state.game.empty()) SaveState(g_state);
                        g_log->Line(std::string("auto update: turned ") + (g_state.autoUpdate ? "on" : "off"));
                        if (!g_state.autoUpdate) g_autoNote.clear();
                        ShowStatus();
                        MaybeAutoUpdate();
                    }
                    break;
                case kIdCheckUpdates:
                    g_autoTried.clear();  // a check asked for: Auto update may try again
                    StartUpdateCheck();
                    ShowStatus();
                    break;
                case kIdSave: Save(false); break;
                case kIdDeveloper:
                    if (code == BN_CLICKED) {
                        g_state.developer = Checked(g_developer);
                        if (!g_state.game.empty()) SaveState(g_state);
                        g_log->Line(std::string("developer: the mod's switch list ") +
                                    (g_state.developer ? "shown (read only)" : "hidden"));
                        ShowPage(g_page);  // the Mod button comes or goes
                    }
                    break;
                case kIdOpenSwitch: OpenSwitch(); break;
                case kIdSwitchList:
                    if (code == LBN_DBLCLK) OpenSwitch();
                    break;
                case kIdUninstall: Uninstall(); break;
                case kIdBrowse: Browse(); break;
                case kIdOpenSaves: OpenSaveFolder(); break;
                case kIdSystemDetails:
                    g_systemDetails = !g_systemDetails;
                    ShowSystemCards();
                    break;
                case kIdRecheck: {  // on the Play and System pages
                    // The headset software picked stays picked, saved or not.
                    const std::wstring saved = g_state.runtime;
                    g_state.runtime = ChosenRuntime();
                    g_runtimes = FindRuntimes();
                    FillHeadsets();
                    g_state.runtime = saved;
                    g_system = FindSystem(g_state.game);
                    CheckGame();
                    break;
                }
                case kIdGetViGEmBus: GetViGEmBus(); break;
                case kIdOpenXrHelp: Message(preflight::OpenXrHelpText()); break;
                case kIdOpenLog:
                    if (!g_state.game.empty() && Exists(g_state.game + kLogFile)) {
                        ShellExecuteW(g_window, L"open", L"notepad.exe",
                                      (L"\"" + g_state.game + kLogFile + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
                    } else {
                        Message(L"There is no log yet. The mod writes tsushimavr.log in the game folder when "
                                L"the game starts.");
                    }
                    break;
                case kIdOpenFolder: RunFix(Fix::OpenFolder); break;
                case kIdGuide: RunFix(Fix::InstallGuide); break;
                case kIdCopyReport: CopyReport(); break;
                case kIdCalibrate: AskCalibration(); break;
                case kIdProfileVr:
                case kIdProfileFlat:
                    if (code == BN_CLICKED && g_editingFlat != (id == kIdProfileFlat)) {
                        ReadProfile();
                        g_editingFlat = id == kIdProfileFlat;
                        ShowProfile();
                    }
                    break;
                case kIdThumbRest:
                    if (code == CBN_SELCHANGE) ApplyThumbRest();
                    break;
                case kIdBloodPick:
                    if (code == CBN_SELCHANGE) ApplyBloodPick();
                    break;
                case kIdNativeStereo:
                    if (code == CBN_SELCHANGE) ApplyNativeStereo();
                    break;
                case kIdVrAa:
                    if (code == CBN_SELCHANGE) ApplyVrUpscalingPick();
                    break;
                case kIdFrameGen:
                    // VR: the game's frame generation per eye (game-fg); Flat's box is read with the
                    // profile (ReadProfile).
                    if (code == BN_CLICKED && !g_editingFlat) ApplyVrFrameGen();
                    else if (code == BN_CLICKED) KeepGraphicsPick();
                    break;
                case kIdHeadsetTable:
                case kIdResolutionScale:
                    if (code == CBN_SELCHANGE) ApplyHeadsetPick(id == kIdHeadsetTable);
                    break;
                case kIdOwn:
                case kIdResolution:
                case kIdAa:
                case kIdUpscaler:
                case kIdUpscale:
                case kIdQuality:
                case kIdVsync:
                case kIdLens:
                    if (code == BN_CLICKED || code == CBN_SELCHANGE) KeepGraphicsPick();
                    break;
                case kIdRestore: {
                    if (GameRunning()) {
                        Message(L"Close the game first.", MB_ICONWARNING);
                    } else if (g_state.originals.empty()) {
                        Message(L"The launcher has not changed the game's graphics settings.");
                    } else {
                        const Profile kept = g_state.flatProfile;
                        g_state.flatProfile.own = true;
                        std::wstring error;
                        const bool ok = ApplyGraphics(&g_state, true, g_system.Nvidia(), &error, true);
                        g_state.flatProfile = kept;
                        Message(ok ? L"Your own graphics settings are back." : error,
                                ok ? MB_ICONINFORMATION : MB_ICONERROR);
                    }
                    break;
                }
                default: break;
            }
            return 0;
        }
        case kUpdateChecked: {
            std::unique_ptr<installer::CheckResult> r(reinterpret_cast<installer::CheckResult*>(l));
            if (!g_installing) {
                g_update.result = *r;
                g_update.state = r->ok ? r->state : installer::UpdateState::Failed;
                ShowStatus();
                MaybeAutoUpdate();
            }
            return 0;
        }
        case kInstallProgress: {
            wchar_t text[96];
            const double done = static_cast<double>(w) / (1024.0 * 1024.0);
            if (l > 0) {
                std::swprintf(text, 96, L"Downloading... %.1f of %.1f MB", done, static_cast<double>(l) / (1024.0 * 1024.0));
            } else {
                std::swprintf(text, 96, L"Downloading... %.1f MB", done);
            }
            g_installProgress = text;
            if (static_cast<LONGLONG>(w) == static_cast<LONGLONG>(l)) g_installProgress = L"Checking and installing...";
            SetText(g_bannerText, g_installProgress);
            return 0;
        }
        case kInstallDone:
            InstallDone(std::unique_ptr<InstallOutcome>(reinterpret_cast<InstallOutcome*>(l)));
            return 0;
        case WM_TIMER:
            if (w == kSkipTimer) SkipTick();
            if (w == kStereoTimer) {
                KillTimer(window, kStereoTimer);
                OfferStereoOff();
            }
            return 0;
        case kHashed:
            g_build = static_cast<Build>(w);
            ShowStatus();
            ShowSystem();
            return 0;
        case WM_CLOSE:
            if (g_installing) {
                Message(L"An install is running: wait for it to finish.", MB_ICONWARNING);
                return 0;
            }
            // The graphics picks are kept as they are made (KeepGraphicsPick); once more here.
            if (!g_state.game.empty() && g_quality) {
                ReadProfile();
                SaveState(g_state);
            }
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(window, message, w, l);
    }
}

// --- Without the window: installs from the command line --------------------------------------
//
//   TsushimaVR.exe --install-zip <zip> --game <folder> [--sha256 <hex>] [--tag <tag>] [--log <file>]
//     Installs a release zip that is already on disk: what the launcher runs with administrator
//     rights for the copy only, and a way to install a downloaded zip by hand. The zip is checked
//     against its manifest (and --sha256) as always.
//   TsushimaVR.exe --install-latest --game <folder> [--log <file>]
//     Checks GitHub, and installs the latest release if it is newer (never a downgrade); for
//     tests with a fake game folder, and scripts. Exit codes: 0 done or nothing to do, 1 failed,
//     2 the check failed, 3 the folder needs administrator rights.
// Both write the tested settings into a folder that has none, as the launcher's first start.

std::wstring ArgValue(int count, wchar_t** args, const wchar_t* name) {
    for (int i = 1; i + 1 < count; ++i) {
        if (std::wcscmp(args[i], name) == 0) return args[i + 1];
    }
    return {};
}

bool HasArg(int count, wchar_t** args, const wchar_t* name) {
    for (int i = 1; i < count; ++i) {
        if (std::wcscmp(args[i], name) == 0) return true;
    }
    return false;
}

int CommandLineInstall(int count, wchar_t** args, bool* handled) {
    const bool fromZip = HasArg(count, args, L"--install-zip");
    const bool latest = HasArg(count, args, L"--install-latest");
    *handled = fromZip || latest;
    if (!*handled) return 0;
    const std::wstring logPath = ArgValue(count, args, L"--log");
    installer::FileLog log(logPath.empty() ? installer::FileLog::DefaultPath() : logPath);
    g_log = &log;
    const std::wstring game = WithSlash(ArgValue(count, args, L"--game"));
    if (game.size() < 2 || !Exists(game + kGameExe)) {
        log.Line("command line: no game folder (--game) with GhostOfTsushima.exe");
        return 1;
    }
    installer::WinFiles files;
    installer::Release release;
    std::string zip;
    if (fromZip) {
        release.tag = installer::Utf8Of(ArgValue(count, args, L"--tag"));
        release.zip.sha256 = installer::Utf8Of(ArgValue(count, args, L"--sha256"));
        log.Line("command line: install " + installer::Utf8Of(ArgValue(count, args, L"--install-zip")) + " into " +
                 installer::Utf8Of(game));
        if (!files.Read(ArgValue(count, args, L"--install-zip"), &zip)) {
            log.Line("command line: the zip could not be read");
            return 1;
        }
    } else {
        installer::WinHttp http;
        const installer::CheckResult check = installer::CheckForUpdate(http, log, LocalNow(game));
        if (!check.ok || !check.hasLatest) return 2;
        if (check.state == installer::UpdateState::UpToDate || check.state == installer::UpdateState::Newer) {
            log.Line("command line: nothing to do");
            return 0;
        }
        if (!FolderWritable(game)) {
            log.Line("command line: the game folder needs administrator rights");
            return 3;
        }
        release = check.latest;
        std::string error;
        if (!installer::DownloadRelease(http, log, release, &zip, &error)) return 1;
    }
    installer::Request req = MakeRequest(game, release, release.zip.sha256);
    if (release.zip.name.empty()) req.asset.clear();
    HANDLE lock = CreateMutexW(nullptr, FALSE, L"TsushimaVR-install");
    WaitForSingleObject(lock, INFINITE);
    const installer::Result r = installer::InstallZip(files, log, zip, req);
    ReleaseMutex(lock);
    CloseHandle(lock);
    if (!r.ok) return 1;
    log.Line("command line: done");
    return 0;
}
}  // namespace

// TsushimaVR.exe --write-tested-settings <folder>: a developer's check (tools/dev_release.ps1)
// that the table's tested defaults can be written, into a scratch folder only: never a game
// folder (2026-12-10: the mod writes its own defaults there, core/ShippedDefaults.h).
int WriteTested(const std::wstring& folder) {
    const std::wstring dir = WithSlash(folder);
    if (Exists(dir + kGameExe)) return 1;
    for (const Setting& s : Settings()) {
        const Value v = Default(s);
        if (!FileWanted(s, v)) continue;
        std::ofstream file(dir + s.file, std::ios::binary | std::ios::trunc);
        file << FileText(s, v);
        if (!file) return 1;
    }
    return 0;
}

// TsushimaVR.exe --restart-game <pid> (the VR main menu's auto load cancelled after the game's
// load began, game/VrMainMenuGame.cpp RestartToMenu): no window. Waits for that process to end
// (only if it is GhostOfTsushima.exe; kRestartWaitMs at most, else nothing is started), lets
// Steam see it stopped, then starts the game through Steam as Play does. The game reads
// menu_once=1 and shows its menu. 0: started; 1: not.
int RestartGame(unsigned long pid) {
    installer::FileLog log;
    log.Line("restart: the game (pid " + std::to_string(pid) + ") asked to start again at its menu");
    if (HANDLE game = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        wchar_t path[MAX_PATH] = {};
        DWORD size = MAX_PATH;
        const bool named = QueryFullProcessImageNameW(game, 0, path, &size) != 0;
        const std::wstring image = named ? std::wstring(path, size) : std::wstring();
        const size_t slash = image.find_last_of(L"\\/");
        const std::wstring file = slash == std::wstring::npos ? image : image.substr(slash + 1);
        if (!named || _wcsicmp(file.c_str(), kGameExe) != 0) {
            CloseHandle(game);
            log.Line("restart: pid " + std::to_string(pid) + " is not the game: nothing started");
            return 1;
        }
        const DWORD waited = WaitForSingleObject(game, tsv::vrmainmenu::kRestartWaitMs);
        CloseHandle(game);
        if (waited != WAIT_OBJECT_0) {
            log.Line("restart: the game did not end in time: nothing started");
            return 1;
        }
    }
    Sleep(tsv::vrmainmenu::kRestartSettleMs);
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", L"steam://rungameid/2215430", nullptr, nullptr,
                                                SW_SHOWNORMAL)) <= 32) {
        log.Line("restart: Steam could not be started");
        return 1;
    }
    log.Line("restart: the game is started again through Steam");
    return 0;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    // Security hardening (audit 2026-12-07): any DLL loaded by name from here on comes from
    // System32 only, never from the folder the launcher was started from (e.g. Downloads),
    // where a planted DLL could otherwise be picked up. The load-time imports get the same
    // rule from the linker's /DEPENDENTLOADFLAG (CMakeLists.txt).
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    int count = 0;
    if (wchar_t** args = CommandLineToArgvW(GetCommandLineW(), &count)) {
        const unsigned long restartPid = tsv::vrmainmenu::RestartPid(std::vector<std::wstring>(args, args + count));
        if (restartPid) {
            LocalFree(args);
            return RestartGame(restartPid);
        }
        const bool write = count == 3 && std::wcscmp(args[1], L"--write-tested-settings") == 0;
        const std::wstring folder = write ? args[2] : L"";
        if (write) {
            LocalFree(args);
            return WriteTested(folder);
        }
        bool handled = false;
        const int code = CommandLineInstall(count, args, &handled);
        const std::wstring gameArg = ArgValue(count, args, L"--game");
        const std::vector<std::wstring> list(args, args + count);
        LocalFree(args);
        if (handled) return code;
        if (!gameArg.empty()) g_gameOverride = WithSlash(gameArg);
        // After a self-update: "Updated to <tag>" once (this start only), and no leftovers.
        const std::string updated = installer::UpdatedTag(list);
        if (!updated.empty()) g_updatedNote = L"Updated to " + Wide(updated);
        for (const std::wstring& leftover : installer::SelfUpdateLeftovers(ExeDir())) DeleteFileW(leftover.c_str());
        g_startMode = StartModeFrom(list, (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0);
    }
    installer::FileLog log;
    g_log = &log;
    g_instance = instance;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    g_dpi = static_cast<int>(GetDpiForSystem());
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    Gdiplus::GdiplusStartupInput gdiplusInput;
    ULONG_PTR gdiplus = 0;
    Gdiplus::GdiplusStartup(&gdiplus, &gdiplusInput, nullptr);  // the Controls page's clips
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES};
    InitCommonControlsEx(&controls);

    NONCLIENTMETRICSW metrics{sizeof(metrics)};
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, static_cast<UINT>(g_dpi));
    LOGFONTW base = metrics.lfMessageFont;
    base.lfHeight = base.lfHeight * 11 / 9;  // larger than Windows' 9 points, for reading
    g_font = CreateFontIndirectW(&base);
    LOGFONTW bold = base;
    bold.lfWeight = FW_SEMIBOLD;
    g_bold = CreateFontIndirectW(&bold);
    LOGFONTW title = base;
    title.lfWeight = FW_SEMIBOLD;
    title.lfHeight = base.lfHeight * 8 / 5;
    g_title = CreateFontIndirectW(&title);
    LOGFONTW little = base;
    little.lfHeight = base.lfHeight * 9 / 10;
    g_small = CreateFontIndirectW(&little);
    LOGFONTW huge = base;  // the home screen's Play
    huge.lfWeight = FW_NORMAL;
    huge.lfHeight = base.lfHeight * 17 / 10;
    g_huge = CreateFontIndirectW(&huge);
    // The ink look's serif (MenuInk.h: the title's face, Palatino Linotype; Windows has it).
    LOGFONTW serif = base;
    wcscpy_s(serif.lfFaceName, L"Palatino Linotype");
    serif.lfWeight = FW_BOLD;
    serif.lfQuality = CLEARTYPE_QUALITY;
    serif.lfHeight = base.lfHeight * 12 / 10;
    g_serif = CreateFontIndirectW(&serif);
    serif.lfHeight = base.lfHeight * 17 / 10;
    g_serifTitle = CreateFontIndirectW(&serif);
    serif.lfHeight = base.lfHeight * 19 / 10;
    g_serifName = CreateFontIndirectW(&serif);
    serif.lfHeight = base.lfHeight * 21 / 10;
    g_serifPlay = CreateFontIndirectW(&serif);
    g_inkBrush = CreateSolidBrush(color::kInk);
    g_sideBrush = CreateSolidBrush(color::kSide);
    g_fieldBrush = CreateSolidBrush(color::kField);

    WNDCLASSEXW page{sizeof(page)};
    page.lpfnWndProc = PageProc;
    page.hInstance = instance;
    page.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    page.lpszClassName = L"TsvPage";
    RegisterClassExW(&page);
    WNDCLASSEXW card = page;
    card.lpfnWndProc = CardProc;
    card.lpszClassName = L"TsvCard";
    RegisterClassExW(&card);
    WNDCLASSEXW controlsPanel = page;
    controlsPanel.lpfnWndProc = ControlsProc;
    controlsPanel.lpszClassName = L"TsvControls";
    RegisterClassExW(&controlsPanel);

    WNDCLASSEXW main{sizeof(main)};
    main.lpfnWndProc = WindowProc;
    main.hInstance = instance;
    main.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    main.hbrBackground = g_sideBrush;
    // The icon (Launcher.rc, id 1) at the sizes the title bar and the taskbar want.
    main.hIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
    main.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    if (!main.hIcon) main.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    main.lpszClassName = L"TsushimaVRLauncher";
    RegisterClassExW(&main);

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT rect{0, 0, S(kWidth), S(kHeight)};
    AdjustWindowRectExForDpi(&rect, style, FALSE, 0, static_cast<UINT>(g_dpi));
    HWND window = CreateWindowExW(WS_EX_CONTROLPARENT, main.lpszClassName, kProductName, style,
                                  CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top,
                                  nullptr, nullptr, instance, nullptr);
    ShowWindow(window, show);

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(window, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    FreeClips();
    Gdiplus::GdiplusShutdown(gdiplus);
    CoUninitialize();
    return 0;
}
