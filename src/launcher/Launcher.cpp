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

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/ModSwitches.h"
#include "core/LaunchProgress.h"
#include "launcher/LauncherCore.h"
#include "launcher/PreGameCalibration.h"
#include "launcher/Preflight.h"
#include "launcher/SystemInfo.h"

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

int WriteTested(const std::wstring& folder);  // below the window code

namespace {

using namespace tsv::launcher;
namespace modswitch = tsv::modswitch;
namespace progress = tsv::progress;
namespace sysinfo = tsv::sysinfo;
namespace preflight = tsv::preflight;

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
    kIdRestore,
    kIdCalibrate,
    kIdGetViGEmBus,
    kIdOpenXrHelp,
    kIdNavBase = 300,     // the side bar's pages
    kIdCardBase = 320,    // the preset cards
    kIdFixBase = 340,     // a status row's "fix it" button
    kIdPresetBase = 360,  // the Debug page's presets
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

std::wstring FindGame() {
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
};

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
        const size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        const std::string key = line.substr(0, equals);
        const std::wstring value = Wide(line.substr(equals + 1));
        if (key == "vr_profile") s->vr = ProfileFrom(value, VrProfile());
        else if (key == "flat_profile") s->flatProfile = ProfileFrom(value, FlatProfile());
        else if (key == "advanced") s->advanced = value == L"1";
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
    Values values;
    if (profile.own) {
        for (const auto& [name, value] : s->originals) {
            const auto& keys = GraphicsKeys();
            const auto known = std::find_if(keys.begin(), keys.end(),
                                            [&](const wchar_t* k) { return name == k; });
            if (known != keys.end()) values.push_back({*known, value});
        }
    } else {
        values = GraphicsValues(profile, !flat, nvidia);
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
constexpr int kStatusRows = 8;
constexpr int kBeforeRows = 6;  // the System page's "Before Play" card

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

struct StatusRow {
    HWND mark = nullptr, what = nullptr, detail = nullptr, fix = nullptr;
    Fix action = Fix::None;
};

HINSTANCE g_instance = nullptr;
HWND g_window = nullptr;
HFONT g_font = nullptr, g_bold = nullptr, g_title = nullptr, g_small = nullptr;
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
std::vector<Row> g_rows;
std::vector<StatusRow> g_statusRows;
std::vector<std::pair<uint32_t, uint32_t>> g_resolutions;
std::map<HWND, COLORREF> g_textColors;  // statics that are not in the paper color
bool g_editingFlat = false;  // which profile the Graphics page shows
HWND g_gamePath, g_summary, g_headset, g_advanced, g_report, g_release;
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
    Fill(dc, r, GetParent(button) == g_window ? color::kSide : color::kInk);

    if (IsNav(id)) {
        const bool chosen = id - kIdNavBase == g_page;
        if (chosen) Fill(dc, r, color::kInk);
        else if (hot) Fill(dc, r, color::kField);
        if (chosen) Fill(dc, RECT{r.left, r.top, r.left + S(3), r.bottom}, color::kAccent);
        RECT t = r;
        t.left += S(22);
        Write(dc, text, t, chosen || hot ? color::kPaper : color::kDim, DT_SINGLELINE | DT_VCENTER,
              chosen ? g_bold : nullptr);
    } else if (IsCard(id)) {
        const Preset preset = static_cast<Preset>(id - kIdCardBase);
        const bool chosen = preset == g_preset;
        const PresetInfo info = PresetText(preset);
        InflateRect(&r, -S(1), -S(1));
        Box(dc, r, hot ? color::kFieldHot : color::kField, chosen ? color::kAccent : color::kLine, chosen ? 2 : 1, 8);
        RECT t{r.left + S(12), r.top + S(10), r.right - S(10), r.top + S(32)};
        Write(dc, info.name, t, color::kPaper, DT_SINGLELINE, g_bold);
        t = RECT{r.left + S(12), r.top + S(34), r.right - S(10), r.bottom - S(22)};
        Write(dc, info.line, t, color::kDim, DT_WORDBREAK);
        t = RECT{r.left + S(12), r.bottom - S(22), r.right - S(10), r.bottom - S(6)};
        const bool own = preset == Preset::Custom;
        Write(dc, own ? L"Graphics page" : info.tested ? L"Tested" : L"Not tested yet", t,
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
        const bool play = id == kIdPlay;
        COLORREF fill = play ? (hot ? color::kAccentHot : color::kAccent) : (hot ? color::kFieldHot : color::kField);
        if (down) fill = play ? color::kAccent : color::kLine;
        if (!enabled) fill = color::kField;
        Box(dc, r, fill, play && enabled ? fill : focus ? color::kDim : color::kLine, 1, 6);
        Write(dc, text, r, enabled ? color::kPaper : color::kDim, DT_SINGLELINE | DT_VCENTER | DT_CENTER,
              play ? g_bold : nullptr);
        if (focus && play) {
            RECT f = r;
            InflateRect(&f, -S(3), -S(3));
            Box(dc, f, CLR_NONE, color::kPaper, 1, 4);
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
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
            return ControlColor(message, reinterpret_cast<HDC>(w), reinterpret_cast<HWND>(l), Surface::Card);
        case WM_ERASEBKGND: {
            HDC dc = reinterpret_cast<HDC>(w);
            RECT rect;
            GetClientRect(window, &rect);
            Fill(dc, rect, color::kInk);
            Box(dc, rect, color::kField, color::kLine, 1, 8);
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

void ShowStatus() {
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
    g_checks = Checks(f);

    for (size_t i = 0; i < g_statusRows.size(); ++i) {
        StatusRow& row = g_statusRows[i];
        const bool shown = i < g_checks.size();
        for (HWND control : {row.mark, row.what, row.detail}) ShowWindow(control, shown ? SW_SHOW : SW_HIDE);
        row.action = shown ? g_checks[i].fix : Fix::None;
        ShowWindow(row.fix, row.action != Fix::None ? SW_SHOW : SW_HIDE);
        if (!shown) continue;
        const StatusCheck& c = g_checks[i];
        SetText(row.mark, Mark(c.level), LevelColor(c.level));
        SetText(row.what, c.what);
        SetText(row.detail, c.detail, c.level == Level::Ok ? color::kDim : color::kPaper);
        if (row.action != Fix::None) SetWindowTextW(row.fix, FixLabel(row.action));
    }
    const bool flat = g_preset == Preset::Flat;
    const std::wstring summary = Summary(g_checks, flat);
    const bool waiting = summary == L"Checking...";
    SetText(g_summary, summary,
            waiting ? color::kDim : Blockers(g_checks, flat) == 0 ? color::kOk : color::kProblem);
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
         L"Default is how the mod was tested for this release. Change what you like; Default puts it back.",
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
         L"Diagnostics for a bug hunt. Each only writes a log, to tsushimavr.log or a file beside it; none is "
         L"in the tested settings. docs/DEBUG-TOOLS.md says what to record and which script reads it.",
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

void BuildComfortPage(HWND page) {
    Text(page, L"Comfort", 24, 18, 600, 28, g_title);
    Text(page,
         L"Ways to make moving in VR easier on you. They change how the view turns and moves, nothing in a fight. "
         L"Off is how the mod has always played.",
         24, 50, 728, 40, nullptr, color::kDim);

    Text(page, L"Turning", 24, 100, 600, 24, g_bold);
    Text(page,
         L"Smooth turn is the game's own: the right stick turns you. Snap turn turns you by a fixed step at once, "
         L"each time you flick the right stick to a side, which many players find easier. Your head always turns "
         L"you freely, and on the horse the left stick still steers it.",
         24, 126, 728, 60, nullptr, color::kDim);
    Text(page, L"Right stick", 24, 197, 180);
    if (Row* row = ComfortRow(page, L"turn_mode.txt", nullptr, 220, 194, 340)) g_turnSetting = row->setting;
    if (Row* row = ComfortRow(page, L"snap_fade.txt", L"A quick fade to black at each snap turn", 24, 232, 600)) {
        g_comfortFade = row->check;
    }

    Text(page, L"Vignette", 24, 282, 600, 24, g_bold);
    Text(page,
         L"Darkens the edges of the view while the sticks move or turn you, and clears again when you stop, so "
         L"there is less motion at the sides. On the horse it follows the horse's speed. Moving your head never "
         L"darkens it.",
         24, 308, 728, 60, nullptr, color::kDim);
    Text(page, L"Strength", 24, 379, 180);
    ComfortRow(page, L"comfort_vignette.txt", nullptr, 220, 376, 340);

    Text(page,
         L"Save or Play writes these. While the game runs, a change is taken within a second.",
         24, 430, 728, 20, nullptr, color::kDim);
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

void FillHeadsets() {
    SendMessageW(g_headset, CB_RESETCONTENT, 0, 0);
    const std::wstring first = L"Windows' active runtime" +
                               (g_runtimes.active.empty() ? L"" : L" (" + RuntimeName(g_runtimes.active) + L")");
    SendMessageW(g_headset, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(first.c_str()));
    int pick = 0;
    for (size_t i = 0; i < g_runtimes.paths.size(); ++i) {
        const std::wstring name = RuntimeName(g_runtimes.paths[i]) + L"   " + g_runtimes.paths[i];
        SendMessageW(g_headset, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
        if (!g_state.runtime.empty() && _wcsicmp(g_state.runtime.c_str(), g_runtimes.paths[i].c_str()) == 0) {
            pick = static_cast<int>(i) + 1;
        }
    }
    Pick(g_headset, pick);
}

void ShowCards() {
    for (HWND card : g_cards) InvalidateRect(card, nullptr, FALSE);
    EnableWindow(g_headset, g_preset != Preset::Flat);
    ShowStatus();
}

void BuildPlayPage(HWND page) {
    g_summary = Text(page, L"Checking...", 24, 18, 600, 32, g_title, color::kDim);
    Button(page, L"Check again", 640, 20, 112, 28, kIdRecheck);
    Text(page, L"Game folder", 24, 62, 90, 20, nullptr, color::kDim);
    g_gamePath = Make(page, L"STATIC", L"", SS_LEFT | SS_PATHELLIPSIS | SS_NOPREFIX, 116, 62, 520, 20, 0);
    Button(page, L"Browse...", 652, 58, 100, 26, kIdBrowse);
    for (int i = 0; i < kStatusRows; ++i) {
        const int y = 98 + i * 28;
        StatusRow row;
        row.mark = Text(page, L"", 24, y, 20, 20, g_bold);
        row.what = Text(page, L"", 48, y, 110);
        row.detail = Make(page, L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS | SS_NOPREFIX, 160, y, 466, 20, 0);
        row.fix = Button(page, L"", 632, y - 3, 120, 25, kIdFixBase + i);
        g_statusRows.push_back(row);
    }
    Text(page, L"How to play", 24, 322, 400, 24, g_bold);
    for (int i = 0; i < static_cast<int>(Preset::Count); ++i) {
        g_cards.push_back(Button(page, PresetText(static_cast<Preset>(i)).name, 24 + i * 147, 350, 137, 128,
                                 kIdCardBase + i));
    }
    Text(page, L"Headset software", 24, 498, 130);
    g_headset = Make(page, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 160, 494, 592, 300,
                     kIdHeadset);
    SetWindowTheme(g_headset, L"DarkMode_CFD", nullptr);
    Text(page,
         L"The PC software your headset connects through: Virtual Desktop, SteamVR or Meta Quest Link. "
         L"Only Meta Quest Touch controllers work for now (Quest 2, 3, 3S and Pro).",
         24, 530, 728, 40, nullptr, color::kDim);
}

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

void BuildGraphicsPage(HWND page) {
    Text(page, L"Graphics", 24, 18, 400, 28, g_title);
    Text(page, L"The game's own graphics settings, one set for VR and one for flat. Saved when the game is closed.",
         24, 50, 720, 20, nullptr, color::kDim);
    Text(page, L"Graphics for", 24, 86, 110);
    g_profileVr = Make(page, L"BUTTON", L"VR", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 140, 84, 80, 24,
                       kIdProfileVr);
    g_profileFlat = Make(page, L"BUTTON", L"Flat", BS_AUTORADIOBUTTON, 230, 84, 80, 24, kIdProfileFlat);
    g_own = Make(page, L"BUTTON", L"Don't change my graphics (keep what I had before TsushimaVR)",
                 BS_AUTOCHECKBOX | WS_TABSTOP | WS_GROUP, 24, 118, 730, 24, kIdOwn);
    int y = 156;
    const auto label = [&](const wchar_t* text) { Text(page, text, 24, y + 3, 190); };
    label(L"Display mode");
    g_display = Combo(page, kIdDisplay, 220, y, 300, {L"Borderless window", L"Fullscreen (exclusive)", L"Window"});
    y += 34;
    label(L"Resolution");
    g_resolution = Combo(page, kIdResolution, 220, y, 300, {});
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
    label(L"Upscaling");
    g_upscaler = Combo(page, kIdUpscaler, 220, y, 300, {kUpscalers[0], kUpscalers[1], kUpscalers[2], kUpscalers[3]});
    y += 34;
    label(L"Upscaling quality");
    g_upscale = Combo(page, kIdUpscale, 220, y, 300,
                      {kUpscaleQualities[0], kUpscaleQualities[1], kUpscaleQualities[2],
                       kUpscaleQualities[3], kUpscaleQualities[4]});
    y += 34;
    label(L"Anti-aliasing");
    g_aa = Combo(page, kIdAa, 220, y, 300,
                 {kAntiAliasing[0], kAntiAliasing[1], kAntiAliasing[2], kAntiAliasing[3],
                  kAntiAliasing[4], kAntiAliasing[5], kAntiAliasing[6]});
    y += 34;
    label(L"Quality");
    g_quality = Combo(page, kIdQuality, 220, y, 300,
                      {L"Don't change", L"Very High", L"Very High, lighter shadows and effects"});
    y += 40;
    g_vsync = Make(page, L"BUTTON", L"V-Sync (flat only)", BS_AUTOCHECKBOX | WS_TABSTOP, 24, y, 230, 24, kIdVsync);
    g_frameGen = Make(page, L"BUTTON", L"Frame generation (flat only)", BS_AUTOCHECKBOX | WS_TABSTOP, 270, y,
                      260, 24, kIdFrameGen);
    y += 30;
    g_lens = Make(page, L"BUTTON", L"Turn off depth of field, motion blur, film grain, vignette and lens flares",
                  BS_AUTOCHECKBOX | WS_TABSTOP, 24, y, 730, 24, kIdLens);
    y += 36;
    Text(page,
         L"In VR, the game draws at this resolution and the headset shows it. Dynamic resolution, frame "
         L"generation and V-Sync are always off in VR. The cards on the Play page fill these in for VR.",
         24, y, 728, 40, nullptr, color::kDim);
    Button(page, L"Put back the graphics I had before", 24, y + 50, 280, 28, kIdRestore);
}

// --- System page ---------------------------------------------------------------------------
//
// This PC (graphics cards, Windows, the headset's runtime), what the mod needs before Play
// (Preflight.h), and what else runs or hooks the game, with the last start. Players see it.
// The same lines go in the report (MakeReport), so that there is one report.

std::wstring BuildText() {
    const std::wstring label = Wide(modswitch::kPinnedLabel);
    switch (g_build) {
        case Build::Supported: return L"Supported (" + label + L")";
        case Build::Other: return L"not " + label + L", the one the mod supports: the mod stays off";
        case Build::Unreadable: return L"could not be read";
        default: return L"checking...";
    }
}

// The runtime picked under Headset software, or empty for Windows' active one.
std::wstring ChosenRuntime() {
    const int headset = g_headset ? Picked(g_headset) : 0;
    return headset > 0 && headset <= static_cast<int>(g_runtimes.paths.size())
               ? g_runtimes.paths[static_cast<size_t>(headset) - 1]
               : std::wstring{};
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
    lines.push_back({gpu ? Level::Ok : Level::Note, L"Graphics card",
                     gpu ? sysinfo::GpuLine(g_system.gpus[static_cast<size_t>(g_system.main)]) : L"not found"});
    std::wstring others;
    for (size_t i = 0; i < g_system.gpus.size(); ++i) {
        if (static_cast<int>(i) != g_system.main) {
            others += (others.empty() ? L"" : L"; ") + sysinfo::GpuLine(g_system.gpus[i]);
        }
    }
    lines.push_back({Level::Ok, L"Other cards", others.empty() ? std::wstring(L"none") : others});
    lines.push_back({Level::Ok, L"Windows", g_system.windows});
    const std::wstring& active = g_runtimes.active;
    const std::wstring chosen = ChosenRuntime();
    std::wstring runtime = active.empty() ? std::wstring(L"none set as Windows' active one")
                                          : RuntimeName(active) + L" (Windows' active one)";
    if (!chosen.empty() && _wcsicmp(chosen.c_str(), active.c_str()) != 0) {
        runtime += L"; the mod uses " + RuntimeName(chosen);
    }
    lines.push_back({active.empty() && chosen.empty() ? Level::Problem : Level::Ok, L"OpenXR runtime", runtime});
    return lines;
}

// The "Other programs and the last start" card.
std::vector<InfoLine> HistoryLines() {
    std::vector<InfoLine> lines;
    std::wstring clashes;
    bool maybe = false;
    for (const sysinfo::Found& f : g_system.clashes) {
        clashes += (clashes.empty() ? L"" : L", ") + f.name +
                   (f.clash == sysinfo::Clash::Close ? L" (close it)" : L" (draws over games)");
        maybe = maybe || f.clash == sysinfo::Clash::Maybe;
    }
    lines.push_back({sysinfo::MustClose(g_system.clashes) ? Level::Problem : maybe ? Level::Note : Level::Ok,
                     L"Programs", clashes.empty() ? std::wstring(L"none running that clash with the mod") : clashes});
    std::wstring proxies;
    for (const std::wstring& p : g_system.proxies) proxies += (proxies.empty() ? L"" : L", ") + p;
    lines.push_back({proxies.empty() ? Level::Ok : Level::Note, L"Other hooks",
                     proxies.empty() ? std::wstring(L"none in the game folder") : proxies});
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
    if (!g_state.game.empty()) {
        const std::wstring dump = g_state.game + progress::kCrashDumpFile;
        lines.push_back({Exists(dump) ? Level::Note : Level::Ok, L"Crash files",
                         std::wstring(progress::kCrashDumpFile) + L": " + FileLine(dump) + L";  " + kLogFile + L": " +
                             FileLine(g_state.game + kLogFile)});
    }
    return lines;
}

struct InfoRow {
    HWND mark = nullptr, what = nullptr, text = nullptr;
};
std::vector<InfoRow> g_pcRows, g_beforeRows, g_historyRows;
HWND g_getViGEmBus = nullptr;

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

void ShowSystem() {
    if (g_pcRows.empty()) return;
    const std::vector<preflight::Item> items = Preflight();
    ShowLines(g_pcRows, PcLines());
    ShowLines(g_beforeRows, BeforePlay(items));
    ShowLines(g_historyRows, HistoryLines());
    bool vigem = false;
    for (const preflight::Item& item : items) {
        vigem = vigem || (item.level == preflight::Level::Block && item.fix == preflight::Fix::GetViGEmBus);
    }
    EnableWindow(g_getViGEmBus, vigem);
    InvalidateRect(g_getViGEmBus, nullptr, TRUE);
}

void BuildSystemPage(HWND page) {
    Text(page, L"System", 24, 18, 400, 28, g_title);
    Button(page, L"Check again", 640, 20, 112, 28, kIdRecheck);
    Text(page, L"This PC, what the mod needs before Play, and what else runs. Copy report puts it all in the report.",
         24, 50, 728, 20, nullptr, color::kDim);
    Card(page, L"This PC", 24, 80, 728, 4, false, &g_pcRows);
    Card(page, L"Before Play", 24, 212, 728, kBeforeRows, true, &g_beforeRows);
    Card(page, L"Other programs and the last start", 24, 386, 728, 4, false, &g_historyRows);
    Button(page, L"Copy report", 24, 522, 140, 28, kIdCopyReport);
    g_getViGEmBus = Button(page, L"Get ViGEmBus...", 444, 522, 150, 28, kIdGetViGEmBus);
    Button(page, L"Set up OpenXR...", 602, 522, 150, 28, kIdOpenXrHelp);
}

// --- Help page ---------------------------------------------------------------------------

std::wstring ReleaseText() {
    for (const std::wstring& dir : {ExeDir(), g_state.game}) {
        if (dir.empty()) continue;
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
    Text(page, L"Help and logs", 24, 18, 400, 28, g_title);
    Text(page, L"When something goes wrong, the log says what the mod did in the last game.", 24, 50, 720, 20,
         nullptr, color::kDim);
    struct Line { const wchar_t* button; int id; const wchar_t* text; };
    const Line lines[] = {
        {L"Open the log", kIdOpenLog, L"tsushimavr.log in the game folder, from the last time the game ran."},
        {L"Copy a report", kIdCopyReport, L"Copies the text below (with the System page), for a bug report."},
        {L"Open game folder", kIdOpenFolder, L"Where the mod, its settings and its older logs are."},
        {L"Install guide", kIdGuide, L"What the mod needs, and how to install it."},
        {L"Calibrate my body", kIdCalibrate, L"Shows the T-pose panel in the game again (it also shows at every start)."},
    };
    int y = 84;
    for (const Line& line : lines) {
        Button(page, line.button, 24, y, 170, 28, line.id);
        Text(page, line.text, 210, y + 5, 540, 20, nullptr, color::kDim);
        y += 36;
    }
    g_report = Make(page, L"EDIT", L"", WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                    24, y + 6, 728, 520 - y - 6, 0);
    SetWindowTheme(g_report, L"DarkMode_Explorer", nullptr);
    Button(page, L"Uninstall...", 24, 534, 120, 28, kIdUninstall);
    Text(page, L"Removes the mod and puts back your own graphics settings.", 160, 539, 590, 20, nullptr,
         color::kDim);
}

// --- Actions ---------------------------------------------------------------------------

void Message(const std::wstring& text, UINT icon = MB_ICONINFORMATION) {
    MessageBoxW(g_window, text.c_str(), L"TsushimaVR", MB_OK | icon);
}

void Open(const std::wstring& what) {
    ShellExecuteW(g_window, L"open", what.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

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
    const int headset = Picked(g_headset);
    g_state.runtime = headset > 0 ? g_runtimes.paths[static_cast<size_t>(headset) - 1] : L"";
    g_state.advanced = Checked(g_advanced);

    std::wstring failed;
    const auto& all = Settings();
    for (size_t i = 0; i < all.size(); ++i) {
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

void Play() {
    if (GameRunning()) {
        Message(L"The game is already running.");
        return;
    }
    ShowStatus();
    // RivaTuner and the like hook the game's Present as the mod does.
    g_system.clashes = sysinfo::FindClashes(RunningPrograms());
    if (sysinfo::MustClose(g_system.clashes) &&
        MessageBoxW(g_window, (sysinfo::CloseWarning(g_system.clashes) + L"\n\nPlay anyway?").c_str(),
                    L"TsushimaVR", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    const bool flat = g_preset == Preset::Flat;
    if (!flat && Blockers(g_checks, false) > 0) {
        std::wstring list;
        for (const StatusCheck& c : g_checks) {
            if (c.level == Level::Problem && c.needed) list += std::wstring(L"• ") + c.what + L": " + c.detail + L"\n";
        }
        if (MessageBoxW(g_window, (L"VR will not work yet:\n\n" + list + L"\nStart the game anyway?").c_str(),
                        L"TsushimaVR", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
            return;
        }
    }
    // The last start never showed the headset a frame: offer the core of the mod only.
    bool safe = false;
    bool found = false;
    const progress::Progress last = LastStart(g_state.game, &found);
    if (found && !flat && progress::OfferSafeMode(last, false)) {
        std::wstring text = progress::StartFailed(last, false)
                                ? L"The last start stopped before the headset showed anything"
                                : L"The last start crashed in the NVIDIA driver's shader compiler";
        text += last.crash.empty() ? L"." : L":\n" + Wide(last.crash);
        text += L"\n\nStart in safe mode? The mod's extras (combat, hands, bow, gadgets, room scale, "
                L"stereo, sparks) are off for this start; the view in the headset stays. Your settings "
                L"come back when you open the launcher again.\n\nYes: safe mode.   No: as set.";
        const int answer = MessageBoxW(g_window, text.c_str(), L"TsushimaVR", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (answer == IDCANCEL) return;
        safe = answer == IDYES;
    }
    if (!Save(true)) return;
    if (safe && !BeginSafeMode(g_state.game)) {
        Message(L"Safe mode could not be written in the game folder; the game starts as set.", MB_ICONWARNING);
    }
    // The calibration in the headset before the game (docs/AUTO-CALIBRATION.md); never blocks Play.
    tsv::pregame::BeforeGame(g_window, g_state.game, g_state.runtime, flat, safe);
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(g_window, L"open", L"steam://rungameid/2215430", nullptr,
                                                nullptr, SW_SHOWNORMAL)) <= 32) {
        Message(L"Steam could not be started. Start the game from Steam.", MB_ICONERROR);
        return;
    }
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
                    L"Remove TsushimaVR from the game folder, and put back your own graphics settings?\n\n"
                    L"The launcher closes, and a window shows what was removed.",
                    L"TsushimaVR", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    std::wstring game = g_state.game;
    if (!game.empty() && game.back() == L'\\') game.pop_back();  // or it escapes the quote
    const std::wstring args = L"-NoProfile -ExecutionPolicy Bypass -File \"" + script + L"\" -GameDir \"" + game +
                              L"\" -Yes -WaitFor " + std::to_wstring(GetCurrentProcessId());
    ShellExecuteW(nullptr, L"open", L"powershell.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
    DestroyWindow(g_window);
}

void ShowPage(int index);

void LoadGame() {
    EndSafeMode(g_state.game);
    FirstStart(g_state.game);
    LoadState(&g_state);
    LoadSettings();
    g_preset = MatchPreset(g_state.vr, g_state.flat);
    FillHeadsets();
    g_editingFlat = g_state.flat;
    ShowProfile();
    ShowCards();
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
                Message(L"Unzip everything in the TsushimaVR zip into the game folder, next to "
                        L"GhostOfTsushima.exe, and open TsushimaVR.exe there.");
            }
            break;
        }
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
                    L"TsushimaVR", MB_OKCANCEL | MB_ICONINFORMATION) == IDOK) {
        Open(preflight::kViGEmBusUrl);
    }
}

void ShowPage(int index) {
    index = std::clamp(index, 0, kPageCount - 1);
    if (!PageShown(static_cast<Page>(index), g_dev)) index = kPlayPage;  // players: never Mod settings or Debug
    if (g_page == kGraphicsPage && index != kGraphicsPage) {
        ReadProfile();
        if (g_preset != Preset::Flat) g_preset = MatchPreset(g_state.vr, false);
    }
    g_page = index;
    for (size_t i = 0; i < g_pages.size(); ++i) {
        ShowWindow(g_pages[i], static_cast<int>(i) == index ? SW_SHOW : SW_HIDE);
    }
    const bool settings = index == kModPage;
    for (HWND control : g_settingsBar) ShowWindow(control, settings ? SW_SHOW : SW_HIDE);
    for (HWND nav : g_nav) InvalidateRect(nav, nullptr, FALSE);
    if (index == kPlayPage) ShowCards();
    if (index == kSystemPage) ShowSystem();
    if (index == kHelpPage) SetWindowTextW(g_report, MakeReport().c_str());
}

void BuildWindow(HWND window) {
    g_window = window;
    BOOL dark = TRUE;
    DwmSetWindowAttribute(window, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));

    // The side bar: the name, the release, and the pages.
    Text(window, L"TsushimaVR", 22, 20, 150, 32, g_title);
    g_release = Text(window, L"", 22, 54, 150, 18, g_small, color::kDim);
    // In the order on the screen (and of the Tab key): the pages to play at the top, System
    // and Help at the bottom. g_nav is by page number, as the ids are.
    g_dev = DevLauncher();
    g_nav.assign(kPageCount, nullptr);
    const struct { Page page; int y; } places[] = {
        {Page::Play, 92}, {Page::Graphics, 128}, {Page::Comfort, 164}, {Page::Mod, 200}, {Page::Debug, 236},
        {Page::System, 396}, {Page::Help, 432},
    };
    for (const auto& place : places) {
        const size_t i = static_cast<size_t>(place.page);
        g_nav[i] = Button(window, PageName(place.page), 0, place.y, kSideWidth, 36, kIdNavBase + static_cast<int>(i));
        // Players do not see Mod settings or Debug yet (DevLauncher).
        if (!PageShown(place.page, g_dev)) ShowWindow(g_nav[i], SW_HIDE);
    }

    for (int i = 0; i < kPageCount; ++i) {
        HWND page = CreateWindowExW(WS_EX_CONTROLPARENT, L"TsvPage", L"", WS_CHILD | WS_CLIPSIBLINGS, S(kSideWidth),
                                    0, S(kWidth - kSideWidth), S(kHeight - kBarHeight), window, nullptr, g_instance,
                                    nullptr);
        g_pages.push_back(page);
    }
    BuildPlayPage(g_pages[kPlayPage]);
    BuildGraphicsPage(g_pages[kGraphicsPage]);
    BuildModPage(g_pages[kModPage]);
    BuildHelpPage(g_pages[kHelpPage]);
    BuildSystemPage(g_pages[kSystemPage]);
    BuildDebugPage(g_pages[kDebugPage]);  // built for players too: Save writes its switches as they are
    BuildComfortPage(g_pages[kComfortPage]);  // players see it: turning and the vignette

    // The bottom bar.
    const int y = kHeight - kBarHeight + 12;
    g_advanced = Make(window, L"BUTTON", L"Show advanced", BS_AUTOCHECKBOX | WS_TABSTOP, kSideWidth + 24, y + 4,
                      150, 24, kIdAdvanced);
    g_settingsBar = {g_advanced, Button(window, L"Default", kSideWidth + 184, y, 96, 32, kIdDefault)};
    Button(window, L"Save", kWidth - 214, y, 90, 32, kIdSave);
    Make(window, L"BUTTON", L"Play", BS_DEFPUSHBUTTON | WS_TABSTOP, kWidth - 114, y, 90, 32, kIdPlay);

    g_runtimes = FindRuntimes();
    g_state.game = FindGame();
    EndSafeMode(g_state.game);  // before the settings are read: they show as the player set them
    FirstStart(g_state.game);
    if (!g_state.game.empty()) LoadState(&g_state);
    g_system = FindSystem(g_state.game);
    Check(g_advanced, g_state.advanced);
    LayoutRows();
    LoadSettings();
    g_preset = MatchPreset(g_state.vr, g_state.flat);
    FillHeadsets();
    g_editingFlat = g_state.flat;
    ShowProfile();
    const std::wstring release = ReleaseText();
    SetWindowTextW(g_release, release.empty() ? L"alpha, development build" : (L"alpha, " + release).c_str());
    CheckGame();
    // TsushimaVR.exe --page N opens on that page (0 Play, 1 Graphics, 2 Mod settings, 3 Help,
    // 4 System, 5 Debug, 6 Comfort), as for pictures of each. Players get Play for 2 and 5 (OpenPage).
    int first = 0;
    int count = 0;
    if (wchar_t** args = CommandLineToArgvW(GetCommandLineW(), &count)) {
        for (int i = 1; i + 1 < count; ++i) {
            if (std::wcscmp(args[i], L"--page") == 0) first = _wtoi(args[i + 1]);
        }
        LocalFree(args);
    }
    ShowPage(static_cast<int>(OpenPage(first, g_dev)));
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
            if (id >= kIdFixBase && id < kIdFixBase + kStatusRows) {
                RunFix(g_statusRows[static_cast<size_t>(id - kIdFixBase)].action);
                return 0;
            }
            switch (id) {
                case kIdPlay: Play(); break;
                case kIdSave: Save(false); break;
                case kIdDefault: ResetSettings(); break;
                case kIdUninstall: Uninstall(); break;
                case kIdBrowse: Browse(); break;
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
                case kIdOwn:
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
        case kHashed:
            g_build = static_cast<Build>(w);
            ShowStatus();
            ShowSystem();
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(window, message, w, l);
    }
}

}  // namespace

// TsushimaVR.exe --write-tested-settings <folder>: the files of the defaults (the tested
// settings), for a release zip (tools/dev_release.ps1), so that the launcher's list is the only one.
int WriteTested(const std::wstring& folder) {
    const std::wstring dir = WithSlash(folder);
    for (const Setting& s : Settings()) {
        const Value v = Default(s);
        if (FileWanted(s, v) && !WriteText(dir + s.file, FileText(s, v))) return 1;
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    int count = 0;
    if (wchar_t** args = CommandLineToArgvW(GetCommandLineW(), &count)) {
        const bool write = count == 3 && std::wcscmp(args[1], L"--write-tested-settings") == 0;
        const std::wstring folder = write ? args[2] : L"";
        LocalFree(args);
        if (write) return WriteTested(folder);
    }
    g_instance = instance;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    g_dpi = static_cast<int>(GetDpiForSystem());
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);

    NONCLIENTMETRICSW metrics{sizeof(metrics)};
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, static_cast<UINT>(g_dpi));
    LOGFONTW base = metrics.lfMessageFont;
    base.lfHeight = base.lfHeight * 10 / 9;  // a little larger than Windows' 9 points, for reading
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

    WNDCLASSEXW main{sizeof(main)};
    main.lpfnWndProc = WindowProc;
    main.hInstance = instance;
    main.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    main.hbrBackground = g_sideBrush;
    main.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    if (!main.hIcon) main.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    main.lpszClassName = L"TsushimaVRLauncher";
    RegisterClassExW(&main);

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT rect{0, 0, S(kWidth), S(kHeight)};
    AdjustWindowRectExForDpi(&rect, style, FALSE, 0, static_cast<UINT>(g_dpi));
    HWND window = CreateWindowExW(WS_EX_CONTROLPARENT, main.lpszClassName, L"TsushimaVR Launcher", style,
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
    CoUninitialize();
    return 0;
}
