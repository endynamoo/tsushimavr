// vr-ui-capture: the game's UI alone, for the VR window. render/UiCapture.h says what, and
// render/UiCaptureRules.h how and why; render/UiWindowShared.h is what the window reads.
#include "render/UiCapture.h"

#include <windows.h>
#include <wrl/client.h>

#include <atomic>
#include <cstring>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "game/SyncStereoGame.h"
#include "platform/Probe.h"
#include "render/FrameCapture.h"
#include "render/HudSplitRules.h"
#include "render/UiCaptureRules.h"
#include "render/UiWindowShared.h"

namespace tsv::uicapture {
namespace {

using Microsoft::WRL::ComPtr;

Config g_config;
bool g_splitOn = false;
std::atomic<bool> g_broken{false};
thread_local bool t_inside = false;

// ---------------------------------------------------------------- the mod's targets

// Everything below the mutex: the device they are on, the views and the ring.
std::mutex g_mutex;
uintptr_t g_device = 0;  // only compared
ComPtr<ID3D12DescriptorHeap> g_rtvHeap;  // black 0..kRing-1, white kRing.., then the snapshots
ComPtr<ID3D12DescriptorHeap> g_dsvHeap;  // black's depth, white's depth, then the snapshots
UINT g_rtvStep = 0;
UINT g_dsvStep = 0;
ComPtr<ID3D12Resource> g_black[kRing];
ComPtr<ID3D12Resource> g_white[kRing];
ComPtr<ID3D12Resource> g_depth[2];  // black's and white's: each gets the game's UI depth's clears and draws
Entry g_ring[kRing];
bool g_menu[kRing] = {};  // set at publication (the image's view)
uint64_t g_number = 0;
int g_held = -1;  // the entry the window holds (Acquire)
ComPtr<ID3D12Fence> g_fence;  // signalled on the present queue at each publication
uint64_t g_fenceValue = 0;
uint64_t g_lastPublishMs = 0;

// The passes being recorded: one per list that bound the UI target, until its end. The draw
// hook scans g_passList without the lock (most draws are not the UI's); a pass is changed only
// by the thread recording its list, and added or removed under g_mutex.
constexpr int kPasses = 8;
struct Pass {
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12Resource* target = nullptr;
    bool bound = false;      // the UI target is the list's binding now
    UINT targets = 0;        // render targets in that binding
    int entry = -1;          // the ring entry it draws into; -1: not started (no draw yet)
    uint64_t number = 0;
    uint64_t frame = 0;
    bool clearSeen = false;  // the game cleared the UI depth in this pass before its first draw
    float clearDepth = 0.0f;
    uint32_t draws = 0, fullscreen = 0, skipped = 0;
    uint32_t width = 0, height = 0;
};
Pass g_passes[kPasses];
std::atomic<ID3D12GraphicsCommandList*> g_passList[kPasses] = {};
std::atomic<int> g_passCount{0};

// The last value the game cleared its UI depth with (for a pass whose clear came before its bind).
std::atomic<uint32_t> g_lastClearBits{0};

// Counts for the 10 s line.
std::atomic<uint32_t> g_cPasses{0}, g_cEmpty{0}, g_cDraws{0}, g_cFullscreen{0}, g_cSkipped{0},
    g_cNoEntry{0}, g_cDropped{0};
uint32_t g_cPublished = 0, g_cRight = 0, g_cMisses = 0, g_cMenus = 0;  // present thread
std::atomic<uint32_t> g_cAcquired{0};

// ---------------------------------------------------------------- viewports (scale 2)

struct ListView {
    ID3D12GraphicsCommandList* list = nullptr;
    bool vpKnown = false, scKnown = false;
    D3D12_VIEWPORT vp{};
    D3D12_RECT sc{};
};
constexpr int kListViews = 64;
std::mutex g_viewMutex;
ListView g_listViews[kListViews];
int g_nextListView = 0;

ListView* ViewOf(ID3D12GraphicsCommandList* list, bool make) {  // under g_viewMutex
    for (ListView& v : g_listViews) {
        if (v.list == list) return &v;
    }
    if (!make) return nullptr;
    ListView& v = g_listViews[g_nextListView];
    g_nextListView = (g_nextListView + 1) % kListViews;
    v = ListView{list};
    return &v;
}

// ---------------------------------------------------------------- helpers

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

D3D12_CPU_DESCRIPTOR_HANDLE Rtv(int index) {
    D3D12_CPU_DESCRIPTOR_HANDLE h = g_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += static_cast<SIZE_T>(index) * g_rtvStep;
    return h;
}

D3D12_CPU_DESCRIPTOR_HANDLE Dsv(int index) {
    D3D12_CPU_DESCRIPTOR_HANDLE h = g_dsvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += static_cast<SIZE_T>(index) * g_dsvStep;
    return h;
}

// Views: the black targets 0..kRing-1, the white kRing..2kRing-1, each pass's copy of the game's
// view at 2kRing + pass. Depth: 0 black's, 1 white's, 2 + pass the game's.
int BlackRtv(int entry) { return entry; }
int WhiteRtv(int entry) { return kRing + entry; }
int GameRtv(int pass) { return 2 * kRing + pass; }
int GameDsv(int pass) { return 2 + pass; }

bool Typeless(DXGI_FORMAT f) {
    return f == DXGI_FORMAT_R8G8B8A8_TYPELESS || f == DXGI_FORMAT_B8G8R8A8_TYPELESS ||
           f == DXGI_FORMAT_R10G10B10A2_TYPELESS || f == DXGI_FORMAT_R16G16B16A16_TYPELESS ||
           f == DXGI_FORMAT_R32G32B32A32_TYPELESS || f == DXGI_FORMAT_B8G8R8X8_TYPELESS;
}

void TurnOff(const char* where, DWORD code) {
    if (!g_broken.exchange(true, std::memory_order_acq_rel)) {
        Log("ui window: a fault (0x%08X) in %s: the UI capture is off for this session; the eyes "
            "keep the UI as before",
            static_cast<unsigned>(code), where);
    }
}

// The device the target is on; a new one (the game makes two and drops the first: bout 130)
// starts everything again: the old objects are let go without release (a copy may be in flight).
// Under g_mutex.
bool UseDevice(ID3D12Resource* target, ComPtr<ID3D12Device>* out) {
    ComPtr<ID3D12Device> device;
    if (!target || FAILED(target->GetDevice(IID_PPV_ARGS(&device))) || !device) return false;
    const uintptr_t key = reinterpret_cast<uintptr_t>(device.Get());
    if (key != g_device) {
        if (g_device) Log("ui window: the UI target is on another device now: the capture starts again");
        for (int i = 0; i < kRing; ++i) {
            g_black[i].Detach();
            g_white[i].Detach();
            g_ring[i] = Entry{};
        }
        g_depth[0].Detach();
        g_depth[1].Detach();
        g_rtvHeap.Detach();
        g_dsvHeap.Detach();
        g_fence.Detach();
        g_fenceValue = 0;
        g_held = -1;
        g_device = key;
        D3D12_DESCRIPTOR_HEAP_DESC rtv{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 2 * kRing + kPasses,
                                       D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
        D3D12_DESCRIPTOR_HEAP_DESC dsv{D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 2 + kPasses,
                                       D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
        if (FAILED(device->CreateDescriptorHeap(&rtv, IID_PPV_ARGS(&g_rtvHeap))) ||
            FAILED(device->CreateDescriptorHeap(&dsv, IID_PPV_ARGS(&g_dsvHeap))) ||
            FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fence)))) {
            g_rtvHeap.Reset();
            g_dsvHeap.Reset();
            g_fence.Reset();
            g_device = 0;
            Log("ui window: its view heaps or fence could not be made: no capture");
            return false;
        }
        g_rtvStep = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        g_dsvStep = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
        Log("ui window: view heaps and fence made on device %p", static_cast<void*>(device.Get()));
    }
    *out = device;
    return true;
}

// A texture of the mod's own (a render target, or the depth-stencil), made again when the size
// or format changed (the old one is let go without release: it may be read still).
bool Ensure(ID3D12Device* device, ComPtr<ID3D12Resource>& texture, UINT64 width, UINT height,
            DXGI_FORMAT format, bool depth, D3D12_CPU_DESCRIPTOR_HANDLE view, const char* what) {
    if (texture) {
        const D3D12_RESOURCE_DESC have = texture->GetDesc();
        if (have.Width == width && have.Height == height && have.Format == format) return true;
        texture.Detach();
    }
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = width;
    desc.Height = height;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = format;
    desc.SampleDesc = {1, 0};
    desc.Flags = depth ? (D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL | D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE)
                       : D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    const HRESULT hr = device->CreateCommittedResource(
        &heap, D3D12_HEAP_FLAG_NONE, &desc,
        depth ? D3D12_RESOURCE_STATE_DEPTH_WRITE : D3D12_RESOURCE_STATE_COMMON, nullptr,
        IID_PPV_ARGS(&texture));
    if (FAILED(hr)) {
        texture.Reset();
        Log("ui window: %s could not be made (0x%08X, %llux%u format %d)", what,
            static_cast<unsigned>(hr), static_cast<unsigned long long>(width), height,
            static_cast<int>(format));
        return false;
    }
    if (depth) {
        device->CreateDepthStencilView(texture.Get(), nullptr, view);
    } else {
        device->CreateRenderTargetView(texture.Get(), nullptr, view);
    }
    Log("ui window: %s made, %llux%u format %d", what, static_cast<unsigned long long>(width), height,
        static_cast<int>(format));
    return true;
}

int FindPass(ID3D12GraphicsCommandList* list) {
    for (int i = 0; i < kPasses; ++i) {
        if (g_passList[i].load(std::memory_order_acquire) == list) return i;
    }
    return -1;
}

void CountPasses() {  // under g_mutex
    int n = 0;
    for (int i = 0; i < kPasses; ++i) n += g_passList[i].load(std::memory_order_relaxed) ? 1 : 0;
    g_passCount.store(n, std::memory_order_release);
}

void DropPass(int at) {  // under g_mutex
    g_passes[at] = Pass{};
    g_passList[at].store(nullptr, std::memory_order_release);
    CountPasses();
}

// ---------------------------------------------------------------- the pass

void EndLocked(int at);  // the pass's end (below)

struct BindCall {
    ID3D12GraphicsCommandList* list;
    ID3D12Resource* target;
    UINT count;
    const D3D12_CPU_DESCRIPTOR_HANDLE* rtvs;
    const D3D12_CPU_DESCRIPTOR_HANDLE* dsv;
};

void RunBind(void* context) {
    const BindCall& c = *static_cast<const BindCall*>(context);
    std::lock_guard lock(g_mutex);
    ComPtr<ID3D12Device> device;
    if (!UseDevice(c.target, &device)) return;
    int at = FindPass(c.list);
    if (at < 0) {
        for (int i = 0; i < kPasses && at < 0; ++i) {
            if (!g_passList[i].load(std::memory_order_relaxed)) at = i;
        }
        if (at < 0) {
            static bool told = false;
            if (!told) {
                told = true;
                Log("ui window: %d UI passes recorded at once, no room for another: it is not captured",
                    kPasses);
            }
            return;
        }
        g_passes[at] = Pass{};
        g_passes[at].list = c.list;
        g_passes[at].frame = probe::FrameIndex();
        g_passList[at].store(c.list, std::memory_order_release);
        CountPasses();
    }
    Pass& p = g_passes[at];
    if (p.target && p.target != c.target) {
        // Another target with the UI depth: a new pass on the same list (not seen in the traces).
        // The first one ends here.
        EndLocked(at);
        p = Pass{};
        p.list = c.list;
        p.frame = probe::FrameIndex();
    }
    p.target = c.target;
    p.bound = true;
    p.targets = c.count;
    // The game's views as they are now: the game makes and reuses view slots all the time, so
    // its binding is put back from the mod's own copy.
    device->CopyDescriptorsSimple(1, Rtv(GameRtv(at)), c.rtvs[0], D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    device->CopyDescriptorsSimple(1, Dsv(GameDsv(at)), *c.dsv, D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
}

// The pass's first draw: an entry of the ring, its two targets cleared (black, white) and the two
// depth-stencils cleared as the game cleared its UI depth. Under g_mutex.
bool Start(Pass& p) {
    ComPtr<ID3D12Device> device;
    if (!UseDevice(p.target, &device)) return false;
    const D3D12_RESOURCE_DESC desc = p.target->GetDesc();
    if (Typeless(desc.Format) || desc.SampleDesc.Count != 1) {
        static bool told = false;
        if (!told) {
            told = true;
            Log("ui window: the UI target's format %d (samples %u) cannot be drawn into by the mod's "
                "own views: no capture",
                static_cast<int>(desc.Format), desc.SampleDesc.Count);
        }
        return false;
    }
    const int at = ChooseRecord(g_ring, kRing);
    if (at < 0) {
        g_cNoEntry.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    const UINT64 w = desc.Width * static_cast<UINT64>(g_config.scale);
    const UINT h = desc.Height * static_cast<UINT>(g_config.scale);
    if (!Ensure(device.Get(), g_black[at], w, h, desc.Format, false, Rtv(BlackRtv(at)), "the UI-over-black target") ||
        !Ensure(device.Get(), g_white[at], w, h, desc.Format, false, Rtv(WhiteRtv(at)), "the UI-over-white target") ||
        !Ensure(device.Get(), g_depth[0], w, h, static_cast<DXGI_FORMAT>(hudsplit::kFormatD32S8), true, Dsv(0),
                "the black target's depth-stencil") ||
        !Ensure(device.Get(), g_depth[1], w, h, static_cast<DXGI_FORMAT>(hudsplit::kFormatD32S8), true, Dsv(1),
                "the white target's depth-stencil")) {
        return false;
    }
    Entry& e = g_ring[at];
    e = Entry{};
    e.number = ++g_number;
    e.frame = p.frame;
    e.recording = true;
    p.entry = at;
    p.number = e.number;
    p.width = static_cast<uint32_t>(w);
    p.height = h;
    float depth = p.clearDepth;
    if (!p.clearSeen) {
        const uint32_t bits = g_lastClearBits.load(std::memory_order_relaxed);
        std::memcpy(&depth, &bits, sizeof depth);
    }
    t_inside = true;
    const D3D12_RESOURCE_BARRIER in[2] = {
        Transition(g_black[at].Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_RENDER_TARGET),
        Transition(g_white[at].Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_RENDER_TARGET)};
    p.list->ResourceBarrier(2, in);
    const float black[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    p.list->ClearRenderTargetView(Rtv(BlackRtv(at)), black, 0, nullptr);
    p.list->ClearRenderTargetView(Rtv(WhiteRtv(at)), white, 0, nullptr);
    const D3D12_CLEAR_FLAGS both = D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL;
    p.list->ClearDepthStencilView(Dsv(0), both, depth, 0, 0, nullptr);
    p.list->ClearDepthStencilView(Dsv(1), both, depth, 0, 0, nullptr);
    t_inside = false;
    static bool first = true;
    if (first) {
        first = false;
        Log("ui window: the first UI pass captured (frame %llu): each of its draws is drawn again "
            "over black and over white, %ux%u (scale %d)",
            static_cast<unsigned long long>(p.frame), p.width, p.height, g_config.scale);
    }
    return true;
}

struct DrawCall {
    ID3D12GraphicsCommandList* list;
    int kind;  // 0 draw, 1 indexed, 2 indirect
    UINT a, b, c;
    INT d;
    UINT e;
    ID3D12CommandSignature* signature;
    ID3D12Resource* arguments;
    UINT64 argumentOffset;
    ID3D12Resource* countBuffer;
    UINT64 countOffset;
};

void Again(const DrawCall& c) {
    switch (c.kind) {
        case 0: c.list->DrawInstanced(c.a, c.b, c.c, c.e); break;
        case 1: c.list->DrawIndexedInstanced(c.a, c.b, c.c, c.d, c.e); break;
        default:
            c.list->ExecuteIndirect(c.signature, c.a, c.arguments, c.argumentOffset, c.countBuffer,
                                    c.countOffset);
            break;
    }
}

void RunDraw(void* context) {
    const DrawCall& c = *static_cast<const DrawCall*>(context);
    const int at = FindPass(c.list);
    if (at < 0) return;
    Pass& p = g_passes[at];  // this thread records the list: nobody else changes its pass now
    if (!p.bound) return;
    if (p.entry < 0) {
        std::lock_guard lock(g_mutex);
        if (!Start(p)) {
            p.bound = false;  // until the next bind: no capture of this pass
            return;
        }
    }
    ++p.draws;
    g_cDraws.fetch_add(1, std::memory_order_relaxed);
    if (c.kind == 0 && c.a == 3 && c.b == 1) {
        ++p.fullscreen;
        g_cFullscreen.fetch_add(1, std::memory_order_relaxed);
    }
    // Scale 2: the viewport and scissor doubled for the mod's targets, the game's put back.
    ListView view{};
    bool vpKnown = false, scKnown = false;
    if (g_config.scale != 1) {
        std::lock_guard lock(g_viewMutex);
        if (const ListView* v = ViewOf(c.list, false)) {
            view = *v;
            vpKnown = v->vpKnown;
            scKnown = v->scKnown;
        }
    }
    if (!MayDouble(p.targets, g_config.scale, vpKnown, scKnown)) {
        ++p.skipped;
        g_cSkipped.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    D3D12_VIEWPORT vp2{};
    D3D12_RECT sc2{};
    if (g_config.scale != 1) {
        const Viewport v = ScaleViewport(Viewport{view.vp.TopLeftX, view.vp.TopLeftY, view.vp.Width,
                                                  view.vp.Height, view.vp.MinDepth, view.vp.MaxDepth},
                                         g_config.scale);
        vp2 = D3D12_VIEWPORT{v.x, v.y, v.w, v.h, v.minDepth, v.maxDepth};
        const Rect r = ScaleRect(Rect{view.sc.left, view.sc.top, view.sc.right, view.sc.bottom},
                                 g_config.scale);
        sc2 = D3D12_RECT{r.left, r.top, r.right, r.bottom};
    }
    const D3D12_CPU_DESCRIPTOR_HANDLE black = Rtv(BlackRtv(p.entry));
    const D3D12_CPU_DESCRIPTOR_HANDLE white = Rtv(WhiteRtv(p.entry));
    const D3D12_CPU_DESCRIPTOR_HANDLE blackDepth = Dsv(0);
    const D3D12_CPU_DESCRIPTOR_HANDLE whiteDepth = Dsv(1);
    const D3D12_CPU_DESCRIPTOR_HANDLE gameRtv = Rtv(GameRtv(at));
    const D3D12_CPU_DESCRIPTOR_HANDLE gameDsv = Dsv(GameDsv(at));
    t_inside = true;
    c.list->OMSetRenderTargets(1, &black, FALSE, &blackDepth);
    if (g_config.scale != 1) {
        c.list->RSSetViewports(1, &vp2);
        c.list->RSSetScissorRects(1, &sc2);
    }
    Again(c);
    c.list->OMSetRenderTargets(1, &white, FALSE, &whiteDepth);
    Again(c);
    c.list->OMSetRenderTargets(1, &gameRtv, FALSE, &gameDsv);
    if (g_config.scale != 1) {
        c.list->RSSetViewports(1, &view.vp);
        c.list->RSSetScissorRects(1, &view.sc);
    }
    t_inside = false;
}

// The pass's end: its two targets back to COMMON in the list, its entry done (or an empty one when
// it drew nothing: the window then shows nothing).
struct EndCall {
    ID3D12GraphicsCommandList* list;
    ID3D12Resource* target;
};

// Under g_mutex, on the thread recording the pass's list.
void EndLocked(int at) {
    Pass& p = g_passes[at];
    if (p.entry >= 0) {
        Entry& e = g_ring[p.entry];
        if (e.number == p.number) {
            t_inside = true;
            const D3D12_RESOURCE_BARRIER out[2] = {
                Transition(g_black[p.entry].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COMMON),
                Transition(g_white[p.entry].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COMMON)};
            p.list->ResourceBarrier(2, out);
            t_inside = false;
            e.recording = false;
            e.done = true;
            e.draws = p.draws;
            e.fullscreen = p.fullscreen;
            e.skipped = p.skipped;
            g_cPasses.fetch_add(1, std::memory_order_relaxed);
        }
    } else {
        const int free = ChooseRecord(g_ring, kRing);
        if (free >= 0) {
            Entry& e = g_ring[free];
            e = Entry{};
            e.number = ++g_number;
            e.frame = p.frame;
            e.done = true;
            e.empty = true;
            g_cEmpty.fetch_add(1, std::memory_order_relaxed);
        } else {
            g_cNoEntry.fetch_add(1, std::memory_order_relaxed);
        }
    }
}

void RunEnd(void* context) {
    const EndCall& c = *static_cast<const EndCall*>(context);
    const int at = FindPass(c.list);
    if (at < 0) return;
    std::lock_guard lock(g_mutex);
    if (c.target && g_passes[at].target != c.target) return;  // a barrier on something else
    EndLocked(at);
    DropPass(at);
}

void RunReset(void* context) {
    ID3D12GraphicsCommandList* list = static_cast<ID3D12GraphicsCommandList*>(context);
    const int at = FindPass(list);
    if (at >= 0) {
        std::lock_guard lock(g_mutex);
        Pass& p = g_passes[at];
        if (p.entry >= 0 && g_ring[p.entry].number == p.number) {
            g_ring[p.entry] = Entry{};  // its commands were thrown away: never written
            g_cDropped.fetch_add(1, std::memory_order_relaxed);
        }
        DropPass(at);
    }
    if (g_config.scale != 1) {
        std::lock_guard lock(g_viewMutex);
        if (ListView* v = ViewOf(list, false)) *v = ListView{list};
    }
}

void Guarded(void (*run)(void*), void* context, const char* where) {
    if (g_broken.load(std::memory_order_acquire)) return;
    DWORD code = 0;
    __try {
        run(context);
    } __except (code = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
        t_inside = false;
        TurnOff(where, code);
    }
}

bool Active() {
    return g_config.on && g_splitOn && !g_broken.load(std::memory_order_acquire);
}

}  // namespace

void Init(const std::wstring& dir, bool splitOn) {
    const bool there = switches::SwitchOn(dir, L"ui_window.txt");
    int unknown = 0;
    g_config = ParseConfig(there, there ? switches::SwitchText(dir, L"ui_window.txt") : std::string(),
                           &unknown);
    g_splitOn = splitOn;
    if (!there) {
        Log("ui window: no ui_window.txt: the UI capture is not used (the HUD as before)");
        return;
    }
    if (!splitOn) {
        Log("ui window: ui_window.txt is there, but the HUD split is off (no_hud_split.txt or "
            "no_floating_ui.txt): no UI capture");
        return;
    }
    Log("ui window: ON (ui_window.txt): the game's UI alone, each draw of its UI pass drawn again "
        "over black and over white, scale %d, menus=%s%s",
        g_config.scale, g_config.menusInWindow ? "window" : "screen",
        unknown ? " (some words not known, left out)" : "");
}

bool Working() { return Active(); }

void StandDown(const char* why) {
    if (!g_config.on || g_broken.exchange(true, std::memory_order_acq_rel)) return;
    Log("ui window: the UI capture stands down for this session (%s): the window hides, the eyes and "
        "the floating screen get the images as without ui_window.txt",
        why ? why : "no reason given");
}
bool WantsViewportHooks() { return Active() && g_config.scale != 1; }
bool Inside() { return t_inside; }
bool MenusInWindow() { return g_config.menusInWindow; }

void OnUiBind(List* list, ID3D12Resource* target, UINT count, const D3D12_CPU_DESCRIPTOR_HANDLE* rtvs,
              const D3D12_CPU_DESCRIPTOR_HANDLE* dsv) {
    if (!Active() || !list || !target || !count || !rtvs || !dsv) return;
    BindCall call{list, target, count, rtvs, dsv};
    Guarded(&RunBind, &call, "a UI bind");
}

void OnOtherBind(List* list) {
    if (!Active() || g_passCount.load(std::memory_order_acquire) == 0) return;
    const int at = FindPass(list);
    if (at >= 0) g_passes[at].bound = false;
}

void OnUiDepthClear(List* list, D3D12_CLEAR_FLAGS flags, float depth, uint8_t stencil) {
    if (!Active()) return;
    uint32_t bits = 0;
    std::memcpy(&bits, &depth, sizeof bits);
    g_lastClearBits.store(bits, std::memory_order_relaxed);
    if (g_passCount.load(std::memory_order_acquire) == 0) return;
    const int at = FindPass(list);
    if (at < 0) return;
    Pass& p = g_passes[at];
    if (p.entry < 0) {
        p.clearSeen = true;
        p.clearDepth = depth;
        return;
    }
    // A clear in the middle of the pass: the same on the mod's depth-stencils.
    struct Clear {
        List* list;
        D3D12_CLEAR_FLAGS flags;
        float depth;
        uint8_t stencil;
    } call{list, flags, depth, stencil};
    Guarded(
        [](void* context) {
            const Clear& c = *static_cast<const Clear*>(context);
            t_inside = true;
            c.list->ClearDepthStencilView(Dsv(0), c.flags, c.depth, c.stencil, 0, nullptr);
            c.list->ClearDepthStencilView(Dsv(1), c.flags, c.depth, c.stencil, 0, nullptr);
            t_inside = false;
        },
        &call, "a UI depth clear");
}

void AfterDraw(List* list, UINT a, UINT b, UINT c, INT d, UINT e, bool indexed) {
    if (g_passCount.load(std::memory_order_acquire) == 0 || !Active()) return;
    if (FindPass(list) < 0) return;
    DrawCall call{list, indexed ? 1 : 0, a, b, c, d, e, nullptr, nullptr, 0, nullptr, 0};
    Guarded(&RunDraw, &call, "a UI draw");
}

void AfterIndirect(List* list, ID3D12CommandSignature* signature, UINT maxCount,
                   ID3D12Resource* arguments, UINT64 argumentOffset, ID3D12Resource* countBuffer,
                   UINT64 countOffset) {
    if (g_passCount.load(std::memory_order_acquire) == 0 || !Active()) return;
    if (FindPass(list) < 0) return;
    DrawCall call{list, 2, maxCount, 0, 0, 0, 0, signature, arguments, argumentOffset, countBuffer,
                  countOffset};
    Guarded(&RunDraw, &call, "a UI draw (indirect)");
}

void OnViewports(List* list, UINT count, const D3D12_VIEWPORT* viewports) {
    if (!WantsViewportHooks() || !list) return;
    std::lock_guard lock(g_viewMutex);
    ListView* v = ViewOf(list, true);
    v->vpKnown = count == 1 && viewports;
    if (v->vpKnown) v->vp = viewports[0];
}

void OnScissors(List* list, UINT count, const D3D12_RECT* rects) {
    if (!WantsViewportHooks() || !list) return;
    std::lock_guard lock(g_viewMutex);
    ListView* v = ViewOf(list, true);
    v->scKnown = count == 1 && rects;
    if (v->scKnown) v->sc = rects[0];
}

void OnPassEnd(List* list, ID3D12Resource* target) {
    if (g_passCount.load(std::memory_order_acquire) == 0 || !Active()) return;
    if (FindPass(list) < 0) return;
    EndCall call{list, target};
    Guarded(&RunEnd, &call, "a UI pass's end");
}

void OnReset(List* list) {
    if (!Active()) return;
    if (g_passCount.load(std::memory_order_acquire) == 0 && g_config.scale == 1) return;
    Guarded(&RunReset, list, "a list's reset");
}

bool HaveForPresent(uint64_t presentFrame) {
    if (!Active()) return false;
    std::lock_guard lock(g_mutex);
    return PickForPresent(g_ring, kRing, presentFrame) >= 0;
}

void Publish(ID3D12CommandQueue* presentQueue, uint64_t presentFrame,
             const capture::RenderedView& view) {
    if (!Active() || !presentQueue) return;
    const uint64_t now = GetTickCount64();
    {
        std::lock_guard lock(g_mutex);
        const int at = PickForPresent(g_ring, kRing, presentFrame);
        ComPtr<ID3D12Device> device;
        const bool sameDevice = SUCCEEDED(presentQueue->GetDevice(IID_PPV_ARGS(&device))) && device &&
                                reinterpret_cast<uintptr_t>(device.Get()) == g_device;
        if (at < 0 || !sameDevice || !g_fence) {
            ++g_cMisses;
        } else if (!PublishThisImage(syncstereo::PairsPerTick(), view.pair, view.eye)) {
            ++g_cRight;
        } else {
            Entry& e = g_ring[at];
            const uint64_t value = ++g_fenceValue;
            if (SUCCEEDED(presentQueue->Signal(g_fence.Get(), value))) {
                e.fence = value;
                e.published = true;
                g_menu[at] = !view.vr;
                g_lastPublishMs = now;
                ++g_cPublished;
                g_cMenus += view.vr ? 0 : 1;
            }
        }
    }
    static uint64_t last = 0;
    if (!last) last = now;
    if (now - last < kLogMs) return;
    last = now;
    Log("ui window: in the last 10 s %u UI passes captured and %u that drew nothing, %u draws drawn "
        "again over black and white (%u full-screen, %u not: more than one target or no viewport "
        "known), %u passes with no free entry, %u thrown away by a reset; %u images published "
        "(%u of a menu), %u right-eye images left out (one a tick), %u images with no capture; "
        "the window took %u new images",
        g_cPasses.exchange(0), g_cEmpty.exchange(0), g_cDraws.exchange(0), g_cFullscreen.exchange(0),
        g_cSkipped.exchange(0), g_cNoEntry.exchange(0), g_cDropped.exchange(0), g_cPublished,
        g_cMenus, g_cRight, g_cMisses, g_cAcquired.exchange(0));
    g_cPublished = g_cMenus = g_cRight = g_cMisses = 0;
}

}  // namespace tsv::uicapture

namespace tsv::uiwindow {

bool Enabled() { return uicapture::Working(); }

bool Acquire(Image* out) {
    using namespace uicapture;
    if (!out || !Active()) return false;
    std::lock_guard lock(g_mutex);
    if (!g_fence) return false;
    const uint64_t completed = g_fence->GetCompletedValue();
    const int at = ChooseAcquire(g_ring, kRing, g_held, completed);
    if (at < 0) return false;
    if (at != g_held) {
        if (g_held >= 0) g_ring[g_held].held = false;
        g_ring[at].held = true;
        g_held = at;
        g_cAcquired.fetch_add(1, std::memory_order_relaxed);
    }
    const Entry& e = g_ring[at];
    Image image;
    image.empty = e.empty;
    if (!e.empty && g_black[at] && g_white[at]) {
        image.black = g_black[at].Get();
        image.white = g_white[at].Get();
        const D3D12_RESOURCE_DESC desc = image.black->GetDesc();
        image.width = static_cast<uint32_t>(desc.Width);
        image.height = desc.Height;
        image.format = static_cast<uint32_t>(desc.Format);
    }
    image.scale = static_cast<uint32_t>(g_config.scale);
    image.number = e.number;
    image.frame = e.frame;
    image.menu = g_menu[at];
    image.hudOnly = !g_menu[at];
    image.stale = GetTickCount64() - g_lastPublishMs > 250;
    image.draws = e.draws;
    image.fullscreen = e.fullscreen;
    *out = image;
    return true;
}

}  // namespace tsv::uiwindow
