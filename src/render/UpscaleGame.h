#pragma once

// upscale.txt in the game (render/Upscale.h, docs/UPSCALE.md): the file, read again once a
// second, and with `fsr` at start, a watch on the game's FidelityFX calls.
//
// The watch replaces the game's import-table entries for amd_fidelityfx_dx12.dll's
// ffxCreateContext, ffxDestroyContext and ffxDispatch with the mod's, which log and call the
// game's own. Nothing in AMD's signed DLL is touched (the driver's FSR 4 upgrade works on
// it), and no upscale call is changed. In VR, without `fsr` too, ffxCreateContext and
// ffxConfigure are watched for frame generation: its configure call goes on with frame
// generation false (AMD's passthrough; render/FrameGenPolicy.h, docs/UPSCALE.md). It logs which upscaler the context really is (FSR 3.1 or the
// driver's FSR 4, "fsr: the game's upscaler is ..."), and every 5 s how many dispatches, how
// big, the jitter and the game's own sharpening.
//
// With `fsr per_eye` and native stereo `on` at start (docs/UPSCALE.md "FSR 4 per eye"), the
// watch also makes a second upscale context (the twin) right after the game's, with the game's
// own create description and through the same DLL, sends the game's settings (ffxConfigure) to
// both, routes the right eye's dispatches to the twin (Upscale.h EyeRouter), and ends the twin
// with the game's. Each eye keeps its own history.

#include <cstdint>
#include <string>

#include "render/Upscale.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::upscale {

// From the camera's start (CameraProbe.cpp). Reads upscale.txt and the game's graphics
// settings (for the log); with `fsr`, puts the watch in.
void Install(uintptr_t base, const std::wstring& dir);

// Reads upscale.txt again, at most once a second. Any thread.
void Poll();

// The settings now.
Settings Current();

// The game's own picture, for the debug panel (xr/DebugPanelLayer.cpp), any thread: its
// graphics settings as read at start (registry: AA, UpscaleMethod, UpscaleQuality, FrameGen,
// DLSSG), and with the FidelityFX watch (`fsr`), the upscaler's name and its last sizes.
struct GameView {
    bool read = false;
    uint32_t aa = 0, method = 0, quality = 0;
    bool frameGen = false, dlssg = false;
    char provider[64] = "";  // e.g. "4.0.0" from the driver, "" without the watch
    uint32_t renderWidth = 0, renderHeight = 0, upscaleWidth = 0, upscaleHeight = 0;
    bool perEye = false;          // upscale.txt `fsr per_eye`: the right eye's context exists
    char twinProvider[64] = "";   // its provider (FSR 4 from the driver, like the game's)
    // The game's frame generation in VR (render/FrameGenPolicy.h), from its configure calls.
    bool frameGenSeen = false;       // its frame-generation configure calls arrive
    bool frameGenHeld = false;       // the last asked for it ON and the mod kept it in passthrough
    bool frameGenLeftAlone = false;  // the last did not read as AMD's layout: not sent on
    bool frameGenPerEye = false;     // game-fg: the game's frame generation runs per eye now (GameFrameGenGame.h)
    // XeSS / DLSS per eye (render/PerEyeUpscaleGame.h): the right eye's own history exists.
    bool xessPerEye = false, dlssPerEye = false;
    bool dlssgHeld = false;          // the game asked for DLSS frame generation and the mod sent it off (VR)
};
GameView Game();

// The frame-rate cap's wait (xr/HeadTracking.cpp PaceGamePresent), for when it waits on the
// game's own thread: called at the game's frame-generation configure call (FrameGenPolicy.h
// ChoosePace). Null: none.
void SetGamePacer(void (*pace)());

// From the Present hook, every present: logs the presenting thread (once, and when it
// changes), counts the presents against the game's frame-generation calls, and says whether
// the cap waits here at the present (true) or on the game's own thread (false). The cap's rate
// is the same either way.
bool NotePresent();

// The game's import-table entry for `function` of `dll`, or null; and the entry changed to `hook`
// (the old kept in *original). For render/PerEyeUpscaleGame.cpp's watch.
namespace detail {
void** ImportSlot(uintptr_t base, const char* dll, const char* function);
bool Patch(void** slot, void* hook, void** original);
}  // namespace detail

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install.
feature::Feature& TableRow();

}  // namespace tsv::upscale
