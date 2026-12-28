#pragma once

// core/FrameTime.h in the game: the GPU's clock round the mod's own command lists, every thread's
// CPU cycles, and with perf_meter.txt's word `lists` the GPU's clock between the game's lists of one
// pair every 10 s. One `frame time: 10 s:` block in the log every 10 s, written by the meter's own
// low-priority thread. docs/FRAME-TIME.md says how to read it.

#include <atomic>
#include <cstdint>

#include "core/FrameTime.h"

// Named, not included: d3d12.h brings rpcndr.h's `#define small char` into whoever reads this.
struct ID3D12CommandList;
struct ID3D12CommandQueue;
struct ID3D12GraphicsCommandList;

namespace tsv::frametime {

// The meter's thread, once (the camera probe's start).
void Start();
// perf_meter.txt, read by the control thread: the meter at all, and the game's lists.
void SetOn(bool on, bool lists);

// The calling thread's name, for this meter's lines and for a crash dump (SetThreadDescription, looked
// up: a Windows without it is fine).
void NameThread(const wchar_t* name);

// --- The mod's own lists ---

// Two stamps on `list`, which runs on `queue`: Begin's right after its Reset, End's right before its
// Close. `what` is Work::Eyes (the XR thread) or Work::Capture (the presenting thread): one thread
// each. -1: not timed (the meter off, no query heap, or the ring is full).
int Begin(Work what, ID3D12CommandQueue* queue, ID3D12GraphicsCommandList* list);
void End(Work what, int ticket, ID3D12GraphicsCommandList* list);

// --- The game's lists (perf_meter.txt `lists`) ---

namespace detail {
extern std::atomic<int> g_phase;  // Phase
extern std::atomic<uint32_t> g_windowMs;  // a line every so often (the self-test's seam)
}
// The lists being recorded are noted now: one load, asked by the hooks before any work.
inline bool Noting() {
    const int p = detail::g_phase.load(std::memory_order_relaxed);
    return p == static_cast<int>(Phase::Noting) || p == static_cast<int>(Phase::Taking);
}
inline bool Taking() { return detail::g_phase.load(std::memory_order_relaxed) == static_cast<int>(Phase::Taking); }
// From HudSplit.cpp's list hooks, while Noting().
void NoteReset(const void* list);
void NoteTarget(const void* list, const Target& target);
void NoteDraw(const void* list);

// From Probe.cpp's ExecuteCommandLists hook, while Taking(): runs the lists through `real` with a stamp
// before each and one after the last. False when it did not (the caller runs them itself).
using ExecuteFn = void(__stdcall*)(ID3D12CommandQueue*, unsigned int, ID3D12CommandList* const*);
bool Execute(ID3D12CommandQueue* queue, unsigned int count, ID3D12CommandList* const* lists, ExecuteFn real);

// From native stereo's present timer, after each real Present: `right`, the second render's.
void OnPresent(bool right);

}  // namespace tsv::frametime
