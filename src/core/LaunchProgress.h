#pragma once

// How far the last start of the game got, for the mod and the launcher. The mod writes
// tsushimavr_progress.txt in the game folder at each step (and when it exits or crashes);
// the launcher reads it before the next Play, and offers safe mode when the last start never
// showed a frame in the headset. No Windows code here, so launcher_selftest and
// diagnostics_selftest can check it.

#include <cstdint>
#include <string>

namespace tsv::progress {

// In the game folder, written by the mod.
inline constexpr const wchar_t* kProgressFile = L"tsushimavr_progress.txt";
// In the game folder, written by the launcher for one start: the mod leaves out what is not
// needed to see the game in the headset (see SafeMode() in the mod), and the launcher sets
// the extra switches aside as .off files, listed in it, until it is opened again.
inline constexpr const wchar_t* kSafeModeFile = L"safe_mode.txt";
// In the game folder: D3D12's breadcrumbs (DRED) for this start, to find a GPU fault. The
// mod also turns them on by itself after a start that crashed before the first frame.
inline constexpr const wchar_t* kDredFile = L"dred.txt";
// In the game folder, written by the mod's crash handler (a small minidump).
inline constexpr const wchar_t* kCrashDumpFile = L"tsushimavr_crash.dmp";

// In the order a good start reaches them.
enum class Stage : int {
    None = 0,
    Started,         // the mod is loaded
    Flat,            // the mod is off (flat_mode.txt, or not the supported build)
    Device,          // the game made its D3D12 device
    Headset,         // OpenXR found the headset (it may come before Device)
    Session,         // the OpenXR session runs
    FirstXrFrame,    // the first frame was given to the headset
    FirstGameFrame,  // a frame of the game went to the headset's copy
};

inline const char* StageName(Stage stage) {
    switch (stage) {
        case Stage::Started: return "started";
        case Stage::Flat: return "flat";
        case Stage::Device: return "device";
        case Stage::Headset: return "headset";
        case Stage::Session: return "session";
        case Stage::FirstXrFrame: return "first_xr_frame";
        case Stage::FirstGameFrame: return "first_game_frame";
        default: return "none";
    }
}

inline Stage StageFrom(const std::string& name) {
    for (int i = 0; i <= static_cast<int>(Stage::FirstGameFrame); ++i) {
        if (name == StageName(static_cast<Stage>(i))) return static_cast<Stage>(i);
    }
    return Stage::None;
}

struct Progress {
    Stage stage = Stage::None;
    bool exited = false;     // the game closed normally
    bool crashed = false;    // the crash handler ran
    bool safeMode = false;   // that start was in safe mode
    std::string crash;       // one line: what the crash handler saw
    std::string started;     // local time of the start, as text
};

// One "key=value" per line.
inline std::string Text(const Progress& p) {
    std::string text = "# TsushimaVR: how far the last start got (the launcher reads it)\n";
    text += "started=" + p.started + "\n";
    text += std::string("stage=") + StageName(p.stage) + "\n";
    text += std::string("safe_mode=") + (p.safeMode ? "1" : "0") + "\n";
    text += std::string("exited=") + (p.exited ? "1" : "0") + "\n";
    text += std::string("crashed=") + (p.crashed ? "1" : "0") + "\n";
    if (!p.crash.empty()) {
        std::string line = p.crash;
        for (char& c : line) {
            if (c == '\r' || c == '\n') c = ' ';
        }
        text += "crash=" + line + "\n";
    }
    return text;
}

// Unknown keys and bad lines are left out. `found` says whether there was a stage at all.
inline Progress Parse(const std::string& text, bool* found = nullptr) {
    Progress p;
    bool any = false;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        const std::string key = line.substr(0, equals);
        const std::string value = line.substr(equals + 1);
        if (key == "stage") {
            p.stage = StageFrom(value);
            any = true;
        } else if (key == "exited") {
            p.exited = value == "1";
        } else if (key == "crashed") {
            p.crashed = value == "1";
        } else if (key == "safe_mode") {
            p.safeMode = value == "1";
        } else if (key == "crash") {
            p.crash = value;
        } else if (key == "started") {
            p.started = value;
        }
    }
    if (found) *found = any;
    return p;
}

// Whether the last start failed before the headset showed anything:
// - the crash handler ran (or the GPU device was lost) before the first frame, or
// - OpenXR had found the headset, and the game ended without a first frame.
// "Closed normally" is rarely known: the game ends its process without unloading the mod
// (no log has "probe: shutdown"). So a start that only waited for a headset that was not
// there does not count, nor one still running, a flat one, or one that reached the headset.
inline bool StartFailed(const Progress& p, bool gameRunning) {
    if (gameRunning) return false;
    if (p.stage == Stage::None || p.stage == Stage::Flat) return false;
    if (p.stage >= Stage::FirstXrFrame) return false;
    if (p.crashed) return true;
    return p.stage >= Stage::Headset && !p.exited;
}

// Whether the launcher should offer safe mode on the next Play.
inline bool OfferSafeMode(const Progress& p, bool gameRunning) {
    return StartFailed(p, gameRunning);
}

// Whether the mod turns D3D12's breadcrumbs on by itself for this start: the last one
// failed before the first frame.
inline bool WantDred(const Progress& previous) {
    return StartFailed(previous, false);
}

}  // namespace tsv::progress
