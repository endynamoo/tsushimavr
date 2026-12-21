#pragma once

// The mod's crash handler, launch progress and GPU-fault reporting.
//
// - A crash (an unhandled exception) is written to the log: the code, the address as
//   module+offset, the registers that matter and a short stack, and a small minidump
//   (tsushimavr_crash.dmp) next to the log. The filter chains to the one it replaced.
// - A first-chance handler only logs what nothing ever catches on purpose (stack overflow,
//   heap corruption); the rest of the first-chance exceptions are left alone, as the game
//   and the mod read memory under __try.
// - tsushimavr_progress.txt says how far this start got (core/LaunchProgress.h), for the
//   launcher's safe mode, and which of the mod's pipelines was being made. After a crash in
//   the driver's shader compiler (nvgpucomp64.dll), the next start leaves that pipeline out.
// - A lost D3D12 device is logged with its reason, and D3D12's breadcrumbs (DRED) when they
//   were turned on before the device was made.

#include <windows.h>

#include <string>

#include "core/LaunchProgress.h"

struct ID3D12Device;

namespace tsv::crash {

// Once, as early as possible. `dir` is the game folder (with the trailing slash). Reads
// the progress of the last start before it writes this one's.
void Install(const std::wstring& dir);

// Puts the filter back on top: the game, Steam or a driver may set their own after us.
// Ours still calls theirs. Cheap; called at the steps of a start.
void Reassert();

// The last start's progress, as it was when this one began.
const progress::Progress& Previous();

// This start's started= (local time, as text), as the progress file has it.
std::string Started();

// Moves this start's progress on (never back).
void Mark(progress::Stage stage);
// How far this start got now, without the progress lock (the start-up watch reads it while
// another thread may hold that lock).
progress::Stage CurrentStage();
// The game closed normally (DLL_PROCESS_DETACH without a crash).
void MarkExited();

// safe_mode.txt was there when the game started.
bool SafeMode();

// The mod's pipelines (render/ShaderSet.h), for a crash in the driver's shader compiler:
// BeginPipeline names the one being made in the progress file (pipeline=), and EndPipeline
// takes the name out again if it is still that one (and nothing crashed). The caller keeps
// the name there for 2 s after the pipeline is made, as a driver may compile on a thread of
// its own (HeadTracking.cpp).
void BeginPipeline(const char* name);
void EndPipeline(const char* name);

// Whether the mod may make the pipeline `name`. The blit ("xr_blit") always; an overlay
// (progress::kOverlayPipelines: highlight, sparks, panel, gadget_meshes, hud, vignette,
// stereo_reproject, and the window's copies as window_<name>) not in safe mode, not while its
// no_<name>_pipeline.txt is in the game folder, and not at the start after one that crashed
// in the driver's compiler while the mod made none of them. Logs why not.
bool PipelineAllowed(const char* name);

// Whether D3D12's breadcrumbs should be on for this start (dred.txt, safe mode, or the
// last start failed before the first frame).
bool WantDred();

// Turns DRED on through the system d3d12.dll. Before the device is made.
void EnableDred(HMODULE systemD3D12);

// Logs once when `hr` (or, with hr == S_OK, the device's own state) says the device is
// lost: where, the reason, and the breadcrumbs. True if it is lost.
bool CheckDevice(ID3D12Device* device, HRESULT hr, const char* where);

}  // namespace tsv::crash
