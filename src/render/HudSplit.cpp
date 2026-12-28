#include "render/HudSplit.h"
#include "core/SwitchFiles.h"

#include <windows.h>
#include <wrl/client.h>

#include <atomic>
#include <cstdio>
#include <new>
#include <string>
#include <mutex>

#include "common/Log.h"
#include "platform/FrameTimeMeter.h"
#include "platform/Probe.h"
#include "platform/VTable.h"
#include "render/HudSplitRules.h"
#include "render/UiCapture.h"  // vr-ui-capture

namespace tsv::hudsplit {
namespace {

using Microsoft::WRL::ComPtr;
using List = ID3D12GraphicsCommandList;

bool g_enabled = false;
bool g_worldWithoutUi = true;  // no_clean_world.txt turns it off
std::atomic<uint32_t> g_cleanImages{0};
bool g_tintGuard = true;  // no_hud_tint_guard.txt turns it off (render/HudTint.h)
std::atomic<uint32_t> g_tintImages{0};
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
std::atomic<uint32_t> g_empties{0};  // pairs of a UI pass that drew nothing (EmptyPassPair)
// UI binds of a frame on a second (or later) command list: the pair's copies are made in one
// list, so another list's draws may fall outside them. While Jin is hurt the game binds the UI
// target a fourth time on about one image in three (its low-health vignette, render/HudTint.h):
// this says whether that bind is on a list of its own.
std::atomic<uint32_t> g_otherListBinds{0};
// Full-screen layers drawn in the UI pass and kept out of the HUD (HudSplitRules.h
// ScreenEffectDraw, AtUiDraw): before the HUD's first draw (no copy started at them), ending a
// pair (its "after" copy made before them), and UI draws on a list after one ended its pair.
std::atomic<uint32_t> g_effectsBefore{0};
std::atomic<uint32_t> g_effectsEnd{0};
std::atomic<uint32_t> g_lostAfterEffect{0};
std::atomic<bool> g_effectBeforeLogged{false};
std::atomic<bool> g_effectEndLogged{false};
std::atomic<bool> g_lostLogged{false};
std::mutex g_bindListsMutex;
uint64_t g_bindListsFrame = 0;
uintptr_t g_bindLists[4] = {};

void NoteBindList(uintptr_t list, uint64_t frame) {
    std::lock_guard lock(g_bindListsMutex);
    if (frame != g_bindListsFrame) {
        g_bindListsFrame = frame;
        for (uintptr_t& l : g_bindLists) l = 0;
    }
    for (int i = 0; i < 4; ++i) {
        if (g_bindLists[i] == list) {
            if (i > 0) g_otherListBinds.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        if (!g_bindLists[i]) {
            g_bindLists[i] = list;
            if (i > 0) g_otherListBinds.fetch_add(1, std::memory_order_relaxed);
            return;
        }
    }
    g_otherListBinds.fetch_add(1, std::memory_order_relaxed);
}

// ---------------------------------------------------------------- hud_trace.txt
//
// HudSplitRules.h says why. Off (no file at start): one bool read in the hooks, nothing else.
// On: the events below go into a ring (overwritten after kTraceEvents, about 8 s of play), and
// L3 writes the window around the press to hud_trace_<n>.log from a thread of its own.

bool g_traceOn = false;
std::wstring g_dir;

enum class Ev : uint8_t {
    Bind,        // a: first target, b: depth, c: w | h << 32, d: format, e: targets, f: flags
    Draw,        // c: count, d: instances, e: pso's blend (PackBlend), f: flags, b: pso
    ClearDepth,  // a: depth, f: flags
    ClearRtv,    // a: target, c: w | h << 32
    Barrier,     // a: resource, d: state before, e: state after, f: flags
    Close,
    Reset,
    CopyBefore,  // a: target, c: ring number
    CopyAfter,   // a: target, c: ring number, d: state
    Present,     // c: ring number of the pair (0: none), d: before's frame, e: after's frame
    World,       // f: 1 when the eyes got the world without the UI
};

// Flags.
constexpr uint32_t kFUiDepth = 1, kFUiTarget = 2, kFBackbufferSized = 4, kFNoDepth = 8,
                   kFUiBind = 16, kFIndexed = 32, kFIndirect = 64, kFCovers = 128,
                   kFFullscreen = 256, kFBackbuffer = 512;

struct TraceEvent {
    int64_t qpc = 0;
    uint64_t frame = 0;
    uintptr_t list = 0;
    uintptr_t a = 0;
    uintptr_t b = 0;
    uint64_t c = 0;
    uint32_t d = 0;
    uint32_t e = 0;
    uint32_t f = 0;
    uint32_t thread = 0;
    float vp[4] = {};
    Ev kind = Ev::Bind;
};

constexpr uint32_t kTraceEvents = 1u << 18;
TraceEvent* g_trace = nullptr;  // kTraceEvents, made at Init when hud_trace.txt is there
std::atomic<uint64_t> g_traceHead{0};
std::atomic<uint64_t> g_traceLast{0};  // GetTickCount64 of the last press
int64_t g_qpcPerMs = 1;

void Trace(Ev kind, const void* list, uintptr_t a = 0, uintptr_t b = 0, uint64_t c = 0,
           uint32_t d = 0, uint32_t e = 0, uint32_t f = 0, const float* vp = nullptr) {
    if (!g_trace) return;
    const uint64_t at = g_traceHead.fetch_add(1, std::memory_order_relaxed);
    TraceEvent& ev = g_trace[at & (kTraceEvents - 1)];
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    ev.qpc = now.QuadPart;
    ev.frame = probe::FrameIndex();
    ev.list = reinterpret_cast<uintptr_t>(list);
    ev.a = a;
    ev.b = b;
    ev.c = c;
    ev.d = d;
    ev.e = e;
    ev.f = f;
    ev.thread = GetCurrentThreadId();
    for (int i = 0; i < 4; ++i) ev.vp[i] = vp ? vp[i] : 0.0f;
    ev.kind = kind;
}

// The pipelines' blend, by pipeline (CreateGraphicsPipelineState), as the views are kept.
constexpr uint32_t kPsoSlots = 1u << 15;
struct PsoSlot {
    std::atomic<uint64_t> key{0};
    std::atomic<uint32_t> blend{0};
    std::atomic<uint32_t> format{0};
};
PsoSlot* g_psos = nullptr;  // kPsoSlots, with the trace

void NotePso(uint64_t pso, uint32_t blend, uint32_t format) {
    if (!g_psos || !pso) return;
    uint32_t at = ViewHash(pso) & (kPsoSlots - 1);
    for (uint32_t i = 0; i < kViewProbe; ++i, at = (at + 1) & (kPsoSlots - 1)) {
        PsoSlot& slot = g_psos[at];
        uint64_t key = slot.key.load(std::memory_order_acquire);
        if (key == 0) {
            uint64_t expected = 0;
            key = slot.key.compare_exchange_strong(expected, pso, std::memory_order_acq_rel)
                      ? pso
                      : expected;
        }
        if (key == pso) {
            slot.blend.store(blend, std::memory_order_relaxed);
            slot.format.store(format, std::memory_order_relaxed);
            return;
        }
    }
}

uint32_t PsoBlend(uint64_t pso) {
    if (!g_psos || !pso) return 0;
    uint32_t at = ViewHash(pso) & (kPsoSlots - 1);
    for (uint32_t i = 0; i < kViewProbe; ++i, at = (at + 1) & (kPsoSlots - 1)) {
        const uint64_t key = g_psos[at].key.load(std::memory_order_acquire);
        if (key == 0) return 0;
        if (key == pso) return g_psos[at].blend.load(std::memory_order_relaxed);
    }
    return 0;
}

// Each list's state for the trace, on the thread recording it (a table of its own, so the
// split's own Recording is never pushed out by the trace).
struct TraceList {
    const void* list = nullptr;
    bool draws = false;  // TraceDraws for its last bind
    uint64_t width = 0;  // its first target's size
    uint32_t height = 0;
    uintptr_t pso = 0;
    float vp[4] = {};
};
thread_local TraceList t_trace[8];
thread_local int t_nextTrace = 0;

TraceList& TraceOf(const void* list) {
    for (TraceList& t : t_trace) {
        if (t.list == list) return t;
    }
    TraceList& t = t_trace[t_nextTrace];
    t_nextTrace = (t_nextTrace + 1) % 8;
    t = TraceList{};
    t.list = list;
    return t;
}

void TraceDraw(const void* list, bool indexed, bool indirect, uint32_t count, uint32_t instances) {
    if (!g_trace) return;
    const TraceList& t = TraceOf(list);
    if (!t.draws) return;
    const bool covers = ViewportCovers(t.vp[0], t.vp[1], t.vp[2], t.vp[3], t.width, t.height);
    uint32_t flags = (indexed ? kFIndexed : 0) | (indirect ? kFIndirect : 0) |
                     (covers ? kFCovers : 0);
    if (FullscreenDraw(indexed || indirect, count, instances, covers)) flags |= kFFullscreen;
    Trace(Ev::Draw, list, 0, t.pso, count, instances, PsoBlend(t.pso), flags, t.vp);
}

const char* EvName(Ev kind) {
    switch (kind) {
        case Ev::Bind: return "BIND";
        case Ev::Draw: return "DRAW";
        case Ev::ClearDepth: return "CLEAR_DEPTH";
        case Ev::ClearRtv: return "CLEAR_RTV";
        case Ev::Barrier: return "BARRIER";
        case Ev::Close: return "CLOSE";
        case Ev::Reset: return "RESET";
        case Ev::CopyBefore: return "COPY_BEFORE";
        case Ev::CopyAfter: return "COPY_AFTER";
        case Ev::Present: return "PRESENT";
        case Ev::World: return "EYES";
    }
    return "?";
}

void WriteTrace(int64_t pressQpc, uint64_t pressMs) {
    // The window's events, oldest first: those still in the ring.
    const uint64_t head = g_traceHead.load(std::memory_order_acquire);
    const uint64_t first = head > kTraceEvents ? head - kTraceEvents : 0;
    const std::wstring path = g_dir + L"hud_trace_" + std::to_wstring(pressMs) + L".log";
    FILE* file = _wfopen(path.c_str(), L"wb");
    if (!file) {
        Log("hud split: hud_trace: could not write %ls", path.c_str());
        return;
    }
    std::fprintf(file,
                 "# hud_trace.txt: the passes around an L3 press (docs/FLOATING-UI.md, \"The area "
                 "banner\").\n# Times in ms from the press; f = probe::FrameIndex(); t = thread; "
                 "list = command list.\n# UI depth %p, UI target %p, backbuffer %llux%u.\n"
                 "# BIND: first target, its size and format, targets, depth; ui-depth = the UI "
                 "pass's depth, ui-target = its target, ui-bind = the split's rule matched.\n"
                 "# DRAW: count x instances, pso and its first target's blend (on src dst op / "
                 "alpha src dst op / mask), viewport; covers = the viewport is the whole target, "
                 "FULLSCREEN = one triangle over it.\n",
                 reinterpret_cast<void*>(g_uiDepth.load()), reinterpret_cast<void*>(g_uiTarget.load()),
                 static_cast<unsigned long long>(g_backbufferWidth.load()),
                 g_backbufferHeight.load());
    uint64_t written = 0, skipped = 0;
    for (uint64_t i = first; i < head; ++i) {
        const TraceEvent ev = g_trace[i & (kTraceEvents - 1)];
        const double ms = static_cast<double>(ev.qpc - pressQpc) / static_cast<double>(g_qpcPerMs);
        const uint64_t atMs = static_cast<uint64_t>(
            static_cast<int64_t>(pressMs) + static_cast<int64_t>(ms));
        if (ms < -static_cast<double>(kTraceBeforeMs) || !InTraceWindow(atMs, pressMs)) {
            ++skipped;
            continue;
        }
        ++written;
        std::fprintf(file, "%+10.3f f=%llu t=%u list=%p %s", ms,
                     static_cast<unsigned long long>(ev.frame), ev.thread,
                     reinterpret_cast<void*>(ev.list), EvName(ev.kind));
        switch (ev.kind) {
            case Ev::Bind:
                std::fprintf(file, " rt=%p %llux%llu fmt=%u n=%u depth=%p%s%s%s%s%s%s",
                             reinterpret_cast<void*>(ev.a),
                             static_cast<unsigned long long>(ev.c & 0xFFFFFFFFull),
                             static_cast<unsigned long long>(ev.c >> 32), ev.d, ev.e,
                             reinterpret_cast<void*>(ev.b), ev.f & kFUiDepth ? " ui-depth" : "",
                             ev.f & kFUiTarget ? " ui-target" : "",
                             ev.f & kFBackbufferSized ? " backbuffer-sized" : "",
                             ev.f & kFBackbuffer ? " BACKBUFFER" : "",
                             ev.f & kFNoDepth ? " no-depth" : "", ev.f & kFUiBind ? " ui-bind" : "");
                break;
            case Ev::Draw: {
                Blend blend;
                char blendText[80] = "blend ?";
                if (UnpackBlend(ev.e, &blend)) {
                    std::snprintf(blendText, sizeof(blendText), "blend %d %u %u %u / %u %u %u / %X",
                                  blend.on ? 1 : 0, blend.src, blend.dst, blend.op, blend.srcAlpha,
                                  blend.dstAlpha, blend.opAlpha, blend.mask);
                }
                std::fprintf(file, " %s%llu x %u pso=%p %s vp=%.0f,%.0f %.0fx%.0f%s%s",
                             ev.f & kFIndirect ? "indirect " : (ev.f & kFIndexed ? "indexed " : ""),
                             static_cast<unsigned long long>(ev.c), ev.d,
                             reinterpret_cast<void*>(ev.b), blendText, ev.vp[0], ev.vp[1], ev.vp[2],
                             ev.vp[3], ev.f & kFCovers ? " covers" : "",
                             ev.f & kFFullscreen ? " FULLSCREEN" : "");
                break;
            }
            case Ev::ClearDepth:
                std::fprintf(file, " depth=%p%s", reinterpret_cast<void*>(ev.a),
                             ev.f & kFUiDepth ? " ui-depth" : "");
                break;
            case Ev::ClearRtv:
                std::fprintf(file, " rt=%p %llux%llu%s", reinterpret_cast<void*>(ev.a),
                             static_cast<unsigned long long>(ev.c & 0xFFFFFFFFull),
                             static_cast<unsigned long long>(ev.c >> 32),
                             ev.f & kFUiTarget ? " ui-target" : "");
                break;
            case Ev::Barrier:
                std::fprintf(file, " res=%p 0x%X -> 0x%X%s", reinterpret_cast<void*>(ev.a), ev.d,
                             ev.e, ev.f & kFUiTarget ? " ui-target" : "");
                break;
            case Ev::CopyBefore:
            case Ev::CopyAfter:
                std::fprintf(file, " rt=%p entry=%llu state=0x%X", reinterpret_cast<void*>(ev.a),
                             static_cast<unsigned long long>(ev.c), ev.d);
                break;
            case Ev::Present:
                std::fprintf(file, " image=%u pair entry=%llu (0: none) before f=%u after f=%u",
                             ev.f, static_cast<unsigned long long>(ev.c), ev.d, ev.e);
                break;
            case Ev::World:
                std::fprintf(file, " %s", ev.f ? "the world without the UI" : "the presented image");
                break;
            default:
                break;
        }
        std::fputc('\n', file);
    }
    std::fclose(file);
    Log("hud split: hud_trace: %ls written, %llu events (%llu outside the window)", path.c_str(),
        static_cast<unsigned long long>(written), static_cast<unsigned long long>(skipped));
}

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
    bool inUi = false;  // the list's last binding was the UI pass's (UiPassBind)
    // A screen effect ended this list's pair (HudSplitRules.h AtUiDraw): UI draws after it on
    // the list are left out of the HUD, counted for the log. Until the list's Reset or Close.
    bool endedByEffect = false;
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

// The list's entry on this thread, or null: never takes another list's slot (Close).
Recording* FindRecording(List* list) {
    for (Recording& r : t_recording) {
        if (r.list == list) return &r;
    }
    return nullptr;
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
        Trace(Ev::CopyBefore, list, key, 0, wait.number, D3D12_RESOURCE_STATE_RENDER_TARGET);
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
    Trace(Ev::CopyAfter, list, wait.target, 0, wait.number, static_cast<uint32_t>(state));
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

// The lists that bound the UI target with the UI depth, and the frame of that bind
// (Pending::number), until their pass ends (HudSplitRules.h EmptyPassPair).
std::mutex g_boundMutex;
Pending g_bound[kPending];
std::atomic<int> g_boundCount{0};

void CountBound() {  // under g_boundMutex
    int n = 0;
    for (const Pending& p : g_bound) n += p.list ? 1 : 0;
    g_boundCount.store(n, std::memory_order_release);
}

void NoteBound(List* list, uintptr_t target, uint64_t frame) {
    std::lock_guard lock(g_boundMutex);
    Wait(g_bound, kPending, Pending{reinterpret_cast<uintptr_t>(list), target, -1, frame});
    CountBound();
}

bool TakeBound(List* list, uintptr_t target, Pending* out) {
    if (g_broken.load(std::memory_order_acquire) || g_boundCount.load(std::memory_order_acquire) == 0) {
        return false;
    }
    std::lock_guard lock(g_boundMutex);
    const bool had = Take(g_bound, kPending, reinterpret_cast<uintptr_t>(list), target, out);
    if (had) CountBound();
    return had;
}

// The end of a UI pass that drew nothing: the target, in `state`, as both copies of a pair
// (the world without the UI), unless that frame and target have a pair already.
void CopyEmptyPass(List* list, const Pending& bound, D3D12_RESOURCE_STATES state) {
    ID3D12Resource* target = reinterpret_cast<ID3D12Resource*>(bound.target);
    if (!MayCopy(list, target, g_broken.load(std::memory_order_acquire))) return;
    const uint64_t frame = bound.number;
    std::lock_guard lock(g_ringMutex);
    if (!EmptyPassPair(g_ring, kRing, bound.target, frame)) return;
    const ComPtr<ID3D12Device> device = DeviceFor(target);
    if (!device) return;
    const int at = static_cast<int>(g_ringNumber % kRing);
    const D3D12_RESOURCE_DESC desc = target->GetDesc();
    if (!Ensure(device.Get(), g_ringBefore[at], desc, at, "before-UI") ||
        !Ensure(device.Get(), g_ringAfter[at], desc, at, "after-UI")) {
        return;
    }
    CopyInto(list, target, state, g_ringBefore[at].Get());
    CopyInto(list, target, state, g_ringAfter[at].Get());
    Entry entry{frame, bound.target, ++g_ringNumber, true, probe::FrameIndex()};
    entry.empty = true;
    g_ring[at] = entry;
    g_empties.fetch_add(1, std::memory_order_relaxed);
    Trace(Ev::CopyBefore, list, bound.target, 0, entry.number, static_cast<uint32_t>(state));
}

struct EmptyCall {
    List* list;
    const Pending* bound;
    D3D12_RESOURCE_STATES state;
};

void RunEmpty(void* context) {
    const EmptyCall* call = static_cast<const EmptyCall*>(context);
    CopyEmptyPass(call->list, *call->bound, call->state);
}

void GuardedEmpty(List* list, const Pending& bound, D3D12_RESOURCE_STATES state) {
    if (g_broken.load(std::memory_order_acquire)) return;
    EmptyCall call{list, &bound, state};
    Guarded(&RunEmpty, &call);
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

// Only with hud_trace.txt: each pipeline's first target's blend, for the trace's draws.
using PFN_CreateGraphicsPso = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*,
                                                          const D3D12_GRAPHICS_PIPELINE_STATE_DESC*,
                                                          REFIID, void**);
VTablePatch g_psoPatch;  // ID3D12Device::CreateGraphicsPipelineState (10)
PFN_CreateGraphicsPso g_createPso = nullptr;

HRESULT STDMETHODCALLTYPE HookCreateGraphicsPso(ID3D12Device* self,
                                                const D3D12_GRAPHICS_PIPELINE_STATE_DESC* desc,
                                                REFIID riid, void** out) {
    const HRESULT hr = g_createPso(self, desc, riid, out);
    if (SUCCEEDED(hr) && desc && out && *out) {
        const D3D12_RENDER_TARGET_BLEND_DESC& rt = desc->BlendState.RenderTarget[0];
        Blend blend;
        blend.on = rt.BlendEnable != FALSE;
        blend.src = static_cast<uint32_t>(rt.SrcBlend);
        blend.dst = static_cast<uint32_t>(rt.DestBlend);
        blend.op = static_cast<uint32_t>(rt.BlendOp);
        blend.srcAlpha = static_cast<uint32_t>(rt.SrcBlendAlpha);
        blend.dstAlpha = static_cast<uint32_t>(rt.DestBlendAlpha);
        blend.opAlpha = static_cast<uint32_t>(rt.BlendOpAlpha);
        blend.mask = rt.RenderTargetWriteMask;
        NotePso(reinterpret_cast<uint64_t>(*out), PackBlend(blend),
                static_cast<uint32_t>(desc->RTVFormats[0]));
    }
    return hr;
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
    kSlotCount,
    // Only with hud_trace.txt: the viewport, the pipeline and colour clears, for the trace.
    kViewports = kSlotCount,
    kPso,
    kClearRtv,
    // vr-ui-capture: the scissors (with the viewports), for ui_window.txt's scale=2.
    kScissors,
    kAllSlots
};
// ID3D12GraphicsCommandList vtable indices of the slots above.
constexpr size_t kSlotIndex[kAllSlots] = {10, 12, 13, 46, 47, 59, 9, 26, 21, 25, 48, 22};

struct ListHooks {
    std::atomic<void**> vtable{nullptr};
    std::atomic<void*> original[kAllSlots] = {};
    VTablePatch patch[kAllSlots];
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

// hud_trace.txt: every bind of a target of the backbuffer's size, or with the UI pass's depth
// or target; whether its draws go in the trace (TraceDraws).
void TraceBind(List* self, UINT count, const D3D12_CPU_DESCRIPTOR_HANDLE* rtvs,
               const D3D12_CPU_DESCRIPTOR_HANDLE* dsv) {
    TraceList& t = TraceOf(self);
    t.draws = false;
    if (!count || !rtvs) return;
    ID3D12Resource* first = FindView(rtvs[0].ptr);
    D3D12_RESOURCE_DESC desc{};
    if (!SafeDesc(first, &desc)) return;
    const bool hasDepth = dsv && dsv->ptr;
    ID3D12Resource* depth = hasDepth ? FindView(dsv->ptr) : nullptr;
    const uintptr_t uiDepth = g_uiDepth.load(std::memory_order_relaxed);
    const uintptr_t uiTarget = g_uiTarget.load(std::memory_order_relaxed);
    const uint64_t width = g_backbufferWidth.load(std::memory_order_relaxed);
    const uint32_t height = g_backbufferHeight.load(std::memory_order_relaxed);
    const uintptr_t key = reinterpret_cast<uintptr_t>(first);
    const bool isUiDepth = depth && reinterpret_cast<uintptr_t>(depth) == uiDepth;
    const bool isUiTarget = uiTarget && key == uiTarget;
    const bool sized = width && desc.Width == width && desc.Height == height;
    t.width = desc.Width;
    t.height = desc.Height;
    t.draws = TraceDraws(isUiDepth, isUiTarget, sized, hasDepth);
    if (!sized && !isUiDepth && !isUiTarget) return;
    const Size target{desc.Width, desc.Height, static_cast<uint32_t>(desc.Format),
                      desc.SampleDesc.Count};
    const bool uiBind = UiPassBind(target, Size{width, height, 0, 1},
                                   reinterpret_cast<uintptr_t>(depth), uiDepth);
    const uint32_t flags = (isUiDepth ? kFUiDepth : 0) | (isUiTarget ? kFUiTarget : 0) |
                           (sized ? kFBackbufferSized : 0) | (hasDepth ? 0 : kFNoDepth) |
                           (uiBind ? kFUiBind : 0) | (IsBackbuffer(key) ? kFBackbuffer : 0);
    Trace(Ev::Bind, self, key, reinterpret_cast<uintptr_t>(depth),
          desc.Width | static_cast<uint64_t>(desc.Height) << 32,
          static_cast<uint32_t>(desc.Format), count, flags);
}

void BeforeDraw(List* self) {
    Recording& r = RecordingOf(self);
    if (r.target) {
        ID3D12Resource* target = r.target;
        r.target = nullptr;
        GuardedBefore(self, target);
    }
}

// The viewport over the whole target: known only with the trace's hooks (hud_trace.txt).
int ViewportCoversNow(const void* list) {
    if (!g_trace) return -1;
    const TraceList& t = TraceOf(list);
    if (!t.width) return -1;
    return ViewportCovers(t.vp[0], t.vp[1], t.vp[2], t.vp[3], t.width, t.height) ? 1 : 0;
}

// Each draw (HudSplitRules.h AtUiDraw): a full-screen layer in the UI pass (the low-health
// vignette and the like, 2026-12-15) never starts the pair and ends an open one; any other draw
// starts the pair as before. False when the draw is a screen effect kept out of the HUD.
void UiDraw(List* self, bool indexed, bool indirect, UINT count, UINT instances) {
    Recording& r = RecordingOf(self);
    if (!r.inUi) {
        BeforeDraw(self);
        return;
    }
    const bool effect =
        ScreenEffectDraw(indexed, indirect, count, instances, ViewportCoversNow(self));
    if (!effect && r.endedByEffect) {
        g_lostAfterEffect.fetch_add(1, std::memory_order_relaxed);
        if (!g_lostLogged.exchange(true, std::memory_order_relaxed)) {
            Log("hud split: a UI draw after a full-screen layer that ended the HUD's pair (list "
                "%p, frame %llu): left out of the HUD (counted in the 10 s line)",
                static_cast<void*>(self), static_cast<unsigned long long>(probe::FrameIndex()));
        }
    }
    Pending wait;
    const bool took = effect && !r.target && TakeWait(self, 0, &wait);
    switch (AtUiDraw(effect, r.target != nullptr, took)) {
        case UiDrawStep::SkipBefore:
            g_effectsBefore.fetch_add(1, std::memory_order_relaxed);
            if (!g_effectBeforeLogged.exchange(true, std::memory_order_relaxed)) {
                Log("hud split: a full-screen layer in the UI pass (one triangle of 3 vertices, "
                    "the UI depth; the low-health vignette among them) before the HUD's first "
                    "draw on list %p, frame %llu: kept out of the HUD (no copy starts at it; the "
                    "game's image keeps it). Counted in the 10 s line",
                    static_cast<void*>(self), static_cast<unsigned long long>(probe::FrameIndex()));
            }
            return;
        case UiDrawStep::EndPair:
            GuardedAfter(self, wait, D3D12_RESOURCE_STATE_RENDER_TARGET);
            r.endedByEffect = true;
            g_effectsEnd.fetch_add(1, std::memory_order_relaxed);
            if (!g_effectEndLogged.exchange(true, std::memory_order_relaxed)) {
                Log("hud split: a full-screen layer in the UI pass (one triangle of 3 vertices) "
                    "after the HUD's draws on list %p, frame %llu: the HUD's copy is taken before "
                    "it, so it is kept out of the HUD (the game's image keeps it). Counted in the "
                    "10 s line",
                    static_cast<void*>(self), static_cast<unsigned long long>(probe::FrameIndex()));
            }
            return;
        case UiDrawStep::Draw:
            break;
    }
    BeforeDraw(self);
}

HRESULT STDMETHODCALLTYPE HookReset(List* self, ID3D12CommandAllocator* allocator,
                                    ID3D12PipelineState* pso) {
    uicapture::OnReset(self);  // vr-ui-capture
    if (frametime::Noting()) frametime::NoteReset(self);
    {
        Recording& r = RecordingOf(self);
        r.target = nullptr;
        r.inUi = false;
        r.endedByEffect = false;
    }
    if (g_trace) {
        TraceList& t = TraceOf(self);
        if (t.draws) Trace(Ev::Reset, self);
        t.draws = false;
    }
    TakeWait(self, 0, nullptr);  // reset without its Close: that pair stays unfinished
    TakeBound(self, 0, nullptr);
    return Original<HRESULT(STDMETHODCALLTYPE*)(List*, ID3D12CommandAllocator*,
                                                ID3D12PipelineState*)>(self, kReset)(
        self, allocator, pso);
}

HRESULT STDMETHODCALLTYPE HookClose(List* self) {
    // The UI pass's list ends with its target still a render target (no barrier moved it).
    if (g_trace) {
        TraceList& t = TraceOf(self);
        if (t.draws) Trace(Ev::Close, self);
        t.draws = false;
    }
    if (Recording* r = FindRecording(self)) {
        r->inUi = false;
        r->endedByEffect = false;
    }
    Pending wait;
    if (TakeWait(self, 0, &wait)) {
        GuardedAfter(self, wait, D3D12_RESOURCE_STATE_RENDER_TARGET);
        g_afterByClose.fetch_add(1, std::memory_order_relaxed);
    }
    // A UI pass that drew nothing ends here too (EmptyPassPair).
    Pending bound;
    if (TakeBound(self, 0, &bound)) GuardedEmpty(self, bound, D3D12_RESOURCE_STATE_RENDER_TARGET);
    uicapture::OnPassEnd(self, nullptr);  // vr-ui-capture: the window's pass ends with the list
    return Original<HRESULT(STDMETHODCALLTYPE*)(List*)>(self, kClose)(self);
}

void STDMETHODCALLTYPE HookBarrier(List* self, UINT count,
                                   const D3D12_RESOURCE_BARRIER* barriers) {
    if (uicapture::Inside()) {  // vr-ui-capture: the capture's own barriers
        Original<void(STDMETHODCALLTYPE*)(List*, UINT, const D3D12_RESOURCE_BARRIER*)>(
            self, kBarrier)(self, count, barriers);
        return;
    }
    if (g_trace && barriers && !t_inside) {
        const uintptr_t ui = g_uiTarget.load(std::memory_order_relaxed);
        for (UINT i = 0; i < count; ++i) {
            const D3D12_RESOURCE_BARRIER& b = barriers[i];
            if (b.Type == D3D12_RESOURCE_BARRIER_TYPE_TRANSITION &&
                reinterpret_cast<uintptr_t>(b.Transition.pResource) == ui && ui) {
                Trace(Ev::Barrier, self, ui, 0, 0, b.Transition.StateBefore,
                      b.Transition.StateAfter, kFUiTarget | (static_cast<uint32_t>(b.Flags) << 16));
            }
        }
    }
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
    // A UI pass that drew nothing ends at such a barrier too (EmptyPassPair).
    if (!t_inside && barriers && count && g_boundCount.load(std::memory_order_acquire) != 0) {
        for (UINT i = 0; i < count; ++i) {
            const D3D12_RESOURCE_BARRIER& b = barriers[i];
            if (b.Type != D3D12_RESOURCE_BARRIER_TYPE_TRANSITION || !b.Transition.pResource) {
                continue;
            }
            Pending bound;
            if (TakeBound(self, reinterpret_cast<uintptr_t>(b.Transition.pResource), &bound)) {
                if (!(b.Flags & D3D12_RESOURCE_BARRIER_FLAG_END_ONLY)) {
                    GuardedEmpty(self, bound, b.Transition.StateBefore);
                }
                break;
            }
        }
    }
    // vr-ui-capture: a transition of the UI target ends the window's pass as well.
    if (!t_inside && barriers && count) {
        for (UINT i = 0; i < count; ++i) {
            const D3D12_RESOURCE_BARRIER& b = barriers[i];
            if (b.Type == D3D12_RESOURCE_BARRIER_TYPE_TRANSITION && b.Transition.pResource) {
                uicapture::OnPassEnd(self, b.Transition.pResource);
            }
        }
    }
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, const D3D12_RESOURCE_BARRIER*)>(
        self, kBarrier)(self, count, barriers);
}

void STDMETHODCALLTYPE HookDraw(List* self, UINT vertices, UINT instances, UINT firstVertex,
                                UINT firstInstance) {
    using Fn = void(STDMETHODCALLTYPE*)(List*, UINT, UINT, UINT, UINT);
    if (uicapture::Inside()) {  // vr-ui-capture: the capture's draw again
        Original<Fn>(self, kDraw)(self, vertices, instances, firstVertex, firstInstance);
        return;
    }
    if (g_trace) TraceDraw(self, false, false, vertices, instances);
    if (frametime::Noting()) frametime::NoteDraw(self);
    UiDraw(self, false, false, vertices, instances);
    Original<Fn>(self, kDraw)(self, vertices, instances, firstVertex, firstInstance);
    uicapture::AfterDraw(self, vertices, instances, firstVertex, 0, firstInstance, false);  // vr-ui-capture
}

void STDMETHODCALLTYPE HookDrawIndexed(List* self, UINT indices, UINT instances, UINT firstIndex,
                                       INT baseVertex, UINT firstInstance) {
    using Fn = void(STDMETHODCALLTYPE*)(List*, UINT, UINT, UINT, INT, UINT);
    if (uicapture::Inside()) {  // vr-ui-capture: the capture's draw again
        Original<Fn>(self, kDrawIndexed)(self, indices, instances, firstIndex, baseVertex, firstInstance);
        return;
    }
    if (g_trace) TraceDraw(self, true, false, indices, instances);
    if (frametime::Noting()) frametime::NoteDraw(self);
    UiDraw(self, true, false, indices, instances);
    Original<Fn>(self, kDrawIndexed)(self, indices, instances, firstIndex, baseVertex, firstInstance);
    uicapture::AfterDraw(self, indices, instances, firstIndex, baseVertex, firstInstance, true);  // vr-ui-capture
}

void STDMETHODCALLTYPE HookIndirect(List* self, ID3D12CommandSignature* signature, UINT maxCount,
                                    ID3D12Resource* arguments, UINT64 argumentOffset,
                                    ID3D12Resource* countBuffer, UINT64 countOffset) {
    using Fn = void(STDMETHODCALLTYPE*)(List*, ID3D12CommandSignature*, UINT, ID3D12Resource*, UINT64,
                                        ID3D12Resource*, UINT64);
    if (uicapture::Inside()) {  // vr-ui-capture: the capture's draw again
        Original<Fn>(self, kIndirect)(self, signature, maxCount, arguments, argumentOffset, countBuffer,
                                      countOffset);
        return;
    }
    if (g_trace) TraceDraw(self, false, true, maxCount, 1);
    if (frametime::Noting()) frametime::NoteDraw(self);
    UiDraw(self, false, true, maxCount, 1);
    Original<Fn>(self, kIndirect)(self, signature, maxCount, arguments, argumentOffset, countBuffer,
                                  countOffset);
    uicapture::AfterIndirect(self, signature, maxCount, arguments, argumentOffset, countBuffer,
                             countOffset);  // vr-ui-capture
}

// perf_meter.txt `lists` (platform/FrameTimeMeter.h): what the list draws into from here on.
void NoteTimedTarget(List* self, UINT count, const D3D12_CPU_DESCRIPTOR_HANDLE* rtvs,
                     const D3D12_CPU_DESCRIPTOR_HANDLE* dsv) {
    frametime::Target t;
    D3D12_RESOURCE_DESC desc{};
    if (dsv && SafeDesc(FindView(dsv->ptr), &desc)) {
        t.width = static_cast<uint32_t>(desc.Width);
        t.height = desc.Height;
        t.depth = static_cast<uint32_t>(desc.Format);
    }
    if (count && rtvs && SafeDesc(FindView(rtvs[0].ptr), &desc)) {
        t.width = static_cast<uint32_t>(desc.Width);
        t.height = desc.Height;
        t.colour = static_cast<uint32_t>(desc.Format);
    }
    frametime::NoteTarget(self, t);
}

void STDMETHODCALLTYPE HookTargets(List* self, UINT count, const D3D12_CPU_DESCRIPTOR_HANDLE* rtvs,
                                   BOOL single, const D3D12_CPU_DESCRIPTOR_HANDLE* dsv) {
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, const D3D12_CPU_DESCRIPTOR_HANDLE*, BOOL,
                                      const D3D12_CPU_DESCRIPTOR_HANDLE*)>(self, kTargets)(
        self, count, rtvs, single, dsv);
    if (uicapture::Inside()) return;  // vr-ui-capture: the capture's own binding
    uicapture::OnOtherBind(self);     // vr-ui-capture: OnUiBind below when it is the UI's
    if (frametime::Noting()) NoteTimedTarget(self, count, rtvs, dsv);
    if (g_trace) TraceBind(self, count, rtvs, dsv);
    Recording& r = RecordingOf(self);
    r.target = nullptr;
    r.inUi = false;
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
    NoteBindList(reinterpret_cast<uintptr_t>(self), probe::FrameIndex());
    NoteBound(self, reinterpret_cast<uintptr_t>(first), probe::FrameIndex());
    r.target = first;
    r.inUi = true;
    uicapture::OnUiBind(self, first, count, rtvs, dsv);  // vr-ui-capture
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
    if (uicapture::Inside()) return;  // vr-ui-capture: the capture's own clears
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
        uicapture::OnUiDepthClear(self, flags, depth, stencil);  // vr-ui-capture
        if (g_trace) Trace(Ev::ClearDepth, self, reinterpret_cast<uintptr_t>(resource), 0, 0, 0, 0, kFUiDepth);
        const uintptr_t was =
            g_uiDepth.exchange(reinterpret_cast<uintptr_t>(resource), std::memory_order_relaxed);
        if (was != reinterpret_cast<uintptr_t>(resource)) {
            Log("hud split: the UI pass's depth is %p (%llux%u, cleared depth only)",
                static_cast<void*>(resource), static_cast<unsigned long long>(desc.Width),
                desc.Height);
        }
    }
}

void STDMETHODCALLTYPE HookViewports(List* self, UINT count, const D3D12_VIEWPORT* viewports) {
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, const D3D12_VIEWPORT*)>(self, kViewports)(
        self, count, viewports);
    if (uicapture::Inside()) return;  // vr-ui-capture
    uicapture::OnViewports(self, count, viewports);  // vr-ui-capture: scale=2
    if (g_trace && count && viewports) {
        TraceList& t = TraceOf(self);
        t.vp[0] = viewports[0].TopLeftX;
        t.vp[1] = viewports[0].TopLeftY;
        t.vp[2] = viewports[0].Width;
        t.vp[3] = viewports[0].Height;
    }
}

// vr-ui-capture: only with ui_window.txt's scale=2.
void STDMETHODCALLTYPE HookScissors(List* self, UINT count, const D3D12_RECT* rects) {
    Original<void(STDMETHODCALLTYPE*)(List*, UINT, const D3D12_RECT*)>(self, kScissors)(self, count,
                                                                                       rects);
    if (uicapture::Inside()) return;
    uicapture::OnScissors(self, count, rects);
}

void STDMETHODCALLTYPE HookPso(List* self, ID3D12PipelineState* pso) {
    Original<void(STDMETHODCALLTYPE*)(List*, ID3D12PipelineState*)>(self, kPso)(self, pso);
    if (g_trace) TraceOf(self).pso = reinterpret_cast<uintptr_t>(pso);
}

void STDMETHODCALLTYPE HookClearRtv(List* self, D3D12_CPU_DESCRIPTOR_HANDLE rtv,
                                    const FLOAT color[4], UINT rects, const D3D12_RECT* rectList) {
    Original<void(STDMETHODCALLTYPE*)(List*, D3D12_CPU_DESCRIPTOR_HANDLE, const FLOAT*, UINT,
                                      const D3D12_RECT*)>(self, kClearRtv)(self, rtv, color, rects,
                                                                           rectList);
    if (!g_trace || uicapture::Inside()) return;
    ID3D12Resource* resource = FindView(rtv.ptr);
    D3D12_RESOURCE_DESC desc{};
    if (!SafeDesc(resource, &desc)) return;
    if (desc.Width != g_backbufferWidth.load(std::memory_order_relaxed) ||
        desc.Height != g_backbufferHeight.load(std::memory_order_relaxed)) {
        return;
    }
    const uintptr_t key = reinterpret_cast<uintptr_t>(resource);
    Trace(Ev::ClearRtv, self, key, 0, desc.Width | static_cast<uint64_t>(desc.Height) << 32, 0, 0,
          key == g_uiTarget.load(std::memory_order_relaxed) ? kFUiTarget : 0);
}

void* const kDetours[kAllSlots] = {
    reinterpret_cast<void*>(&HookReset),       reinterpret_cast<void*>(&HookDraw),
    reinterpret_cast<void*>(&HookDrawIndexed), reinterpret_cast<void*>(&HookTargets),
    reinterpret_cast<void*>(&HookClearDepth),  reinterpret_cast<void*>(&HookIndirect),
    reinterpret_cast<void*>(&HookClose),       reinterpret_cast<void*>(&HookBarrier),
    reinterpret_cast<void*>(&HookViewports),   reinterpret_cast<void*>(&HookPso),
    reinterpret_cast<void*>(&HookClearRtv),    reinterpret_cast<void*>(&HookScissors),
};

}  // namespace

void Init(const std::wstring& dir) {
    const bool off = switches::SwitchOn(dir, L"no_hud_split.txt");
    const bool noFloating = switches::SwitchOn(dir, L"no_floating_ui.txt");
    g_enabled = !off && !noFloating;
    g_worldWithoutUi = !switches::SwitchOn(dir, L"no_clean_world.txt");
    Log("hud split: %s", g_enabled ? "ON: the HUD's quads show only what the game's UI pass "
                                     "draws (no_hud_split.txt turns it off)"
                        : off      ? "off (no_hud_split.txt): the HUD uses the key"
                                   : "off (no_floating_ui.txt)");
    g_tintGuard = !switches::SwitchOn(dir, L"no_hud_tint_guard.txt");
    if (g_enabled) {
        Log("hud split: the eyes get the world without the UI: %s",
            g_worldWithoutUi ? "ON (no_clean_world.txt turns it off)"
                             : "off (no_clean_world.txt): the eyes keep the UI");
        Log("hud split: the hit tint guard (a coloured tint the UI pass draws over much of the "
            "image, the low-health vignette, kept off the HUD): %s",
            g_tintGuard ? "ON (no_hud_tint_guard.txt turns it off)" : "off (no_hud_tint_guard.txt)");
    }
    // hud_trace.txt (HudSplitRules.h): read at start, as the hooks it needs are put in then.
    g_dir = dir;
    g_traceOn = g_enabled &&
                switches::SwitchOn(dir, L"hud_trace.txt");
    if (g_traceOn) {
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        g_qpcPerMs = frequency.QuadPart / 1000 > 0 ? frequency.QuadPart / 1000 : 1;
        g_trace = new (std::nothrow) TraceEvent[kTraceEvents];
        g_psos = new (std::nothrow) PsoSlot[kPsoSlots];
        if (!g_trace || !g_psos) {
            delete[] g_trace;
            delete[] g_psos;
            g_trace = nullptr;
            g_psos = nullptr;
            g_traceOn = false;
            Log("hud split: hud_trace.txt: no memory for the trace");
        } else {
            Log("hud split: hud_trace.txt ON: L3 writes the UI passes from %llu s before the press "
                "to %llu s after it to hud_trace_<n>.log",
                static_cast<unsigned long long>(kTraceBeforeMs / 1000),
                static_cast<unsigned long long>(kTraceAfterMs / 1000));
        }
    }
}

void OnTraceButton() {
    if (!g_trace) return;
    const uint64_t now = GetTickCount64();
    const uint64_t last = g_traceLast.load(std::memory_order_relaxed);
    if (!MayTrigger(now, last)) return;
    uint64_t expected = last;
    if (!g_traceLast.compare_exchange_strong(expected, now)) return;
    // At most kMostTraces a session (HudSplitRules.h UnderTraceCap): L3 is a game button too.
    static std::atomic<int> started{0};
    const int already = started.fetch_add(1, std::memory_order_relaxed);
    if (!UnderTraceCap(already)) {
        if (already == kMostTraces) {
            Log("hud split: hud_trace: %d traces written this session, no more (remove "
                "hud_trace.txt from the game folder when the trace is not wanted: each is about "
                "20 MB)",
                kMostTraces);
        }
        return;
    }
    LARGE_INTEGER press;
    QueryPerformanceCounter(&press);
    Log("hud split: hud_trace: L3, the trace is written in %llu s",
        static_cast<unsigned long long>(kTraceAfterMs / 1000));
    // A thread of its own waits for the rest of the window, then writes it.
    struct Job {
        int64_t qpc;
        uint64_t ms;
    };
    Job* job = new (std::nothrow) Job{press.QuadPart, now};
    if (!job) return;
    HANDLE thread = CreateThread(
        nullptr, 0,
        [](void* context) -> DWORD {
            Job* j = static_cast<Job*>(context);
            Sleep(static_cast<DWORD>(kTraceAfterMs + 100));
            WriteTrace(j->qpc, j->ms);
            delete j;
            return 0;
        },
        job, 0, nullptr);
    if (thread) {
        CloseHandle(thread);
    } else {
        delete job;
    }
}

bool Enabled() { return g_enabled; }

bool WorldWithoutUi() { return g_enabled && g_worldWithoutUi; }

void NoteWorld(bool clean) {
    if (clean) g_cleanImages.fetch_add(1, std::memory_order_relaxed);
    if (g_trace) Trace(Ev::World, nullptr, 0, 0, 0, 0, 0, clean ? 1u : 0u);
}

bool Working() { return g_enabled && !g_broken.load(std::memory_order_acquire); }

bool TintGuard() { return Working() && g_tintGuard; }

void NoteTint(bool keptOut) {
    if (keptOut) g_tintImages.fetch_add(1, std::memory_order_relaxed);
}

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
    if (g_trace && g_psoPatch.Install(vtable, 10, reinterpret_cast<void*>(&HookCreateGraphicsPso))) {
        g_createPso = reinterpret_cast<PFN_CreateGraphicsPso>(g_psoPatch.original());
    }
    Log("hud split: device hooks rtv=%d dsv=%d%s", g_rtvPatch.installed() ? 1 : 0,
        g_dsvPatch.installed() ? 1 : 0,
        !g_trace ? "" : g_psoPatch.installed() ? " pipelines=1 (hud_trace.txt)" : " pipelines=0");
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
    // The trace's slots with hud_trace.txt; the viewports and scissors with ui_window.txt's
    // scale=2 (vr-ui-capture).
    const bool viewports = uicapture::WantsViewportHooks();
    const auto wanted = [&](int s) {
        if (s < kSlotCount) return true;
        if (s == kViewports) return g_trace != nullptr || viewports;
        if (s == kScissors) return viewports;
        return g_trace != nullptr;
    };
    int slots = 0;
    for (int s = 0; s < kAllSlots; ++s) {
        entry.original[s].store(vtable[kSlotIndex[s]], std::memory_order_relaxed);
        slots += wanted(s) ? 1 : 0;
    }
    entry.vtable.store(vtable, std::memory_order_relaxed);
    g_listCount.store(n + 1, std::memory_order_release);
    int hooked = 0;
    for (int s = 0; s < kAllSlots; ++s) {
        if (!wanted(s)) continue;
        if (entry.patch[s].Install(vtable, kSlotIndex[s], kDetours[s])) {
            entry.original[s].store(entry.patch[s].original(), std::memory_order_relaxed);
            ++hooked;
        }
    }
    Log("hud split: command list vtable %p hooked (%d of %d)", static_cast<void*>(vtable),
        hooked, slots);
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
    if (g_trace) {
        Trace(Ev::Present, nullptr, 0, 0, pair ? pair.number : 0,
              static_cast<uint32_t>(pair.beforeFrame), static_cast<uint32_t>(pair.afterFrame),
              static_cast<uint32_t>(presentFrame));
    }
    ++presents;
    withCopy += pair ? 1 : 0;
    const uint64_t now = GetTickCount64();
    if (now - last < 1000) return;
    last = now;
    // A second with every image paired is written only every kQuietLogMs (HudSplitRules.h
    // LogSecondNow); its counts are kept until then, so the line covers that time.
    static uint64_t lastLogged = 0;
    if (!LogSecondNow(now - lastLogged, withCopy == presents && Working())) return;
    const uint64_t span = lastLogged && now - lastLogged < 600000 ? (now - lastLogged + 500) / 1000 : 1;
    lastLogged = now;
    const uint32_t byBarrier = g_afterByBarrier.exchange(0, std::memory_order_relaxed);
    const uint32_t byClose = g_afterByClose.exchange(0, std::memory_order_relaxed);
    const bool working = Working();
    const uint32_t effectsBefore = g_effectsBefore.exchange(0, std::memory_order_relaxed);
    const uint32_t effectsEnd = g_effectsEnd.exchange(0, std::memory_order_relaxed);
    const uint32_t lostAfterEffect = g_lostAfterEffect.exchange(0, std::memory_order_relaxed);
    Log("hud split: in the last %llu s %u UI depth clears, %u binds of a target with the UI "
        "depth (%u on a frame's second list), %u copies before the UI and %u after it (%u at a "
        "barrier, %u at the list's end), %u passes that drew nothing (both copies the world); %u "
        "of %u images had the pair%s; %u gave the eyes the world without the UI%s; %u had a tint "
        "kept out of the UI; %u full-screen layers in the UI pass kept out of the HUD (%u before "
        "its first draw, %u ending its pair), %u UI draws after one left out",
        static_cast<unsigned long long>(span < 1 ? 1 : span), g_clears.exchange(0, std::memory_order_relaxed),
        g_uiBinds.exchange(0, std::memory_order_relaxed),
        g_otherListBinds.exchange(0, std::memory_order_relaxed),
        g_copies.exchange(0, std::memory_order_relaxed), byBarrier + byClose, byBarrier, byClose,
        g_empties.exchange(0, std::memory_order_relaxed),
        withCopy, presents,
        withCopy == presents ? ""
        : working            ? " (the others show nothing: no UI drawn, or a copy missed)"
                             : " (the split is off: the HUD uses the key)",
        g_cleanImages.exchange(0, std::memory_order_relaxed),
        g_worldWithoutUi ? "" : " (no_clean_world.txt)",
        g_tintImages.exchange(0, std::memory_order_relaxed), effectsBefore + effectsEnd,
        effectsBefore, effectsEnd, lostAfterEffect);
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
