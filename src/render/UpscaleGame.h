#pragma once

// upscale.txt in the game (render/Upscale.h, docs/UPSCALE.md): the file, read again once a
// second, and with `fsr` at start, a watch on the game's FidelityFX calls.
//
// The watch replaces the game's import-table entries for amd_fidelityfx_dx12.dll's
// ffxCreateContext, ffxDestroyContext and ffxDispatch with the mod's, which log and call the
// game's own. Nothing in AMD's signed DLL is touched (the driver's FSR 4 upgrade works on
// it), and no call is changed. It logs which upscaler the context really is (FSR 3.1 or the
// driver's FSR 4, "fsr: the game's upscaler is ..."), and every 5 s how many dispatches, how
// big, the jitter and the game's own sharpening.

#include <cstdint>
#include <string>

#include "render/Upscale.h"

namespace tsv::upscale {

// From the camera's start (CameraProbe.cpp). Reads upscale.txt and the game's graphics
// settings (for the log); with `fsr`, puts the watch in.
void Install(uintptr_t base, const std::wstring& dir);

// Reads upscale.txt again, at most once a second. Any thread.
void Poll();

// The settings now.
Settings Current();

}  // namespace tsv::upscale
