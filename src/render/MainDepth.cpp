#include "render/MainDepth.h"
#include "core/SwitchFiles.h"

#include <windows.h>
#include <d3d12.h>

#include <atomic>
#include <fstream>
#include <mutex>
#include <sstream>

#include "common/Log.h"
#include "game/SyncStereo.h"
#include "platform/VTable.h"

namespace tsv::maindepth {
namespace {

std::wstring g_dir;
bool g_hooks = false;          // native_stereo.txt or game_depth.txt was there at start
bool g_stereoAtStart = false;  // native_stereo.txt was

std::mutex g_settingsMutex;
nativestereo::Settings g_settings;  // under g_settingsMutex
gamedepth::FileSettings g_gameDepth;  // under g_settingsMutex
std::atomic<bool> g_copyWanted{false};    // native stereo's
std::atomic<bool> g_depthWanted{false};   // game_depth.txt's
std::atomic<uint64_t> g_lastPoll{0};

std::atomic<uint64_t> g_lastCopyTick{0};
std::atomic<uint64_t> g_copies{0};
std::atomic<uint64_t> g_misses{0};

// ---------------------------------------------------------------- views of the depth format

// Open addressing on the descriptor handle; a handle seen again overwrites its slot. Only views
// of D32_FLOAT_S8X24_UINT resources are kept (a few per frame), so it never fills in practice;
// full, new views are dropped (the main depth's are made every frame, so one gets in).
constexpr uint32_t kViews = 4096;
struct ViewSlot {
    std::atomic<uint64_t> handle{0};
    std::atomic<ID3D12Resource*> resource{nullptr};
};
ViewSlot g_views[kViews];

uint32_t Hash(uint64_t handle) {
    uint64_t h = handle * 0x9E3779B97F4A7C15ull;
    return static_cast<uint32_t>(h >> 40) % kViews;
}

void Remember(uint64_t handle, ID3D12Resource* resource) {
    for (uint32_t i = 0, at = Hash(handle); i < 32; ++i, at = (at + 1) % kViews) {
        uint64_t key = g_views[at].handle.load(std::memory_order_acquire);
        if (key == 0) {
            uint64_t expected = 0;
            if (!g_views[at].handle.compare_exchange_strong(expected, handle,
                                                            std::memory_order_acq_rel)) {
                key = expected;
            } else {
                key = handle;
            }
        }
        if (key == handle) {
            g_views[at].resource.store(resource, std::memory_order_release);
            return;
        }
    }
}

// A handle written again for another format: forget it.
void Forget(uint64_t handle) {
    for (uint32_t i = 0, at = Hash(handle); i < 32; ++i, at = (at + 1) % kViews) {
        const uint64_t key = g_views[at].handle.load(std::memory_order_acquire);
        if (key == 0) return;
        if (key == handle) {
            g_views[at].resource.store(nullptr, std::memory_order_release);
            return;
        }
    }
}

ID3D12Resource* Find(uint64_t handle) {
    for (uint32_t i = 0, at = Hash(handle); i < 32; ++i, at = (at + 1) % kViews) {
        const uint64_t key = g_views[at].handle.load(std::memory_order_acquire);
        if (key == 0) return nullptr;
        if (key == handle) return g_views[at].resource.load(std::memory_order_acquire);
    }
    return nullptr;
}

bool MainFormat(DXGI_FORMAT format) {
    return format == DXGI_FORMAT_D32_FLOAT_S8X24_UINT || format == DXGI_FORMAT_R32G8X24_TYPELESS;
}

// ---------------------------------------------------------------- the main depth

std::mutex g_mainMutex;           // only when the resource changes, and in Acquire
ID3D12Resource* g_main = nullptr; // with our reference, under g_mainMutex
std::atomic<ID3D12Resource*> g_mainSeen{nullptr};  // the same pointer, for the hook's fast path
std::atomic<uint64_t> g_mainTick{0};
uint32_t g_mainWidth = 0, g_mainHeight = 0;  // under g_mainMutex

void Adopt(ID3D12Resource* resource) {
    g_mainTick.store(GetTickCount64(), std::memory_order_relaxed);
    if (g_mainSeen.load(std::memory_order_acquire) == resource) {
        return;
    }
    const D3D12_RESOURCE_DESC desc = resource->GetDesc();
    if (desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || desc.SampleDesc.Count != 1 ||
        desc.DepthOrArraySize != 1 || !MainFormat(desc.Format)) {
        return;
    }
    ID3D12Resource* old = nullptr;
    {
        std::lock_guard lock(g_mainMutex);
        resource->AddRef();
        old = g_main;
        g_main = resource;
        g_mainWidth = static_cast<uint32_t>(desc.Width);
        g_mainHeight = desc.Height;
        g_mainSeen.store(resource, std::memory_order_release);
    }
    // Logged the first 8 times: more means two buffers take turns (say so in the test notes).
    static std::atomic<int> logged{0};
    if (logged.fetch_add(1, std::memory_order_relaxed) < 8) {
        Log("native stereo: the main depth is %p (%llux%u format %d)", static_cast<void*>(resource),
            static_cast<unsigned long long>(desc.Width), desc.Height, static_cast<int>(desc.Format));
    }
    // The old one may still be in a copy the GPU has not run; it is the game's, and it keeps its
    // own references until it replaces it, so ours is not the last one in practice.
    if (old) old->Release();
}

// ---------------------------------------------------------------- hooks

using PFN_CreateDsv = void(STDMETHODCALLTYPE*)(ID3D12Device*, ID3D12Resource*,
                                               const D3D12_DEPTH_STENCIL_VIEW_DESC*,
                                               D3D12_CPU_DESCRIPTOR_HANDLE);
using PFN_ClearDepth = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*,
                                                D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_CLEAR_FLAGS,
                                                FLOAT, UINT8, UINT, const D3D12_RECT*);

VTablePatch g_dsvPatch;  // ID3D12Device::CreateDepthStencilView (21)
PFN_CreateDsv g_createDsv = nullptr;

constexpr size_t kClearDepthSlot = 47;  // ID3D12GraphicsCommandList::ClearDepthStencilView
constexpr int kMaxLists = 8;
struct ListPatch {
    std::atomic<void**> vtable{nullptr};
    std::atomic<PFN_ClearDepth> original{nullptr};
    VTablePatch patch;
};
ListPatch g_lists[kMaxLists];
std::atomic<int> g_listCount{0};
std::mutex g_installMutex;

void STDMETHODCALLTYPE HookCreateDsv(ID3D12Device* self, ID3D12Resource* resource,
                                     const D3D12_DEPTH_STENCIL_VIEW_DESC* desc,
                                     D3D12_CPU_DESCRIPTOR_HANDLE handle) {
    g_createDsv(self, resource, desc, handle);
    if (resource) {
        const DXGI_FORMAT format = desc && desc->Format != DXGI_FORMAT_UNKNOWN
                                       ? desc->Format
                                       : resource->GetDesc().Format;
        if (MainFormat(format)) {
            Remember(handle.ptr, resource);
            return;
        }
    }
    Forget(handle.ptr);
}

PFN_ClearDepth OriginalClear(void* self) {
    void** vtable = *reinterpret_cast<void***>(self);
    const int n = g_listCount.load(std::memory_order_acquire);
    for (int i = 0; i < n; ++i) {
        if (g_lists[i].vtable.load(std::memory_order_relaxed) == vtable) {
            return g_lists[i].original.load(std::memory_order_relaxed);
        }
    }
    return n > 0 ? g_lists[0].original.load(std::memory_order_relaxed) : nullptr;
}

void STDMETHODCALLTYPE HookClearDepth(ID3D12GraphicsCommandList* self,
                                      D3D12_CPU_DESCRIPTOR_HANDLE dsv, D3D12_CLEAR_FLAGS flags,
                                      FLOAT depth, UINT8 stencil, UINT rects,
                                      const D3D12_RECT* rectList) {
    if (const PFN_ClearDepth original = OriginalClear(self)) {
        original(self, dsv, flags, depth, stencil, rects, rectList);
    }
    if ((flags & (D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL)) ==
        (D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL)) {
        if (ID3D12Resource* resource = Find(dsv.ptr)) {
            Adopt(resource);
        }
    }
}

std::string ReadSwitch(bool* there, const wchar_t* name = nativestereo::kSwitchFile) {
    const std::wstring path = g_dir + name;
    *there = switches::SwitchOnAt(path);
    if (!*there) return {};
    switches::Stream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

void Apply(const nativestereo::Settings& s, bool log) {
    {
        std::lock_guard lock(g_settingsMutex);
        g_settings = s;
    }
    g_copyWanted.store(g_stereoAtStart && s.there && s.stateKnown, std::memory_order_release);
    if (log) {
        Log("native stereo: %s; depth_state=%s0x%X grid=%d edge=%.2f ipd_scale=%.2f show_holes=%d "
            "copy=%s%s",
            s.there ? "native_stereo.txt is there" : "off (no native_stereo.txt)",
            s.stateKnown ? "" : "(none) ", s.depthState, s.grid, s.edge, s.ipdScale,
            s.showHoles ? 1 : 0, s.copyByBuffer ? "buffer" : "direct",
            s.there && !s.stateKnown
                ? ": no depth_state= line, so no depth is copied and nothing changes "
                  "(docs/NATIVE-STEREO.md: the barrier trace gives it)"
                : (s.there && !g_stereoAtStart ? ": it was not there at start, so its hooks are not "
                                         "installed (restart the game)"
                                       : ""));
    }
}

bool SameSettings(const nativestereo::Settings& a, const nativestereo::Settings& b) {
    return a.there == b.there && a.stateKnown == b.stateKnown && a.depthState == b.depthState &&
           a.grid == b.grid && a.edge == b.edge && a.ipdScale == b.ipdScale &&
           a.showHoles == b.showHoles && a.copyByBuffer == b.copyByBuffer;
}

bool SameDepth(const gamedepth::FileSettings& a, const gamedepth::FileSettings& b) {
    return a.depth.on == b.depth.on && a.depth.biasCm == b.depth.biasCm &&
           a.scaled == b.scaled && a.keepOccluders == b.keepOccluders &&
           a.gameLight == b.gameLight && a.softEdge == b.softEdge && a.fadeCm == b.fadeCm &&
           a.stereoLightLeft == b.stereoLightLeft &&
           a.depth.nearCm == b.depth.nearCm && a.depth.farCm == b.depth.farCm &&
           a.state == b.state && a.byBuffer == b.byBuffer;
}

void ApplyDepth(const gamedepth::FileSettings& d, bool log) {
    {
        std::lock_guard lock(g_settingsMutex);
        g_gameDepth = d;
    }
    g_depthWanted.store(g_hooks && d.depth.on, std::memory_order_release);
    if (log) {
        Log("game depth: %s; depth_state=0x%X%s bias %.1f cm, near %.1f, far %.0f, copy=%s, "
            "scaled=%d occluders=%s light=%s edge=%s fade=%.1f cm stereo_light=%s%s",
            d.depth.on ? "game_depth.txt is there: the gadget meshes hide behind the game's "
                         "surfaces"
                       : "off (no game_depth.txt)",
            d.state, d.state == gamedepth::kMeasuredState ? " (measured, draw_trace_2)" : "",
            d.depth.biasCm, d.depth.nearCm, d.depth.farCm, d.byBuffer ? "buffer" : "direct",
            d.scaled ? 1 : 0, d.keepOccluders ? "keep" : "auto (left out where the game's depth is)",
            d.gameLight ? "game (its sun or moon)" : "above",
            d.softEdge ? "soft (faded around the bias, 2 x 2 texels)" : "hard (the nearest texel)",
            d.fadeCm,
            d.stereoLightLeft ? "left (native stereo: both eyes lit from the left image)"
                              : "own (each eye from its own image)",
            d.depth.on && !g_hooks ? ": it was not there at start, so its hooks are not "
                                     "installed (restart the game)"
                                   : "");
    }
}

}  // namespace

void Init(const std::wstring& dir) {
    g_dir = dir;
    bool there = false;
    const std::string text = ReadSwitch(&there);
    bool depthThere = false;
    const std::string depthText = ReadSwitch(&depthThere, gamedepth::kSwitchFile);
    // A file with only native stereo's second-render word (`probe`, `on`: game/SyncStereo.h)
    // and no depth_state= is not this: no depth hooks, no warp pipeline.
    const bool syncOnly = there && syncstereo::SyncOnly(text);
    if (syncOnly) there = false;
    g_stereoAtStart = there;
    g_hooks = there || depthThere;
    Apply(nativestereo::Parse(there, text), there);
    ApplyDepth(gamedepth::ParseFile(depthThere, depthText), depthThere);
    g_lastPoll.store(GetTickCount64(), std::memory_order_relaxed);
}

bool HooksOn() {
    return g_hooks;
}

bool StereoAtStart() {
    return g_stereoAtStart;
}

gamedepth::FileSettings GameDepth() {
    std::lock_guard lock(g_settingsMutex);
    gamedepth::FileSettings d = g_gameDepth;
    d.depth.on = d.depth.on && g_hooks;
    return d;
}

bool CopyState(uint32_t* state, bool* byBuffer) {
    if (g_copyWanted.load(std::memory_order_acquire)) {
        std::lock_guard lock(g_settingsMutex);
        if (g_settings.stateKnown) {
            *state = g_settings.depthState;
            *byBuffer = g_settings.copyByBuffer;
            return true;
        }
    }
    if (g_depthWanted.load(std::memory_order_acquire)) {
        std::lock_guard lock(g_settingsMutex);
        *state = g_gameDepth.state;
        *byBuffer = g_gameDepth.byBuffer;
        return true;
    }
    return false;
}

void HookDevice(ID3D12Device* device) {
    if (!g_hooks || !device) return;
    static std::atomic<bool> patched{false};
    if (patched.exchange(true)) return;
    void** vtable = *reinterpret_cast<void***>(device);
    if (g_dsvPatch.Install(vtable, 21, reinterpret_cast<void*>(&HookCreateDsv))) {
        g_createDsv = reinterpret_cast<PFN_CreateDsv>(g_dsvPatch.original());
    }
    Log("native stereo: depth view hook %s", g_dsvPatch.installed() ? "on" : "NOT installed");
}

void HookList(IUnknown* object) {
    if (!g_hooks || !object) return;
    ID3D12GraphicsCommandList* list = nullptr;
    if (FAILED(object->QueryInterface(IID_PPV_ARGS(&list))) || !list) return;
    void** vtable = *reinterpret_cast<void***>(list);
    list->Release();
    {
        const int n = g_listCount.load(std::memory_order_acquire);
        for (int i = 0; i < n; ++i) {
            if (g_lists[i].vtable.load(std::memory_order_relaxed) == vtable) return;
        }
    }
    std::lock_guard lock(g_installMutex);
    const int n = g_listCount.load(std::memory_order_relaxed);
    for (int i = 0; i < n; ++i) {
        if (g_lists[i].vtable.load(std::memory_order_relaxed) == vtable) return;
    }
    if (n >= kMaxLists) return;
    ListPatch& p = g_lists[n];
    // The original first, then the vtable, then the count: a hook that finds this entry finds
    // its original. The patch goes in last.
    p.original.store(reinterpret_cast<PFN_ClearDepth>(vtable[kClearDepthSlot]),
                     std::memory_order_relaxed);
    p.vtable.store(vtable, std::memory_order_relaxed);
    g_listCount.store(n + 1, std::memory_order_release);
    if (p.patch.Install(vtable, kClearDepthSlot, reinterpret_cast<void*>(&HookClearDepth))) {
        p.original.store(reinterpret_cast<PFN_ClearDepth>(p.patch.original()),
                         std::memory_order_release);
    }
    Log("native stereo: depth clear hook on list vtable %p: %s", static_cast<void*>(vtable),
        p.patch.installed() ? "on" : "NOT installed");
}

void Poll() {
    if (!g_hooks) return;  // not there at start: nothing at all, not even a read of the file
    const uint64_t now = GetTickCount64();
    uint64_t last = g_lastPoll.load(std::memory_order_relaxed);
    if (now - last < 500 || !g_lastPoll.compare_exchange_strong(last, now)) return;
    bool there = false;
    const std::string text = ReadSwitch(&there);
    // Only native stereo's second-render word (`probe`, `on`): not this, as at start.
    if (there && syncstereo::SyncOnly(text)) there = false;
    const nativestereo::Settings s = nativestereo::Parse(there, text);
    bool changed = false;
    {
        std::lock_guard lock(g_settingsMutex);
        changed = !SameSettings(s, g_settings);
    }
    if (changed) Apply(s, true);
    bool depthThere = false;
    const std::string depthText = ReadSwitch(&depthThere, gamedepth::kSwitchFile);
    const gamedepth::FileSettings d = gamedepth::ParseFile(depthThere, depthText);
    bool depthChanged = false;
    {
        std::lock_guard lock(g_settingsMutex);
        depthChanged = !SameDepth(d, g_gameDepth);
    }
    if (depthChanged) ApplyDepth(d, true);
    // Once every 10 s while on: how the copies go.
    static std::atomic<uint64_t> lastReport{0};
    if ((s.there || d.depth.on) && now - lastReport.load(std::memory_order_relaxed) >= 10000) {
        lastReport.store(now, std::memory_order_relaxed);
        Log("%s: copies=%llu misses=%llu main depth %s, %s",
            s.there ? "native stereo" : "game depth",
            static_cast<unsigned long long>(g_copies.load()),
            static_cast<unsigned long long>(g_misses.load()),
            g_mainSeen.load() ? "found" : "not found yet",
            s.there ? (Active() ? "ACTIVE" : "not active")
                    : "the gadget meshes read it");
    }
}

nativestereo::Settings Current() {
    std::lock_guard lock(g_settingsMutex);
    return g_settings;
}

bool CopyWanted() {
    return g_copyWanted.load(std::memory_order_acquire) ||
           g_depthWanted.load(std::memory_order_acquire);
}

ID3D12Resource* Acquire(uint32_t width, uint32_t height) {
    if (GetTickCount64() - g_mainTick.load(std::memory_order_relaxed) > 1000) return nullptr;
    bool scaled = true;
    {
        std::lock_guard lock(g_settingsMutex);
        scaled = g_gameDepth.scaled;
    }
    std::lock_guard lock(g_mainMutex);
    if (!g_main) return nullptr;
    // Under the game's upscaler (FSR quality modes) its depth is at the render size, smaller than
    // the image it presents (1792x1920 under 2688x2880): before fix/gadget-render that was never
    // taken, so every present missed and the gadget meshes had no depth (misses=93921 in the
    // owner's log of 2026-12-14 12:40). The shader reads it stretched (its own size).
    const bool fits = gamedepth::DepthFitsImage(g_mainWidth, g_mainHeight, width, height, scaled);
    static uint64_t loggedPair = 0;
    const uint64_t pair = (static_cast<uint64_t>(g_mainWidth) << 48) ^
                          (static_cast<uint64_t>(g_mainHeight) << 32) ^
                          (static_cast<uint64_t>(width) << 16) ^ height ^ (fits ? 1ull << 63 : 0);
    if (pair != loggedPair) {
        loggedPair = pair;
        Log("game depth: the main depth %ux%u for the %ux%u image: %s", g_mainWidth, g_mainHeight,
            width, height,
            fits ? (g_mainWidth == width ? "the same size, copied"
                                         : "the game's render size under its upscaler, copied and "
                                           "read stretched (scaled=1)")
                 : (scaled ? "NOT the image's (another size or shape), not copied"
                           : "not the image's size and scaled=0, not copied"));
    }
    if (!fits) return nullptr;
    g_main->AddRef();
    return g_main;
}

bool OccludersKept() {
    std::lock_guard lock(g_settingsMutex);
    return g_gameDepth.keepOccluders;
}

bool GameLight() {
    std::lock_guard lock(g_settingsMutex);
    return g_gameDepth.gameLight;
}

void NoteCopy(bool copied) {
    if (copied) {
        g_copies.fetch_add(1, std::memory_order_relaxed);
        g_lastCopyTick.store(GetTickCount64(), std::memory_order_relaxed);
    } else {
        g_misses.fetch_add(1, std::memory_order_relaxed);
    }
}

bool Active() {
    return g_copyWanted.load(std::memory_order_acquire) &&
           GetTickCount64() - g_lastCopyTick.load(std::memory_order_relaxed) <= 1000;
}

}  // namespace tsv::maindepth
