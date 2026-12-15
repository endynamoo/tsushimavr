#pragma once

// What the mod needs before Play, checked by the launcher (the System page, and
// before Play). The finding is in Launcher.cpp; the rules are here, without Windows code, so
// diagnostics_selftest can check them.
//
// Must-haves block Play in VR (with a "Play anyway"): an OpenXR runtime whose .json and .dll are
// there. The rest are warnings. Flat needs none of them. ViGEmBus is no longer needed (2026-12-15:
// the VR controllers go into the game's own pad object, no driver); it is checked only when
// vr_input.txt asks for the legacy virtual pad (`vigem`), and then only as a warning.

#include <string>
#include <vector>

namespace tsv::preflight {

inline constexpr const wchar_t* kViGEmBusUrl = L"https://github.com/nefarius/ViGEmBus/releases";

enum class Level { Ok, Warn, Block };

// What the button next to an item does.
enum class Fix { None, GetViGEmBus, OpenXrHelp, Browse };

struct Item {
    Level level = Level::Ok;
    std::wstring text;
    Fix fix = Fix::None;
};

struct Input {
    bool flat = false;               // Play flat: the mod does nothing
    bool gameFound = false;
    bool buildSupported = false;     // the game exe is the build the mod supports
    std::wstring buildText;          // the launcher's line about the build
    bool modInstalled = false;       // tsushimavr.asi
    std::wstring loader;             // the ASI loader's file name, or empty
    bool vigemInstalled = false;     // the ViGEmBus service
    bool vigemRunning = false;
    bool vigemAsked = false;         // vr_input.txt asks for the legacy virtual pad (`vigem`)
    std::wstring runtimeName;        // the OpenXR runtime the mod will use, or empty
    bool runtimeJson = false;        // its .json is there
    bool runtimeLibrary = false;     // the .dll the .json names is there
    bool folderWritable = false;     // the game folder (settings, logs)
    std::vector<std::wstring> proxies;  // other D3D hooks in the game folder
    bool gameFrameGen = false;       // the game's settings have FrameGen (or DLSSG) on now
    bool gameFgPerEye = false;       // game-fg: FrameGen only (no DLSSG), and the mod can run it per eye
};

inline std::vector<Item> Check(const Input& in) {
    std::vector<Item> items;
    const auto add = [&](Level level, std::wstring text, Fix fix = Fix::None) {
        items.push_back({level, std::move(text), fix});
    };
    if (!in.gameFound) {
        add(Level::Block, L"Game not found", Fix::Browse);
        return items;
    }
    if (!in.flat) {
        if (!in.vigemAsked) {
            add(Level::Ok, L"Controllers: the game's own pad (no driver needed)");
        } else if (!in.vigemInstalled) {
            add(Level::Warn, L"vr_input.txt asks vigem (legacy), but ViGEmBus is missing: the game's own pad is used",
                Fix::GetViGEmBus);
        } else if (!in.vigemRunning) {
            add(Level::Warn, L"vr_input.txt asks vigem (legacy), but ViGEmBus is not running: the game's own pad is used",
                Fix::GetViGEmBus);
        } else {
            add(Level::Ok, L"Controllers: ViGEmBus virtual pad (vr_input.txt vigem, legacy)");
        }
        if (in.runtimeName.empty()) {
            add(Level::Block, L"No OpenXR runtime", Fix::OpenXrHelp);
        } else if (!in.runtimeJson || !in.runtimeLibrary) {
            add(Level::Block, L"OpenXR " + in.runtimeName + L": " + (in.runtimeJson ? L".dll" : L".json") + L" missing",
                Fix::OpenXrHelp);
        } else {
            add(Level::Ok, L"OpenXR: " + in.runtimeName);
        }
    }
    add(in.buildSupported ? Level::Ok : Level::Warn, L"Game: " + in.buildText);
    if (!in.modInstalled) add(Level::Warn, L"Mod not installed");
    if (in.loader.empty()) {
        add(Level::Warn, L"No ASI loader");
    }
    if (!in.folderWritable) {
        add(Level::Warn, L"Game folder read-only");
    }
    for (const std::wstring& proxy : in.proxies) {
        add(Level::Warn, L"Also hooks the game: " + proxy);
    }
    if (!in.flat && in.gameFrameGen) {
        // game-fg: per eye where the mod can route it; otherwise Play writes it off for VR and the
        // mod holds FSR's in passthrough.
        if (in.gameFgPerEye) {
            add(Level::Ok, L"Game frame generation: per eye in VR");
        } else {
            add(Level::Warn, L"Game frame generation on: Play turns it off for VR");
        }
    }
    return items;
}

inline bool Blocks(const std::vector<Item>& items) {
    for (const Item& item : items) {
        if (item.level == Level::Block) return true;
    }
    return false;
}

// The first fix that a blocking item asks for (for Play's question), or None.
inline Fix FirstFix(const std::vector<Item>& items) {
    for (const Item& item : items) {
        if (item.level == Level::Block && item.fix != Fix::None) return item.fix;
    }
    return Fix::None;
}

inline const wchar_t* Mark(Level level) {
    return level == Level::Ok ? L"✓" : level == Level::Warn ? L"!" : L"✗";
}

// "library_path" from an OpenXR runtime's .json (a plain string; \\ and \/ unescaped).
inline std::wstring LibraryPath(const std::wstring& json) {
    const size_t key = json.find(L"\"library_path\"");
    if (key == std::wstring::npos) return {};
    size_t at = json.find(L':', key + 14);
    if (at == std::wstring::npos) return {};
    at = json.find(L'"', at);
    if (at == std::wstring::npos) return {};
    std::wstring value;
    for (++at; at < json.size() && json[at] != L'"'; ++at) {
        if (json[at] == L'\\' && at + 1 < json.size()) ++at;
        value += json[at];
    }
    return at < json.size() ? value : std::wstring{};
}

// The .dll's full path: as written if absolute, else next to the .json.
inline std::wstring LibraryFile(const std::wstring& jsonPath, const std::wstring& library) {
    if (library.empty()) return {};
    const bool absolute = (library.size() > 2 && library[1] == L':') ||
                          (library.size() > 1 && (library[0] == L'\\' || library[0] == L'/'));
    if (absolute) return library;
    const size_t slash = jsonPath.find_last_of(L"\\/");
    return (slash == std::wstring::npos ? std::wstring{} : jsonPath.substr(0, slash + 1)) + library;
}

inline const wchar_t* OpenXrHelpText() {
    return L"The mod shows the game through your headset's OpenXR runtime. Set one as Windows' "
           L"OpenXR runtime:\n\n"
           L"- Virtual Desktop: in the Streamer's options, keep \"OpenXR runtime\" on (VDXR).\n"
           L"- Meta Quest Link / Air Link: in the Meta Quest Link app, Settings, General, "
           L"\"OpenXR Runtime\": Set Meta Quest Link as active.\n"
           L"- SteamVR: SteamVR, Settings, OpenXR: \"Set SteamVR as OpenXR runtime\".\n"
           L"- Windows Mixed Reality: the Mixed Reality Portal sets itself as the runtime.\n\n"
           L"Then press Check again. The launcher's Headset list can also pick an installed "
           L"runtime for the mod only.";
}

}  // namespace tsv::preflight
