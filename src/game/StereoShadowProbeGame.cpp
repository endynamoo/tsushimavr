// Native stereo, the right eye's shadow radius probe (StereoShadowProbe.h, docs/NATIVE-STEREO.md
// "B13-right-radius", fix/ns-right-radius):
//   shadow_probe=1   compare the two renders' cascades, casters, matrices and proxy items
// Read-only: nothing here writes the game's memory.

#include "game/StereoShadowProbeGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <mutex>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"

namespace tsv::syncstereo::shadowprobe {
namespace {

uintptr_t g_base = 0;
Places g_found;
safetyhook::MidHook g_drawHook;
safetyhook::MidHook g_uploadHook;
safetyhook::MidHook g_proxyHook;
std::atomic<bool> g_on{false};
bool g_applied = false;
bool g_wordOn = false;
std::atomic<int> g_render{0};

// What each render leaves (index: the render, 0 the first, 1 the second).
std::atomic<uint32_t> g_counter[2] = {};
std::atomic<bool> g_open[2] = {};
std::atomic<uintptr_t> g_entries[kViews][kCascades] = {};  // the cascades, at the last fit
int8_t g_drawn[2][kViews][kCascades];                       // game thread
std::atomic<int32_t> g_casters[2][kViews][kCascades];
std::atomic<uint32_t> g_flagKeys[kFlagSlots] = {};
std::atomic<uint32_t> g_proxy[2][kFlagSlots] = {};
// The matrices: the first render's copy, and the comparison made at the second's upload.
std::vector<uint8_t> g_leftMatrices(static_cast<size_t>(kMostMatrices) * kMatrixBytes);
std::vector<uint8_t> g_rightMatrices(static_cast<size_t>(kMostMatrices) * kMatrixBytes);
uint32_t g_leftLightCounter = 0;
int g_leftLightCount = -1;
struct LightResult {
    uint32_t counter = 0;
    int left = -1, right = -1, differ = 0, first = -1;
};
LightResult g_light;  // game thread

std::mutex g_statsLock;
Stats g_stats;  // under g_statsLock

bool ReadBytes(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    return ReadBytes(address, out, sizeof(T));
}

uint32_t Counter() {
    uint32_t c = 0;
    ReadValue(g_base + kFrameCounter, &c);
    return c;
}

void ClearRender(int phase, uint32_t counter) {
    for (int v = 0; v < kViews; ++v) {
        for (int c = 0; c < kCascades; ++c) {
            g_drawn[phase][v][c] = -1;
            g_casters[phase][v][c].store(-1, std::memory_order_relaxed);
        }
    }
    for (auto& n : g_proxy[phase]) n.store(0, std::memory_order_relaxed);
    g_counter[phase].store(counter, std::memory_order_release);
    g_open[phase].store(true, std::memory_order_release);
}

Eye Snapshot(int phase) {
    Eye e;
    e.Clear(g_counter[phase].load(std::memory_order_acquire));
    e.valid = g_open[phase].load(std::memory_order_acquire);
    for (int v = 0; v < kViews; ++v) {
        for (int c = 0; c < kCascades; ++c) {
            e.drawn[v][c] = g_drawn[phase][v][c];
            e.casters[v][c] = g_casters[phase][v][c].load(std::memory_order_relaxed);
        }
    }
    for (int i = 0; i < kFlagSlots; ++i) {
        e.flags[i] = g_flagKeys[i].load(std::memory_order_relaxed);
        e.proxy[i] = g_proxy[phase][i].load(std::memory_order_relaxed);
    }
    if (phase == 1 && g_light.counter == e.counter) {
        e.lightLeft = g_light.left;
        e.lightRight = g_light.right;
        e.lightDiffer = g_light.differ;
        e.lightFirst = g_light.first;
    }
    return e;
}

// +0x652A94 (a job thread): rbx is the cascade being drawn.
void OnDraw(SafetyHookContext& ctx) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    const uintptr_t cascade = static_cast<uintptr_t>(ctx.rbx);
    const int phase = g_render.load(std::memory_order_acquire);
    for (int v = 0; v < kViews; ++v) {
        for (int c = 0; c < kCascades; ++c) {
            if (g_entries[v][c].load(std::memory_order_relaxed) != cascade) continue;
            uintptr_t object = 0;
            int32_t first = 0, end = 0;
            if (ReadValue(cascade + kDrawObject, &object) && object &&
                ReadValue(object + kRangeFirst, &first) && ReadValue(object + kRangeEnd, &end)) {
                g_casters[phase][v][c].store(end >= first ? end - first : 0,
                                             std::memory_order_relaxed);
            }
            return;
        }
    }
}

// +0x643E80's entry (the game's thread): rcx is the shadow manager.
void OnUpload(SafetyHookContext& ctx) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    const uintptr_t manager = static_cast<uintptr_t>(ctx.rcx);
    uintptr_t array = 0;
    int32_t count = 0;
    if (!ReadValue(manager + kMatrixArray, &array) || !ReadValue(manager + kMatrixCount, &count) ||
        !array || count < 0) {
        return;
    }
    if (count > kMostMatrices) count = kMostMatrices;
    const uint32_t counter = Counter();
    const size_t bytes = static_cast<size_t>(count) * kMatrixBytes;
    if (g_render.load(std::memory_order_acquire) == 0) {
        if (ReadBytes(array, g_leftMatrices.data(), bytes)) {
            g_leftLightCount = count;
            g_leftLightCounter = counter;
        } else {
            g_leftLightCount = -1;
        }
        return;
    }
    if (g_leftLightCount < 0 || g_leftLightCounter != counter ||
        !ReadBytes(array, g_rightMatrices.data(), bytes)) {
        return;
    }
    LightResult r;
    r.counter = counter;
    r.left = g_leftLightCount;
    r.right = count;
    CompareMatrices(g_leftMatrices.data(), g_leftLightCount, g_rightMatrices.data(), count,
                    &r.differ, &r.first);
    g_light = r;
}

// +0x785A6E (a job thread): a proxy item taken for a view whose flags are r13d.
void OnProxy(SafetyHookContext& ctx) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    const uint32_t key = static_cast<uint32_t>(ctx.r13) | 0x80000000u;
    int slot = kFlagSlots - 1;
    for (int i = 0; i < kFlagSlots - 1; ++i) {
        uint32_t k = g_flagKeys[i].load(std::memory_order_relaxed);
        if (k == key) {
            slot = i;
            break;
        }
        if (k == 0) {
            uint32_t expected = 0;
            if (g_flagKeys[i].compare_exchange_strong(expected, key, std::memory_order_relaxed) ||
                expected == key) {
                slot = i;
                break;
            }
        }
    }
    if (slot == kFlagSlots - 1) {
        g_flagKeys[slot].store(0x80000000u | 0x7FFFFFFFu, std::memory_order_relaxed);
    }
    g_proxy[g_render.load(std::memory_order_acquire)][slot].fetch_add(1, std::memory_order_relaxed);
}

void MakeProxyHook() {
    if (g_proxyHook || !g_found.proxy || !g_base) return;
    g_proxyHook = safetyhook::create_mid(reinterpret_cast<void*>(g_base + kProxySite), &OnProxy);
    Log("sync stereo: ns-right-radius: the proxy walk's accept (+0x%X) %s", kProxySite,
        g_proxyHook ? "hooked (for shadow_probe=1)" : "could NOT be hooked: no proxy counts");
}

}  // namespace

void Hook(uintptr_t base, const Places& found) {
    g_base = base;
    g_found = found;
    for (int p = 0; p < 2; ++p) ClearRender(p, 0), g_open[p].store(false);
    if (found.draw) {
        g_drawHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kDrawSite), &OnDraw);
    }
    if (found.upload) {
        g_uploadHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kUploadSite), &OnUpload);
    }
    Log("sync stereo: ns-right-radius places: the cascade draw's caster range (+0x%X) %s; the "
        "shadow/light matrices' upload (+0x%X) %s; the proxy walk's accept (+0x%X) %s",
        kDrawSite, g_drawHook ? "hooked" : found.draw ? "NOT hooked" : "NOT found (other bytes)",
        kUploadSite, g_uploadHook ? "hooked" : found.upload ? "NOT hooked" : "NOT found (other bytes)",
        kProxySite, found.proxy ? "found (hooked at the first shadow_probe=1)" : "NOT found (other bytes)");
    if (g_wordOn) MakeProxyHook();
}

void Unhook() {
    g_on.store(false);
    g_drawHook = {};
    g_uploadHook = {};
    g_proxyHook = {};
}

void Apply(bool there, const std::string& text) {
    const Words w = ParseWords(there, text);
    if (g_applied && w.on == g_wordOn) return;
    g_applied = true;
    g_wordOn = w.on;
    if (w.on) MakeProxyHook();
    g_on.store(w.on, std::memory_order_relaxed);
    {
        std::lock_guard lock(g_statsLock);
        g_stats = Stats{};
    }
    Log("sync stereo: ns-right-radius words: shadow_probe=%d (%s)", w.on ? 1 : 0,
        !g_base   ? "native stereo's places not hooked yet: it starts with them"
        : w.on    ? "each pair's cascades, casters, shadow/light matrices and proxy items compared "
                    "between the renders, every 10 s; read-only"
                  : "not compared, as before");
}

void Render(int phase) {
    g_render.store(phase ? 1 : 0, std::memory_order_release);
}

void FitDone(int phase, uint32_t counter) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    phase = phase ? 1 : 0;
    if (phase == 0) {
        // The tick before is complete: both its renders' jobs ended with their step 46.
        const Eye l = Snapshot(0);
        const Eye r = Snapshot(1);
        if (l.valid) {
            std::lock_guard lock(g_statsLock);
            g_stats.Add(l, r);
        }
        g_open[1].store(false, std::memory_order_release);
    }
    ClearRender(phase, counter);
    for (int v = 0; v < kViews; ++v) {
        const uintptr_t view = g_base + kShadowViews[v];
        uintptr_t cascades = 0;
        int32_t count = 0;
        if (!ReadValue(view + kViewCascades, &cascades) || !ReadValue(view + kViewCascadeCount, &count) ||
            !cascades || count < 0) {
            count = 0;
        }
        if (count > kCascades) count = kCascades;
        for (int c = 0; c < kCascades; ++c) {
            if (c >= count) {
                g_entries[v][c].store(0, std::memory_order_relaxed);
                continue;
            }
            const uintptr_t entry = cascades + static_cast<uintptr_t>(c) * kCascadeStride;
            g_entries[v][c].store(entry, std::memory_order_relaxed);
            uintptr_t object = 0, camera = 0;
            uint8_t flag = 0;
            const bool drawn = ReadValue(entry + kDrawObject, &object) && object &&
                               ReadValue(entry + kCascadeCamera, &camera) && camera &&
                               ReadValue(camera + kDrawnFlag, &flag) && flag;
            g_drawn[phase][v][c] = drawn ? 1 : 0;
        }
    }
}

void Log10s() {
    if (!g_on.load(std::memory_order_relaxed)) return;
    Stats s;
    {
        std::lock_guard lock(g_statsLock);
        s = g_stats;
        g_stats = Stats{};
    }
    Log("sync stereo: ns-right-radius 10 s: shadow_probe=1: %s; %s", s.Text().c_str(),
        !s.ticks         ? "no pair compared"
        : s.AnyDiffers() ? "the renders DIFFER in what they give the shadow maps (above)"
                         : "the renders give the shadow maps the same: the right eye's maps are "
                           "the left eye's, the difference is in its sampling");
}

}  // namespace tsv::syncstereo::shadowprobe
