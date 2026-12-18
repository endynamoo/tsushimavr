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
// In the game folder: how much the crash handler's minidump holds (`small`, `indirect` or `full`;
// no file: indirect). The owner, 2026-12-10: "set up a listener ... it catches the memory address".
inline constexpr const wchar_t* kCrashDumpSwitch = L"crash_dump.txt";
// Where the timestamped dumps go when this folder is there (else the game folder, as before).
inline constexpr const wchar_t* kCrashDumpArchive = L"D:\\TsushimaVR-recordings";
inline constexpr const wchar_t* kCrashDumpSubfolder = L"\\crash_dumps";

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
    // The pipeline the mod was making (xr_blit, highlight, sparks, ...), or had made less
    // than 2 s before: a driver may compile on a thread of its own. Empty: none.
    std::string pipeline;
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
    if (!p.pipeline.empty()) {
        text += "pipeline=" + p.pipeline + "\n";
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
        } else if (key == "pipeline") {
            p.pipeline = value;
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

// --- A crash in the driver's shader compiler -------------------------------------------
//
// A tester's NVIDIA driver (617.42, RTX 5070 Ti, 2026-12-03) overflowed the stack of its
// shader compiler's thread (nvgpucomp64.dll) while the mod made its pipelines. The mod now
// makes them one at a time after the headset shows the game, and names the one it is making
// in the progress file (pipeline=). After such a crash, the next start leaves that one out.

// The mod's pipelines that it can do without, and the file in the game folder that keeps
// each from being made. The mod writes it after a crash in the driver's compiler while it
// made that pipeline; a player (or a tester who looks for the one) can write it too. The
// blit, which shows the game in the headset, is not one of them.
struct OverlayPipeline {
    const char* name;         // as in the log and in pipeline=
    const wchar_t* offFile;
};
inline constexpr OverlayPipeline kOverlayPipelines[] = {
    {"highlight", L"no_highlight_pipeline.txt"},  // the scabbard's highlight
    {"sparks", L"no_sparks_pipeline.txt"},        // the sparks of a block
    {"flame", L"no_flame_pipeline.txt"},          // Chi-Homura's own fire (render/FlameMath.h)
    {"bolt", L"no_bolt_pipeline.txt"},            // Ikazuchi's lightning (render/BoltMath.h)
    {"paper", L"no_paper_pipeline.txt"},          // Gofu's paper talismans (render/PaperMath.h)
    {"panel", L"no_panel_pipeline.txt"},          // the old world-space menu (not drawn now)
    {"gadget_meshes", L"no_gadget_meshes_pipeline.txt"},  // the torso gadgets' meshes
    {"hud", L"no_hud_pipeline.txt"},              // the HUD's quads (the floating UI, hud.txt)
    // the calibration prompt's panel (game/CalibrationPrompt.h); without it, only buzzes
    {"calibration_panel", L"no_calibration_panel_pipeline.txt"},
    {"vignette", L"no_vignette_pipeline.txt"},    // the comfort vignette (comfort_vignette.txt)
    // the cutscene skip's ring (game/CutsceneSkip.h); without it, holding A still skips
    {"skip_ring", L"no_skip_ring_pipeline.txt"},
    // the controller overlay in the window, for recordings (controller_overlay.txt)
    {"controller_overlay", L"no_controller_overlay_pipeline.txt"},
    // the VR menu's panel (game/VrMenu.h), made when the menu first opens; without it, the
    // menu still opens and closes (buzzes), nothing is shown
    {"vr_menu", L"no_vr_menu_pipeline.txt"},
    {"stereo_reproject", L"no_stereo_reproject_pipeline.txt"},  // native_stereo.txt's warp
    // the title's background in the Legends red (title_background.txt); without it, the
    // title is the game's
    {"title_grade", L"no_title_grade_pipeline.txt"},
    // the sharpened blit (upscale.txt); without it, the plain blit
    {"sharpen", L"no_sharpen_pipeline.txt"},
    // the VR main menu's realm (render/MenuRealm.h); without it, the boot's black behind the menu
    {"menu_realm", L"no_menu_realm_pipeline.txt"},
    // the VR main menu's 3D lobby (render/MenuLobby.h); without it, the realm flat
    {"menu_lobby", L"no_menu_lobby_pipeline.txt"},
};

// The overlay pipeline with this name, or nullptr. The window's copy of one for recordings
// ("window_sparks", "window_gadget_meshes"; render/FrameCapture.cpp) has the same shaders,
// so a crash while it was made turns off the same one.
inline const OverlayPipeline* FindOverlayPipeline(const std::string& name) {
    constexpr const char kWindow[] = "window_";
    const std::string own =
        name.rfind(kWindow, 0) == 0 ? name.substr(sizeof(kWindow) - 1) : name;
    for (const OverlayPipeline& pipeline : kOverlayPipelines) {
        if (own == pipeline.name) return &pipeline;
    }
    return nullptr;
}

// Whether the crash was in NVIDIA's shader compiler, as in
// "0xC00000FD (stack overflow) at nvgpucomp64.dll+0x41F4E36".
inline bool DriverCompilerCrash(const Progress& p) {
    if (!p.crashed) return false;
    std::string lower = p.crash;
    for (char& c : lower) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return lower.find("nvgpucomp") != std::string::npos;
}

// What the mod does at the start after one that crashed in the driver's compiler.
struct CompilerCrashPlan {
    bool crashed = false;                         // the last start crashed there
    const OverlayPipeline* switchOff = nullptr;   // it was making this one: off from now on
    bool overlaysOffOnce = false;                 // it was not: no overlays for this start
};

inline CompilerCrashPlan PlanAfterCompilerCrash(const Progress& previous) {
    CompilerCrashPlan plan;
    plan.crashed = DriverCompilerCrash(previous);
    if (plan.crashed) {
        plan.switchOff = FindOverlayPipeline(previous.pipeline);
        plan.overlaysOffOnce = plan.switchOff == nullptr;
    }
    return plan;
}

// Whether the launcher should offer safe mode on the next Play: the last start failed before
// the headset showed anything, or it crashed in the driver's compiler while the mod was not
// making one of the pipelines that it leaves out by itself after that (see above).
inline bool OfferSafeMode(const Progress& p, bool gameRunning) {
    if (StartFailed(p, gameRunning)) return true;
    return !gameRunning && DriverCompilerCrash(p) && !FindOverlayPipeline(p.pipeline);
}

// Whether the mod turns D3D12's breadcrumbs on by itself for this start: the last one
// failed before the first frame.
inline bool WantDred(const Progress& previous) {
    return StartFailed(previous, false);
}

}  // namespace tsv::progress
