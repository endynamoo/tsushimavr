#include "render/HudSplit.h"

#include <windows.h>
#include <wrl/client.h>

#include <atomic>
#include <mutex>

#include "common/Log.h"
#include "platform/Probe.h"
#include "platform/VTable.h"
#include "render/HudSplitRules.h"

namespace tsv::hudsplit {
namespace {

using Microsoft::WRL::ComPtr;
using List = ID3D12GraphicsCommandList;

bool g_enabled = false;
bool g_worldWithoutUi = true;  // no_clean_world.txt turns it off
std::atomic<uint32_t> g_cleanImages{0};
// Set when a copy faulted (Guarded): the split stays off for the session.
std::atomic<bool> g_broken{false};

// ---------------------------------------------------------------- views

// Render-target and depth-stencil views by CPU handle, written when the game makes a view and
// read when it binds one. The game makes depth views all the time (946,147 since start in the
// trace of 2026-12-03, handles reused), so a reused handle overwrites its slot. Open
// addressing, never deleted, as the draw trace's.
constexpr uint32_t kViewSlots = 1u << 16;
constexpr uint32_t kViewProbe = 64;
struct ViewSlot {
    std::atomic<uint64_t> key{0};
    std::atomic<uint64_t> resource{0};
};
ViewSlot g_views[kViewSlots];

uint32_t ViewHash(uint64_t handle) {
    return static_cast<uint32_t>((handle * 0x9E3779B97F4A7C15ull) >> 48) & (kViewSlots - 1);
}

void NoteView(uint64_t handle, ID3D12Resource* resource) {
    if (!handle) return;
    uint32_t at = ViewHash(handle);
    for (uint32_t i = 0; i < kViewProbe; ++i, at = (at + 1) & (kViewSlots - 1)) {
        ViewSlot& slot = g_views[at];
        uint64_t key = slot.key.load(std::memory_order_acquire);
        if (key == 0) {
            uint64_t expected = 0;
            key = slot.key.compare_exchange_strong(expected, handle, std::memory_order_acq_rel)
                      ? handle
                      : expected;
        }
        if (key == handle) {
            slot.resource.store(reinterpret_cast<uint64_t>(resource), std::memory_order_release);
            return;
        }
    }
}

ID3D12Resource* FindView(uint64_t handle) {
    if (!handle) return nullptr;
    uint32_t at = ViewHash(handle);
    for (uint32_t i = 0; i < kViewProbe; ++i, at = (at + 1) & (kViewSlots - 1)) {
        const ViewSlot& slot = g_views[at];
        const uint64_t key = slot.key.load(std::memory_order_acquire);
        if (key == 0) return nullptr;
        if (key == handle) {
            return reinterpret_cast<ID3D12Resource*>(slot.resource.load(std::memory_order_acquire));
        }
    }
    return nullptr;
}

// ---------------------------------------------------------------- what is known

/// The backbuffers the game presents (FrameCapture.cpp tells), and their size. The UI pass
// draws into a target of that size which is not one of them (bout 128, HudSplitRules.h).
constexpr int kBackbuffers = 4;
std::atomic<uintptr_t> g_backbuffers[kBackbuffers] = {};
std::atomic<int> g_nextBackbuffer{0};
std::atomic<uint64_t> g_backbufferWidth{0};
std::atomic<uint32_t> g_backbufferHeight{0};

bool IsBackbuffer(uintptr_t resource) {
    if (!resource) return false;
    for (const auto& b : g_backbuffers) {
        if (b.load(std::memory_order_relaxed) == resource) return true;
    }
    return false;
}

// The UI pass's depth buffer, once a clear has shown it, and its target, once a bind has.
std::atomic<uintptr_t> g_uiDepth{0};
std::atomic<uintptr_t> g_uiTarget{0};

// Counts for the log line.
std::atomic<uint32_t> g_clears{0};
std::atomic<uint32_t> g_uiBinds{0};
std::atomic<uint32_t> g_copies{0};
std::atomic<uint32_t> g_afterByBarrier{0};
std::atomic<uint32_t> g_afterByClose{0};
std::atomic<uint32_t> g_failures{0};

// The copies, a ring: the target before the UI pass and after it.
std::mutex g_ringMutex;
Entry g_ring[kRing];
ComPtr<ID3D12Resource> g_ringBefore[kRing];
ComPtr<ID3D12Resource> g_ringAfter[kRing];
uint64_t g_ringNumber = 0;
uintptr_t g_ringDevice = 0;  // the device the ring's textures are on (only compared)

// The lists waiting for their "after" copy (HudSplitRules.h Pending). g_waiting lets the
// barrier hook, called very often, skip the lock while none waits.
std::mutex g_pendingMutex;
Pending g_pending[kPending];
std::atomic<int> g_waiting{0};

void CountWaiting() {  // under g_pendingMutex
    int n = 0;
    for (const Pending& p : g_pending) n += p.list ? 1 : 0;
    g_waiting.store(n, std::memory_order_release);
}

// The command list being recorded on this thread, and whether its next draw starts the UI
// pass. The binding and the draws that follow it are recorded by one thread (the trace: the
// list moves between threads, but each bind and its draws stay together), so this needs no
// lock.
struct Recording {
    List* list = nullptr;
    ID3D12Resource* target = nullptr;  // the UI pass's target to copy before the next draw
};
thread_local Recording t_recording[4];
thread_local int t_nextRecording = 0;
// Set while the mod records its own commands into a game list (its barriers pass the hooks).
thread_local bool t_inside = false;

Recording& RecordingOf(List* list) {
    for (Recording& r : t_recording) {
        if (r.list == list) return r;
    }
    Recording& r = t_recording[t_nextRecording];
    t_nextRecording = (t_nextRecording + 1) % 4;
    r = Recording{list, nullptr};
    return r;
}

D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* resource, D3D12_RESOURCE_STATES before,
                                  D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = resource;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore = before;
    barrier.Transition.StateAfter = after;
    return barrier;
}

// A texture of the mod's own like `source`, in COMMON; a new one when the size or format
// changed (the old one may still be read by a copy in flight, so it is kept, not released).
bool Ensure(ID3D12Device* device, ComPtr<ID3D12Resource>& texture,
            const D3D12_RESOURCE_DESC& source, int at, const char* which) {
    if (texture) {
        const D3D12_RESOURCE_DESC have = texture->GetDesc();
        if (have.Width == source.Width && have.Height == source.Height &&
            have.Format == source.Format) {
            return true;
        }
        texture.Detach();
    }
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = source.Width;
    desc.Height = source.Height;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = source.Format;
    desc.SampleDesc = {1, 0};
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    const HRESULT hr = device->CreateCommittedResource(
        &heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COMMON, nullptr,
        IID_PPV_ARGS(&texture));
    if (FAILED(hr)) {
        texture.Reset();
        if (g_failures.fetch_add(1, std::memory_order_relaxed) < 3) {
            Log("hud split: texture creation failed (0x%08X)", static_cast<unsigned>(hr));
        }
        return false;
    }
    Log("hud split: %s texture %d made, %llux%u format %d", which, at,
        static_cast<unsigned long long>(source.Width), source.Height,
        static_cast<int>(source.Format));
    return true;
}

// The target, in `state`, into `texture` (in COMMON), and both back to where they were.
void CopyInto(List* list, ID3D12Resource* target, D3D12_RESOURCE_STATES state,
              ID3D12Resource* texture) {
    const UINT n = state == D3D12_RESOURCE_STATE_COPY_SOURCE ? 1 : 2;
    t_inside = true;
    const D3D12_RESOURCE_BARRIER before[2] = {
        Transition(texture, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_DEST),
        Transition(target, state, D3D12_RESOURCE_STATE_COPY_SOURCE)};
    list->ResourceBarrier(n, before);
    list->CopyResource(texture, target);
    const D3D12_RESOURCE_BARRIER after[2] = {
        Transition(texture, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COMMON),
        Transition(target, D3D12_RESOURCE_STATE_COPY_SOURCE, state)};
    list->ResourceBarrier(n, after);
    t_inside = false;
}

// The device the target was made on (the game makes two devices and drops the first: bout 130
// crashed on the first one's stale pointer), or null. The ring's textures belong to one
// device; a target of another one drops them (kept, not released: a copy may be in flight)
// and starts the ring again. Under g_ringMutex.
ComPtr<ID3D12Device> DeviceFor(ID3D12Resource* target) {
    ComPtr<ID3D12Device> device;
    if (!target || FAILED(target->GetDevice(IID_PPV_ARGS(&device))) || !device) return nullptr;
    if (!SameDevice(g_ringDevice, reinterpret_cast<uintptr_t>(device.Get()))) {
        if (g_ringDevice) {
            Log("hud split: the UI target is on another device now: the copies start again");
        }
        for (int i = 0; i < kRing; ++i) {
            g_ringBefore[i].Detach();
            g_ringAfter[i].Detach();
            g_ring[i] = Entry{};
        }
        g_ringDevice = reinterpret_cast<uintptr_t>(device.Get());
    }
    return device;
}

// Before the UI pass's first draw: its target, which is a render target there (the draw that
// follows needs it so), into the ring; the list then waits for the "after" copy.
void CopyBeforeUi(List* list, ID3D12Resource* target) {
    if (!MayCopy(list, target, g_broken.load(std::memory_order_acquire))) return;
    const uint64_t frame = probe::FrameIndex();
    const uintptr_t key = reinterpret_cast<uintptr_t>(target);
    Pending wait;
    {
        std::lock_guard lock(g_ringMutex);
        if (AlreadyCopied(g_ring, kRing, key, frame)) return;
        const ComPtr<ID3D12Device> device = DeviceFor(target);
        if (!device) return;
        const int at = static_cast<int>(g_ringNumber % kRing);
        if (!Ensure(device.Get(), g_ringBefore[at], target->GetDesc(), at, "before-UI")) return;
        CopyInto(list, target, D3D12_RESOURCE_STATE_RENDER_TARGET, g_ringBefore[at].Get());
        g_ring[at] = Entry{frame, key, ++g_ringNumber, false};
        wait = Pending{reinterpret_cast<uintptr_t>(list), key, at, g_ring[at].number};
    }
    g_copies.fetch_add(1, std::memory_order_relaxed);
    std::lock_guard lock(g_pendingMutex);
    Wait(g_pending, kPending, wait);
    CountWaiting();
}

// At the end of the UI pass (a barrier on its target, or the list's Close): the target, in
// `state`, into the ring next to its "before" copy; the pair is then complete.
void CopyAfterUi(List* list, const Pending& wait, D3D12_RESOURCE_STATES state) {
    ID3D12Resource* target = reinterpret_cast<ID3D12Resource*>(wait.target);
    if (!MayCopy(list, target, g_broken.load(std::memory_order_acquire))) return;
    std::lock_guard lock(g_ringMutex);
    if (wait.at < 0 || wait.at >= kRing || g_ring[wait.at].number != wait.number) return;
    const ComPtr<ID3D12Device> device = DeviceFor(target);
    if (!device || !g_ringBefore[wait.at]) return;
    if (!Ensure(device.Get(), g_ringAfter[wait.at], target->GetDesc(), wait.at, "after-UI")) {
        return;
    }
    CopyInto(list, target, state, g_ringAfter[wait.at].Get());
    Finish(g_ring, kRing, wait.at, wait.number, probe::FrameIndex());
}

// The copies run under a structured-exception guard: anything that faults in them turns the
// split off for the rest of the session (the HUD then uses the key) instead of taking the game
// down. No lock is touched again after that (one may be held by the faulted call).
struct BeforeCall {
    List* list;
    ID3D12Resource* target;
};
struct AfterCall {
    List* list;
    const Pending* wait;
    D3D12_RESOURCE_STATES state;
};

void RunBefore(void* context) {
    const BeforeCall* call = static_cast<const BeforeCall*>(context);
    CopyBeforeUi(call->list, call->target);
}

void RunAfter(void* context) {
    const AfterCall* call = static_cast<const AfterCall*>(context);
    CopyAfterUi(call->list, *call->wait, call->state);
}

void TurnOff(DWORD code) {
    if (!g_broken.exchange(true, std::memory_order_acq_rel)) {
        Log("hud split: a fault (0x%08X) in its copies: the split is off for this session, "
            "the HUD uses the key",
            static_cast<unsigned>(code));
    }
}

void Guarded(void (*run)(void*), void* context) {
    DWORD code = 0;
    __try {
        run(context);
    } __except (code = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
        t_inside = false;
        TurnOff(code);
    }
}

void GuardedBefore(List* list, ID3D12Resource* target) {
    if (g_broken.load(std::memory_order_acquire)) return;
    BeforeCall call{list, target};
    Guarded(&RunBefore, &call);
}

void GuardedAfter(List* list, const Pending& wait, D3D12_RESOURCE_STATES state) {
    if (g_broken.load(std::memory_order_acquire)) return;
    AfterCall call{list, &wait, state};
    Guarded(&RunAfter, &call);
}

// A resource's description, or false if reading it faults (a view whose resource is gone).
bool SafeDesc(ID3D12Resource* resource, D3D12_RESOURCE_DESC* out) {
    if (!resource || !out) return false;
    __try {
        *out = resource->GetDesc();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Takes this list's wait (for `target`, or any with 0), if it has one.
bool TakeWait(List* list, uintptr_t target, Pending* out) {
    if (g_broken.load(std::memory_order_acquire) || g_waiting.load(std::memory_order_acquire) == 0) {
        return false;
    }
    std::lock_guard lock(g_pendingMutex);
    const bool had = Take(g_pending, kPending, reinterpret_cast<uintptr_t>(list), target, out);
    if (had) CountWaiting();
    return had;
}

// ---------------------------------------------------------------- hooks

using PFN_CreateRtv = void(STDMETHODCALLTYPE*)(ID3D12Device*, ID3D12Resource*,
                                               const D3D12_RENDER_TARGET_VIEW_DESC*,
                                               D3D12_CPU_DESCRIPTOR_HANDLE);
using PFN_CreateDsv = void(STDMETHODCALLTYPE*)(ID3D12Device*, ID3D12Resource*,
                                               const D3D12_DEPTH_STENCIL_VIEW_DESC*,
                                               D3D12_CPU_DESCRIPTOR_HANDLE);
VTablePatch g_rtvPatch;  // ID3D12Device::CreateRenderTargetView (20)
VTablePatch g_dsvPatch;  // ID3D12Device::CreateDepthStencilView (21)
PFN_CreateRtv g_createRtv = nullptr;
PFN_CreateDsv g_createDsv = nullptr;

void STDMETHODCALLTYPE HookCreateRtv(ID3D12Device* self, ID3D12Resource* resource,
                                     const D3D12_RENDER_TARGET_VIEW_DESC* desc,
                                     D3D12_CPU_DESCRIPTOR_HANDLE handle) {
    g_createRtv(self, resource, desc, handle);
    NoteView(handle.ptr, resource);
}

void STDMETHODCALLTYPE HookCreateDsv(ID3D12Device* self, ID3D12Resource* resource,
                                     const D3D12_DEPTH_STENCIL_VIEW_DESC* desc,
                                     D3D12_CPU_DESCRIPTOR_HANDLE handle) {
    g_createDsv(self, resource, desc, handle);
    NoteView(handle.ptr, resource);
}

enum Slot : int {
    kReset,
    kDraw,
    kDrawIndexed,
    kTargets,
    kClearDepth,
    kIndirect,
    kClose,
    kBarrier,
    kSlotCount
};
// ID3D12GraphicsCommandList vtable indices of the slots above.
constexpr size_t kSlotIndex[kSlotCount] = {10, 12, 13, 46, 47, 59, 9, 26};

struct ListHooks {
    std::atomic<void**> vtable{nullptr};
    std::atomic<void*> original[kSlotCount] = {};
    VTablePatch patch[kSlotCount];
};
constexpr uint32_t kMaxVtables = 8;
ListHooks g_lists[kMaxVtables];
std::atomic<uint32_t> g_listCount{0};
std::mutex g_installMutex;  // installing only, never in a hook's call path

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

void BeforeDraw(List* self) {
    Recording& r = RecordingOf(self);
    if (r.target) {
        ID3D12Resource* target = r.target;
        r.target = nullptr;
        GuardedBefore(self, target);
    }
}

HRESULT STDMETHODCALLTYPE HookReset(List* self, ID3D12CommandAllocator* allocator,
                                    ID3D12PipelineState* pso) {
    RecordingOf(self).target = nullptr;
    TakeWait(self, 0, nullptr);  // reset without its Close: that pair stays unfinished
    return Original<HRESULT(STDMETHODCALLTYPE*)(List*, ID3D12CommandAllocator*,
                                                ID3D12PipelineState*)>(self, kReset)(
        self, allocator, pso);
}

HRESULT STDMETHODCALLTYPE HookClose(List* self) {
    // The UI pass's list ends with its target still a render target (no barrier moved it).
    Pending wait;
    if (TakeWait(self, 0, &wait)) {
        GuardedAfter(self, wait, D3D12_RESOURCE_STATE_RENDER_TARGET);
        g_afterByClose.fetch_add(1, std::memory_order_relaxed);
    }
    return Original<HRESULT(STDMETHODCALLTYPE*)(List*)>(self, kClose)(self);
}

void STDMETHODCALLTYPE HookBarrier(List* self, UINT count,
                                   const D3D12_RESOURCE_BARRIER* barriers) {
    // A transition of the UI pass's target ends the pass: the copy goes before it, from the
    // state the barrier says the target is in.
    if (!t_inside && barriers && count && g_waiting.load(std::memory_order_acquire) != 0) {
        for (UINT i = 0; i < count; ++i) {
            const D3D12_RESOURCE_BARRIER& b = barriers[i];
            if (b.Type != D3D12_RESOURCE_BARRIER_TYPE_TRANSITION || !b.Transition.pResource) {
                continue;
            }
            Pending wait;
            if (TakeWait(self, reinterpret_cast<uintptr_t>(b.Transition.pResource), &wait)) {
                // The end of a split barrier: the target is between states and may not be
                // copied. That frame has no pair (the HUD uses the key for it).
                if (!(b.Flags & D3D12_RESOURCE_BARRIER_FLAG_END_ONLY)) {
                    GuardedAfter(self, wait, b.Transition.StateBefore);
                    g_afterByBarrier.fetch_add(1, std::memory_order_relaxed);
                }
                break;
            }
        }
    }
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, const D3D12_RESOURCE_BARRIER*)>(
        self, kBarrier)(self, count, barriers);
}

void STDMETHODCALLTYPE HookDraw(List* self, UINT vertices, UINT instances, UINT firstVertex,
                                UINT firstInstance) {
    BeforeDraw(self);
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, UINT, UINT, UINT)>(self, kDraw)(
        self, vertices, instances, firstVertex, firstInstance);
}

void STDMETHODCALLTYPE HookDrawIndexed(List* self, UINT indices, UINT instances, UINT firstIndex,
                                       INT baseVertex, UINT firstInstance) {
    BeforeDraw(self);
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, UINT, UINT, INT, UINT)>(self, kDrawIndexed)(
        self, indices, instances, firstIndex, baseVertex, firstInstance);
}

void STDMETHODCALLTYPE HookIndirect(List* self, ID3D12CommandSignature* signature, UINT maxCount,
                                    ID3D12Resource* arguments, UINT64 argumentOffset,
                                    ID3D12Resource* countBuffer, UINT64 countOffset) {
    BeforeDraw(self);
    Original<void(STDMETHODCALLTYPE*)(List*, ID3D12CommandSignature*, UINT, ID3D12Resource*, UINT64,
                                      ID3D12Resource*, UINT64)>(self, kIndirect)(
        self, signature, maxCount, arguments, argumentOffset, countBuffer, countOffset);
}

void STDMETHODCALLTYPE HookTargets(List* self, UINT count, const D3D12_CPU_DESCRIPTOR_HANDLE* rtvs,
                                   BOOL single, const D3D12_CPU_DESCRIPTOR_HANDLE* dsv) {
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, const D3D12_CPU_DESCRIPTOR_HANDLE*, BOOL,
                                      const D3D12_CPU_DESCRIPTOR_HANDLE*)>(self, kTargets)(
        self, count, rtvs, single, dsv);
    Recording& r = RecordingOf(self);
    r.target = nullptr;
    if (!count || !rtvs || !dsv || g_broken.load(std::memory_order_acquire)) return;
    // The cheap test first: the depth must be the UI pass's.
    const uintptr_t uiDepth = g_uiDepth.load(std::memory_order_relaxed);
    if (!uiDepth) return;
    ID3D12Resource* depth = FindView(dsv->ptr);
    if (reinterpret_cast<uintptr_t>(depth) != uiDepth) return;
    ID3D12Resource* first = FindView(rtvs[0].ptr);
    D3D12_RESOURCE_DESC desc{};
    if (!SafeDesc(first, &desc)) return;
    const Size target{desc.Width, desc.Height, static_cast<uint32_t>(desc.Format),
                      desc.SampleDesc.Count};
    const Size backbuffer{g_backbufferWidth.load(std::memory_order_relaxed),
                          g_backbufferHeight.load(std::memory_order_relaxed), 0, 1};
    if (!UiPassBind(target, backbuffer, reinterpret_cast<uintptr_t>(depth), uiDepth)) return;
    g_uiBinds.fetch_add(1, std::memory_order_relaxed);
    r.target = first;
    const uintptr_t key = reinterpret_cast<uintptr_t>(first);
    if (g_uiTarget.exchange(key, std::memory_order_relaxed) != key) {
        Log("hud split: the UI pass draws into %p (%llux%u format %d, %s)",
            static_cast<void*>(first), static_cast<unsigned long long>(desc.Width), desc.Height,
            static_cast<int>(desc.Format),
            IsBackbuffer(key) ? "a backbuffer" : "the game's own target, not a backbuffer");
    }
}

void STDMETHODCALLTYPE HookClearDepth(List* self, D3D12_CPU_DESCRIPTOR_HANDLE dsv,
                                      D3D12_CLEAR_FLAGS flags, FLOAT depth, UINT8 stencil,
                                      UINT rects, const D3D12_RECT* rectList) {
    Original<void(STDMETHODCALLTYPE*)(List*, D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_CLEAR_FLAGS, FLOAT,
                                      UINT8, UINT, const D3D12_RECT*)>(self, kClearDepth)(
        self, dsv, flags, depth, stencil, rects, rectList);
    if (flags != D3D12_CLEAR_FLAG_DEPTH) return;  // the cheap test first: most are not
    ID3D12Resource* resource = FindView(dsv.ptr);
    D3D12_RESOURCE_DESC desc{};
    if (!SafeDesc(resource, &desc)) return;
    Size depthSize{desc.Width, desc.Height, static_cast<uint32_t>(desc.Format),
                   desc.SampleDesc.Count};
    Size backbuffer{g_backbufferWidth.load(std::memory_order_relaxed),
                    g_backbufferHeight.load(std::memory_order_relaxed), 0, 1};
    if (UiDepthClear(static_cast<uint32_t>(flags), depthSize, backbuffer)) {
        g_clears.fetch_add(1, std::memory_order_relaxed);
        const uintptr_t was =
            g_uiDepth.exchange(reinterpret_cast<uintptr_t>(resource), std::memory_order_relaxed);
        if (was != reinterpret_cast<uintptr_t>(resource)) {
            Log("hud split: the UI pass's depth is %p (%llux%u, cleared depth only)",
                static_cast<void*>(resource), static_cast<unsigned long long>(desc.Width),
                desc.Height);
        }
    }
}

void* const kDetours[kSlotCount] = {
    reinterpret_cast<void*>(&HookReset),       reinterpret_cast<void*>(&HookDraw),
    reinterpret_cast<void*>(&HookDrawIndexed), reinterpret_cast<void*>(&HookTargets),
    reinterpret_cast<void*>(&HookClearDepth),  reinterpret_cast<void*>(&HookIndirect),
    reinterpret_cast<void*>(&HookClose),       reinterpret_cast<void*>(&HookBarrier),
};

}  // namespace

void Init(const std::wstring& dir) {
    const bool off = GetFileAttributesW((dir + L"no_hud_split.txt").c_str()) !=
                     INVALID_FILE_ATTRIBUTES;
    const bool noFloating = GetFileAttributesW((dir + L"no_floating_ui.txt").c_str()) !=
                            INVALID_FILE_ATTRIBUTES;
    g_enabled = !off && !noFloating;
    g_worldWithoutUi = GetFileAttributesW((dir + L"no_clean_world.txt").c_str()) ==
                       INVALID_FILE_ATTRIBUTES;
    Log("hud split: %s", g_enabled ? "ON: the HUD's quads show only what the game's UI pass "
                                     "draws (no_hud_split.txt turns it off)"
                        : off      ? "off (no_hud_split.txt): the HUD uses the key"
                                   : "off (no_floating_ui.txt)");
    if (g_enabled) {
        Log("hud split: the eyes get the world without the UI: %s",
            g_worldWithoutUi ? "ON (no_clean_world.txt turns it off)"
                             : "off (no_clean_world.txt): the eyes keep the UI");
    }
}

bool Enabled() { return g_enabled; }

bool WorldWithoutUi() { return g_enabled && g_worldWithoutUi; }

void NoteWorld(bool clean) {
    if (clean) g_cleanImages.fetch_add(1, std::memory_order_relaxed);
}

bool Working() { return g_enabled && !g_broken.load(std::memory_order_acquire); }

void HookDevice(ID3D12Device* device) {
    if (!g_enabled || !device) return;
    static bool patched = false;
    if (patched) return;
    patched = true;
    void** vtable = *reinterpret_cast<void***>(device);
    if (g_rtvPatch.Install(vtable, 20, reinterpret_cast<void*>(&HookCreateRtv))) {
        g_createRtv = reinterpret_cast<PFN_CreateRtv>(g_rtvPatch.original());
    }
    if (g_dsvPatch.Install(vtable, 21, reinterpret_cast<void*>(&HookCreateDsv))) {
        g_createDsv = reinterpret_cast<PFN_CreateDsv>(g_dsvPatch.original());
    }
    Log("hud split: device hooks rtv=%d dsv=%d", g_rtvPatch.installed() ? 1 : 0,
        g_dsvPatch.installed() ? 1 : 0);
}

void HookList(IUnknown* object) {
    if (!g_enabled || !object) return;
    ID3D12GraphicsCommandList* list = nullptr;
    if (FAILED(object->QueryInterface(IID_PPV_ARGS(&list))) || !list) return;
    void** vtable = *reinterpret_cast<void***>(list);
    std::lock_guard lock(g_installMutex);
    const uint32_t n = g_listCount.load(std::memory_order_relaxed);
    for (uint32_t i = 0; i < n; ++i) {
        if (g_lists[i].vtable.load(std::memory_order_relaxed) == vtable) {
            list->Release();
            return;
        }
    }
    if (n >= kMaxVtables) {
        list->Release();
        return;
    }
    // Originals first, published before any slot points at a hook, so a hook always finds
    // its own vtable's original.
    ListHooks& entry = g_lists[n];
    for (int s = 0; s < kSlotCount; ++s) {
        entry.original[s].store(vtable[kSlotIndex[s]], std::memory_order_relaxed);
    }
    entry.vtable.store(vtable, std::memory_order_relaxed);
    g_listCount.store(n + 1, std::memory_order_release);
    int hooked = 0;
    for (int s = 0; s < kSlotCount; ++s) {
        if (entry.patch[s].Install(vtable, kSlotIndex[s], kDetours[s])) {
            entry.original[s].store(entry.patch[s].original(), std::memory_order_relaxed);
            ++hooked;
        }
    }
    Log("hud split: command list vtable %p hooked (%d of %d)", static_cast<void*>(vtable),
        hooked, static_cast<int>(kSlotCount));
    list->Release();
}

void NoteBackbuffer(ID3D12Resource* backbuffer) {
    if (!g_enabled || !backbuffer) return;
    const uintptr_t key = reinterpret_cast<uintptr_t>(backbuffer);
    if (!IsBackbuffer(key)) {
        const int at = g_nextBackbuffer.fetch_add(1, std::memory_order_relaxed) % kBackbuffers;
        g_backbuffers[at].store(key, std::memory_order_relaxed);
        const D3D12_RESOURCE_DESC desc = backbuffer->GetDesc();
        g_backbufferWidth.store(desc.Width, std::memory_order_relaxed);
        g_backbufferHeight.store(desc.Height, std::memory_order_relaxed);
        Log("hud split: backbuffer %p (%llux%u format %d)", static_cast<void*>(backbuffer),
            static_cast<unsigned long long>(desc.Width), desc.Height,
            static_cast<int>(desc.Format));
    }
}

Pair Find(ID3D12Resource* backbuffer, uint64_t presentFrame) {
    if (!g_enabled || !backbuffer || g_broken.load(std::memory_order_acquire)) return {};
    ComPtr<ID3D12Device> device;
    if (FAILED(backbuffer->GetDevice(IID_PPV_ARGS(&device))) || !device) return {};
    std::lock_guard lock(g_ringMutex);
    // Copies on another device than the one presenting cannot be read there.
    if (!SameDevice(g_ringDevice, reinterpret_cast<uintptr_t>(device.Get()))) return {};
    const int at = Pick(g_ring, kRing, presentFrame);
    if (at < 0) return {};
    ID3D12Resource* before = g_ringBefore[at].Get();
    ID3D12Resource* after = g_ringAfter[at].Get();
    if (!before || !after) return {};
    // The same size as the image presented (a window being resized has none).
    const D3D12_RESOURCE_DESC have = after->GetDesc();
    const D3D12_RESOURCE_DESC want = backbuffer->GetDesc();
    if (have.Width != want.Width || have.Height != want.Height) return {};
    return Pair{before, after, g_ring[at].frame, g_ring[at].afterFrame, g_ring[at].number};
}

void LogSecond(const Pair& pair, uint64_t presentFrame) {
    if (!g_enabled) return;
    static uint64_t last = 0;
    static uint32_t presents = 0;
    static uint32_t withCopy = 0;
    ++presents;
    withCopy += pair ? 1 : 0;
    const uint64_t now = GetTickCount64();
    if (now - last < 1000) return;
    last = now;
    const uint32_t byBarrier = g_afterByBarrier.exchange(0, std::memory_order_relaxed);
    const uint32_t byClose = g_afterByClose.exchange(0, std::memory_order_relaxed);
    const bool working = Working();
    Log("hud split: in the last second %u UI depth clears, %u binds of a target with the UI "
        "depth, %u copies before the UI and %u after it (%u at a barrier, %u at the list's "
        "end); %u of %u images had the pair%s; %u gave the eyes the world without the UI%s",
        g_clears.exchange(0, std::memory_order_relaxed),
        g_uiBinds.exchange(0, std::memory_order_relaxed),
        g_copies.exchange(0, std::memory_order_relaxed), byBarrier + byClose, byBarrier, byClose,
        withCopy, presents,
        withCopy == presents ? ""
        : working            ? " (the others show nothing: no UI drawn, or a copy missed)"
                             : " (the split is off: the HUD uses the key)",
        g_cleanImages.exchange(0, std::memory_order_relaxed),
        g_worldWithoutUi ? "" : " (no_clean_world.txt)");
    // The pairing, for this image: both copies are of one UI pass (one ring entry, one list),
    // recorded at these frames, for the image presented at presentFrame.
    if (pair) {
        Log("hud split: pairing: image %llu shows entry %llu, before copied at frame %llu, "
            "after at frame %llu",
            static_cast<unsigned long long>(presentFrame),
            static_cast<unsigned long long>(pair.number),
            static_cast<unsigned long long>(pair.beforeFrame),
            static_cast<unsigned long long>(pair.afterFrame));
    }
    presents = 0;
    withCopy = 0;
}

}  // namespace tsv::hudsplit
