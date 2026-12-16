// Read-only D3D12 draw trace (docs/HEAD-SHADOW-PLAN.md, step 1). See DrawTrace.h.
//
// Every hook calls the original with the arguments it was given, and only copies them.
// Recording is lock-free: each thread fills its own chunk of a pool that is allocated
// before a capture starts; the worker thread writes the file after the last frame.

#include "platform/DrawTrace.h"
#include "core/SwitchFiles.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "common/Log.h"
#include "platform/DrawTraceFormat.h"
#include "platform/SliceProbe.h"
#include "platform/VTable.h"

namespace tsv::drawtrace {
namespace {

// ---------------------------------------------------------------- state

constexpr uint32_t kFrames = 4;
constexpr uint32_t kChunkRecords = 8192;  // 512 KB
constexpr uint32_t kChunks = 128;         // 64 MB, about 1M records
constexpr uint64_t kTimeoutMs = 10000;    // presents stopped: write what there is

enum State : int { kIdle = 0, kArmed, kCapturing, kDone };

std::wstring g_dir;
bool g_enabled = false;  // set once by Init, before any hook exists

Record* g_pool = nullptr;
std::atomic<uint32_t> g_chunkUsed[kChunks];
std::atomic<uint32_t> g_nextChunk{0};
std::atomic<uint32_t> g_generation{0};
std::atomic<uint64_t> g_seq{0};
std::atomic<uint64_t> g_dropped{0};
std::atomic<int> g_inflight{0};
std::atomic<bool> g_capturing{false};
std::atomic<int> g_state{kIdle};
std::atomic<uint32_t> g_presentsInCapture{0};
std::atomic<uint64_t> g_armTick{0};
std::atomic<bool> g_running{false};
std::thread g_worker;

struct Cursor {
    Record* next = nullptr;
    Record* end = nullptr;
    uint32_t chunk = 0;
    uint32_t generation = 0;
    uint32_t thread = 0;
};
thread_local Cursor t_cursor;

Record* Allocate() {
    Cursor& c = t_cursor;
    const uint32_t generation = g_generation.load(std::memory_order_relaxed);
    if (c.generation != generation || c.next == c.end) {
        c.generation = generation;
        c.next = c.end = nullptr;
        const uint32_t chunk = g_nextChunk.fetch_add(1, std::memory_order_relaxed);
        if (chunk >= kChunks) {
            return nullptr;
        }
        c.chunk = chunk;
        c.next = g_pool + static_cast<size_t>(chunk) * kChunkRecords;
        c.end = c.next + kChunkRecords;
    }
    if (!c.thread) {
        c.thread = GetCurrentThreadId();
    }
    return c.next;
}

// Copies one call into this thread's chunk. Never waits.
void Put(uint16_t kind, const void* list, uint64_t a0 = 0, uint64_t a1 = 0, uint64_t a2 = 0,
         uint64_t a3 = 0, uint64_t a4 = 0) {
    g_inflight.fetch_add(1, std::memory_order_seq_cst);
    if (g_capturing.load(std::memory_order_seq_cst)) {
        if (Record* r = Allocate()) {
            Cursor& c = t_cursor;
            r->seq = g_seq.fetch_add(1, std::memory_order_relaxed);
            r->list = reinterpret_cast<uint64_t>(list);
            r->kind = kind;
            r->pad = 0;
            r->thread = c.thread;
            r->a[0] = a0;
            r->a[1] = a1;
            r->a[2] = a2;
            r->a[3] = a3;
            r->a[4] = a4;
            ++c.next;
            const auto used = static_cast<uint32_t>(
                c.next - (g_pool + static_cast<size_t>(c.chunk) * kChunkRecords));
            g_chunkUsed[c.chunk].store(used, std::memory_order_release);
        } else {
            g_dropped.fetch_add(1, std::memory_order_relaxed);
        }
    }
    g_inflight.fetch_sub(1, std::memory_order_seq_cst);
}

inline bool Capturing() {
    return g_capturing.load(std::memory_order_relaxed);
}

uint64_t Ptr(const void* p) {
    return reinterpret_cast<uint64_t>(p);
}

// ---------------------------------------------------------------- views

// Render-target and depth-stencil descriptors by CPU handle. Written when the game
// creates a view, read when it binds one. Open addressing, never deleted; a reused
// handle overwrites its slot.
constexpr uint32_t kViewSlots = 1u << 16;
constexpr uint32_t kViewProbe = 64;

struct ViewSlot {
    std::atomic<uint64_t> key{0};
    std::atomic<uint64_t> resource{0};
    std::atomic<uint64_t> view{0};
    std::atomic<uint64_t> slice{0};
};
ViewSlot g_views[kViewSlots];
std::atomic<uint64_t> g_rtvViews{0};
std::atomic<uint64_t> g_dsvViews{0};
std::atomic<uint64_t> g_viewTableFull{0};
std::atomic<uint32_t> g_rtvIncrement{0};

uint32_t ViewHash(uint64_t handle) {
    return static_cast<uint32_t>((handle * 0x9E3779B97F4A7C15ull) >> 48) & (kViewSlots - 1);
}

void NoteView(uint64_t handle, uint64_t resource, uint64_t view, uint64_t slice) {
    if (!handle) {
        return;
    }
    uint32_t at = ViewHash(handle);
    for (uint32_t i = 0; i < kViewProbe; ++i, at = (at + 1) & (kViewSlots - 1)) {
        ViewSlot& slot = g_views[at];
        uint64_t key = slot.key.load(std::memory_order_acquire);
        if (key == 0) {
            uint64_t expected = 0;
            if (slot.key.compare_exchange_strong(expected, handle, std::memory_order_acq_rel)) {
                key = handle;
            } else {
                key = expected;
            }
        }
        if (key == handle) {
            slot.resource.store(resource, std::memory_order_relaxed);
            slot.view.store(view, std::memory_order_relaxed);
            slot.slice.store(slice, std::memory_order_release);
            return;
        }
    }
    g_viewTableFull.fetch_add(1, std::memory_order_relaxed);
}

bool FindView(uint64_t handle, uint64_t* resource, uint64_t* view, uint64_t* slice) {
    *resource = *view = *slice = 0;
    if (!handle) {
        return false;
    }
    uint32_t at = ViewHash(handle);
    for (uint32_t i = 0; i < kViewProbe; ++i, at = (at + 1) & (kViewSlots - 1)) {
        const ViewSlot& slot = g_views[at];
        const uint64_t key = slot.key.load(std::memory_order_acquire);
        if (key == 0) {
            return false;
        }
        if (key == handle) {
            *slice = slot.slice.load(std::memory_order_acquire);
            *resource = slot.resource.load(std::memory_order_relaxed);
            *view = slot.view.load(std::memory_order_relaxed);
            return true;
        }
    }
    return false;
}

View ResourceView(ID3D12Resource* resource) {
    View v;
    if (!resource) {
        return v;
    }
    const D3D12_RESOURCE_DESC desc = resource->GetDesc();
    v.width = static_cast<uint32_t>(desc.Width > 0xFFFFFFFFull ? 0xFFFFFFFFull : desc.Width);
    v.height = desc.Height;
    v.arraySize = desc.DepthOrArraySize;
    v.format = static_cast<uint32_t>(desc.Format);
    v.samples = desc.SampleDesc.Count;
    return v;
}

// ---------------------------------------------------------------- device hooks

using PFN_CreateRtv = void(STDMETHODCALLTYPE*)(ID3D12Device*, ID3D12Resource*,
                                               const D3D12_RENDER_TARGET_VIEW_DESC*,
                                               D3D12_CPU_DESCRIPTOR_HANDLE);
using PFN_CreateDsv = void(STDMETHODCALLTYPE*)(ID3D12Device*, ID3D12Resource*,
                                               const D3D12_DEPTH_STENCIL_VIEW_DESC*,
                                               D3D12_CPU_DESCRIPTOR_HANDLE);
using PFN_CreateSignature = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*,
                                                        const D3D12_COMMAND_SIGNATURE_DESC*,
                                                        ID3D12RootSignature*, REFIID, void**);

VTablePatch g_rtvPatch;        // ID3D12Device::CreateRenderTargetView (20)
VTablePatch g_dsvPatch;        // ID3D12Device::CreateDepthStencilView (21)
VTablePatch g_signaturePatch;  // ID3D12Device::CreateCommandSignature (41)
PFN_CreateRtv g_createRtv = nullptr;
PFN_CreateDsv g_createDsv = nullptr;
PFN_CreateSignature g_createSignature = nullptr;

void STDMETHODCALLTYPE HookCreateRtv(ID3D12Device* self, ID3D12Resource* resource,
                                     const D3D12_RENDER_TARGET_VIEW_DESC* desc,
                                     D3D12_CPU_DESCRIPTOR_HANDLE handle) {
    g_createRtv(self, resource, desc, handle);
    View v = ResourceView(resource);
    uint64_t slice = PackSlice(0, v.arraySize, 0);
    if (desc) {
        if (desc->Format != DXGI_FORMAT_UNKNOWN) {
            v.format = static_cast<uint32_t>(desc->Format);
        }
        v.dimension = static_cast<uint32_t>(desc->ViewDimension);
        switch (desc->ViewDimension) {
        case D3D12_RTV_DIMENSION_TEXTURE2D:
            slice = PackSlice(0, 1, desc->Texture2D.MipSlice);
            break;
        case D3D12_RTV_DIMENSION_TEXTURE2DARRAY:
            slice = PackSlice(desc->Texture2DArray.FirstArraySlice, desc->Texture2DArray.ArraySize,
                              desc->Texture2DArray.MipSlice);
            break;
        case D3D12_RTV_DIMENSION_TEXTURE2DMSARRAY:
            slice = PackSlice(desc->Texture2DMSArray.FirstArraySlice,
                              desc->Texture2DMSArray.ArraySize, 0);
            break;
        case D3D12_RTV_DIMENSION_TEXTURE3D:
            slice = PackSlice(desc->Texture3D.FirstWSlice, desc->Texture3D.WSize,
                              desc->Texture3D.MipSlice);
            break;
        default:
            break;
        }
    }
    NoteView(handle.ptr, Ptr(resource), PackView(v), slice);
    g_rtvViews.fetch_add(1, std::memory_order_relaxed);
}

void STDMETHODCALLTYPE HookCreateDsv(ID3D12Device* self, ID3D12Resource* resource,
                                     const D3D12_DEPTH_STENCIL_VIEW_DESC* desc,
                                     D3D12_CPU_DESCRIPTOR_HANDLE handle) {
    g_createDsv(self, resource, desc, handle);
    View v = ResourceView(resource);
    uint64_t slice = PackSlice(0, v.arraySize, 0);
    if (desc) {
        if (desc->Format != DXGI_FORMAT_UNKNOWN) {
            v.format = static_cast<uint32_t>(desc->Format);
        }
        v.dimension = static_cast<uint32_t>(desc->ViewDimension);
        switch (desc->ViewDimension) {
        case D3D12_DSV_DIMENSION_TEXTURE2D:
            slice = PackSlice(0, 1, desc->Texture2D.MipSlice);
            break;
        case D3D12_DSV_DIMENSION_TEXTURE2DARRAY:
            slice = PackSlice(desc->Texture2DArray.FirstArraySlice, desc->Texture2DArray.ArraySize,
                              desc->Texture2DArray.MipSlice);
            break;
        case D3D12_DSV_DIMENSION_TEXTURE2DMSARRAY:
            slice = PackSlice(desc->Texture2DMSArray.FirstArraySlice,
                              desc->Texture2DMSArray.ArraySize, 0);
            break;
        default:
            break;
        }
    }
    NoteView(handle.ptr, Ptr(resource), PackView(v), slice);
    g_dsvViews.fetch_add(1, std::memory_order_relaxed);
}

struct Signature {
    uint64_t pointer = 0;
    uint32_t stride = 0;
    uint32_t count = 0;
    uint32_t types[8] = {};
};
std::mutex g_signatureMutex;  // creation time only, never in a command list hook
std::vector<Signature> g_signatures;

HRESULT STDMETHODCALLTYPE HookCreateSignature(ID3D12Device* self,
                                              const D3D12_COMMAND_SIGNATURE_DESC* desc,
                                              ID3D12RootSignature* root, REFIID riid, void** out) {
    const HRESULT hr = g_createSignature(self, desc, root, riid, out);
    if (SUCCEEDED(hr) && out && *out && desc) {
        Signature s;
        s.pointer = Ptr(*out);
        s.stride = desc->ByteStride;
        s.count = desc->NumArgumentDescs;
        for (uint32_t i = 0; i < s.count && i < 8 && desc->pArgumentDescs; ++i) {
            s.types[i] = static_cast<uint32_t>(desc->pArgumentDescs[i].Type);
        }
        std::lock_guard lock(g_signatureMutex);
        if (g_signatures.size() < 4096) {
            g_signatures.push_back(s);
        }
    }
    return hr;
}

const char* ArgumentName(uint32_t type) {
    static const char* const kNames[] = {"Draw",  "DrawIndexed", "Dispatch", "VertexBuffer",
                                         "IndexBuffer", "Constant", "CBV", "SRV",
                                         "UAV",   "DispatchRays", "DispatchMesh"};
    return type < sizeof(kNames) / sizeof(kNames[0]) ? kNames[type] : "?";
}

// ---------------------------------------------------------------- command list hooks

enum Slot : int {
    kSlotClose,
    kSlotReset,
    kSlotDraw,
    kSlotDrawIndexed,
    kSlotPipeline,
    kSlotBundle,
    kSlotIndexBuffer,
    kSlotTargets,
    kSlotClearDepth,
    kSlotViewports,
    kSlotMarker,
    kSlotBeginEvent,
    kSlotEndEvent,
    kSlotIndirect,
    kSlotBarrier,
    kSlotDiscard,
    kSlotCopyRegion,
    kSlotCopyResource,
    kSlotBarrier7,  // only on lists that are ID3D12GraphicsCommandList7
    // The graphics root arguments (mesh slicing's stage 0, docs/MESH-SLICING.md).
    kSlotRootSig,
    kSlotRootTable,
    kSlotRoot32,
    kSlotRoot32s,
    kSlotRootCbv,
    kSlotRootSrv,
    kSlotRootUav,
    kSlotCount
};

// ID3D12GraphicsCommandList vtable indices of the slots above (DrawTraceFormat.h, checked
// against the SDK by tests/draw_trace_vtable.cpp).
constexpr size_t kSlotIndex[kSlotCount] = {
    slot::kClose,           slot::kReset,           slot::kDrawInstanced,
    slot::kDrawIndexedInstanced, slot::kSetPipelineState, slot::kExecuteBundle,
    slot::kIASetIndexBuffer, slot::kOMSetRenderTargets, slot::kClearDepthStencilView,
    slot::kRSSetViewports,  slot::kSetMarker,       slot::kBeginEvent,
    slot::kEndEvent,        slot::kExecuteIndirect, slot::kResourceBarrier,
    slot::kDiscardResource, slot::kCopyTextureRegion, slot::kCopyResource,
    slot::kBarrier7,
    slot::kSetGraphicsRootSignature, slot::kSetGraphicsRootDescriptorTable,
    slot::kSetGraphicsRoot32BitConstant, slot::kSetGraphicsRoot32BitConstants,
    slot::kSetGraphicsRootConstantBufferView, slot::kSetGraphicsRootShaderResourceView,
    slot::kSetGraphicsRootUnorderedAccessView};

struct ListHooks {
    std::atomic<void**> vtable{nullptr};
    std::atomic<void*> original[kSlotCount] = {};
    VTablePatch patch[kSlotCount];
};

constexpr uint32_t kMaxVtables = 8;
ListHooks g_lists[kMaxVtables];
std::atomic<uint32_t> g_listCount{0};
std::mutex g_installMutex;  // installing only, never in a hook's call path

// Vtables already looked at (hooked or not a graphics command list), so that
// ExecuteCommandLists asks each only once.
constexpr uint32_t kMaxSeen = 16;
std::atomic<void**> g_seen[kMaxSeen];
std::atomic<uint32_t> g_seenCount{0};

template <typename Fn> Fn Original(const void* self, int slot) {
    void** vtable = *static_cast<void** const*>(self);
    const uint32_t n = g_listCount.load(std::memory_order_acquire);
    for (uint32_t i = 0; i < n; ++i) {
        if (g_lists[i].vtable.load(std::memory_order_relaxed) == vtable) {
            return reinterpret_cast<Fn>(g_lists[i].original[slot].load(std::memory_order_relaxed));
        }
    }
    // Not a vtable we patched (a wrapper calling through ours): the first one's original.
    return reinterpret_cast<Fn>(g_lists[0].original[slot].load(std::memory_order_relaxed));
}

using List = ID3D12GraphicsCommandList;

HRESULT STDMETHODCALLTYPE HookClose(List* self) {
    if (Capturing()) Put(kClose, self);
    return Original<HRESULT(STDMETHODCALLTYPE*)(List*)>(self, kSlotClose)(self);
}

HRESULT STDMETHODCALLTYPE HookReset(List* self, ID3D12CommandAllocator* allocator,
                                    ID3D12PipelineState* pso) {
    if (Capturing()) Put(kReset, self, Ptr(pso));
    sliceprobe::OnReset(self, pso);
    return Original<HRESULT(STDMETHODCALLTYPE*)(List*, ID3D12CommandAllocator*,
                                                ID3D12PipelineState*)>(self, kSlotReset)(
        self, allocator, pso);
}

// The marked enemy's draw (slice.txt): a line before it in the trace. Stage 1 (`visual on`,
// during a cut): `swap` gets the variant to draw his main-pass draw with.
void MarkSlice(List* self, int kind, sliceprobe::Swap* swap) {
    const uint32_t mark = sliceprobe::OnDraw(self, kind, swap);
    if (mark && Capturing()) Put(kSliceDraw, self, mark & 0xFF, mark >> 8);
}

// The swap around one draw, through the originals (the probe's own hooks never see it, so the
// list's state as the game set it stays what the probe tracks): the variant and the cut's
// constants before, the game's pipeline after. The game's root signature and arguments stay.
void SwapIn(List* self, const sliceprobe::Swap& swap) {
    Original<void(STDMETHODCALLTYPE*)(List*, ID3D12PipelineState*)>(self, kSlotPipeline)(self,
                                                                                         swap.pso);
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, UINT, const void*, UINT)>(self, kSlotRoot32s)(
        self, swap.param, 4, swap.plane, 0);
}

void SwapOut(List* self, const sliceprobe::Swap& swap) {
    Original<void(STDMETHODCALLTYPE*)(List*, ID3D12PipelineState*)>(self, kSlotPipeline)(
        self, swap.restore);
}

void STDMETHODCALLTYPE HookDraw(List* self, UINT vertices, UINT instances, UINT firstVertex,
                                UINT firstInstance) {
    sliceprobe::Swap swap;
    MarkSlice(self, 0, &swap);
    if (Capturing()) Put(kDraw, self, vertices, instances, firstVertex, firstInstance);
    if (swap.pso) SwapIn(self, swap);
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, UINT, UINT, UINT)>(self, kSlotDraw)(
        self, vertices, instances, firstVertex, firstInstance);
    if (swap.pso) SwapOut(self, swap);
}

void STDMETHODCALLTYPE HookDrawIndexed(List* self, UINT indices, UINT instances, UINT firstIndex,
                                       INT baseVertex, UINT firstInstance) {
    sliceprobe::Swap swap;
    MarkSlice(self, 1, &swap);
    if (Capturing()) {
        Put(kDrawIndexed, self, indices, instances, firstIndex,
            static_cast<uint32_t>(baseVertex), firstInstance);
    }
    if (swap.pso) SwapIn(self, swap);
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, UINT, UINT, INT, UINT)>(self, kSlotDrawIndexed)(
        self, indices, instances, firstIndex, baseVertex, firstInstance);
    if (swap.pso) SwapOut(self, swap);
}

void STDMETHODCALLTYPE HookPipeline(List* self, ID3D12PipelineState* pso) {
    if (Capturing()) Put(kPipeline, self, Ptr(pso));
    sliceprobe::OnPipeline(self, pso);
    Original<void(STDMETHODCALLTYPE*)(List*, ID3D12PipelineState*)>(self, kSlotPipeline)(self, pso);
}

void STDMETHODCALLTYPE HookBundle(List* self, List* bundle) {
    if (Capturing()) Put(kBundle, self, Ptr(bundle));
    Original<void(STDMETHODCALLTYPE*)(List*, List*)>(self, kSlotBundle)(self, bundle);
}

void STDMETHODCALLTYPE HookIndexBuffer(List* self, const D3D12_INDEX_BUFFER_VIEW* view) {
    if (Capturing()) {
        if (view) {
            Put(kIndexBuffer, self, view->BufferLocation, view->SizeInBytes,
                static_cast<uint32_t>(view->Format));
        } else {
            Put(kIndexBuffer, self);
        }
    }
    Original<void(STDMETHODCALLTYPE*)(List*, const D3D12_INDEX_BUFFER_VIEW*)>(
        self, kSlotIndexBuffer)(self, view);
}

void RecordTargets(List* self, UINT count, const D3D12_CPU_DESCRIPTOR_HANDLE* rtvs, BOOL single,
                   const D3D12_CPU_DESCRIPTOR_HANDLE* dsv) {
    const uint64_t dsvHandle = dsv ? dsv->ptr : 0;
    uint64_t resource = 0, view = 0, slice = 0;
    FindView(dsvHandle, &resource, &view, &slice);
    Put(kTargets, self, (count & 0xFF) | (single ? 0x100u : 0u), dsvHandle, resource, view, slice);
    if (!rtvs) {
        return;
    }
    const uint64_t increment = g_rtvIncrement.load(std::memory_order_relaxed);
    for (UINT i = 0; i < count && i < 8; ++i) {
        const uint64_t handle = single ? rtvs[0].ptr + i * increment : rtvs[i].ptr;
        FindView(handle, &resource, &view, &slice);
        Put(kRtv, self, i, handle, resource, view, slice);
    }
}

void STDMETHODCALLTYPE HookTargets(List* self, UINT count, const D3D12_CPU_DESCRIPTOR_HANDLE* rtvs,
                                   BOOL single, const D3D12_CPU_DESCRIPTOR_HANDLE* dsv) {
    if (Capturing()) RecordTargets(self, count, rtvs, single, dsv);
    if (sliceprobe::Probing()) {
        uint64_t resource = 0, view = 0, slice = 0;
        FindView(dsv ? dsv->ptr : 0, &resource, &view, &slice);
        sliceprobe::OnTargets(self, resource, view);
    }
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, const D3D12_CPU_DESCRIPTOR_HANDLE*, BOOL,
                                      const D3D12_CPU_DESCRIPTOR_HANDLE*)>(self, kSlotTargets)(
        self, count, rtvs, single, dsv);
}

uint64_t Bits(float value) {
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

void STDMETHODCALLTYPE HookClearDepth(List* self, D3D12_CPU_DESCRIPTOR_HANDLE dsv,
                                      D3D12_CLEAR_FLAGS flags, FLOAT depth, UINT8 stencil,
                                      UINT rects, const D3D12_RECT* rectList) {
    if (Capturing()) {
        uint64_t resource = 0, view = 0, slice = 0;
        FindView(dsv.ptr, &resource, &view, &slice);
        Put(kClearDepth, self, dsv.ptr, resource, view, slice,
            PackClear(static_cast<uint32_t>(flags), stencil, static_cast<uint32_t>(Bits(depth))));
    }
    Original<void(STDMETHODCALLTYPE*)(List*, D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_CLEAR_FLAGS, FLOAT,
                                      UINT8, UINT, const D3D12_RECT*)>(self, kSlotClearDepth)(
        self, dsv, flags, depth, stencil, rects, rectList);
}

void STDMETHODCALLTYPE HookViewports(List* self, UINT count, const D3D12_VIEWPORT* viewports) {
    if (Capturing()) {
        if (count && viewports) {
            Put(kViewport, self, count, Bits(viewports[0].TopLeftX), Bits(viewports[0].TopLeftY),
                Bits(viewports[0].Width), Bits(viewports[0].Height));
        } else {
            Put(kViewport, self, count);
        }
    }
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, const D3D12_VIEWPORT*)>(self, kSlotViewports)(
        self, count, viewports);
}

void RecordEvent(uint16_t kind, List* self, UINT metadata, const void* data, UINT size) {
    uint64_t text[4] = {};
    if (data && size) {
        std::memcpy(text, data, size < sizeof(text) ? size : sizeof(text));
    }
    Put(kind, self, metadata | (static_cast<uint64_t>(size) << 32), text[0], text[1], text[2],
        text[3]);
}

void STDMETHODCALLTYPE HookMarker(List* self, UINT metadata, const void* data, UINT size) {
    if (Capturing()) RecordEvent(kMarker, self, metadata, data, size);
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, const void*, UINT)>(self, kSlotMarker)(
        self, metadata, data, size);
}

void STDMETHODCALLTYPE HookBeginEvent(List* self, UINT metadata, const void* data, UINT size) {
    if (Capturing()) RecordEvent(kBeginEvent, self, metadata, data, size);
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, const void*, UINT)>(self, kSlotBeginEvent)(
        self, metadata, data, size);
}

void STDMETHODCALLTYPE HookEndEvent(List* self) {
    if (Capturing()) Put(kEndEvent, self);
    Original<void(STDMETHODCALLTYPE*)(List*)>(self, kSlotEndEvent)(self);
}

void STDMETHODCALLTYPE HookIndirect(List* self, ID3D12CommandSignature* signature, UINT maxCount,
                                    ID3D12Resource* arguments, UINT64 argumentOffset,
                                    ID3D12Resource* countBuffer, UINT64 countOffset) {
    sliceprobe::Swap swap;
    MarkSlice(self, 2, &swap);
    if (Capturing()) {
        Put(kIndirect, self, Ptr(signature), maxCount, Ptr(arguments), argumentOffset,
            Ptr(countBuffer));
    }
    if (swap.pso) SwapIn(self, swap);
    Original<void(STDMETHODCALLTYPE*)(List*, ID3D12CommandSignature*, UINT, ID3D12Resource*, UINT64,
                                      ID3D12Resource*, UINT64)>(self, kSlotIndirect)(
        self, signature, maxCount, arguments, argumentOffset, countBuffer, countOffset);
    if (swap.pso) SwapOut(self, swap);
}

// The game's barriers, discards and copies: only for the depth targets' states
// (docs/GAME-DEPTH-PLAN.md). One record per barrier.
void STDMETHODCALLTYPE HookBarrier(List* self, UINT count, const D3D12_RESOURCE_BARRIER* barriers) {
    if (Capturing() && barriers) {
        for (UINT i = 0; i < count; ++i) {
            const D3D12_RESOURCE_BARRIER& b = barriers[i];
            const uint64_t head = PackBarrier(static_cast<uint32_t>(b.Type),
                                              static_cast<uint32_t>(b.Flags), i, count);
            switch (b.Type) {
            case D3D12_RESOURCE_BARRIER_TYPE_TRANSITION:
                Put(kBarrier, self, head, Ptr(b.Transition.pResource), b.Transition.Subresource,
                    static_cast<uint32_t>(b.Transition.StateBefore),
                    static_cast<uint32_t>(b.Transition.StateAfter));
                break;
            case D3D12_RESOURCE_BARRIER_TYPE_ALIASING:
                Put(kBarrier, self, head, Ptr(b.Aliasing.pResourceBefore),
                    Ptr(b.Aliasing.pResourceAfter));
                break;
            default:
                Put(kBarrier, self, head, Ptr(b.UAV.pResource));
                break;
            }
        }
    }
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, const D3D12_RESOURCE_BARRIER*)>(
        self, kSlotBarrier)(self, count, barriers);
}

void STDMETHODCALLTYPE HookBarrier7(ID3D12GraphicsCommandList7* self, UINT32 count,
                                    const D3D12_BARRIER_GROUP* groups) {
    if (Capturing() && groups) {
        for (UINT32 g = 0; g < count; ++g) {
            if (groups[g].Type != D3D12_BARRIER_TYPE_TEXTURE || !groups[g].pTextureBarriers) {
                continue;  // global and buffer barriers: never a depth target's layout
            }
            const UINT32 n = groups[g].NumBarriers;
            for (UINT32 i = 0; i < n; ++i) {
                const D3D12_TEXTURE_BARRIER& b = groups[g].pTextureBarriers[i];
                Put(kTextureBarrier, self, PackBarrier(1, 0, i, n), Ptr(b.pResource),
                    static_cast<uint32_t>(b.LayoutBefore) |
                        (static_cast<uint64_t>(static_cast<uint32_t>(b.LayoutAfter)) << 32),
                    static_cast<uint32_t>(b.AccessBefore) |
                        (static_cast<uint64_t>(static_cast<uint32_t>(b.AccessAfter)) << 32),
                    PackTextureRange(b.Subresources.IndexOrFirstMipLevel, b.Subresources.FirstPlane,
                                     b.Subresources.NumPlanes, static_cast<uint32_t>(b.Flags)));
            }
        }
    }
    Original<void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList7*, UINT32,
                                      const D3D12_BARRIER_GROUP*)>(self, kSlotBarrier7)(
        self, count, groups);
}

void STDMETHODCALLTYPE HookDiscard(List* self, ID3D12Resource* resource,
                                   const D3D12_DISCARD_REGION* region) {
    if (Capturing()) {
        Put(kDiscard, self, Ptr(resource),
            region ? (region->FirstSubresource |
                      (static_cast<uint64_t>(region->NumSubresources) << 32))
                   : ~0ull);
    }
    Original<void(STDMETHODCALLTYPE*)(List*, ID3D12Resource*, const D3D12_DISCARD_REGION*)>(
        self, kSlotDiscard)(self, resource, region);
}

uint32_t CopySubresource(const D3D12_TEXTURE_COPY_LOCATION* at) {
    return at && at->Type == D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX ? at->SubresourceIndex
                                                                        : kAllSubresources;
}

void STDMETHODCALLTYPE HookCopyRegion(List* self, const D3D12_TEXTURE_COPY_LOCATION* to, UINT x,
                                      UINT y, UINT z, const D3D12_TEXTURE_COPY_LOCATION* from,
                                      const D3D12_BOX* box) {
    if (Capturing()) {
        Put(kCopy, self, Ptr(to ? to->pResource : nullptr), Ptr(from ? from->pResource : nullptr),
            CopySubresource(to) | (static_cast<uint64_t>(CopySubresource(from)) << 32), 1);
    }
    Original<void(STDMETHODCALLTYPE*)(List*, const D3D12_TEXTURE_COPY_LOCATION*, UINT, UINT, UINT,
                                      const D3D12_TEXTURE_COPY_LOCATION*, const D3D12_BOX*)>(
        self, kSlotCopyRegion)(self, to, x, y, z, from, box);
}

void STDMETHODCALLTYPE HookCopyResource(List* self, ID3D12Resource* to, ID3D12Resource* from) {
    if (Capturing()) Put(kCopy, self, Ptr(to), Ptr(from), ~0ull, 0);
    Original<void(STDMETHODCALLTYPE*)(List*, ID3D12Resource*, ID3D12Resource*)>(
        self, kSlotCopyResource)(self, to, from);
}

// The graphics root arguments: recorded, and handed to the slice probe (both read only).
void STDMETHODCALLTYPE HookRootSig(List* self, ID3D12RootSignature* root) {
    if (Capturing()) Put(kRootSignature, self, Ptr(root));
    sliceprobe::OnRootSignature(self, root);
    Original<void(STDMETHODCALLTYPE*)(List*, ID3D12RootSignature*)>(self, kSlotRootSig)(self, root);
}

void STDMETHODCALLTYPE HookRootTable(List* self, UINT param, D3D12_GPU_DESCRIPTOR_HANDLE base) {
    if (Capturing()) Put(kRootArg, self, kArgTable, param, base.ptr);
    sliceprobe::OnRootArgument(self, sliceprobe::kRootTable, param, base.ptr);
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, D3D12_GPU_DESCRIPTOR_HANDLE)>(
        self, kSlotRootTable)(self, param, base);
}

void STDMETHODCALLTYPE HookRoot32(List* self, UINT param, UINT value, UINT at) {
    if (Capturing()) Put(kRootArg, self, kArgConstant, param, value, at);
    sliceprobe::OnRootArgument(self, sliceprobe::kRootConstant, param, value);
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, UINT, UINT)>(self, kSlotRoot32)(self, param,
                                                                                   value, at);
}

void STDMETHODCALLTYPE HookRoot32s(List* self, UINT param, UINT count, const void* data, UINT at) {
    if (Capturing()) {
        uint64_t first = 0;
        if (data && count) std::memcpy(&first, data, count >= 2 ? 8 : 4);
        Put(kRootArg, self, kArgConstants, param, at, count, first);
    }
    sliceprobe::OnRootArgument(self, sliceprobe::kRootConstants, param, count);
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, UINT, const void*, UINT)>(self, kSlotRoot32s)(
        self, param, count, data, at);
}

void STDMETHODCALLTYPE HookRootCbv(List* self, UINT param, D3D12_GPU_VIRTUAL_ADDRESS va) {
    if (Capturing()) Put(kRootArg, self, kArgCbv, param, va);
    sliceprobe::OnRootArgument(self, sliceprobe::kRootCbv, param, va);
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, D3D12_GPU_VIRTUAL_ADDRESS)>(self, kSlotRootCbv)(
        self, param, va);
}

void STDMETHODCALLTYPE HookRootSrv(List* self, UINT param, D3D12_GPU_VIRTUAL_ADDRESS va) {
    if (Capturing()) Put(kRootArg, self, kArgSrv, param, va);
    sliceprobe::OnRootArgument(self, sliceprobe::kRootSrv, param, va);
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, D3D12_GPU_VIRTUAL_ADDRESS)>(self, kSlotRootSrv)(
        self, param, va);
}

void STDMETHODCALLTYPE HookRootUav(List* self, UINT param, D3D12_GPU_VIRTUAL_ADDRESS va) {
    if (Capturing()) Put(kRootArg, self, kArgUav, param, va);
    sliceprobe::OnRootArgument(self, sliceprobe::kRootUav, param, va);
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, D3D12_GPU_VIRTUAL_ADDRESS)>(self, kSlotRootUav)(
        self, param, va);
}

void* const kDetours[kSlotCount] = {
    reinterpret_cast<void*>(&HookClose),       reinterpret_cast<void*>(&HookReset),
    reinterpret_cast<void*>(&HookDraw),        reinterpret_cast<void*>(&HookDrawIndexed),
    reinterpret_cast<void*>(&HookPipeline),    reinterpret_cast<void*>(&HookBundle),
    reinterpret_cast<void*>(&HookIndexBuffer), reinterpret_cast<void*>(&HookTargets),
    reinterpret_cast<void*>(&HookClearDepth),  reinterpret_cast<void*>(&HookViewports),
    reinterpret_cast<void*>(&HookMarker),      reinterpret_cast<void*>(&HookBeginEvent),
    reinterpret_cast<void*>(&HookEndEvent),    reinterpret_cast<void*>(&HookIndirect),
    reinterpret_cast<void*>(&HookBarrier),     reinterpret_cast<void*>(&HookDiscard),
    reinterpret_cast<void*>(&HookCopyRegion),  reinterpret_cast<void*>(&HookCopyResource),
    reinterpret_cast<void*>(&HookBarrier7),
    reinterpret_cast<void*>(&HookRootSig),     reinterpret_cast<void*>(&HookRootTable),
    reinterpret_cast<void*>(&HookRoot32),      reinterpret_cast<void*>(&HookRoot32s),
    reinterpret_cast<void*>(&HookRootCbv),     reinterpret_cast<void*>(&HookRootSrv),
    reinterpret_cast<void*>(&HookRootUav),
};

bool Seen(void** vtable) {
    const uint32_t n = g_seenCount.load(std::memory_order_acquire);
    for (uint32_t i = 0; i < n && i < kMaxSeen; ++i) {
        if (g_seen[i].load(std::memory_order_relaxed) == vtable) {
            return true;
        }
    }
    return n >= kMaxSeen;  // full: stop asking
}

// Caller holds g_installMutex.
void MarkSeen(void** vtable) {
    const uint32_t n = g_seenCount.load(std::memory_order_relaxed);
    if (n < kMaxSeen) {
        g_seen[n].store(vtable, std::memory_order_relaxed);
    }
    g_seenCount.store(n + 1 > kMaxSeen ? kMaxSeen : n + 1, std::memory_order_release);
}

// ---------------------------------------------------------------- worker

FILETIME g_lastWrite{};
bool g_fileThere = false;

bool SwitchTime(FILETIME* time) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW((g_dir + L"draw_trace.txt").c_str(), GetFileExInfoStandard, &data)) {
        return false;
    }
    *time = data.ftLastWriteTime;
    return true;
}

void Arm() {
    if (!g_pool) {
        g_pool = static_cast<Record*>(VirtualAlloc(nullptr, sizeof(Record) * kChunkRecords * kChunks,
                                                   MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        if (!g_pool) {
            Log("draw trace: cannot allocate the record pool (err=%lu)", GetLastError());
            return;
        }
    }
    for (auto& used : g_chunkUsed) {
        used.store(0, std::memory_order_relaxed);
    }
    g_nextChunk.store(0, std::memory_order_relaxed);
    g_seq.store(0, std::memory_order_relaxed);
    g_dropped.store(0, std::memory_order_relaxed);
    g_presentsInCapture.store(0, std::memory_order_relaxed);
    g_generation.fetch_add(1, std::memory_order_relaxed);
    g_armTick.store(GetTickCount64(), std::memory_order_relaxed);
    g_state.store(kArmed, std::memory_order_release);
    Log("draw trace: armed, recording the next %u frames", kFrames);
}

void WaitInflight() {
    for (int i = 0; i < 1000 && g_inflight.load(std::memory_order_seq_cst) != 0; ++i) {
        Sleep(1);
    }
}

std::wstring NextPath(int* number) {
    for (int n = 1; n < 10000; ++n) {
        std::wstring path = g_dir + L"draw_trace_" + std::to_wstring(n) + L".log";
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
            *number = n;
            return path;
        }
    }
    *number = 0;
    return g_dir + L"draw_trace_0.log";
}

void Flush(bool timedOut) {
    std::vector<Record> records;
    const uint32_t chunks = std::min(g_nextChunk.load(std::memory_order_relaxed), kChunks);
    size_t total = 0;
    for (uint32_t c = 0; c < chunks; ++c) {
        total += g_chunkUsed[c].load(std::memory_order_acquire);
    }
    records.reserve(total);
    for (uint32_t c = 0; c < chunks; ++c) {
        const uint32_t used = g_chunkUsed[c].load(std::memory_order_acquire);
        const Record* base = g_pool + static_cast<size_t>(c) * kChunkRecords;
        records.insert(records.end(), base, base + used);
    }
    std::sort(records.begin(), records.end(),
              [](const Record& a, const Record& b) { return a.seq < b.seq; });

    int number = 0;
    const std::wstring path = NextPath(&number);
    FILE* file = _wfopen(path.c_str(), L"wb");
    if (!file) {
        Log("draw trace: cannot write %ls", path.c_str());
        return;
    }
    std::setvbuf(file, nullptr, _IOFBF, 1 << 20);
    const unsigned long long dropped = g_dropped.load(std::memory_order_relaxed);
    std::fprintf(file,
                 "# draw trace %d: %u frames, %zu records, %llu dropped (pool full), %u chunks, %s\n"
                 "# list vtables hooked=%u, views seen rtv=%llu dsv=%llu (table full %llu), "
                 "rtv increment=%u\n"
                 "# read-only: every call went to the original unchanged. Head counts LOD1536:",
                 number, kFrames, records.size(), dropped, chunks,
                 timedOut ? "TIMED OUT (presents stopped)" : "complete",
                 g_listCount.load(std::memory_order_relaxed),
                 static_cast<unsigned long long>(g_rtvViews.load(std::memory_order_relaxed)),
                 static_cast<unsigned long long>(g_dsvViews.load(std::memory_order_relaxed)),
                 static_cast<unsigned long long>(g_viewTableFull.load(std::memory_order_relaxed)),
                 g_rtvIncrement.load(std::memory_order_relaxed));
    for (const uint32_t c : kHeadCounts1536) std::fprintf(file, " %u", c);
    std::fprintf(file, "; LOD2310:");
    for (const uint32_t c : kHeadCounts2310) std::fprintf(file, " %u", c);
    std::fprintf(file, "\n\n## command signatures created\n");
    {
        std::lock_guard lock(g_signatureMutex);
        if (g_signatures.empty()) std::fprintf(file, "none\n");
        for (const Signature& s : g_signatures) {
            std::fprintf(file, "sig 0x%llX stride=%u args=%u:", static_cast<unsigned long long>(s.pointer),
                         s.stride, s.count);
            for (uint32_t i = 0; i < s.count && i < 8; ++i) {
                std::fprintf(file, " %s", ArgumentName(s.types[i]));
            }
            std::fprintf(file, "\n");
        }
    }
    std::fprintf(file, "\n");
    const std::string slices = sliceprobe::TraceHeader();
    std::fwrite(slices.data(), 1, slices.size(), file);
    const std::string summary = Summarize(records);
    std::fwrite(summary.data(), 1, summary.size(), file);
    std::fprintf(file, "\n## trace (seq, thread, list, call)\n");
    for (const Record& r : records) {
        const std::string line = FormatRecord(r);
        std::fwrite(line.data(), 1, line.size(), file);
        std::fputc('\n', file);
    }
    std::fclose(file);
    Log("draw trace: wrote %ls (%zu records, %llu dropped%s)", path.c_str(), records.size(), dropped,
        timedOut ? ", timed out" : "");
}

void Worker() {
    g_fileThere = SwitchTime(&g_lastWrite);
    uint32_t tick = 0;
    while (g_running.load(std::memory_order_relaxed)) {
        Sleep(100);
        const int state = g_state.load(std::memory_order_acquire);
        if (state == kDone) {
            WaitInflight();
            Flush(false);
            g_state.store(kIdle, std::memory_order_release);
            continue;
        }
        const uint64_t age = GetTickCount64() - g_armTick.load(std::memory_order_relaxed);
        if (state == kArmed && age > kTimeoutMs) {
            int expected = kArmed;
            if (g_state.compare_exchange_strong(expected, kIdle)) {
                Log("draw trace: no present in %llu ms, nothing recorded",
                    static_cast<unsigned long long>(kTimeoutMs));
            }
            continue;
        }
        if (state == kCapturing && age > kTimeoutMs) {
            int expected = kCapturing;
            if (g_state.compare_exchange_strong(expected, kDone)) {
                g_capturing.store(false, std::memory_order_seq_cst);
                WaitInflight();
                Flush(true);
                g_state.store(kIdle, std::memory_order_release);
            }
            continue;
        }
        if (++tick % 3 != 0 || state != kIdle) {
            continue;
        }
        // The switch was saved again, or put back: record the next frames.
        FILETIME now{};
        const bool there = SwitchTime(&now);
        const bool changed = there && (!g_fileThere || CompareFileTime(&now, &g_lastWrite) != 0);
        g_fileThere = there;
        if (there) {
            g_lastWrite = now;
        }
        if (changed) {
            Arm();
        }
    }
}

}  // namespace

// ---------------------------------------------------------------- public

void Init(const std::wstring& dir) {
    g_dir = dir;
    const bool file = switches::SwitchOn(g_dir, L"draw_trace.txt");
    // slice.txt's probe (SliceProbe.h) reads the same calls: the hooks go in for it too, and a
    // draw_trace.txt put in the game folder later still records a trace.
    g_enabled = file || sliceprobe::Wanted();
    if (!g_enabled) {
        return;
    }
    if (file) {
        Log("draw trace: draw_trace.txt is there: command-list hooks will be installed (read-only); "
            "save the file again in game to record %u frames to draw_trace_<n>.log",
            kFrames);
    } else {
        Log("draw trace: command-list hooks will be installed for slice.txt's probe (read-only); "
            "put draw_trace.txt in the game folder to record %u frames to draw_trace_<n>.log",
            kFrames);
    }
    g_running.store(true, std::memory_order_relaxed);
    g_worker = std::thread(Worker);
}

bool Enabled() {
    return g_enabled;
}

void Stop() {
    if (!g_running.exchange(false)) {
        return;
    }
    if (g_worker.joinable()) {
        g_worker.join();
    }
}

void HookDevice(ID3D12Device* device) {
    if (!g_enabled || !device) {
        return;
    }
    static bool patched = false;
    if (patched) {
        return;
    }
    patched = true;
    g_rtvIncrement.store(device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV),
                         std::memory_order_relaxed);
    void** vtable = *reinterpret_cast<void***>(device);
    if (g_rtvPatch.Install(vtable, 20, reinterpret_cast<void*>(&HookCreateRtv))) {
        g_createRtv = reinterpret_cast<PFN_CreateRtv>(g_rtvPatch.original());
    }
    if (g_dsvPatch.Install(vtable, 21, reinterpret_cast<void*>(&HookCreateDsv))) {
        g_createDsv = reinterpret_cast<PFN_CreateDsv>(g_dsvPatch.original());
    }
    if (g_signaturePatch.Install(vtable, 41, reinterpret_cast<void*>(&HookCreateSignature))) {
        g_createSignature = reinterpret_cast<PFN_CreateSignature>(g_signaturePatch.original());
    }
    Log("draw trace: device hooks rtv=%d dsv=%d signature=%d", g_rtvPatch.installed() ? 1 : 0,
        g_dsvPatch.installed() ? 1 : 0, g_signaturePatch.installed() ? 1 : 0);
}

void HookList(IUnknown* object) {
    if (!g_enabled || !object) {
        return;
    }
    void** raw = *reinterpret_cast<void***>(object);
    if (Seen(raw)) {
        return;
    }
    std::lock_guard lock(g_installMutex);
    if (Seen(raw)) {
        return;
    }
    MarkSeen(raw);
    ID3D12GraphicsCommandList* list = nullptr;
    if (FAILED(object->QueryInterface(IID_PPV_ARGS(&list))) || !list) {
        Log("draw trace: vtable %p is not a graphics command list", static_cast<void*>(raw));
        return;
    }
    void** vtable = *reinterpret_cast<void***>(list);
    const uint32_t n = g_listCount.load(std::memory_order_relaxed);
    bool known = false;
    for (uint32_t i = 0; i < n; ++i) {
        known = known || g_lists[i].vtable.load(std::memory_order_relaxed) == vtable;
    }
    if (vtable != raw && !Seen(vtable)) {
        MarkSeen(vtable);
    }
    if (known) {
        list->Release();
        return;
    }
    if (n >= kMaxVtables) {
        Log("draw trace: more than %u command list vtables; %p not hooked", kMaxVtables,
            static_cast<void*>(vtable));
        list->Release();
        return;
    }
    // Barrier (slot 80) only where the list is an ID3D12GraphicsCommandList7 of this same
    // vtable: on an older runtime the slot is past the vtable's end.
    bool list7 = false;
    ID3D12GraphicsCommandList7* seven = nullptr;
    if (SUCCEEDED(list->QueryInterface(IID_PPV_ARGS(&seven))) && seven) {
        list7 = *reinterpret_cast<void***>(seven) == vtable;
        seven->Release();
    }
    // Originals first, published before any slot points at a hook, so a hook always
    // finds its own vtable's original.
    ListHooks& entry = g_lists[n];
    for (int s = 0; s < kSlotCount; ++s) {
        if (s == kSlotBarrier7 && !list7) continue;
        entry.original[s].store(vtable[kSlotIndex[s]], std::memory_order_relaxed);
    }
    entry.vtable.store(vtable, std::memory_order_relaxed);
    g_listCount.store(n + 1, std::memory_order_release);
    int hooked = 0;
    for (int s = 0; s < kSlotCount; ++s) {
        if (s == kSlotBarrier7 && !list7) continue;
        if (entry.patch[s].Install(vtable, kSlotIndex[s], kDetours[s])) {
            entry.original[s].store(entry.patch[s].original(), std::memory_order_relaxed);
            ++hooked;
        }
    }
    Log("draw trace: command list vtable %p hooked (%d of %d slots, list7 barrier %s, vtables=%u)",
        static_cast<void*>(vtable), hooked, static_cast<int>(kSlotCount), list7 ? "yes" : "no",
        n + 1);
    list->Release();
}

void OnExecute(ID3D12CommandQueue* queue, UINT count, ID3D12CommandList* const* lists) {
    if (!g_enabled || !lists) {
        return;
    }
    for (UINT i = 0; i < count; ++i) {
        if (lists[i] && !Seen(*reinterpret_cast<void***>(lists[i]))) {
            HookList(lists[i]);
        }
    }
    if (!Capturing()) {
        return;
    }
    const D3D12_COMMAND_QUEUE_DESC desc = queue->GetDesc();
    Put(kExecute, queue, count, static_cast<uint32_t>(desc.Type));
    for (UINT i = 0; i < count; ++i) {
        Put(kExecuteList, lists[i], Ptr(queue), i);
    }
}

void Note(uint64_t what, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4) {
    if (!g_enabled || !g_capturing.load(std::memory_order_relaxed)) return;
    Put(kNote, nullptr, what, a1, a2, a3, a4);
}

void OnPresent() {
    if (!g_enabled) {
        return;
    }
    const int state = g_state.load(std::memory_order_acquire);
    if (state == kArmed) {
        int expected = kArmed;
        if (g_state.compare_exchange_strong(expected, kCapturing)) {
            g_capturing.store(true, std::memory_order_seq_cst);
            Put(kPresent, nullptr, 0);
        }
        return;
    }
    if (state != kCapturing) {
        return;
    }
    const uint32_t presents = g_presentsInCapture.fetch_add(1, std::memory_order_relaxed) + 1;
    Put(kPresent, nullptr, presents);
    if (presents >= kFrames) {
        g_capturing.store(false, std::memory_order_seq_cst);
        int expected = kCapturing;
        g_state.compare_exchange_strong(expected, kDone);
    }
}

}  // namespace tsv::drawtrace
