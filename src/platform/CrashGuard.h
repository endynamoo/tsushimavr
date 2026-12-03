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
//   launcher's safe mode.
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

// Moves this start's progress on (never back).
void Mark(progress::Stage stage);
// The game closed normally (DLL_PROCESS_DETACH without a crash).
void MarkExited();

// safe_mode.txt was there when the game started.
bool SafeMode();

// Whether D3D12's breadcrumbs should be on for this start (dred.txt, safe mode, or the
// last start failed before the first frame).
bool WantDred();

// Turns DRED on through the system d3d12.dll. Before the device is made.
void EnableDred(HMODULE systemD3D12);

// Logs once when `hr` (or, with hr == S_OK, the device's own state) says the device is
// lost: where, the reason, and the breadcrumbs. True if it is lost.
bool CheckDevice(ID3D12Device* device, HRESULT hr, const char* where);

}  // namespace tsv::crash
