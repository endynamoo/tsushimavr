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
#include "launcher/Installer.h"
#include "launcher/ControlArt.h"
#include "launcher/ControlClips.h"
#include "launcher/ControlsTable.h"
#include "launcher/InstallerWin.h"
#include "launcher/LauncherCore.h"
#include "launcher/PreGameCalibration.h"
#include "launcher/ResolutionPicker.h"
#include "launcher/Preflight.h"
#include "launcher/SystemInfo.h"

#pragma comment(lib, "gdiplus.lib")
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
constexpr UINT kHashed = WM_APP + 1;
constexpr UINT kUpdateChecked = WM_APP + 2;   // lParam: a new installer::CheckResult
constexpr UINT kInstallProgress = WM_APP + 3; // wParam: bytes so far, lParam: the total (0 unknown)
constexpr UINT kInstallDone = WM_APP + 4;     // lParam: a new InstallOutcome
constexpr UINT_PTR kSkipTimer = 1;            // Skip launcher's countdown, once a second
constexpr UINT_PTR kStereoTimer = 3;          // once, after the window shows: OfferStereoOff

enum : int {
    kIdPlay = 100,
    kIdSave,
    kIdDefault,
    kIdUninstall,
    kIdAdvanced,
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
    kIdHeadsetTable,  // Graphics: the headset's preview (resolution.txt, docs/HEADSET-RESOLUTION.md)
    kIdResolutionPick,  // Graphics: the headset's Resolution list (ResolutionPicker.h), writes resolution.txt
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
    kIdSaveChoice,    // home: Your save (save.txt, docs/MOD-SAVE.md)
    kIdOpenSaves,     // home: open the save folder in use
    kIdAutoLoad,      // home: the VR main menu's Auto load (menu_auto_load= in tsushimavr_state.txt)
    kIdNavBase = 300,     // the side bar's pages
    kIdCardBase = 320,    // the preset cards
    kIdPresetBase = 360,  // the Debug page's presets
    kIdContextBase = 400, // the Controls page's tabs (controls::Context)
    kIdSettingBase = 1000,  // a setting's check box; its number boxes are +1 and +2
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

bool WriteText(const std::wstring& path, const std::string& text) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << text;
    return static_cast<bool>(file);
}

bool Remove(const std::wstring& path) {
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

// Puts back the switches that safe mode set aside, and removes safe_mode.txt. When the
// launcher opens, and before it reads the settings, so that they show as the player had
// them. Not while the game runs: the mod reads some switches again as it plays.
void EndSafeMode(const std::wstring& game) {
    const std::wstring marker = game + progress::kSafeModeFile;
    if (game.empty() || !Exists(marker) || GameRunning()) return;
    for (const std::wstring& file : SafeModeList(ReadText(marker))) {
        const std::wstring path = game + file;
        if (!Exists(path) && Exists(path + L".off")) MoveFileExW((path + L".off").c_str(), path.c_str(), 0);
    }
    DeleteFileW(marker.c_str());
}

// For one start: every extra switch is set aside as .off, and safe_mode.txt lists them.
bool BeginSafeMode(const std::wstring& game) {
    std::vector<std::wstring> aside;
    for (const std::wstring& file : SafeModeAside()) {
        const std::wstring path = game + file;
        if (Exists(path) && MoveFileExW(path.c_str(), (path + L".off").c_str(), MOVEFILE_REPLACE_EXISTING)) {
            aside.push_back(file);
        }
    }
    return WriteText(game + progress::kSafeModeFile, SafeModeText(aside));
}


// --- The launcher's own file -----------------------------------------------------------

struct State {
    std::wstring game;
    bool flat = false;
    std::wstring runtime;  // empty: Windows' active one
    Profile vr = VrProfile();
    Profile flatProfile = FlatProfile();
    std::vector<std::pair<std::wstring, uint32_t>> originals;  // the game's, before any change
    bool advanced = false;
    bool skipLauncher = false;  // Skip launcher: play after a 3 s countdown (LauncherCore.h DecideSkip)
    std::wstring updateSeen;    // the last release the launcher showed (an update is shown once)
    bool controlsSeen = false;  // Don't show again was ticked on the Controls page (ControlsTable.h ShowOnStart)
    bool autoUpdate = false;    // Auto update: install a newer release by itself (Installer.h DecideAuto)
    int savesWarned = 0;        // the save-breaking warning shown and accepted (kSavesWarning)
};

// The owner (2026-12-05): from 0.2 on the mod changes the game's progress and keeps its own save,
// so saves can break. Shown once before a VR Play; raise it to show it again after a bigger change.
constexpr int kSavesWarning = 1;

void LoadState(State* s) {
    s->flat = Exists(s->game + modswitch::kFlatFile);
    s->runtime = Wide(modswitch::RuntimePath(ReadText(s->game + modswitch::kRuntimeFile)));
    s->originals.clear();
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
        else if (key == "update_seen") s->updateSeen = value;
        else if (key == controls::kSeenKey) s->controlsSeen = controls::SeenFromLine(line.c_str());
        else if (key.rfind("original.", 0) == 0) {
            s->originals.push_back({Wide(key.substr(9)), static_cast<uint32_t>(_wtoi64(value.c_str()))});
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
    text += KnownLine(Settings());
    for (const auto& [name, value] : s.originals) {
        text += "original." + Utf8(name) + "=" + std::to_string(value) + "\n";
    }
    return WriteText(s.game + kStateFile, text);
}

// --- The game's graphics settings -----------------------------------------------------

// Writes a profile, after keeping the player's own values the first time. False, with
// `error` set, if nothing could be written.
System g_system;  // this PC: its GPUs, clashing programs, other D3D hooks in the game folder

// launcher_dev.txt next to the launcher: the Mod settings and Debug pages are shown. Without
// it (players), they are not (the owner, 2026-12-03: "I don't want users to access mod
// settings right now; give them the vision"). LauncherCore.h PageShown.
bool DevLauncher() {
    return Exists(ExeDir() + L"launcher_dev.txt");
}

// A first start in a game folder with none of the mod's settings: the tested ones (the
// owner's own). A folder with any of them keeps them all as they are: nothing is forced.
void FirstStart(const std::wstring& game) {
    if (game.empty()) return;
    for (const Setting& s : Settings()) {
        if (Exists(game + s.file)) return;
    }
    WriteTested(game);
}

// Settings new to this folder since its launcher last saved (LauncherCore.h NewDefaults): their
// default files, if missing. True when the launcher's file should be saved to know them now.
bool OfferNewDefaults(const std::wstring& game) {
    if (game.empty()) return false;
    std::string value;
    bool listed = false;
    const std::string text = ReadText(game + kStateFile);
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string key = std::string(kKnownKey) + "=";
        if (line.rfind(key, 0) == 0) {
            value = line.substr(key.size());
            listed = true;
        }
    }
    const std::vector<size_t> fresh = NewDefaults(Settings(), value);
    for (size_t i : fresh) {
        const Setting& s = Settings()[i];
        if (!Exists(game + s.file)) WriteText(game + s.file, FileText(s, Default(s)));
    }
    return !listed || !fresh.empty();
}

bool ApplyGraphics(State* s, bool flat, bool nvidia, std::wstring* error) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, GraphicsKey().c_str(), 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &key) !=
        ERROR_SUCCESS) {
        *error = L"The game's settings were not found. Start the game once first.";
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
    // The VR anti-aliasing (LauncherCore.h ChooseVrAa): SMAA in stereo (native or alternating
    // eyes: the game keeps one history for both), the profile's own in mono, vr_aa.txt over all.
    const VrAa vrAa =
        flat ? VrAa::Keep
             : ChooseVrAa(NativeStereoOn(ReadText(s->game + L"native_stereo.txt")),
                          Exists(s->game + L"stereo_on.txt"), g_system.Kind(),
                          HighPixels(ReadText(s->game + L"resolution.txt"), profile.height),
                          ParseVrAa(ReadText(s->game + L"vr_aa.txt")),
                          UpscalePerEye(ReadText(s->game + L"upscale.txt")))
                   .aa;
    Values values;
    if (profile.own) {
        for (const auto& [name, value] : s->originals) {
            const auto& keys = GraphicsKeys();
            const auto known = std::find_if(keys.begin(), keys.end(),
                                            [&](const wchar_t* k) { return name == k; });
            if (known != keys.end()) values.push_back({*known, value});
        }
        ApplyVrAa(vrAa, &values);
    } else {
        values = GraphicsValues(profile, !flat, nvidia, vrAa);
    }
    for (const auto& [name, value] : values) {
        uint32_t old = 0;
        if (read(name, &old) && old != value) {  // only what this build of the game has
            RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
        }
    }
    RegCloseKey(key);
    return true;
}

// --- The window ------------------------------------------------------------------------
//
// Dark, like ink on a night page, with one accent (vermilion, as the game's seals) for
// what is chosen and for Play. Controls are the system's, drawn by the launcher through
// custom draw, so that keyboard use and screen readers still work (docs/LAUNCHER-DESIGN.md).

namespace color {
constexpr COLORREF kInk = RGB(0x17, 0x18, 0x1B);       // the pages
constexpr COLORREF kSide = RGB(0x0E, 0x0F, 0x11);      // the side and bottom bars
constexpr COLORREF kField = RGB(0x24, 0x26, 0x2B);     // boxes and buttons
constexpr COLORREF kFieldHot = RGB(0x30, 0x33, 0x39);
constexpr COLORREF kLine = RGB(0x3C, 0x3F, 0x46);
constexpr COLORREF kPaper = RGB(0xEA, 0xE4, 0xD6);     // text
constexpr COLORREF kDim = RGB(0x9D, 0x98, 0x8D);
constexpr COLORREF kAccent = RGB(0xB8, 0x36, 0x2A);    // vermilion
constexpr COLORREF kAccentHot = RGB(0xCF, 0x45, 0x37);
constexpr COLORREF kOk = RGB(0x93, 0xAD, 0x80);
constexpr COLORREF kNote = RGB(0xDB, 0xAB, 0x52);
constexpr COLORREF kProblem = RGB(0xE4, 0x72, 0x62);
}  // namespace color

// The window, in pixels at 100%.
constexpr int kWidth = 960, kHeight = 640, kSideWidth = 184, kBarHeight = 56;
constexpr int kPageCount = static_cast<int>(Page::Count);
constexpr int kPlayPage = static_cast<int>(Page::Play);
constexpr int kGraphicsPage = static_cast<int>(Page::Graphics);
constexpr int kModPage = static_cast<int>(Page::Mod);
constexpr int kHelpPage = static_cast<int>(Page::Help);
constexpr int kSystemPage = static_cast<int>(Page::System);
constexpr int kDebugPage = static_cast<int>(Page::Debug);
constexpr int kComfortPage = static_cast<int>(Page::Comfort);
constexpr int kControlsPage = static_cast<int>(Page::Controls);
constexpr int kBeforeRows = 6;
// Home: Play, and the row of buttons under its status line.
constexpr int kHomeNoBannerLift = 56;
constexpr int kHomePlayTop = 232, kHomePlayHeight = 64, kHomeButtonsTop = kHomePlayTop + kHomePlayHeight + 92;  // the System page's "Before Play" card

// A setting's controls. A setting may have two rows (Comfort's are on the Comfort page and on
// Mod settings): they show the same value (MirrorRow).
struct Row {
    size_t setting = 0;
    HWND check = nullptr, label = nullptr, range = nullptr;
    HWND edit[2] = {};
    HWND combo = nullptr;  // a Choice
    std::string own;       // a Choice's file that holds none of its lines, kept as it is
    bool comfort = false;  // on the Comfort page, not laid out with Mod settings
};

HINSTANCE g_instance = nullptr;
HWND g_window = nullptr;
HFONT g_font = nullptr, g_bold = nullptr, g_title = nullptr, g_small = nullptr, g_huge = nullptr;
HBRUSH g_inkBrush = nullptr, g_sideBrush = nullptr, g_fieldBrush = nullptr;
int g_dpi = 96;
int g_page = 0;
bool g_dev = false;  // launcher_dev.txt: Mod settings and Debug are shown
State g_state;
Runtimes g_runtimes;
Build g_build = Build::Checking;
std::vector<StatusCheck> g_checks;
Preset g_preset = Preset::Recommended;
std::vector<HWND> g_pages, g_nav, g_cards, g_settingsBar;
std::vector<HWND> g_settingsChrome;  // the side bar and bottom bar of Settings (hidden at home)
std::vector<Row> g_rows;
// Home: the one status line and its fix, the mode line, the Install/Update banner.
HWND g_homeStatus = nullptr, g_homeFix = nullptr, g_homeRecheck = nullptr, g_modeLine = nullptr;
HWND g_banner = nullptr, g_bannerText = nullptr, g_bannerButton = nullptr, g_versionText = nullptr;
Fix g_homeAction = Fix::None;
HWND g_playButton = nullptr;
int g_homeShift = 0;  // Play and what is under it move up when there is no banner
HWND g_autoUpdate = nullptr;  // home: Auto update (Installer.h DecideAuto)
HWND g_saveChoice = nullptr;  // home: Your save (save.txt)
HWND g_autoLoad = nullptr;    // home: the VR main menu's Auto load (game/VrMainMenu.h)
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
std::vector<std::pair<uint32_t, uint32_t>> g_resolutions;
std::map<HWND, COLORREF> g_textColors;  // statics that are not in the paper color
bool g_editingFlat = false;  // which profile the Graphics page shows
HWND g_gamePath, g_headset, g_advanced, g_report;
HWND g_headsetTable = nullptr, g_headsetInfo = nullptr, g_guardNote = nullptr;
HWND g_resolutionPick = nullptr;  // the headset's Resolution list (ResolutionPicker.h)
std::vector<tsv::launcher::ResolutionEntry> g_resolutionEntries;  // what g_resolutionPick lists
tsv::headsetres::Known g_knownHeadset;  // tsushimavr_headset.txt, written by the mod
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

bool IsNav(int id) { return id >= kIdNavBase && id < kIdNavBase + kPageCount; }
bool IsCard(int id) { return id >= kIdCardBase && id < kIdCardBase + static_cast<int>(Preset::Count); }
constexpr int kContextCount = static_cast<int>(controls::Context::Count);
int g_context = 0;  // the Controls page's tab
bool IsContextTab(int id) { return id >= kIdContextBase && id < kIdContextBase + kContextCount; }

// Every button, check box and radio button, through NM_CUSTOMDRAW.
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

    if (IsNav(id)) {
        const bool chosen = id - kIdNavBase == g_page;
        if (chosen) Fill(dc, r, color::kInk);
        else if (hot) Fill(dc, r, color::kField);
        if (chosen) Fill(dc, RECT{r.left, r.top, r.left + S(3), r.bottom}, color::kAccent);
        RECT t = r;
        t.left += S(SystemChild(static_cast<Page>(id - kIdNavBase)) ? 44 : 22);  // System's children, indented
        Write(dc, text, t, chosen || hot ? color::kPaper : color::kDim, DT_SINGLELINE | DT_VCENTER,
              chosen ? g_bold : nullptr);
    } else if (IsContextTab(id)) {
        // The Controls page's tabs: quiet words, the chosen one on a field with a vermilion line
        // under it, as the side bar marks its page.
        const bool chosen = id - kIdContextBase == g_context;
        if (chosen || hot) Box(dc, r, chosen ? color::kField : color::kFieldHot, chosen ? color::kField : color::kFieldHot, 1, 8);
        if (chosen) Fill(dc, RECT{r.left + S(14), r.bottom - S(3), r.right - S(14), r.bottom}, color::kAccent);
        Write(dc, text, r, chosen || hot ? color::kPaper : color::kDim, DT_SINGLELINE | DT_VCENTER | DT_CENTER,
              chosen ? g_bold : nullptr);
        if (focus) {
            RECT f = r;
            InflateRect(&f, -S(3), -S(3));
            Box(dc, f, CLR_NONE, color::kDim, 1, 6);
        }
    } else if (IsCard(id)) {
        const Preset preset = static_cast<Preset>(id - kIdCardBase);
        const bool chosen = preset == g_preset;
        const PresetInfo info = PresetText(preset);
        InflateRect(&r, -S(1), -S(1));
        const COLORREF cardFill = hot ? color::kFieldHot : color::kField;
        Box(dc, r, cardFill, chosen ? color::kAccent : cardFill, chosen ? 2 : 1, 12);
        RECT t{r.left + S(12), r.top + S(10), r.right - S(10), r.top + S(32)};
        Write(dc, info.name, t, color::kPaper, DT_SINGLELINE, g_bold);
        t = RECT{r.left + S(12), r.top + S(34), r.right - S(10), r.bottom - S(22)};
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
        const COLORREF line = focus ? color::kPaper : hot ? color::kDim : color::kLine;
        Box(dc, b, on && enabled ? color::kAccent : color::kField, on && enabled ? color::kAccent : line, 1, 4, radio);
        if (focus && on) Box(dc, b, CLR_NONE, color::kPaper, 1, 4, radio);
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
        // Flat, borderless buttons; the accent for Play and for Install / Update.
        const bool play = id == kIdPlay;
        const bool accent = play || id == kIdBanner;
        COLORREF fill = accent ? (hot ? color::kAccentHot : color::kAccent) : (hot ? color::kFieldHot : color::kField);
        if (down) fill = accent ? color::kAccent : color::kLine;
        if (!enabled) fill = color::kField;
        const int round = play ? 14 : 10;
        Box(dc, r, fill, focus && !accent ? color::kDim : fill, 1, round);
        Write(dc, text, r, enabled ? color::kPaper : color::kDim, DT_SINGLELINE | DT_VCENTER | DT_CENTER,
              play ? nullptr : accent ? g_bold : nullptr);
        if (focus && accent) {
            RECT f = r;
            InflateRect(&f, -S(4), -S(4));
            Box(dc, f, CLR_NONE, color::kPaper, 1, round - 4);
        }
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
        case WM_ERASEBKGND: {
            RECT rect;
            GetClientRect(window, &rect);
            Fill(reinterpret_cast<HDC>(w), rect, color::kInk);
            return 1;
        }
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

void ShowSaveChoice() {
    if (!g_saveChoice) return;
    Pick(g_saveChoice, SaveChoiceNow());
    EnableWindow(g_saveChoice, !g_state.game.empty());
}

// The player changed Your save: written at once (the player's own setting, read by the mod
// at the game's next start).
void ChooseSave() {
    const int index = Picked(g_saveChoice);
    const auto& choices = SaveChoices();
    if (g_state.game.empty() || index < 0 || index >= static_cast<int>(choices.size())) return;
    const bool ok = WriteText(g_state.game + kSaveFile, choices[static_cast<size_t>(index)].text);
    if (g_log) {
        g_log->Line(std::string("save: save.txt set to ") + modsave::ChoiceName(static_cast<modsave::Choice>(index)) +
                    (ok ? " (the game's next start)" : " (could not be written)"));
    }
    if (!ok) {
        Message(L"save.txt could not be written in the game folder.", MB_ICONWARNING);
        ShowSaveChoice();
        return;
    }
    if (GameRunning()) {
        Message(L"The game is running: the save choice takes effect at its next start.", MB_ICONINFORMATION);
    }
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

void ShowStatus() {
    ShowSaveChoice();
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
    // The VR main menu's Auto load: the same key the headset's box writes.
    Check(g_autoLoad, !g_state.game.empty() &&
                          tsv::vrmainmenu::AutoLoadFromText(ReadText(g_state.game + tsv::vrmainmenu::kStateFile)) ==
                              tsv::vrmainmenu::AutoLoad::On);
    EnableWindow(g_autoLoad, !g_state.game.empty());
    Check(g_skipSettings, g_state.skipLauncher);

    // The banner: only when there is something to install, or an install is running.
    const bool offer = f.updateFix == Fix::Install || f.updateFix == Fix::Update;
    const bool banner = f.gameFound && (offer || g_installing);
    ShowWindow(g_banner, banner ? SW_SHOW : SW_HIDE);
    const int shift = banner ? 0 : -kHomeNoBannerLift;
    if (shift != g_homeShift) {
        for (HWND control : {g_playButton, g_modeLine, g_homeStatus, g_cancelSkip, g_safeStart, g_playFlat}) {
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

// --- The Mod settings and Debug pages ----------------------------------------------------
//
// Mod settings: one page with every setting, in groups (Sword, Combat, ...). Debug: the
// diagnostics, in groups, with presets above them. On both, the rows are in a content window
// that moves inside a view with a scroll bar.

struct Scroller {
    HWND view = nullptr, content = nullptr;
    int scroll = 0;  // pixels
    int height = 0;  // the content's, in pixels
};
Scroller g_mod, g_debug;
std::vector<HWND> g_groupTitles, g_groupHints;  // one of each per Tab (none for Debug)

Scroller* ScrollerOf(HWND window) {
    for (Scroller* s : {&g_mod, &g_debug}) {
        if (s->view && (s->view == window || s->content == window)) return s;
    }
    return nullptr;
}

void ScrollTo(Scroller& s, int to) {
    RECT view;
    GetClientRect(s.view, &view);
    const int most = std::max(0, s.height - static_cast<int>(view.bottom));
    s.scroll = std::clamp(to, 0, most);
    SCROLLINFO info{sizeof(info), SIF_RANGE | SIF_PAGE | SIF_POS};
    info.nMin = 0;
    info.nMax = std::max(0, s.height - 1);
    info.nPage = static_cast<UINT>(view.bottom);
    info.nPos = s.scroll;
    SetScrollInfo(s.view, SB_VERT, &info, TRUE);
    SetWindowPos(s.content, nullptr, 0, -s.scroll, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

// The content's height, once its rows are placed.
void SetContentHeight(Scroller& s, int height) {
    s.height = height;
    RECT view;
    GetClientRect(s.view, &view);
    SetWindowPos(s.content, nullptr, 0, 0, view.right, s.height, SWP_NOMOVE | SWP_NOZORDER);
    ScrollTo(s, s.scroll);
}

// Puts the groups and rows one under the other, without the advanced ones unless asked.
// The Debug tab's rows are on the Debug page.
void LayoutRows() {
    int at = 8;
    bool first = true;
    for (int t = 0; t < static_cast<int>(Tab::Count); ++t) {
        if (static_cast<Tab>(t) == Tab::Debug) continue;
        at += first ? 0 : 20;
        first = false;
        SetWindowPos(g_groupTitles[static_cast<size_t>(t)], nullptr, S(24), S(at), 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        SetWindowPos(g_groupHints[static_cast<size_t>(t)], nullptr, S(24), S(at + 26), 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        at += 56;
        for (Row& row : g_rows) {
            const Setting& s = Settings()[row.setting];
            if (static_cast<int>(s.tab) != t || row.comfort) continue;
            const bool show = !s.advanced || g_state.advanced;
            for (HWND control : {row.check, row.label, row.range, row.edit[0], row.edit[1], row.combo}) {
                if (!control) continue;
                ShowWindow(control, show ? SW_SHOW : SW_HIDE);
                if (!show) continue;
                RECT rect;
                GetWindowRect(control, &rect);
                MapWindowPoints(nullptr, GetParent(control), reinterpret_cast<POINT*>(&rect), 2);
                const bool top = control == row.check || control == row.combo;
                SetWindowPos(control, nullptr, rect.left, S(at) + (top ? 0 : S(2)), 0, 0,
                             SWP_NOSIZE | SWP_NOZORDER);
            }
            if (show) at += 32;
        }
    }
    SetContentHeight(g_mod, S(at + 16));
}

LRESULT CALLBACK ViewProc(HWND window, UINT message, WPARAM w, LPARAM l) {
    Scroller* s = ScrollerOf(window);
    switch (message) {
        case WM_VSCROLL: {
            if (!s) return 0;
            SCROLLINFO info{sizeof(info), SIF_ALL};
            GetScrollInfo(window, SB_VERT, &info);
            int to = s->scroll;
            switch (LOWORD(w)) {
                case SB_LINEUP: to -= S(32); break;
                case SB_LINEDOWN: to += S(32); break;
                case SB_PAGEUP: to -= static_cast<int>(info.nPage); break;
                case SB_PAGEDOWN: to += static_cast<int>(info.nPage); break;
                case SB_THUMBTRACK:
                case SB_THUMBPOSITION: to = info.nTrackPos; break;
                case SB_TOP: to = 0; break;
                case SB_BOTTOM: to = s->height; break;
                default: break;
            }
            ScrollTo(*s, to);
            return 0;
        }
        case WM_MOUSEWHEEL:
            if (s) ScrollTo(*s, s->scroll - GET_WHEEL_DELTA_WPARAM(w) * S(96) / WHEEL_DELTA);
            return 0;
        case WM_ERASEBKGND: {
            RECT rect;
            GetClientRect(window, &rect);
            Fill(reinterpret_cast<HDC>(w), rect, color::kInk);
            return 1;
        }
        default:
            return DefWindowProcW(window, message, w, l);
    }
}

// Keeps the row that the keyboard moves to in view.
void ShowFocused(HWND control) {
    Scroller* s = ScrollerOf(GetParent(control));
    if (!s || GetParent(control) != s->content) return;
    RECT rect, view;
    GetWindowRect(control, &rect);
    MapWindowPoints(nullptr, s->content, reinterpret_cast<POINT*>(&rect), 2);
    GetClientRect(s->view, &view);
    if (rect.top < s->scroll) ScrollTo(*s, rect.top - S(64));
    else if (rect.bottom > s->scroll + view.bottom) ScrollTo(*s, rect.bottom - view.bottom + S(16));
}

// A Choice's line, for the item that keeps a file the launcher did not write.
std::wstring OwnLine(const std::string& own) {
    std::wstring line;
    for (const char c : ChoiceKey(own)) line += static_cast<wchar_t>(static_cast<unsigned char>(c));
    return L"As in the file: " + line;
}

void ShowValue(Row& row, const Value& v) {
    const Setting& s = Settings()[row.setting];
    if (s.kind == Kind::Choice) {
        // The choices, and the player's own line after them when the file holds another.
        SendMessageW(row.combo, CB_RESETCONTENT, 0, 0);
        const size_t count = s.choices ? s.choices->size() : 0;
        for (size_t i = 0; i < count; ++i) {
            SendMessageW(row.combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>((*s.choices)[i].label));
        }
        row.own = v.choice < 0 ? v.own : std::string();
        if (v.choice < 0) {
            const std::wstring line = OwnLine(row.own);
            SendMessageW(row.combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
        }
        Pick(row.combo, v.choice < 0 ? static_cast<int>(count) : v.choice);
        return;
    }
    if (s.kind != Kind::Numbers) {
        Check(row.check, v.on);
        InvalidateRect(row.check, nullptr, TRUE);
        return;
    }
    for (int i = 0; i < s.count; ++i) {
        wchar_t text[32];
        std::swprintf(text, 32, L"%g", v.numbers[i]);
        SetWindowTextW(row.edit[i], text);
    }
}

// What a row of a switch or a Choice shows (numbers are read in CollectSettings).
Value ReadRow(const Row& row) {
    const Setting& s = Settings()[row.setting];
    Value v = Default(s);
    if (s.kind == Kind::Choice) {
        const int count = s.choices ? static_cast<int>(s.choices->size()) : 0;
        const int picked = Picked(row.combo);
        if (picked >= count && !row.own.empty()) {
            v.choice = -1;
            v.own = row.own;
        } else {
            v.choice = std::clamp(picked, 0, std::max(0, count - 1));
        }
    } else if (s.kind != Kind::Numbers) {
        v.on = Checked(row.check);
    }
    return v;
}

void ShowDebugNote();
void ShowComfort();

// The setting's other row shows what this control now says (Comfort's are on two pages).
void MirrorRow(HWND control) {
    const Row* from = nullptr;
    for (const Row& row : g_rows) {
        if (control && (row.check == control || row.combo == control)) from = &row;
    }
    if (!from || Settings()[from->setting].kind == Kind::Numbers) return;
    const Value v = ReadRow(*from);
    for (Row& row : g_rows) {
        if (&row != from && row.setting == from->setting) ShowValue(row, v);
    }
    ShowComfort();
}

// What the files say. Before the launcher has ever saved in this folder (no
// tsushimavr_launcher.ini), the defaults, so that every player starts the same.
void LoadSettings() {
    const bool fresh = g_state.game.empty() || !Exists(g_state.game + kStateFile);
    for (Row& row : g_rows) {
        const Setting& s = Settings()[row.setting];
        const std::wstring path = g_state.game + s.file;
        ShowValue(row, fresh ? Default(s) : FromFile(s, Exists(path), ReadText(path)));
    }
    ShowDebugNote();
    ShowComfort();
}

// A view with a scroll bar from `top` to the page's bottom, and the content in it.
void MakeScroller(HWND page, int top, Scroller* s) {
    RECT area;
    GetClientRect(page, &area);
    s->view = CreateWindowExW(WS_EX_CONTROLPARENT, L"TsvView", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_CLIPCHILDREN,
                              0, S(top), area.right, area.bottom - S(top), page, nullptr, g_instance, nullptr);
    SetWindowTheme(s->view, L"DarkMode_Explorer", nullptr);
    RECT view;
    GetClientRect(s->view, &view);
    s->content = CreateWindowExW(WS_EX_CONTROLPARENT, L"TsvPage", L"", WS_CHILD | WS_VISIBLE, 0, 0, view.right,
                                 S(2000), s->view, nullptr, g_instance, nullptr);
}

void BuildModPage(HWND page) {
    Text(page, L"Mod settings", 24, 18, 600, 28, g_title);
    Text(page,
         L"Defaults are the tested settings.",
         24, 50, 728, 20, nullptr, color::kDim);
    MakeScroller(page, 80, &g_mod);
    HWND content = g_mod.content;
    for (int t = 0; t < static_cast<int>(Tab::Count); ++t) {
        const bool debug = static_cast<Tab>(t) == Tab::Debug;
        g_groupTitles.push_back(debug ? nullptr : Text(content, TabName(static_cast<Tab>(t)), 24, 0, 600, 24, g_bold));
        g_groupHints.push_back(debug ? nullptr
                                     : Text(content, TabHint(static_cast<Tab>(t)), 24, 0, 700, 20, nullptr, color::kDim));
    }
    const auto& all = Settings();
    for (size_t i = 0; i < all.size(); ++i) {
        const Setting& s = all[i];
        if (s.tab == Tab::Debug) continue;  // the Debug page's
        Row row;
        row.setting = i;
        const int id = kIdSettingBase + static_cast<int>(i) * 4;
        const std::wstring label = std::wstring(s.label) + (s.advanced ? L"  (advanced)" : L"");
        if (s.kind == Kind::Numbers) {
            row.label = Text(content, label.c_str(), 40, 0, 360);
            for (int k = 0; k < s.count; ++k) {
                row.edit[k] = Make(content, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP,
                                   410 + k * 76, 0, 68, 22, id + 1 + k);
            }
            wchar_t range[80];
            if (s.count == 1) std::swprintf(range, 80, L"%g to %g", s.low[0], s.high[0]);
            else std::swprintf(range, 80, L"%g to %g, %g to %g", s.low[0], s.high[0], s.low[1], s.high[1]);
            row.range = Text(content, range, 566, 0, 180, 20, nullptr, color::kDim);
        } else if (s.kind == Kind::Choice) {
            row.label = Text(content, label.c_str(), 40, 0, 360);
            row.combo = Combo(content, id, 410, 0, 336, {});
        } else {
            row.check = Make(content, L"BUTTON", label.c_str(), BS_AUTOCHECKBOX | BS_NOTIFY | WS_TABSTOP, 40, 0,
                             700, 24, id);
        }
        g_rows.push_back(row);
    }
}

// The Debug page (launcher_dev.txt only): the diagnostics by group, each a check box with
// what it logs beside it, and presets above them that set the whole list (LauncherCore.h
// DebugSwitches, DebugPresets). Save or Play writes the files, as on Mod settings.
HWND g_debugNote = nullptr;

bool DebugOn(const wchar_t* file) {
    for (const Row& row : g_rows) {
        const Setting& s = Settings()[row.setting];
        if (s.tab == Tab::Debug && std::wcscmp(s.file, file) == 0) return Checked(row.check);
    }
    return false;
}

// Which preset the boxes match, under the presets.
void ShowDebugNote() {
    if (!g_debugNote) return;
    const int preset = MatchDebugPreset(DebugOn);
    int on = 0;
    for (const DebugSwitch& d : DebugSwitches()) on += DebugOn(d.file) ? 1 : 0;
    std::wstring text;
    if (preset >= 0) {
        const DebugPreset& p = DebugPresets()[static_cast<size_t>(preset)];
        text = std::wstring(p.name) + L": " + p.what + L".";
    } else {
        text = std::to_wstring(on) + (on == 1 ? L" diagnostic" : L" diagnostics") + L" on, as ticked below.";
    }
    SetText(g_debugNote, text + L" Save or Play writes the files.", color::kDim);
}

// A preset's files on, every other debug file off (written at Save or Play).
void ApplyDebugPreset(size_t index) {
    const DebugPreset& preset = DebugPresets()[index];
    for (Row& row : g_rows) {
        const Setting& s = Settings()[row.setting];
        if (s.tab != Tab::Debug) continue;
        Value v = Default(s);
        v.on = PresetHas(preset, s.file);
        ShowValue(row, v);
    }
    ShowDebugNote();
}

void BuildDebugPage(HWND page) {
    Text(page, L"Debug", 24, 18, 600, 28, g_title);
    Text(page,
         L"Logging only, and fallbacks to old code (last). See docs/DEBUG-TOOLS.md.",
         24, 50, 728, 40, nullptr, color::kDim);
    const auto& presets = DebugPresets();
    for (size_t i = 0; i < presets.size(); ++i) {
        Button(page, presets[i].name, 24 + static_cast<int>(i) * 124, 96, 116, 28,
               kIdPresetBase + static_cast<int>(i));
    }
    g_debugNote = Text(page, L"", 24, 132, 728, 20, nullptr, color::kDim);
    MakeScroller(page, 160, &g_debug);
    HWND content = g_debug.content;
    const auto& all = Settings();
    int at = 4;
    for (int g = 0; g < static_cast<int>(DebugGroup::Count); ++g) {
        at += g ? 14 : 0;
        Text(content, DebugGroupName(static_cast<DebugGroup>(g)), 24, at, 600, 24, g_bold);
        at += 30;
        for (size_t i = 0; i < all.size(); ++i) {
            const Setting& s = all[i];
            const DebugSwitch* d = s.tab == Tab::Debug ? FindDebug(s.file) : nullptr;
            if (!d || static_cast<int>(d->group) != g) continue;
            Row row;
            row.setting = i;
            row.check = Make(content, L"BUTTON", s.file, BS_AUTOCHECKBOX | BS_NOTIFY | WS_TABSTOP, 40, at, 230, 24,
                             kIdSettingBase + static_cast<int>(i) * 4);
            row.label = Text(content, d->what, 280, at + 3, 460, 36, g_small, color::kDim);
            g_rows.push_back(row);
            at += 38;
        }
    }
    SetContentHeight(g_debug, S(at + 8));
}

// --- Comfort page ----------------------------------------------------------------------------
//
// Turning and the vignette (docs/COMFORT.md). Players see this page: comfort is accessibility,
// not a mod setting. Its rows are the Movement tab's own settings (turn_mode.txt, snap_fade.txt,
// comfort_vignette.txt), shown here too; Save or Play writes them, as on Mod settings.
HWND g_comfortFade = nullptr;  // the snap's fade: only with snap turn
size_t g_turnSetting = 0;

// A row of the Comfort page for the setting in `file`, at (x, y).
Row* ComfortRow(HWND page, const wchar_t* file, const wchar_t* check, int x, int y, int w) {
    const auto& all = Settings();
    for (size_t i = 0; i < all.size(); ++i) {
        if (std::wcscmp(all[i].file, file) != 0) continue;
        Row row;
        row.setting = i;
        row.comfort = true;
        const int id = kIdSettingBase + static_cast<int>(i) * 4;
        if (all[i].kind == Kind::Choice) {
            row.combo = Combo(page, id, x, y, w, {});
        } else {
            row.check = Make(page, L"BUTTON", check, BS_AUTOCHECKBOX | BS_NOTIFY | WS_TABSTOP, x, y, w, 24, id);
        }
        g_rows.push_back(row);
        return &g_rows.back();
    }
    return nullptr;
}

// Settings, Comfort (after Mod settings: its rows mirror the ones there).
void BuildComfortPage(HWND page) {
    Text(page, L"Comfort", 32, 24, 600, 36, g_title);
    Text(page, L"Easier moving in VR.", 32, 64, 720, 22, nullptr, color::kDim);
    Tip(Text(page, L"Turning", 32, 117, 160, 22),
        L"Smooth: the right stick turns you, as in the game. Snap: each flick turns you by a fixed step. Your head always "
        L"turns you freely; on the horse the left stick still steers.");
    if (Row* row = ComfortRow(page, L"turn_mode.txt", nullptr, 200, 112, 300)) g_turnSetting = row->setting;
    if (Row* row = ComfortRow(page, L"snap_fade.txt", L"Snap fade", 200, 160, 300)) {
        g_comfortFade = row->check;
        Tip(g_comfortFade, L"A quick fade to black at each snap turn.");
    }
    Tip(Text(page, L"Vignette", 32, 217, 160, 22),
        L"Darkens the edges of the view while the sticks move or turn you; on the horse it follows its speed. Moving "
        L"your head never darkens it.");
    ComfortRow(page, L"comfort_vignette.txt", nullptr, 200, 212, 300);
}
// The fade only means something with snap turn.
void ShowComfort() {
    if (!g_comfortFade) return;
    bool snap = false;
    for (const Row& row : g_rows) {
        if (row.comfort && row.setting == g_turnSetting && row.combo) snap = ReadRow(row).choice != 0;
    }
    EnableWindow(g_comfortFade, snap);
    InvalidateRect(g_comfortFade, nullptr, TRUE);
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
// The first view only (controls::FirstView): the start line, Got it, Don't show again.
HWND g_startLine = nullptr, g_gotIt = nullptr, g_dontShow = nullptr;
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
                Write(cards, GroupName(l.groups[i]), t, color::kDim, DT_SINGLELINE | DT_BOTTOM, g_small);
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
void BuildControlsPage(HWND page) {
    Text(page, L"Controls", 32, 24, 160, 36, g_title);
    // The first view's header: the start line beside the title, Got it at the right and Don't
    // show again under it, hidden until ShowPage shows them (docs/FIRST-RUN-PLAN.md step 1).
    g_startLine = Text(page, controls::kStartLine, 196, 22, 424, 40);
    g_gotIt = Button(page, controls::kGotIt, kWidth - kSideWidth - 32 - 120, 22, 120, 36, kIdGotIt);
    g_dontShow = Make(page, L"BUTTON", controls::kDontShow, BS_AUTOCHECKBOX | WS_TABSTOP,
                      kWidth - kSideWidth - 32 - 120, 62, 150, 24, kIdDontShow);
    ShowWindow(g_startLine, SW_HIDE);
    ShowWindow(g_gotIt, SW_HIDE);
    ShowWindow(g_dontShow, SW_HIDE);
    Text(page, L"L is the left controller, R the right. Grip is the side button.", 32, 60, 580, 20, nullptr, color::kDim);
    Text(page, L"In game: this guide opens by itself once, after the prologue; it is always here.", 32,
         78, 580, 20, nullptr, color::kDim);
    for (int i = 0; i < kContextCount; ++i) {
        g_contextTabs.push_back(Button(page, controls::ContextName(static_cast<controls::Context>(i)), 32 + i * 128,
                                       100, 120, 36, kIdContextBase + i));
    }
    g_controlsPanel = CreateWindowExW(0, L"TsvControls", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL, S(32), S(152),
                                      S(728), S(424), page, nullptr, g_instance, nullptr);
    SetWindowTheme(g_controlsPanel, L"DarkMode_Explorer", nullptr);
    ScrollControls(0);
}

// Reads every row. False, with the problems listed, if a number is not right.
bool CollectSettings(std::vector<Value>* values, std::wstring* problems) {
    values->assign(Settings().size(), Value{});
    for (const Row& row : g_rows) {
        const Setting& s = Settings()[row.setting];
        Value& v = (*values)[row.setting];
        v = Default(s);
        if (s.kind != Kind::Numbers) {
            v = ReadRow(row);
            continue;
        }
        for (int i = 0; i < s.count; ++i) {
            const std::wstring text = WindowString(row.edit[i]);
            wchar_t* end = nullptr;
            v.numbers[i] = std::wcstof(text.c_str(), &end);
            if (text.empty() || end == text.c_str() || *end != L'\0') v.numbers[i] = NAN;
        }
        const std::wstring problem = Problem(s, v.numbers);
        if (!problem.empty()) *problems += L"• " + problem + L"\n";
    }
    return problems->empty();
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
    // The name and version, centred and narrow enough to clear Controls and Settings.
    Make(page, L"STATIC", kProductName, SS_CENTER | SS_NOPREFIX, 324, 30, kWidth - 648, 40, 0, g_title);
    g_homeRelease = Make(page, L"STATIC", L"", SS_CENTER | SS_NOPREFIX, 324, 74, kWidth - 648, 22, 0, g_small);
    g_textColors[g_homeRelease] = color::kDim;
    Button(page, L"Controls", kWidth - 48 - 132 - 12 - 132, 40, 132, 40, kIdControls);
    Button(page, L"Settings", kWidth - 48 - 132, 40, 132, 40, kIdSettings);

    g_banner = CreateWindowExW(WS_EX_CONTROLPARENT, L"TsvCard", L"", WS_CHILD | WS_CLIPSIBLINGS, S(48), S(128),
                               S(kWidth - 96), S(64), page, nullptr, g_instance, nullptr);
    g_bannerText = Make(g_banner, L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS | SS_NOPREFIX, 24, 22, kWidth - 96 - 230, 22, 0);
    g_bannerButton = Button(g_banner, L"Update", kWidth - 96 - 24 - 170, 12, 170, 40, kIdBanner);

    // Play: the primary button, but not a shout (the owner, bout 132: "a little smaller").
    const int playTop = kHomePlayTop, playHeight = kHomePlayHeight, playWidth = 232;
    g_playButton = Make(page, L"BUTTON", L"Play", BS_DEFPUSHBUTTON | WS_TABSTOP, (kWidth - playWidth) / 2, playTop,
                        playWidth, playHeight, kIdPlay, g_huge);
    g_modeLine = Make(page, L"STATIC", L"", SS_CENTER | SS_NOPREFIX, 80, playTop + playHeight + 18, kWidth - 160, 22, 0);
    g_homeStatus = Make(page, L"STATIC", L"Checking...", SS_CENTER | SS_ENDELLIPSIS | SS_NOPREFIX, 60,
                        playTop + playHeight + 48, kWidth - 120, 26, 0, g_bold);
    g_homeFix = Button(page, L"", kWidth / 2 - 176, kHomeButtonsTop, 200, 40, kIdHomeFix);
    g_homeRecheck = Button(page, L"Recheck", kWidth / 2 + 36, kHomeButtonsTop, 140, 40, kIdRecheck);

    g_cancelSkip = Button(page, L"Stop", kWidth / 2 - 100, kHomeButtonsTop, 200, 40, kIdCancelSkip);
    ShowWindow(g_cancelSkip, SW_HIDE);
    // The safe mode launcher (--safe, or Shift): the mod's safe mode start, and Flat.
    g_safeStart = Button(page, L"Safe start", kWidth / 2 - 210, kHomeButtonsTop + 52, 200, 40, kIdSafeStart);
    g_playFlat = Button(page, L"Play flat", kWidth / 2 + 10, kHomeButtonsTop + 52, 200, 40, kIdPlayFlat);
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
    g_autoLoad = Make(footer, L"BUTTON", L"Auto load newest save",
                      BS_AUTOCHECKBOX | WS_TABSTOP, 16, 128, footerWidth - 24, 24, kIdAutoLoad);
    SetWindowTheme(g_headset, L"DarkMode_CFD", nullptr);
    Tip(g_skipHome, L"Next time, start the game right away after a 3 s countdown. Hold Shift while opening to see the launcher.");
    Tip(g_autoUpdate, L"Join the rolling alpha: get the newest bug fixes and features as they ship. A newer release is "
                      L"downloaded, checked and installed by itself, and the launcher starts again.");
    Tip(g_autoLoad, L"Skip the VR main menu: the game loads your newest save straight away in the headset. "
                    L"Hold B while it loads to see the menu. The same box as the menu's own.");
    Tip(g_safeStart, L"Play once with the mod's extras off.");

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
        L"Takes effect at the game's next start.");
    Tip(Button(saves, L"Open save folder", 16, 84, footerWidth - 8, 34, kIdOpenSaves),
        L"Open the folder your saves are in with this choice.");
    Tip(g_cancelSkip, L"Stop the countdown and stay in the launcher.");
}

void ShowHeadset();  // below

void ShowProfile() {
    const Profile& p = g_editingFlat ? g_state.flatProfile : g_state.vr;
    Check(g_profileVr, !g_editingFlat);
    Check(g_profileFlat, g_editingFlat);
    Check(g_own, p.own);
    Pick(g_display, static_cast<int>(p.display));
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
    Check(g_frameGen, p.frameGen);
    Check(g_lens, p.lensOff);
    for (HWND control : {g_display, g_resolution, g_upscaler, g_upscale, g_aa, g_quality, g_vsync,
                         g_frameGen, g_lens}) {
        EnableWindow(control, !p.own);
    }
    EnableWindow(g_upscale, !p.own && p.upscaler != 0);
    EnableWindow(g_vsync, !p.own && g_editingFlat);
    EnableWindow(g_frameGen, !p.own && g_editingFlat);
    for (HWND box : {g_profileVr, g_profileFlat, g_own, g_vsync, g_frameGen, g_lens}) {
        InvalidateRect(box, nullptr, TRUE);
    }
    ShowHeadset();
}

// A setting file's text as the Mod page has it now (not saved yet), else as it is on disk.
std::string SettingText(const wchar_t* file) {
    for (const Row& row : g_rows) {
        const Setting& setting = Settings()[row.setting];
        if (std::wcscmp(setting.file, file) == 0) {
            const Value v = ReadRow(row);
            if (setting.kind == Kind::On) return v.on ? std::string("on") : std::string();
            return FileText(setting, v);
        }
    }
    return g_state.game.empty() || !Exists(g_state.game + file) ? std::string()
                                                                : ReadText(g_state.game + file) + " ";
}

// The headset's Resolution list (Graphics page): its sizes, with the one resolution.txt holds
// picked, or the file's own line after them.
void ShowResolutionList(const tsv::headsetres::Known& known, int pick) {
    if (!g_resolutionPick) return;
    const Profile& vr = g_state.vr;
    g_resolutionEntries = ResolutionEntries(known, pick, vr.width, vr.height);
    const std::string text = SettingText(L"resolution.txt");
    SendMessageW(g_resolutionPick, CB_RESETCONTENT, 0, 0);
    for (const ResolutionEntry& e : g_resolutionEntries) {
        SendMessageW(g_resolutionPick, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(e.label.c_str()));
    }
    int index = FindResolutionEntry(g_resolutionEntries, text);
    if (index < 0) {
        const std::string words = ResolutionWords(tsv::headsetres::Parse(text));
        const std::wstring line = words.empty() ? std::wstring(L"As in the file (not understood: off)")
                                                : L"As in the file: " + std::wstring(words.begin(), words.end());
        SendMessageW(g_resolutionPick, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
        index = static_cast<int>(g_resolutionEntries.size());
    }
    Pick(g_resolutionPick, index);
    EnableWindow(g_resolutionPick, !g_state.game.empty());
}

// The player picked a size: resolution.txt now (the player's own setting, kept on Play), with
// the file's other words, and the Mod page's Picture row shows the same.
void PickResolution() {
    const int index = Picked(g_resolutionPick);
    if (g_state.game.empty() || index < 0 || index >= static_cast<int>(g_resolutionEntries.size())) return;
    const std::wstring path = g_state.game + L"resolution.txt";
    const std::string text =
        ResolutionFileText(Exists(path) ? ReadText(path) : std::string(), g_resolutionEntries[index].words);
    if (!WriteText(path, text)) {
        MessageBoxW(g_window, L"Could not write resolution.txt in the game's folder.", kProductName,
                    MB_OK | MB_ICONWARNING);
    }
    for (Row& row : g_rows) {
        const Setting& setting = Settings()[row.setting];
        if (std::wcscmp(setting.file, L"resolution.txt") == 0) ShowValue(row, FromFile(setting, true, text));
    }
}

// The headset's preview and the anti-aliasing note (Graphics page).
void ShowHeadset() {
    if (!g_headsetTable) return;
    const tsv::headsetres::Known known =
        g_state.game.empty() ? tsv::headsetres::Known{}
                             : tsv::headsetres::ParseKnown(ReadText(g_state.game + L"tsushimavr_headset.txt"));
    std::vector<std::wstring> names = HeadsetNames(known);
    names.push_back(OtherHeadsetName());
    int pick = Picked(g_headsetTable);
    if (SendMessageW(g_headsetTable, CB_GETCOUNT, 0, 0) != static_cast<LRESULT>(names.size()) ||
        known.Valid() != g_knownHeadset.Valid()) {
        SendMessageW(g_headsetTable, CB_RESETCONTENT, 0, 0);
        for (const std::wstring& name : names) {
            SendMessageW(g_headsetTable, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
        }
        // The one found at the last start, else "Other headset" (its sizes come from its eye).
        pick = known.Valid() ? 0 : static_cast<int>(names.size()) - 1;
        Pick(g_headsetTable, pick);
    }
    g_knownHeadset = known;
    const Profile& vr = g_state.vr;
    SetText(g_headsetInfo,
            HeadsetPreview(known, std::max(0, pick), SettingText(L"resolution.txt"), vr.width, vr.height),
            color::kDim);
    ShowResolutionList(known, std::max(0, pick));
    const bool native = NativeStereoOn(SettingText(L"native_stereo.txt"));
    const bool pairs = !SettingText(L"stereo_on.txt").empty();
    const bool perEyeFsr = UpscalePerEye(SettingText(L"upscale.txt"));
    const VrAaPick vrAa = ChooseVrAa(native, pairs, g_system.Kind(),
                                     HighPixels(SettingText(L"resolution.txt"), vr.height),
                                     ParseVrAa(SettingText(L"vr_aa.txt")), perEyeFsr);
    SetText(g_guardNote, VrAaNote(vrAa, native, pairs, g_system.Kind(), perEyeFsr), color::kNote);
}

void ReadProfile() {
    Profile& p = g_editingFlat ? g_state.flatProfile : g_state.vr;
    p.own = Checked(g_own);
    p.display = static_cast<Display>(std::max(0, Picked(g_display)));
    const int resolution = Picked(g_resolution);
    if (resolution >= 0 && resolution < static_cast<int>(g_resolutions.size())) {
        p.width = g_resolutions[static_cast<size_t>(resolution)].first;
        p.height = g_resolutions[static_cast<size_t>(resolution)].second;
    }
    p.upscaler = static_cast<uint32_t>(std::max(0, Picked(g_upscaler)));
    p.upscale = static_cast<uint32_t>(std::max(0, Picked(g_upscale)));
    p.aa = static_cast<uint32_t>(std::max(0, Picked(g_aa)));
    p.quality = static_cast<Quality>(std::max(0, Picked(g_quality)));
    p.vsync = Checked(g_vsync);
    p.frameGen = Checked(g_frameGen);
    p.lensOff = Checked(g_lens);
}

// Settings, Graphics: the preset cards (VR in three sizes, your own, or flat), and under them
// the game's own graphics settings for VR and for flat.
void BuildGraphicsPage(HWND page) {
    Text(page, L"Graphics", 32, 24, 400, 36, g_title);
    Text(page, L"Pick a preset.",
         32, 64, 720, 22, nullptr, color::kDim);
    for (int i = 0; i < static_cast<int>(Preset::Count); ++i) {
        g_cards.push_back(Button(page, PresetText(static_cast<Preset>(i)).name, 32 + i * 146, 96, 136, 124,
                                 kIdCardBase + i));
    }
    Text(page, L"Settings for", 32, 244, 110, 22, g_bold);
    g_profileVr = Make(page, L"BUTTON", L"VR", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 150, 242, 70, 24,
                       kIdProfileVr);
    g_profileFlat = Make(page, L"BUTTON", L"Flat", BS_AUTORADIOBUTTON, 228, 242, 70, 24, kIdProfileFlat);
    g_own = Make(page, L"BUTTON", L"Keep my graphics",
                 BS_AUTOCHECKBOX | WS_TABSTOP | WS_GROUP, 32, 272, 720, 24, kIdOwn);
    int y = 306;
    const auto label = [&](int x, const wchar_t* text) { Text(page, text, x, y + 4, 130, 22, nullptr, color::kDim); };
    label(32, L"Display");
    g_display = Combo(page, kIdDisplay, 160, y, 220, {L"Borderless", L"Fullscreen", L"Window"});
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
    y += 38;
    label(32, L"Upscaler");
    g_upscaler = Combo(page, kIdUpscaler, 160, y, 220, {kUpscalers[0], kUpscalers[1], kUpscalers[2], kUpscalers[3]});
    label(404, L"Upscale");
    g_upscale = Combo(page, kIdUpscale, 532, y, 220,
                      {kUpscaleQualities[0], kUpscaleQualities[1], kUpscaleQualities[2],
                       kUpscaleQualities[3], kUpscaleQualities[4]});
    y += 38;
    label(32, L"Anti-aliasing");
    g_aa = Combo(page, kIdAa, 160, y, 220,
                 {kAntiAliasing[0], kAntiAliasing[1], kAntiAliasing[2], kAntiAliasing[3],
                  kAntiAliasing[4], kAntiAliasing[5], kAntiAliasing[6]});
    label(404, L"Quality");
    g_quality = Combo(page, kIdQuality, 532, y, 220,
                      {L"Keep", L"Very High", L"Lighter"});
    y += 44;
    g_vsync = Make(page, L"BUTTON", L"V-Sync", BS_AUTOCHECKBOX | WS_TABSTOP, 32, y, 230, 24, kIdVsync);
    g_frameGen = Make(page, L"BUTTON", L"Frame gen", BS_AUTOCHECKBOX | WS_TABSTOP, 280, y,
                      300, 24, kIdFrameGen);
    y += 30;
    g_lens = Make(page, L"BUTTON", L"No lens effects",
                  BS_AUTOCHECKBOX | WS_TABSTOP, 32, y, 300, 24, kIdLens);
    Tip(Button(page, L"Default", 592, y - 6, 160, 34, kIdRestore), L"Put back the graphics you had before the mod.");
    y += 34;
    // EXPERIMENTAL (docs/HEADSET-RESOLUTION.md): the headset, its Resolution list (writes
    // resolution.txt, also on Mod, Picture), and what that draws for its eye.
    label(32, L"Headset");
    g_headsetTable = Combo(page, kIdHeadsetTable, 160, y, 220, {});
    label(404, L"In the headset");
    g_resolutionPick = Combo(page, kIdResolutionPick, 532, y, 220, {});
    SendMessageW(g_resolutionPick, CB_SETDROPPEDWIDTH, S(470), 0);
    y += 32;
    g_headsetInfo = Text(page, L"", 32, y, 720, 36, nullptr, color::kDim);
    y += 38;
    g_guardNote = Text(page, L"", 32, y, 720, 20, nullptr, color::kNote);
    Tip(g_headsetTable, L"Experimental: your headset's eye, as the mod found it at the last start, or a common "
                        L"headset's. Its sizes are in the list beside it.");
    Tip(g_resolutionPick, L"Experimental: the size the game draws at, in your headset eye's shape instead of 16:9 "
                          L"(Borderless or Window). Picking one saves it now. 100% is one game pixel for each of "
                          L"the eye's; the fps is a rough guide against 2560 x 1440.");
    Tip(g_own, L"Leave the game's graphics as you had them before the mod.");
    Tip(g_vsync, L"Flat only: always off in VR.");
    Tip(g_frameGen, L"Flat only: always off in VR.");
    Tip(g_lens, L"No depth of field, motion blur, film grain, vignette or lens flares.");
    Tip(g_resolution, L"In VR the game draws at this size and the headset shows it. Dynamic resolution is off in VR.");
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
        vigem = vigem || (item.level == preflight::Level::Block && item.fix == preflight::Fix::GetViGEmBus);
    }
    EnableWindow(g_getViGEmBus, vigem);
    InvalidateRect(g_getViGEmBus, nullptr, TRUE);
}

void BuildSystemPage(HWND page) {
    Text(page, L"System", 32, 24, 300, 36, g_title);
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
    Button(page, L"Browse...", next(), kY, kW, kH, kIdBrowse);
    Button(page, L"Copy report", next(), kY, kW, kH, kIdCopyReport);
    g_getViGEmBus = Button(page, L"Get ViGEmBus", next(), kY, kW, kH, kIdGetViGEmBus);
    Tip(Button(page, L"OpenXR help", next(), kY, kW, kH, kIdOpenXrHelp), L"How to set your headset's software as the OpenXR runtime.");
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
    Text(page, L"Help", 32, 24, 400, 36, g_title);
    Text(page, L"Version", 32, 72, 90, 22, nullptr, color::kDim);
    g_versionText = Make(page, L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS | SS_NOPREFIX, 124, 72, 470, 22, 0);
    Button(page, L"Check updates", 602, 66, 150, 34, kIdCheckUpdates);
    struct Line { const wchar_t* button; int id; const wchar_t* text; };
    const Line lines[] = {
        {L"Open log", kIdOpenLog, L"tsushimavr.log, from the last game."},
        {L"Copy report", kIdCopyReport, L"The text below, for a bug report."},
        {L"Game folder", kIdOpenFolder, L"Where the mod, its settings and logs are."},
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
}

// --- Actions ---------------------------------------------------------------------------

void Message(const std::wstring& text, UINT icon = MB_ICONINFORMATION) {
    MessageBoxW(g_window, text.c_str(), kProductName, MB_OK | icon);
}

void Open(const std::wstring& what) {
    ShellExecuteW(g_window, L"open", what.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// The run-only switches' boxes (Setting::runOnly), from the last Save: what Play sends in
// launcher_run.txt in developer mode.
std::vector<runoverride::Line> g_runLines;

// Writes everything. False if something could not be.
bool Save(bool quiet) {
    if (g_state.game.empty()) {
        Message(L"Choose the game folder first.", MB_ICONWARNING);
        return false;
    }
    std::vector<Value> values;
    std::wstring problems;
    if (!CollectSettings(&values, &problems)) {
        Message(L"Some numbers are not right, so nothing was saved:\n\n" + problems, MB_ICONWARNING);
        return false;
    }
    ReadProfile();
    g_state.flat = g_preset == Preset::Flat;
    g_state.runtime = ChosenRuntime();
    g_state.advanced = Checked(g_advanced);

    std::wstring failed;
    const auto& all = Settings();
    g_runLines.clear();
    for (size_t i = 0; i < all.size(); ++i) {
        if (all[i].runOnly) {  // the mod's file: never written here (core/RunOverride.h)
            std::string name;
            for (const wchar_t* c = all[i].file; *c; ++c) name += static_cast<char>(*c);
            g_runLines.push_back({name, FileWanted(all[i], values[i]) ? runoverride::Say::On : runoverride::Say::Off});
            continue;
        }
        const std::wstring path = g_state.game + all[i].file;
        const bool ok = FileWanted(all[i], values[i])
                            ? WriteText(path, SaveText(all[i], values[i], Exists(path), ReadText(path)))
                            : Remove(path);
        if (!ok) failed += std::wstring(L"• ") + all[i].file + L"\n";
    }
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
    // Developer mode: the run-only switches for this run (the mod reads and removes the file).
    // Otherwise nothing is sent: the mod's own files.
    {
        const std::wstring run = g_state.game + runoverride::kRunFile;
        if (g_dev) WriteText(run, runoverride::Text(g_runLines));
        else Remove(run);
    }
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
    Message(L"In the game, a panel in front of you asks for it (it also does at every start). With the headset on: stand up straight, hold your arms out in a T with the "
            L"grips let go, and look straight ahead. Hold still until both controllers buzz long "
            L"(about 2 seconds; a short tick each second).\n\n"
            L"Your reach and the view's fallback are written as your own settings. Anything you had "
            L"set by hand is kept next to it as <file>.before_calibration.");
}

// Default: every mod setting as it was tested for the release. Graphics are not changed,
// nor the Debug page's switches (its own "All debug off" preset clears them).
void ResetSettings() {
    for (Row& row : g_rows) {
        const Setting& s = Settings()[row.setting];
        if (s.tab != Tab::Debug) ShowValue(row, Default(s));
    }
    ShowComfort();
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
    const std::wstring args = L"-NoProfile -ExecutionPolicy Bypass -File \"" + script + L"\" -GameDir \"" + game +
                              L"\" -Yes -WaitFor " + std::to_wstring(GetCurrentProcessId());
    // PowerShell by its full path in System32 (audit 2026-12-07), never a powershell.exe that
    // a search of the current folder or PATH might find first.
    wchar_t system[MAX_PATH] = {};
    const UINT length = GetSystemDirectoryW(system, MAX_PATH);
    const std::wstring powershell = (length > 0 && length < MAX_PATH ? std::wstring(system, length)
                                                                     : std::wstring(L"C:\\Windows\\System32")) +
                                    L"\\WindowsPowerShell\\v1.0\\powershell.exe";
    ShellExecuteW(nullptr, L"open", powershell.c_str(), args.c_str(), nullptr, SW_SHOWNORMAL);
    DestroyWindow(g_window);
}

void ShowPage(int index);

void LoadGame() {
    EndSafeMode(g_state.game);
    FirstStart(g_state.game);
    const bool offered = OfferNewDefaults(g_state.game);
    LoadState(&g_state);
    if (offered) SaveState(g_state);
    LoadSettings();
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
    for (const wchar_t* dev : DevSwitches()) {
        // The mod's shipped switches stay (core/ShippedDefaults.h: on by default, 2026-12-09).
        bool kept = false;
        for (const shipped::Default& d : shipped::All()) kept = kept || std::wcscmp(d.file, dev) == 0;
        if (std::wcscmp(dev, L"launcher_dev.txt") != 0 && !kept) req.oldFiles.push_back(dev);
    }
    for (const Setting& s : Settings()) req.keep.push_back(s.file);
    for (const wchar_t* own : {modswitch::kFlatFile, modswitch::kRuntimeFile, kStateFile, L"launcher_dev.txt",
                               shipped::kKnownFile}) {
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
                    L"ViGEmBus lets the VR controllers press the game's buttons, as a game controller.\n\n"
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
    if (answer != IDYES) {
        g_log->Line("native stereo: kept on (the next start tries again)");
        return;
    }
    const std::wstring path = g_state.game + L"native_stereo.txt";
    if (MoveFileExW(path.c_str(), (path + L".off").c_str(), MOVEFILE_REPLACE_EXISTING)) {
        g_log->Line("native stereo: off (native_stereo.txt set aside as native_stereo.txt.off)");
    } else {
        g_log->Line("native stereo: native_stereo.txt could NOT be set aside");
        MessageBoxW(g_window, L"Could not turn Native stereo off (native_stereo.txt in the game's folder).",
                    kProductName, MB_OK | MB_ICONERROR);
    }
    LoadSettings();
    ShowHeadset();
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
    if (!PageShown(static_cast<Page>(index), g_dev)) index = kPlayPage;  // players: never Mod settings or Debug
    if (g_page == kGraphicsPage && index != kGraphicsPage) {
        ReadProfile();
        if (g_preset != Preset::Flat) g_preset = MatchPreset(g_state.vr, false);
    }
    g_page = index;
    const bool home = index == kPlayPage;
    for (HWND control : g_settingsChrome) ShowWindow(control, home ? SW_HIDE : SW_SHOW);
    for (size_t i = 0; i < g_nav.size(); ++i) {  // System's children only under an open System
        if (g_nav[i] && !home) {
            ShowWindow(g_nav[i], NavShown(static_cast<Page>(i), static_cast<Page>(index)) ? SW_SHOW : SW_HIDE);
        }
    }
    for (size_t i = 0; i < g_pages.size(); ++i) {
        ShowWindow(g_pages[i], static_cast<int>(i) == index ? SW_SHOW : SW_HIDE);
    }
    const bool mod = index == kModPage;
    for (HWND control : g_settingsBar) ShowWindow(control, mod ? SW_SHOW : SW_HIDE);
    for (HWND nav : g_nav) {
        if (nav) InvalidateRect(nav, nullptr, FALSE);
    }
    InvalidateRect(g_window, nullptr, TRUE);
    if (home || index == kGraphicsPage) ShowCards();
    if (index == kSystemPage) ShowSystem();
    if (index == kGraphicsPage) ShowHeadset();
    if (index == kHelpPage) SetWindowTextW(g_report, MakeReport().c_str());
    ShowControlsClips(index == kControlsPage);  // the clips play only while it is shown
    // The first view's start line, Got it and Don't show again; gone once the page is left.
    // Only the tick sets controls_seen (ControlsTable.h): unticked, it opens first next start.
    g_controlsByItself = g_controlsByItself && index == kControlsPage;
    const bool firstView = index == kControlsPage && controls::FirstView(g_state.controlsSeen, g_controlsByItself);
    for (HWND control : {g_startLine, g_gotIt, g_dontShow}) {
        if (control) ShowWindow(control, firstView ? SW_SHOW : SW_HIDE);
    }
}

void BuildWindow(HWND window) {
    g_window = window;
    BOOL dark = TRUE;
    DwmSetWindowAttribute(window, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    g_dev = DevLauncher();

    // Settings' side bar: Back, the title, and the sections (SettingsPages: players never see
    // Mod settings or Debug). g_nav is by page number, as the ids are.
    g_settingsChrome.push_back(Button(window, L"‹  Back", 0, 20, kSideWidth, 40, kIdBack));
    g_settingsChrome.push_back(Text(window, L"Settings", 24, 76, kSideWidth - 30, 36, g_title));
    g_nav.assign(kPageCount, nullptr);
    int y = 128;
    for (Page page : SettingsPages(g_dev)) {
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
    BuildDebugPage(g_pages[kDebugPage]);  // built for players too: Save writes its switches as they are
    BuildComfortPage(g_pages[kComfortPage]);  // players see it: turning and the vignette
    BuildControlsPage(g_pages[kControlsPage]);  // players see it, and once by itself

    // Settings' bottom bar.
    const int bar = kHeight - kBarHeight + 10;
    g_advanced = Make(window, L"BUTTON", L"Advanced", BS_AUTOCHECKBOX | WS_TABSTOP, kSideWidth + 32, bar + 6,
                      150, 24, kIdAdvanced);
    g_settingsBar = {g_advanced, Button(window, L"Defaults", kSideWidth + 192, bar, 100, 36, kIdDefault)};
    for (HWND control : g_settingsBar) g_settingsChrome.push_back(control);
    g_skipSettings = Make(window, L"BUTTON", L"Skip launcher", BS_AUTOCHECKBOX | WS_TABSTOP, kSideWidth + 320, bar + 6,
                          200, 24, kIdSkipSettings);
    g_settingsChrome.push_back(g_skipSettings);
    g_settingsChrome.push_back(Button(window, L"Save", kWidth - 214, bar, 90, 36, kIdSave));
    g_settingsChrome.push_back(Button(window, L"Done", kWidth - 114, bar, 90, 36, kIdBack));

    g_runtimes = FindRuntimes();
    g_state.game = FindGame();
    EndSafeMode(g_state.game);  // before the settings are read: they show as the player set them
    FirstStart(g_state.game);
    if (!g_state.game.empty()) {
        const bool offered = OfferNewDefaults(g_state.game);
        LoadState(&g_state);
        if (offered) SaveState(g_state);
        installer::WinFiles files;  // what an interrupted install left (never anything else)
        files.RemoveTree(g_state.game + installer::kStagingDir);
    }
    g_system = FindSystem(g_state.game);
    Check(g_advanced, g_state.advanced);
    LayoutRows();
    LoadSettings();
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
    // TsushimaVR.exe --page N opens on that page (0 home, 1 Graphics, 2 Mod settings, 3 Help,
    // 4 System, 5 Debug, 6 Comfort, 7 Controls), as for pictures of each (--controls-tab N picks
    // the Controls page's tab). Players get home for 2 and 5. Without --page, the Controls page
    // the first time (ControlsTable.h ShowOnStart): before the first Play, not while Skip
    // launcher counts down.
    int open = static_cast<int>(OpenPage(first, g_dev));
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
            Fill(dc, RECT{S(kSideWidth), client.bottom - S(kBarHeight), client.right,
                          client.bottom - S(kBarHeight) + 1}, color::kLine);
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
            if (id >= kIdSettingBase && (code == BN_SETFOCUS || code == EN_SETFOCUS || code == CBN_SETFOCUS)) {
                ShowFocused(reinterpret_cast<HWND>(l));
                return 0;
            }
            if (id >= kIdSettingBase && (code == BN_CLICKED || code == CBN_SELCHANGE)) {
                MirrorRow(reinterpret_cast<HWND>(l));  // Comfort's rows are on two pages
                ShowDebugNote();  // a Debug box may now match a preset, or no longer
                return 0;
            }
            if (id >= kIdPresetBase && id < kIdPresetBase + static_cast<int>(DebugPresets().size())) {
                ApplyDebugPreset(static_cast<size_t>(id - kIdPresetBase));
                return 0;
            }
            switch (id) {
                case kIdPlay: Play(); break;
                case kIdSettings: ShowPage(kGraphicsPage); break;
                case kIdControls: ShowPage(kControlsPage); break;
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
                case kIdAutoLoad:
                    if (code == BN_CLICKED && !g_state.game.empty()) {
                        const bool on = Checked(reinterpret_cast<HWND>(l));
                        const std::wstring path = g_state.game + tsv::vrmainmenu::kStateFile;
                        const bool written = WriteText(path, tsv::vrmainmenu::WithAutoLoad(ReadText(path), on));
                        g_log->Line(std::string("vr main menu: Auto load ") + (on ? "ticked" : "unticked") +
                                    " (menu_auto_load=" + (on ? "1" : "0") + " in tsushimavr_state.txt" +
                                    (written ? ")" : "; NOT written)"));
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
                case kIdDefault: ResetSettings(); break;
                case kIdUninstall: Uninstall(); break;
                case kIdBrowse: Browse(); break;
                case kIdSaveChoice:
                    if (code == CBN_SELCHANGE) ChooseSave();
                    break;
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
                case kIdAdvanced:
                    g_state.advanced = Checked(g_advanced);
                    LayoutRows();
                    break;
                case kIdProfileVr:
                case kIdProfileFlat:
                    if (code == BN_CLICKED && g_editingFlat != (id == kIdProfileFlat)) {
                        ReadProfile();
                        g_editingFlat = id == kIdProfileFlat;
                        ShowProfile();
                    }
                    break;
                case kIdHeadsetTable:
                    if (code == CBN_SELCHANGE) ShowHeadset();
                    break;
                case kIdResolutionPick:
                    if (code == CBN_SELCHANGE) {
                        PickResolution();
                        ShowHeadset();
                    }
                    break;
                case kIdOwn:
                case kIdResolution:
                case kIdAa:
                case kIdUpscaler:
                    if (code == BN_CLICKED || code == CBN_SELCHANGE) {
                        ReadProfile();
                        ShowProfile();
                    }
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
                        const bool ok = ApplyGraphics(&g_state, true, g_system.Nvidia(), &error);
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
    FirstStart(game);
    log.Line("command line: done");
    return 0;
}
}  // namespace

// TsushimaVR.exe --write-tested-settings <folder>: the files of the defaults (the tested
// settings), for a release zip (tools/dev_release.ps1), so that the launcher's list is the only one.
int WriteTested(const std::wstring& folder) {
    const std::wstring dir = WithSlash(folder);
    for (const Setting& s : Settings()) {
        if (s.runOnly) continue;  // the mod ships its own (LauncherCore.h ReadPerRun)
        const Value v = Default(s);
        if (FileWanted(s, v) && !WriteText(dir + s.file, FileText(s, v))) return 1;
    }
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
    g_inkBrush = CreateSolidBrush(color::kInk);
    g_sideBrush = CreateSolidBrush(color::kSide);
    g_fieldBrush = CreateSolidBrush(color::kField);

    WNDCLASSEXW page{sizeof(page)};
    page.lpfnWndProc = PageProc;
    page.hInstance = instance;
    page.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    page.lpszClassName = L"TsvPage";
    RegisterClassExW(&page);
    WNDCLASSEXW view = page;
    view.lpfnWndProc = ViewProc;
    view.lpszClassName = L"TsvView";
    RegisterClassExW(&view);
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
