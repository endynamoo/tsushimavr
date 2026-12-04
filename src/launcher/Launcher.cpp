// TsushimaVR.exe: the launcher. It finds the game, shows whether everything the mod needs
// is there, changes the mod's settings (the files in the game folder), the headset's
// OpenXR runtime, VR or flat, and the game's own graphics settings for each, and then
// starts the game through Steam. It can also run the uninstall script.
//
// What it decides is in LauncherCore.h, which launcher_selftest checks.

#include <windows.h>
#include <bcrypt.h>
#include <commctrl.h>
#include <dxgi1_4.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/LaunchProgress.h"
#include "core/ModSwitches.h"
#include "launcher/LauncherCore.h"
#include "launcher/Preflight.h"
#include "launcher/SystemInfo.h"

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

int WriteTested(const std::wstring& folder);  // below the launcher's window code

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
    kIdTabs = 100,
    kIdPlay,
    kIdSave,
    kIdTested,
    kIdDefaults,
    kIdUninstall,
    kIdAdvanced,
    kIdBrowse,
    kIdModeVr,
    kIdModeFlat,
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
    kIdCopyReport,
    kIdRefreshSystem,
    kIdGetViGEmBus,
    kIdOpenXrHelp,
    kIdDebugList,
    kIdPresetBase = 900,    // the Debug tab's preset buttons, in the order of DebugPresets()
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

struct Row {
    size_t setting = 0;
    HWND check = nullptr, label = nullptr, range = nullptr;
    HWND edit[2] = {};
    // The Debug tab's rows are items with check boxes in one list (g_debugList), by group.
    HWND list = nullptr;
    int item = -1;
};

HINSTANCE g_instance = nullptr;
HWND g_window = nullptr, g_tabs = nullptr;
HFONT g_font = nullptr, g_bold = nullptr;
int g_dpi = 96;
State g_state;
Runtimes g_runtimes;
std::vector<HWND> g_pages;
std::vector<Row> g_rows;
std::vector<std::pair<uint32_t, uint32_t>> g_resolutions;
bool g_editingFlat = false;  // which profile the Graphics page shows
HWND g_gamePath, g_status, g_modeVr, g_modeFlat, g_headset, g_advanced, g_systemText;
HWND g_debugList = nullptr;
System g_system;
HWND g_profileVr, g_profileFlat, g_own, g_display, g_resolution, g_upscaler, g_upscale, g_aa,
    g_quality, g_vsync, g_frameGen, g_lens, g_graphicsNote;
std::wstring g_buildText = L"checking...";

int S(int value) { return MulDiv(value, g_dpi, 96); }

HWND Make(HWND parent, const wchar_t* type, const wchar_t* text, DWORD style, int x, int y, int w,
          int h, int id, HFONT font = nullptr) {
    HWND control = CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h),
                                   parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_instance,
                                   nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font ? font : g_font), TRUE);
    return control;
}

HWND Text(HWND parent, const wchar_t* text, int x, int y, int w, int h = 20, HFONT font = nullptr) {
    return Make(parent, L"STATIC", text, SS_LEFT, x, y, w, h, 0, font);
}

HWND Combo(HWND parent, int id, int x, int y, int w, std::initializer_list<const wchar_t*> items) {
    HWND combo = Make(parent, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x, y, w, 300, id);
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

LRESULT CALLBACK PageProc(HWND window, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
        case WM_COMMAND:
            return SendMessageW(g_window, message, w, l);
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
            if (reinterpret_cast<HWND>(l) == g_systemText) {  // a read-only edit: it scrolls
                SetBkColor(reinterpret_cast<HDC>(w), GetSysColor(COLOR_WINDOW));
                return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
            }
            SetBkMode(reinterpret_cast<HDC>(w), TRANSPARENT);
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
        case WM_ERASEBKGND: {
            RECT rect;
            GetClientRect(window, &rect);
            FillRect(reinterpret_cast<HDC>(w), &rect, GetSysColorBrush(COLOR_WINDOW));
            return 1;
        }
        default:
            return DefWindowProcW(window, message, w, l);
    }
}

// --- What the mod needs before Play ---------------------------------------------------------

std::vector<preflight::Item> Preflight(bool flat) {
    preflight::Input in;
    const std::wstring& game = g_state.game;
    in.flat = flat;
    in.gameFound = !game.empty();
    in.buildText = g_buildText;
    in.buildSupported = g_buildText.rfind(L"Supported", 0) == 0;
    in.modInstalled = in.gameFound && Exists(game + L"tsushimavr.asi");
    in.loader = in.gameFound ? AsiLoader(game) : std::wstring{};
    in.vigemInstalled = ServiceInstalled(L"ViGEmBus");
    in.vigemRunning = ServiceRunning(L"ViGEmBus");
    // The runtime the mod will use: the one picked under Headset, or Windows' active one.
    const std::wstring json = g_state.runtime.empty() ? g_runtimes.active : g_state.runtime;
    if (!json.empty()) {
        in.runtimeName = RuntimeName(json);
        in.runtimeJson = Exists(json);
        const std::wstring library =
            preflight::LibraryFile(json, preflight::LibraryPath(Wide(ReadText(json))));
        in.runtimeLibrary = !library.empty() && Exists(library);
    }
    in.folderWritable = in.gameFound && FolderWritable(game);
    in.proxies = g_system.proxies;
    return preflight::Check(in);
}

// --- Status ----------------------------------------------------------------------------

void ShowStatus() {
    const std::wstring& game = g_state.game;
    std::wstring text;
    const auto line = [&](const wchar_t* ok, const std::wstring& what) {
        text += std::wstring(ok) + L"   " + what + L"\r\n";
    };
    if (game.empty()) {
        line(L"✗", L"The game was not found. Choose its folder with Browse.");
        SetWindowTextW(g_status, text.c_str());
        return;
    }
    for (const preflight::Item& item : Preflight(Checked(g_modeFlat))) line(preflight::Mark(item.level), item.text);
    const std::wstring loader = AsiLoader(game);
    if (!loader.empty() && Exists(game + L"tsushimavr.asi")) line(L"✓", L"The mod is installed, with its ASI loader (" + loader + L").");
    const bool running = GameRunning();
    if (running) line(L"!", L"The game is running. Graphics settings change after it closes.");
    if (sysinfo::MustClose(g_system.clashes)) line(L"✗", sysinfo::CloseWarning(g_system.clashes));
    for (const sysinfo::Found& f : g_system.clashes) {
        if (f.clash == sysinfo::Clash::Maybe) {
            line(L"!", f.name + L" is running: it draws in games. If the game crashes, close it.");
        }
    }
    bool found = false;
    const progress::Progress last = LastStart(game, &found);
    const progress::OverlayPipeline* left = progress::FindOverlayPipeline(last.pipeline);
    if (found && !running && progress::DriverCompilerCrash(last) && left) {
        line(L"!", L"The last start crashed in the NVIDIA driver's shader compiler while the mod made its " +
                       Wide(left->name) + L" pipeline. The mod leaves it out from now on (" + left->offFile +
                       L" in the game folder; delete it to try again). See TsushimaVR-INSTALL.md, Troubleshooting.");
    } else if (found && progress::OfferSafeMode(last, running)) {
        line(L"!", std::wstring(progress::DriverCompilerCrash(last)
                                    ? L"The last start crashed in the NVIDIA driver's shader compiler. "
                                    : L"The last start stopped before the headset showed anything. ") +
                       L"Play offers safe mode; the System tab can copy a report.");
    }
    SetWindowTextW(g_status, text.c_str());
}

// --- System page and the report ------------------------------------------------------------

void Message(const std::wstring& text, UINT icon = MB_ICONINFORMATION);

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

// What a player pastes in a report, and what the System page shows.
std::wstring SystemSummary() {
    const std::wstring& game = g_state.game;
    std::wstring text;
    const auto line = [&](const std::wstring& what) { text += what + L"\r\n"; };
    line(L"TsushimaVR system report");
    line(L"");
    line(L"Before Play:");
    for (const preflight::Item& item : Preflight(g_state.flat)) {
        line(std::wstring(L"  ") + preflight::Mark(item.level) + L"  " + item.text);
    }
    line(L"");
    if (g_system.main >= 0) {
        line(L"GPU: " + sysinfo::GpuLine(g_system.gpus[static_cast<size_t>(g_system.main)]));
    } else {
        line(L"GPU: not found");
    }
    for (size_t i = 0; i < g_system.gpus.size(); ++i) {
        if (static_cast<int>(i) != g_system.main) line(L"Other GPU: " + sysinfo::GpuLine(g_system.gpus[i]));
    }
    line(L"Windows: " + g_system.windows);
    line(L"OpenXR runtime (Windows' active): " +
         (g_runtimes.active.empty() ? L"none" : RuntimeName(g_runtimes.active) + L" (" + g_runtimes.active + L")"));
    line(L"OpenXR runtime for the mod: " +
         (g_state.runtime.empty() ? std::wstring(L"Windows' active one") : RuntimeName(g_state.runtime)));
    std::wstring clashes;
    for (const sysinfo::Found& f : g_system.clashes) {
        clashes += (clashes.empty() ? L"" : L", ") + f.name +
                   (f.clash == sysinfo::Clash::Close ? L" (close it)" : L" (may draw an overlay)");
    }
    line(L"Programs that can clash: " + (clashes.empty() ? std::wstring(L"none running") : clashes));
    std::wstring proxies;
    for (const std::wstring& p : g_system.proxies) proxies += (proxies.empty() ? L"" : L", ") + p;
    line(L"Other D3D hooks in the game folder: " + (proxies.empty() ? std::wstring(L"none") : proxies));
    line(L"Game version: " + g_buildText);
    line(L"Mode: " + std::wstring(g_state.flat ? L"flat" : L"VR"));
    if (g_system.Nvidia()) {
        line(L"NVIDIA: the VR graphics settings turn off Reflex and frame generation (DLSS FG).");
    }
    bool found = false;
    const progress::Progress last = LastStart(game, &found);
    if (found) {
        line(L"Last start: " + Wide(last.started) + L", reached \"" + Wide(progress::StageName(last.stage)) +
             L"\"" + (last.exited ? L", closed normally" : L", did not close normally") +
             (last.safeMode ? L", in safe mode" : L""));
        if (!last.crash.empty()) line(L"Last crash: " + Wide(last.crash));
        if (!last.pipeline.empty()) line(L"The mod was making its pipeline: " + Wide(last.pipeline));
    } else {
        line(L"Last start: no record");
    }
    if (!game.empty()) {
        line(L"Crash dump: " + std::wstring(progress::kCrashDumpFile) + L": " +
             FileLine(game + progress::kCrashDumpFile));
        line(L"Log: tsushimavr.log: " + FileLine(game + L"tsushimavr.log"));
    }
    return text;
}

HWND g_getViGEmBus, g_openXrHelp;

void ShowSystem() {
    if (g_systemText) SetWindowTextW(g_systemText, SystemSummary().c_str());
    bool vigem = false, openxr = false;
    for (const preflight::Item& item : Preflight(false)) {
        vigem = vigem || (item.level == preflight::Level::Block && item.fix == preflight::Fix::GetViGEmBus);
        openxr = openxr || (item.level == preflight::Level::Block && item.fix == preflight::Fix::OpenXrHelp);
    }
    if (g_getViGEmBus) EnableWindow(g_getViGEmBus, vigem);
    if (g_openXrHelp) EnableWindow(g_openXrHelp, openxr);
}

// No driver is installed without the player: the button opens ViGEmBus's official release
// page, where they run its installer themselves.
void GetViGEmBus() {
    if (MessageBoxW(g_window,
                    L"ViGEmBus lets the VR controllers press the game's buttons, as a game controller.\n\n"
                    L"Its official release page opens in your browser. Download the .exe of the latest "
                    L"release, run it, and accept its driver. Then press Check again on the System tab.",
                    L"TsushimaVR", MB_OKCANCEL | MB_ICONINFORMATION) == IDOK) {
        ShellExecuteW(g_window, L"open", preflight::kViGEmBusUrl, nullptr, nullptr, SW_SHOWNORMAL);
    }
}

void RunFix(preflight::Fix fix) {
    if (fix == preflight::Fix::GetViGEmBus) GetViGEmBus();
    if (fix == preflight::Fix::OpenXrHelp) Message(preflight::OpenXrHelpText());
}

// The last `count` lines of a text file.
std::string Tail(const std::string& text, size_t count) {
    size_t at = text.size();
    for (size_t lines = 0; at > 0 && lines <= count;) {
        --at;
        if (text[at] == '\n') ++lines;
    }
    return at == 0 ? text : text.substr(at + 1);
}

bool ToClipboard(const std::wstring& text) {
    if (!OpenClipboard(g_window)) return false;
    EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    bool ok = false;
    if (memory) {
        if (void* to = GlobalLock(memory)) {
            std::memcpy(to, text.c_str(), bytes);
            GlobalUnlock(memory);
            ok = SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
        }
        if (!ok) GlobalFree(memory);
    }
    CloseClipboard();
    return ok;
}

std::wstring Quoted(std::wstring path) {  // for PowerShell's single quotes
    for (size_t at = 0; (at = path.find(L'\'', at)) != std::wstring::npos; at += 2) path.insert(at, L"'");
    return L"'" + path + L"'";
}

// Runs a hidden PowerShell command and waits up to a minute.
bool RunPowerShell(const std::wstring& command) {
    std::wstring line = L"powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command " + command;
    STARTUPINFOW startup{sizeof(startup)};
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr,
                        &startup, &process)) {
        return false;
    }
    const bool done = WaitForSingleObject(process.hProcess, 60000) == WAIT_OBJECT_0;
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return done && code == 0;
}

// The summary goes to the clipboard (to paste in the message), and a zip with it, the
// newest logs, the progress, the crash dump and the settings goes on the desktop (to attach).
void CopyReport() {
    const std::wstring& game = g_state.game;
    g_system = FindSystem(game);
    ShowSystem();
    ShowStatus();
    const std::wstring summary = SystemSummary();
    const bool copied = ToClipboard(summary);
    if (game.empty()) {
        Message(copied ? L"The system summary is in the clipboard. (The game was not found, so there are no logs.)"
                       : L"The clipboard could not be used.");
        return;
    }

    std::string report = Utf8(summary);
    report += "\r\nSwitch files in the game folder:\r\n";
    for (const Setting& s : Settings()) {
        if (Exists(game + s.file)) report += "  " + Utf8(s.file) + "\r\n";
        if (Exists(game + s.file + L".off")) report += "  " + Utf8(s.file) + ".off (set aside)\r\n";
    }
    report += "\r\nThe end of tsushimavr.log:\r\n" + Tail(ReadText(game + L"tsushimavr.log"), 80);

    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temp);
    const std::wstring folder = std::wstring(temp) + L"TsushimaVR-report\\";
    CreateDirectoryW(folder.c_str(), nullptr);
    WIN32_FIND_DATAW entry{};
    HANDLE find = FindFirstFileW((folder + L"*").c_str(), &entry);
    if (find != INVALID_HANDLE_VALUE) {  // the last report's files
        do {
            if (!(entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((folder + entry.cFileName).c_str());
        } while (FindNextFileW(find, &entry));
        FindClose(find);
    }
    WriteText(folder + L"TsushimaVR-report.txt", report);  // in TEMP, not the game folder
    for (const std::wstring& name : {std::wstring(L"tsushimavr.log"), std::wstring(L"tsushimavr.1.log"),
                                     std::wstring(L"tsushimavr.2.log"), std::wstring(progress::kProgressFile),
                                     std::wstring(progress::kCrashDumpFile), std::wstring(L"tsushimavr.ini"),
                                     std::wstring(kStateFile), std::wstring(progress::kSafeModeFile)}) {
        if (Exists(game + name)) CopyFileW((game + name).c_str(), (folder + name).c_str(), FALSE);
    }

    PWSTR desktop = nullptr;
    std::wstring zipDir = folder;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desktop)) && desktop) {
        zipDir = WithSlash(desktop);
    }
    if (desktop) CoTaskMemFree(desktop);
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t name[64];
    std::swprintf(name, 64, L"TsushimaVR-report-%04u%02u%02u-%02u%02u.zip", now.wYear, now.wMonth, now.wDay,
                  now.wHour, now.wMinute);
    const std::wstring zip = zipDir + name;
    const bool zipped = RunPowerShell(L"\"Compress-Archive -Path " + Quoted(folder + L"*") + L" -DestinationPath " +
                                      Quoted(zip) + L" -Force\"") &&
                        Exists(zip);
    if (zipped) {
        Message(L"The report is on your desktop:\n" + std::wstring(name) +
                L"\n\nAttach it to your report on Discord. " +
                (copied ? L"A short summary is in the clipboard: paste it in the message." : L""));
        ShellExecuteW(nullptr, L"open", L"explorer.exe", (L"/select,\"" + zip + L"\"").c_str(), nullptr,
                      SW_SHOWNORMAL);
    } else {
        Message(L"The zip could not be made. The files are in:\n" + folder + L"\n\nAttach them to your report. " +
                    (copied ? L"A short summary is in the clipboard." : L""),
                MB_ICONWARNING);
        ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

DWORD WINAPI HashThread(LPVOID) {
    const std::wstring exe = g_state.game + kGameExe;
    const std::string hash = Sha256(exe);
    auto* text = new std::wstring;
    if (hash.empty()) *text = L"could not be read";
    else if (hash == modswitch::kPinnedSha256)
        *text = L"Supported (" + Wide(modswitch::kPinnedLabel) + L")";
    else
        *text = L"not the one the mod supports (" + Wide(modswitch::kPinnedLabel) +
                L"). The mod stays off, and the game is played flat, until an update.";
    PostMessageW(g_window, kHashed, 0, reinterpret_cast<LPARAM>(text));
    return 0;
}

void CheckGame() {
    g_buildText = L"checking...";
    if (!g_state.game.empty()) {
        if (HANDLE thread = CreateThread(nullptr, 0, HashThread, nullptr, 0, nullptr)) CloseHandle(thread);
    }
    SetWindowTextW(g_gamePath, g_state.game.empty() ? L"(not found)" : g_state.game.c_str());
    ShowStatus();
}

// --- Settings pages --------------------------------------------------------------------

void LayoutRows() {
    std::vector<int> y(static_cast<size_t>(Tab::Count), 44);
    for (Row& row : g_rows) {
        if (row.list) continue;  // the Debug tab's list lays itself out
        const Setting& s = Settings()[row.setting];
        const bool show = !s.advanced || g_state.advanced;
        int& at = y[static_cast<size_t>(s.tab)];
        for (HWND control : {row.check, row.label, row.range, row.edit[0], row.edit[1]}) {
            if (!control) continue;
            ShowWindow(control, show ? SW_SHOW : SW_HIDE);
            if (!show) continue;
            RECT rect;
            GetWindowRect(control, &rect);
            MapWindowPoints(nullptr, GetParent(control), reinterpret_cast<POINT*>(&rect), 2);
            SetWindowPos(control, nullptr, rect.left, S(at) + (control == row.check ? 0 : S(2)), 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER);
        }
        if (show) at += 30;
    }
}

void ShowValue(const Row& row, const Value& v) {
    const Setting& s = Settings()[row.setting];
    if (row.list) {
        ListView_SetCheckState(row.list, row.item, v.on ? TRUE : FALSE);
        return;
    }
    if (s.kind != Kind::Numbers) {
        Check(row.check, v.on);
        return;
    }
    for (int i = 0; i < s.count; ++i) {
        wchar_t text[32];
        std::swprintf(text, 32, L"%g", v.numbers[i]);
        SetWindowTextW(row.edit[i], text);
    }
}

void LoadSettings() {
    for (const Row& row : g_rows) {
        const Setting& s = Settings()[row.setting];
        const std::wstring path = g_state.game + s.file;
        ShowValue(row, FromFile(s, Exists(path), ReadText(path)));
    }
}

// The Debug tab: the diagnostics in one list with check boxes, by group, and presets above
// it that set the whole list (LauncherCore.h DebugSwitches, DebugPresets).
HWND g_debugNote = nullptr;

void BuildDebugPage(HWND page) {
    Text(page, L"Debug: diagnostics", 16, 12, 600, 22, g_bold);
    Text(page,
         L"Each one only logs, to tsushimavr.log or a file beside it; none is in the tested settings. "
         L"A preset sets the whole list. Save or Play writes the files. docs/DEBUG-TOOLS.md: what to "
         L"record, and which script reads the log.",
         16, 38, 750, 34);
    const auto& presets = DebugPresets();
    for (size_t i = 0; i < presets.size(); ++i) {
        Make(page, L"BUTTON", presets[i].name, BS_PUSHBUTTON | WS_TABSTOP, 16 + static_cast<int>(i) * 112, 76,
             104, 28, kIdPresetBase + static_cast<int>(i));
    }
    g_debugNote = Text(page, L"", 16 + static_cast<int>(presets.size()) * 112, 76, 760 - static_cast<int>(presets.size()) * 112, 32);
    RECT client;
    GetClientRect(page, &client);
    const int height = std::max(120, MulDiv(client.bottom, 96, g_dpi) - 116 - 8);
    HWND list = Make(page, WC_LISTVIEWW, L"",
                     LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_BORDER | WS_TABSTOP,
                     16, 116, 750, height, kIdDebugList);
    g_debugList = list;
    ListView_SetExtendedListViewStyle(list, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_LABELTIP |
                                                LVS_EX_INFOTIP | LVS_EX_DOUBLEBUFFER);
    const wchar_t* headers[] = {L"Switch", L"What it logs"};
    const int widths[] = {180, 545};
    for (int c = 0; c < 2; ++c) {
        LVCOLUMNW column{};
        column.mask = LVCF_TEXT | LVCF_WIDTH;
        column.pszText = const_cast<wchar_t*>(headers[c]);
        column.cx = S(widths[c]);
        ListView_InsertColumn(list, c, &column);
    }
    ListView_EnableGroupView(list, TRUE);
    for (int g = 0; g < static_cast<int>(DebugGroup::Count); ++g) {
        LVGROUP group{};
        group.cbSize = sizeof(group);
        group.mask = LVGF_HEADER | LVGF_GROUPID;
        group.pszHeader = const_cast<wchar_t*>(DebugGroupName(static_cast<DebugGroup>(g)));
        group.iGroupId = g;
        ListView_InsertGroup(list, -1, &group);
    }
    const auto& all = Settings();
    int count = 0;
    for (size_t i = 0; i < all.size(); ++i) {
        const Setting& s = all[i];
        const DebugSwitch* d = s.tab == Tab::Debug ? FindDebug(s.file) : nullptr;
        if (!d) continue;
        LVITEMW item{};
        item.mask = LVIF_TEXT | LVIF_GROUPID | LVIF_PARAM;
        item.iItem = count++;
        item.pszText = const_cast<wchar_t*>(s.file);
        item.iGroupId = static_cast<int>(d->group);
        item.lParam = static_cast<LPARAM>(i);
        Row row;
        row.setting = i;
        row.list = list;
        row.item = ListView_InsertItem(list, &item);
        ListView_SetItemText(list, row.item, 1, const_cast<wchar_t*>(s.label));
        g_rows.push_back(row);
    }
}

// A preset's files on, every other debug file off (not saved until Save or Play).
void ApplyPreset(size_t index) {
    const DebugPreset& preset = DebugPresets()[index];
    for (const Row& row : g_rows) {
        if (!row.list) continue;
        Value v = Default(Settings()[row.setting]);
        v.on = PresetHas(preset, Settings()[row.setting].file);
        ShowValue(row, v);
    }
    SetWindowTextW(g_debugNote, (std::wstring(preset.name) + L": " + preset.what + L". Save to keep it.").c_str());
}

void BuildSettingPage(HWND page, Tab tab) {
    if (tab == Tab::Debug) {
        BuildDebugPage(page);
        return;
    }
    Text(page, (std::wstring(TabName(tab)) + L" settings").c_str(), 16, 12, 600, 22, g_bold);
    const auto& all = Settings();
    for (size_t i = 0; i < all.size(); ++i) {
        const Setting& s = all[i];
        if (s.tab != tab) continue;
        Row row;
        row.setting = i;
        const int id = kIdSettingBase + static_cast<int>(i) * 4;
        const std::wstring label = std::wstring(s.label) + (s.advanced ? L"  (advanced)" : L"");
        if (s.kind == Kind::Numbers) {
            row.label = Text(page, label.c_str(), 16, 0, 420);
            for (int k = 0; k < s.count; ++k) {
                row.edit[k] = Make(page, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP,
                                   440 + k * 76, 0, 68, 22, id + 1 + k);
            }
            wchar_t range[80];
            if (s.count == 1) std::swprintf(range, 80, L"%g to %g", s.low[0], s.high[0]);
            else std::swprintf(range, 80, L"%g to %g, %g to %g", s.low[0], s.high[0], s.low[1], s.high[1]);
            row.range = Text(page, range, 600, 0, 170);
        } else {
            row.check = Make(page, L"BUTTON", label.c_str(), BS_AUTOCHECKBOX | WS_TABSTOP, 16, 0, 740, 24, id);
        }
        g_rows.push_back(row);
    }
}

// Reads every row. False, with the problems listed, if a number is not right.
bool CollectSettings(std::vector<Value>* values, std::wstring* problems) {
    values->assign(Settings().size(), Value{});
    for (const Row& row : g_rows) {
        const Setting& s = Settings()[row.setting];
        Value& v = (*values)[row.setting];
        v = Default(s);
        if (row.list) {
            v.on = ListView_GetCheckState(row.list, row.item) != FALSE;
            continue;
        }
        if (s.kind != Kind::Numbers) {
            v.on = Checked(row.check);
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

void BuildPlayPage(HWND page) {
    Text(page, L"TsushimaVR", 16, 12, 400, 24, g_bold);
    Text(page, L"Game folder:", 16, 46, 100);
    g_gamePath = Make(page, L"STATIC", L"", SS_LEFT | SS_PATHELLIPSIS, 120, 46, 540, 20, 0);
    Make(page, L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, 670, 42, 90, 26, kIdBrowse);
    g_status = Make(page, L"STATIC", L"", SS_LEFT, 16, 80, 744, 186, 0);

    const int y = 276;  // below the status, which has room for ten lines
    Text(page, L"Play", 16, y, 400, 22, g_bold);
    g_modeVr = Make(page, L"BUTTON", L"In VR, with the mod", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP,
                    16, y + 28, 300, 24, kIdModeVr);
    g_modeFlat = Make(page, L"BUTTON", L"Flat, on the screen (the mod stays off)", BS_AUTORADIOBUTTON,
                      330, y + 28, 400, 24, kIdModeFlat);
    Text(page, L"Headset (OpenXR runtime):", 16, y + 68, 190);
    g_headset = Make(page, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP | WS_GROUP,
                     210, y + 64, 550, 300, kIdHeadset);
    Text(page,
         L"Pick the PC software your headset connects through, such as Virtual Desktop, SteamVR or "
         L"Meta Quest Link. Only Meta Quest Touch controllers are supported for now (Quest 2, 3, "
         L"3S and Pro).",
         16, y + 100, 744, 40);
    Text(page,
         L"Settings are saved in the game folder. Graphics settings are changed for VR, and your own "
         L"are kept and put back for Flat, or when you uninstall.",
         16, y + 146, 744, 40);
}

void BuildSystemPage(HWND page) {
    Text(page, L"System", 16, 12, 400, 22, g_bold);
    g_systemText = Make(page, L"EDIT", L"",
                        ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_BORDER | WS_TABSTOP, 16,
                        44, 744, 330, 0);
    Text(page,
         L"If the game crashes or the headset stays black, press Copy report: a zip with this, the "
         L"mod's logs and its crash dump goes on your desktop, to attach to your report on Discord.",
         16, 384, 744, 40);
    Make(page, L"BUTTON", L"Copy report", BS_PUSHBUTTON | WS_TABSTOP, 16, 430, 140, 30, kIdCopyReport);
    Make(page, L"BUTTON", L"Check again", BS_PUSHBUTTON | WS_TABSTOP, 166, 430, 120, 30, kIdRefreshSystem);
    g_getViGEmBus = Make(page, L"BUTTON", L"Get ViGEmBus...", BS_PUSHBUTTON | WS_TABSTOP, 400, 430, 170, 30,
                         kIdGetViGEmBus);
    g_openXrHelp = Make(page, L"BUTTON", L"Set up OpenXR...", BS_PUSHBUTTON | WS_TABSTOP, 580, 430, 180, 30,
                        kIdOpenXrHelp);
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
    Text(page, L"Graphics", 16, 12, 400, 22, g_bold);
    Text(page, L"Settings for:", 16, 46, 110);
    g_profileVr = Make(page, L"BUTTON", L"VR", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 130, 44, 80, 24,
                       kIdProfileVr);
    g_profileFlat = Make(page, L"BUTTON", L"Flat", BS_AUTORADIOBUTTON, 220, 44, 80, 24, kIdProfileFlat);
    g_own = Make(page, L"BUTTON", L"Use my own game settings (as they were before the launcher changed them)",
                 BS_AUTOCHECKBOX | WS_TABSTOP | WS_GROUP, 16, 80, 740, 24, kIdOwn);
    int y = 116;
    const auto label = [&](const wchar_t* text) { Text(page, text, 16, y + 3, 200); };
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
                      {L"Leave the game's own", L"Very High (the game's preset)",
                       L"Lighter, for stereo in matched pairs"});
    y += 38;
    g_vsync = Make(page, L"BUTTON", L"V-Sync (flat only)", BS_AUTOCHECKBOX | WS_TABSTOP, 16, y, 240, 24, kIdVsync);
    g_frameGen = Make(page, L"BUTTON", L"Frame generation (flat only)", BS_AUTOCHECKBOX | WS_TABSTOP, 260, y,
                      260, 24, kIdFrameGen);
    y += 30;
    g_lens = Make(page, L"BUTTON", L"Turn off depth of field, motion blur, film grain, vignette and lens flares",
                  BS_AUTOCHECKBOX | WS_TABSTOP, 16, y, 740, 24, kIdLens);
    y += 36;
    g_graphicsNote = Text(page,
         L"In VR, the game draws its picture at this resolution, and the mod shows it in the headset "
         L"(2560 x 1440 with no upscaling was tested). Dynamic resolution, frame generation and V-Sync "
         L"are always off in VR, and NVIDIA Reflex too. These are written when you save or play, while "
         L"the game is closed.",
         16, y, 744, 60);
    Make(page, L"BUTTON", L"Put my own game settings back now", BS_PUSHBUTTON | WS_TABSTOP, 16, y + 66, 280, 28,
         kIdRestore);
}

// --- Actions ---------------------------------------------------------------------------

void Message(const std::wstring& text, UINT icon) {
    MessageBoxW(g_window, text.c_str(), L"TsushimaVR", MB_OK | icon);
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
    g_state.flat = Checked(g_modeFlat);
    const int headset = Picked(g_headset);
    g_state.runtime = headset > 0 ? g_runtimes.paths[static_cast<size_t>(headset) - 1] : L"";
    g_state.advanced = Checked(g_advanced);

    std::wstring failed;
    const auto& all = Settings();
    for (size_t i = 0; i < all.size(); ++i) {
        const std::wstring path = g_state.game + all[i].file;
        const bool wanted = FileWanted(all[i], values[i]);
        const bool keep = wanted && all[i].content && Exists(path);  // the player's own numbers
        const bool ok = keep || (wanted ? WriteText(path, FileText(all[i], values[i])) : Remove(path));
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
    // RivaTuner and the like hook the game's Present as the mod does.
    g_system.clashes = sysinfo::FindClashes(RunningPrograms());
    if (sysinfo::MustClose(g_system.clashes) &&
        MessageBoxW(g_window, (sysinfo::CloseWarning(g_system.clashes) + L"\n\nPlay anyway?").c_str(),
                    L"TsushimaVR", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        ShowStatus();
        return;
    }
    // What the mod needs: without ViGEmBus or an OpenXR runtime, VR cannot work.
    if (!Checked(g_modeFlat)) {
        const std::vector<preflight::Item> items = Preflight(false);
        if (preflight::Blocks(items)) {
            std::wstring text = L"Missing for VR:\n";
            for (const preflight::Item& item : items) {
                if (item.level == preflight::Level::Block) text += L"\n- " + item.text;
            }
            text += L"\n\nYes: play anyway.   No: fix it first.";
            const int answer = MessageBoxW(g_window, text.c_str(), L"TsushimaVR",
                                           MB_YESNOCANCEL | MB_ICONWARNING | MB_DEFBUTTON2);
            if (answer != IDYES) {
                if (answer == IDNO) RunFix(preflight::FirstFix(items));
                ShowStatus();
                ShowSystem();
                return;
            }
        }
    }
    // The last start never showed the headset a frame: offer the core of the mod only.
    bool safe = false;
    bool found = false;
    const progress::Progress last = LastStart(g_state.game, &found);
    if (found && !Checked(g_modeFlat) && progress::OfferSafeMode(last, false)) {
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
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(g_window, L"open", L"steam://rungameid/2215430", nullptr,
                                                nullptr, SW_SHOWNORMAL)) <= 32) {
        Message(L"Steam could not be started. Start the game from Steam.", MB_ICONERROR);
        return;
    }
    DestroyWindow(g_window);
}

void SetAll(bool tested) {
    for (const Row& row : g_rows) {
        const Setting& s = Settings()[row.setting];
        Value v = Default(s);
        if (tested && s.tested) v.on = true;
        ShowValue(row, v);
    }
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
            EndSafeMode(game);
            LoadState(&g_state);
            g_system = FindSystem(game);
            LoadSettings();
            Check(g_modeVr, !g_state.flat);
            Check(g_modeFlat, g_state.flat);
            FillHeadsets();
            ShowProfile();
            CheckGame();
        } else {
            Message(L"GhostOfTsushima.exe is not in that folder.", MB_ICONWARNING);
        }
    }
    if (path) CoTaskMemFree(path);
    if (item) item->Release();
    dialog->Release();
}

// The page each tab shows (players see no settings tabs: g_tabPage skips them).
std::vector<int> g_tabPage;

// launcher_dev.txt next to the launcher: the mod's settings tabs and buttons are shown. Without
// it (players), only Play, Graphics and System (the owner, 2026-12-03: "I don't want users to
// access mod settings right now; give them the vision").
bool DevLauncher() {
    wchar_t path[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return false;
    std::wstring dir(path, n);
    dir = dir.substr(0, dir.find_last_of(L"\\/") + 1);
    return GetFileAttributesW((dir + L"launcher_dev.txt").c_str()) != INVALID_FILE_ATTRIBUTES;
}

void ShowPage(int tab) {
    const int index = tab >= 0 && tab < static_cast<int>(g_tabPage.size()) ? g_tabPage[tab] : tab;
    for (size_t i = 0; i < g_pages.size(); ++i) {
        if (static_cast<int>(i) == index) {
            // Above the tab control, which would otherwise paint over it.
            SetWindowPos(g_pages[i], HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        } else {
            ShowWindow(g_pages[i], SW_HIDE);
        }
    }
}

void Build(HWND window) {
    g_window = window;
    RECT client;
    GetClientRect(window, &client);
    const int bottom = client.bottom - S(52);
    g_tabs = CreateWindowExW(0, WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP,
                             S(10), S(10), client.right - S(20), bottom - S(10), window,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdTabs)), g_instance, nullptr);
    SendMessageW(g_tabs, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
    std::vector<std::wstring> names = {L"Play", L"Graphics"};
    for (int t = 0; t < static_cast<int>(Tab::Count); ++t) names.push_back(TabName(static_cast<Tab>(t)));
    names.push_back(L"System");
    const bool dev = DevLauncher();
    g_tabPage.clear();
    for (size_t i = 0; i < names.size(); ++i) {
        const bool setting = i >= 2 && i + 1 < names.size();
        if (setting && !dev) continue;
        TCITEMW item{TCIF_TEXT};
        item.pszText = names[i].data();
        SendMessageW(g_tabs, TCM_INSERTITEMW, g_tabPage.size(), reinterpret_cast<LPARAM>(&item));
        g_tabPage.push_back(static_cast<int>(i));
    }
    RECT area;
    GetWindowRect(g_tabs, &area);
    MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&area), 2);
    SendMessageW(g_tabs, TCM_ADJUSTRECT, FALSE, reinterpret_cast<LPARAM>(&area));
    for (size_t i = 0; i < names.size(); ++i) {
        HWND page = CreateWindowExW(WS_EX_CONTROLPARENT, L"TsvPage", L"", WS_CHILD | WS_CLIPSIBLINGS, area.left,
                                    area.top, area.right - area.left, area.bottom - area.top, window, nullptr,
                                    g_instance, nullptr);
        g_pages.push_back(page);
    }
    BuildPlayPage(g_pages[0]);
    BuildGraphicsPage(g_pages[1]);
    for (int t = 0; t < static_cast<int>(Tab::Count); ++t) BuildSettingPage(g_pages[2 + t], static_cast<Tab>(t));
    BuildSystemPage(g_pages.back());

    const int y = (bottom + S(12)) * 96 / g_dpi;
    g_advanced = Make(window, L"BUTTON", L"Show advanced settings", BS_AUTOCHECKBOX | WS_TABSTOP, 14, y + 4, 190,
                      24, kIdAdvanced);
    HWND tested = Make(window, L"BUTTON", L"Use the tested settings", BS_PUSHBUTTON | WS_TABSTOP, 210, y, 170, 30, kIdTested);
    HWND defaults = Make(window, L"BUTTON", L"Defaults", BS_PUSHBUTTON | WS_TABSTOP, 386, y, 80, 30, kIdDefaults);
    if (!dev) {
        ShowWindow(g_advanced, SW_HIDE);
        ShowWindow(tested, SW_HIDE);
        ShowWindow(defaults, SW_HIDE);
    }
    Make(window, L"BUTTON", L"Uninstall...", BS_PUSHBUTTON | WS_TABSTOP, 472, y, 96, 30, kIdUninstall);
    Make(window, L"BUTTON", L"Save", BS_PUSHBUTTON | WS_TABSTOP, 610, y, 90, 30, kIdSave);
    Make(window, L"BUTTON", L"Play", BS_DEFPUSHBUTTON | WS_TABSTOP, 706, y, 90, 30, kIdPlay);

    g_runtimes = FindRuntimes();
    g_state.game = FindGame();
    EndSafeMode(g_state.game);  // before the settings are read: they show as the player set them
    // A first start in a game folder with none of the mod's settings: the tested ones (the
    // owner's own). A folder with any of them keeps them all as they are: nothing is forced.
    if (!g_state.game.empty()) {
        const std::wstring dir = WithSlash(g_state.game);
        bool any = false;
        for (const Setting& s : Settings()) {
            any = any || GetFileAttributesW((dir + s.file).c_str()) != INVALID_FILE_ATTRIBUTES;
        }
        if (!any) WriteTested(dir);
    }
    if (!g_state.game.empty()) LoadState(&g_state);
    g_system = FindSystem(g_state.game);
    Check(g_advanced, g_state.advanced);
    LayoutRows();
    LoadSettings();
    Check(g_modeVr, !g_state.flat);
    Check(g_modeFlat, g_state.flat);
    FillHeadsets();
    g_editingFlat = g_state.flat;
    ShowProfile();
    CheckGame();
    ShowSystem();
    // TsushimaVR.exe --page N opens on that page (0 is Play), as for pictures of each.
    int first = 0;
    int count = 0;
    if (wchar_t** args = CommandLineToArgvW(GetCommandLineW(), &count)) {
        for (int i = 1; i + 1 < count; ++i) {
            if (std::wcscmp(args[i], L"--page") == 0) first = _wtoi(args[i + 1]);
        }
        LocalFree(args);
    }
    first = std::clamp(first, 0, static_cast<int>(g_tabPage.size()) - 1);  // a tab, of those shown
    SendMessageW(g_tabs, TCM_SETCURSEL, static_cast<WPARAM>(first), 0);
    ShowPage(first);
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
        case WM_CREATE:
            Build(window);
            return 0;
        case WM_NOTIFY: {
            const auto* note = reinterpret_cast<NMHDR*>(l);
            if (note->hwndFrom == g_tabs && note->code == TCN_SELCHANGE) {
                ShowPage(static_cast<int>(SendMessageW(g_tabs, TCM_GETCURSEL, 0, 0)));
            }
            return 0;
        }
        case WM_COMMAND: {
            const int id = LOWORD(w);
            const int code = HIWORD(w);
            switch (id) {
                case kIdPlay: Play(); break;
                case kIdSave: Save(false); break;
                case kIdTested: SetAll(true); break;
                case kIdDefaults: SetAll(false); break;
                case kIdUninstall: Uninstall(); break;
                case kIdBrowse: Browse(); break;
                case kIdCopyReport: CopyReport(); break;
                case kIdGetViGEmBus: GetViGEmBus(); break;
                case kIdOpenXrHelp: Message(preflight::OpenXrHelpText()); break;
                case kIdRefreshSystem:
                    g_system = FindSystem(g_state.game);
                    ShowSystem();
                    ShowStatus();
                    break;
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
                        const bool ok = ApplyGraphics(&g_state, true, false, &error);
                        g_state.flatProfile = kept;
                        Message(ok ? L"Your own graphics settings are back." : error,
                                ok ? MB_ICONINFORMATION : MB_ICONERROR);
                    }
                    break;
                }
                default:
                    if (id >= kIdPresetBase && id < kIdPresetBase + static_cast<int>(DebugPresets().size()) &&
                        code == BN_CLICKED) {
                        ApplyPreset(static_cast<size_t>(id - kIdPresetBase));
                    }
                    break;
            }
            return 0;
        }
        case kHashed: {
            auto* text = reinterpret_cast<std::wstring*>(l);
            g_buildText = *text;
            delete text;
            ShowStatus();
            ShowSystem();
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(window, message, w, l);
    }
}

}  // namespace

// TsushimaVR.exe --write-tested-settings <folder>: the files of the tested settings, for a
// release zip (tools/dev_release.ps1), so that the launcher's list is the only one.
int WriteTested(const std::wstring& folder) {
    const std::wstring dir = WithSlash(folder);
    for (const Setting& s : Settings()) {
        Value v = Default(s);
        if (s.tested) v.on = true;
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
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_TAB_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);

    NONCLIENTMETRICSW metrics{sizeof(metrics)};
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, static_cast<UINT>(g_dpi));
    g_font = CreateFontIndirectW(&metrics.lfMessageFont);
    LOGFONTW bold = metrics.lfMessageFont;
    bold.lfWeight = FW_SEMIBOLD;
    bold.lfHeight = bold.lfHeight * 5 / 4;
    g_bold = CreateFontIndirectW(&bold);

    WNDCLASSEXW page{sizeof(page)};
    page.lpfnWndProc = PageProc;
    page.hInstance = instance;
    page.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    page.lpszClassName = L"TsvPage";
    RegisterClassExW(&page);

    WNDCLASSEXW main{sizeof(main)};
    main.lpfnWndProc = WindowProc;
    main.hInstance = instance;
    main.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    main.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    main.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    if (!main.hIcon) main.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    main.lpszClassName = L"TsushimaVRLauncher";
    RegisterClassExW(&main);

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rect{0, 0, S(810), S(620)};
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
