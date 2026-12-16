#pragma once

#include <d3d12.h>

#include <string>

// A read-only recording of the game's D3D12 command lists, to find out which draws are
// Jin's head, and which passes are shadows (docs/HEAD-SHADOW-PLAN.md, step 1). It never
// changes a call: every hook calls the original with the same arguments. Since 2026-12-03 it
// also records resource barriers (legacy and ID3D12GraphicsCommandList7 texture barriers),
// discards, copies and the depth clear values, so the trace shows the state each depth target
// is in at present (docs/GAME-DEPTH-PLAN.md).
//
// Off unless draw_trace.txt is in the game folder when the game starts: only then are
// the hooks installed. Each time the file is saved again (its write time changes), or
// deleted and put back, the next 4 frames are recorded and written to
// draw_trace_<n>.log next to the DLL. Hooks record into per-thread chunks of a
// preallocated pool; a worker thread writes the file.
namespace tsv::drawtrace {

// Reads the switch and starts the worker. Call once, before the device is created.
void Init(const std::wstring& dir);
bool Enabled();
void Stop();

// Hooks a command list's functions, once for each vtable. Safe to call often.
void HookList(IUnknown* list);
// Records what render target and depth views point to, and the command signatures.
void HookDevice(ID3D12Device* device);

// A note from the mod while a capture runs (no list; the global sequence orders it among the
// lists' records): kNote's what, a1..a4 (DrawTraceFormat.h). Nothing when not capturing.
void Note(uint64_t what, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4);

// From the probe's own hooks.
void OnExecute(ID3D12CommandQueue* queue, UINT count, ID3D12CommandList* const* lists);
void OnPresent();

}  // namespace tsv::drawtrace
