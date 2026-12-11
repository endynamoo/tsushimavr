#pragma once

#include <d3d12.h>

#include <cstdint>
#include <string>

// slice.txt, stage 0 (docs/MESH-SLICING.md "Stage 0"): a READ-ONLY probe that answers the four
// open questions before any slicing is built. Nothing on screen changes: every hook calls the
// original with the arguments it was given, and only reads.
//
//   1. Which D3D12 draws are one enemy's. The probe marks one enemy (the one Jin last hit in
//      the last 15 s, else the nearest living enemy within 15 m) and watches him at both ends:
//      the engine's per-person draw records (sites A/B, HeadwearGame.cpp) and his palette
//      binder's constant block (+0xAAD940, its pointer at context +0x22B0/+0x2390), and the
//      D3D12 calls (DrawTrace.cpp's command-list hooks): whether his block's GPU address is
//      bound before a draw, and whether that draw is on the thread that made his record.
//   2. Every root signature the game creates (ID3D12Device::CreateRootSignature): its DWORDs,
//      flags and version, so one appended root CBV is known to fit or not.
//   3. The shadow cameras' matrices: 4x4 matrices in each camera object his draws were listed
//      under (kind 1 = shadow), and in the root CBVs bound for his shadow-pass draws.
//   4. Every pipeline's vertex shader: DXIL or DXBC, and its output signature.
//
// Off without slice.txt (read once at start, as draw_trace.txt: the device hooks must be in
// before the game makes its root signatures). The first fault in a guarded read turns the probe
// off until the game restarts. Lines are throttled (a summary every 2 s, at most 2000 lines).
namespace tsv::sliceprobe {

// Reads slice.txt. Call once, before the device is created (Probe.cpp, with drawtrace::Init).
void Init(const std::wstring& dir);
// slice.txt says probe (set by Init; then for the rest of the run).
bool Wanted();
// The probe is running: Wanted() and no fault yet.
bool Probing();

// Device hooks: CreateRootSignature, CreateGraphicsPipelineState, CreatePipelineState,
// CreatePipelineLibrary (and the library's loads). Once.
void HookDevice(ID3D12Device* device);
// Probe.cpp's buffer tracking: an upload buffer, persistently mapped at `cpu`.
void NoteUpload(uint64_t gpu, uint64_t size, const void* cpu);
void OnPresent();

// The command-list side (DrawTrace.cpp's hooks; any render thread). Cheap.
enum RootKind : uint8_t { kRootTable = 0, kRootCbv, kRootSrv, kRootUav, kRootConstant, kRootConstants };
void OnReset(const void* list, const void* pso);
void OnRootSignature(const void* list, const void* rootSignature);
void OnRootArgument(const void* list, RootKind kind, uint32_t param, uint64_t value);
void OnPipeline(const void* list, const void* pso);
void OnTargets(const void* list, uint64_t dsvResource, uint64_t dsvPackedView);
// A draw (0 DrawInstanced, 1 DrawIndexedInstanced, 2 ExecuteIndirect). Returns a mark for the
// draw trace: bit 0 his by address, bit 1 his by tag; bits 8.. the root parameter.
uint32_t OnDraw(const void* list, int kind);

// The game's side (HeadwearGame.cpp's hooks; any render thread).
// One draw record at site A (0) or B (1): `record` the 0x80-byte record, `listSlot` where the
// site keeps its draw list, `mainCameraAt` the main camera's global (0: not known).
void OnSite(int site, uintptr_t record, uintptr_t listSlot, uintptr_t mainCameraAt);
// The palette binder: whether this binding is the marked enemy's (then call Before and After
// around the original).
bool HisBinding(uintptr_t binding);
void BinderBefore(uintptr_t context, uint64_t before[2]);
void BinderAfter(uintptr_t context, const uint64_t before[2]);

// RealHit's hits (dismember::NoteHit): the last one Jin struck is marked first.
void NoteHit(uintptr_t target);

// The control thread (headwear::Poll): marks the enemy, logs the throttled lines.
// `mainCameraAt`: the main camera's global (0: not known).
void Poll(uintptr_t mainCameraAt);

// For draw_trace_<n>.log's header: the root signatures and pipelines seen.
std::string TraceHeader();

}  // namespace tsv::sliceprobe
