// TsushimaVR.exe: the launcher. It finds the game, shows whether everything the mod needs
// is there, changes the mod's settings (the files in the game folder), the headset's
// OpenXR runtime, VR or flat, and the game's own graphics settings for each, and then
// starts the game through Steam. It can also run the uninstall script.
//
// What it decides is in LauncherCore.h, which launcher_selftest checks.

#include <windows.h>
#include <bcrypt.h>
#include <commctrl.h>
#include <shellapi.h>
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

#include "core/ModSwitches.h"
#include "launcher/LauncherCore.h"

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {

using namespace tsv::launcher;
namespace modswitch = tsv::modswitch;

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
bool ApplyGraphics(State* s, bool flat, std::wstring* error) {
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
        values = GraphicsValues(profile, !flat);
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
HWND g_gamePath, g_status, g_modeVr, g_modeFlat, g_headset, g_advanced;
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
    line(g_buildText.rfind(L"Supported", 0) == 0 ? L"✓" : L"!", L"Game version: " + g_buildText);
    line(Exists(game + L"tsushimavr.asi") ? L"✓" : L"✗",
         Exists(game + L"tsushimavr.asi") ? L"The mod is installed (tsushimavr.asi)."
                                          : L"The mod is not installed: tsushimavr.asi is missing.");
    const std::wstring loader = AsiLoader(game);
    line(loader.empty() ? L"✗" : L"✓",
         loader.empty() ? L"No ASI loader: the game will not load the mod."
                        : L"ASI loader: " + loader);
    const bool vigem = ServiceInstalled(L"ViGEmBus");
    line(vigem ? L"✓" : L"✗",
         vigem ? L"ViGEmBus is installed (for the controllers)."
               : L"ViGEmBus is missing: the VR controllers cannot move Jin.");
    const bool vc = VcRuntimeInstalled();
    line(vc ? L"✓" : L"✗", vc ? L"The Visual C++ runtime is installed."
                              : L"The Visual C++ 2015-2022 runtime (x64) is missing.");
    line(g_runtimes.paths.empty() ? L"✗" : L"✓",
         g_runtimes.paths.empty() ? L"No OpenXR runtime: install your headset's PC software."
                                  : L"Windows' active OpenXR runtime: " + RuntimeName(g_runtimes.active));
    if (GameRunning()) line(L"!", L"The game is running. Graphics settings change after it closes.");
    SetWindowTextW(g_status, text.c_str());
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

void BuildSettingPage(HWND page, Tab tab) {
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
    g_status = Make(page, L"STATIC", L"", SS_LEFT, 16, 80, 744, 150, 0);

    Text(page, L"Play", 16, 244, 400, 22, g_bold);
    g_modeVr = Make(page, L"BUTTON", L"In VR, with the mod", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP,
                    16, 272, 300, 24, kIdModeVr);
    g_modeFlat = Make(page, L"BUTTON", L"Flat, on the screen (the mod stays off)", BS_AUTORADIOBUTTON,
                      330, 272, 400, 24, kIdModeFlat);
    Text(page, L"Headset (OpenXR runtime):", 16, 312, 190);
    g_headset = Make(page, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP | WS_GROUP,
                     210, 308, 550, 300, kIdHeadset);
    Text(page,
         L"Pick the PC software your headset connects through, such as Virtual Desktop, SteamVR or "
         L"Meta Quest Link. Only Meta Quest Touch controllers are supported for now (Quest 2, 3, "
         L"3S and Pro).",
         16, 344, 744, 40);
    Text(page,
         L"Settings are saved in the game folder. Graphics settings are changed for VR, and your own "
         L"are kept and put back for Flat, or when you uninstall.",
         16, 396, 744, 40);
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
         L"are always off in VR. These are written when you save or play, while the game is closed.",
         16, y, 744, 60);
    Make(page, L"BUTTON", L"Put my own game settings back now", BS_PUSHBUTTON | WS_TABSTOP, 16, y + 66, 280, 28,
         kIdRestore);
}

// --- Actions ---------------------------------------------------------------------------

void Message(const std::wstring& text, UINT icon = MB_ICONINFORMATION) {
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
        graphics = ApplyGraphics(&g_state, g_state.flat, &error) ? L"" : error;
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
    if (!Save(true)) return;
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
            LoadState(&g_state);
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

void ShowPage(int index) {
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
    for (size_t i = 0; i < names.size(); ++i) {
        TCITEMW item{TCIF_TEXT};
        item.pszText = names[i].data();
        SendMessageW(g_tabs, TCM_INSERTITEMW, i, reinterpret_cast<LPARAM>(&item));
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

    const int y = (bottom + S(12)) * 96 / g_dpi;
    g_advanced = Make(window, L"BUTTON", L"Show advanced settings", BS_AUTOCHECKBOX | WS_TABSTOP, 14, y + 4, 190,
                      24, kIdAdvanced);
    Make(window, L"BUTTON", L"Use the tested settings", BS_PUSHBUTTON | WS_TABSTOP, 210, y, 170, 30, kIdTested);
    Make(window, L"BUTTON", L"Defaults", BS_PUSHBUTTON | WS_TABSTOP, 386, y, 80, 30, kIdDefaults);
    Make(window, L"BUTTON", L"Uninstall...", BS_PUSHBUTTON | WS_TABSTOP, 472, y, 96, 30, kIdUninstall);
    Make(window, L"BUTTON", L"Save", BS_PUSHBUTTON | WS_TABSTOP, 610, y, 90, 30, kIdSave);
    Make(window, L"BUTTON", L"Play", BS_DEFPUSHBUTTON | WS_TABSTOP, 706, y, 90, 30, kIdPlay);

    g_runtimes = FindRuntimes();
    g_state.game = FindGame();
    if (!g_state.game.empty()) LoadState(&g_state);
    Check(g_advanced, g_state.advanced);
    LayoutRows();
    LoadSettings();
    Check(g_modeVr, !g_state.flat);
    Check(g_modeFlat, g_state.flat);
    FillHeadsets();
    g_editingFlat = g_state.flat;
    ShowProfile();
    CheckGame();
    // TsushimaVR.exe --page N opens on that page (0 is Play), as for pictures of each.
    int first = 0;
    int count = 0;
    if (wchar_t** args = CommandLineToArgvW(GetCommandLineW(), &count)) {
        for (int i = 1; i + 1 < count; ++i) {
            if (std::wcscmp(args[i], L"--page") == 0) first = _wtoi(args[i + 1]);
        }
        LocalFree(args);
    }
    first = std::clamp(first, 0, static_cast<int>(g_pages.size()) - 1);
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
                        const bool ok = ApplyGraphics(&g_state, true, &error);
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
        case kHashed: {
            auto* text = reinterpret_cast<std::wstring*>(l);
            g_buildText = *text;
            delete text;
            ShowStatus();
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
