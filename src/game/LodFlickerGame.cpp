// LOD flicker (LodFlicker.h, docs/LOD-FLICKER.md): the hooks. The probe counts how often the
// game's own verdicts change back and forth; lod_hold= gives the distance tests a lazy origin.

#include "game/LodFlickerGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/LodFlicker.h"

namespace tsv::syncstereo::lodflicker {
namespace {

uintptr_t g_base = 0;
safetyhook::MidHook g_entryHook;      // +0x785A47: a proxy entry's range verdict
safetyhook::MidHook g_occlusionHook;  // +0x78575B: a proxy set's occlusion verdict
safetyhook::MidHook g_jobHook;        // +0x9E638F: the cull job's origin
std::atomic<bool> g_hooked{false};

std::mutex g_wordsLock;
Words g_words;  // under g_wordsLock
bool g_applied = false;
std::atomic<float> g_holdCm{0.0f};
std::atomic<bool> g_probe{false};  // off by default: its hooks run for every proxy entry (cost)

// Under g_lock (the walk and the job may run on several threads).
std::mutex g_lock;
Hold g_walkHold;  // the walk's +0x8C0
Hold g_jobHold;   // the job's +0x880
Sway g_sway;      // the walk's eye and the origin handed on
FlipTable<16384> g_entries;
FlipTable<4096> g_sets;
VerdictTally g_entryTally;
VerdictTally g_setTally;
uint64_t g_walkHeld = 0;   // walk renders given a held origin (another than the eye's)
uint64_t g_jobHeld = 0;    // cull jobs given one
uint64_t g_jobOther = 0;   // cull jobs on another camera
double g_siteGap = 0.0;    // the most the two culling positions (+0x8C0, +0x880) were apart
float g_lastWalkIn[3] = {};
bool g_haveWalkIn = false;

bool ReadBytes(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t MainCamera() {
    uintptr_t main = 0;
    return ReadBytes(g_base + kMainCamera, &main, sizeof(main)) ? main : 0;
}

uint32_t Counter() {
    uint32_t counter = 0;
    ReadBytes(g_base + kFrameCounter, &counter, sizeof(counter));
    return counter;
}

uint32_t NowMs() { return static_cast<uint32_t>(GetTickCount64()); }

// The walk's view's camera, from the stack slot the walk keeps the view in.
uintptr_t WalkCamera(const SafetyHookContext& ctx) {
    uintptr_t view = 0, inner = 0, camera = 0;
    if (!ReadBytes(static_cast<uintptr_t>(ctx.rsp) + kWalkViewSlot, &view, sizeof(view)) ||
        !ReadBytes(view, &inner, sizeof(inner)) || !ReadBytes(inner + kViewCamera, &camera, sizeof(camera))) {
        return 0;
    }
    return camera;
}

// +0x785A47: rsi the set, r15 the entry, dil whether it is in range this render (the main view's
// walk only: the stamp's path).
void OnEntry(SafetyHookContext& ctx) {
    if (!g_probe.load(std::memory_order_relaxed)) return;
    const uintptr_t main = MainCamera();
    if (!main || WalkCamera(ctx) != main) return;
    const bool inRange = (ctx.rdi & 0xFF) != 0;
    const uint64_t key = EntryKey(static_cast<uint64_t>(ctx.rsi), static_cast<uint64_t>(ctx.r15));
    const uint32_t tick = Counter();
    const uint32_t ms = NowMs();
    std::lock_guard lock(g_lock);
    g_entryTally.Add(g_entries.Note(key, inRange, tick, ms));
}

// +0x78575B: rsi the set, rbp the view's inner object (its +0x6E8 the camera), al visible.
void OnSetOcclusion(SafetyHookContext& ctx) {
    if (!g_probe.load(std::memory_order_relaxed)) return;
    uintptr_t camera = 0;
    const uintptr_t main = MainCamera();
    if (!main || !ReadBytes(static_cast<uintptr_t>(ctx.rbp) + kViewCamera, &camera, sizeof(camera)) ||
        camera != main) {
        return;
    }
    const bool visible = (ctx.rax & 0xFF) != 0;
    const uint32_t tick = Counter();
    const uint32_t ms = NowMs();
    std::lock_guard lock(g_lock);
    g_setTally.Add(g_sets.Note(static_cast<uint64_t>(ctx.rsi), visible, tick, ms));
}

// +0x9E638F: xmm0 the camera's +0x880 about to be the job's origin, rax the camera.
void OnJobOrigin(SafetyHookContext& ctx) {
    const float hold = g_holdCm.load(std::memory_order_relaxed);
    const bool probe = g_probe.load(std::memory_order_relaxed);
    if (!(hold > 0.0f) && !probe) return;
    const uintptr_t main = MainCamera();
    if (!main || static_cast<uintptr_t>(ctx.rax) != main) {
        std::lock_guard lock(g_lock);
        ++g_jobOther;
        return;
    }
    const float in[3] = {ctx.xmm0.f32[0], ctx.xmm0.f32[1], ctx.xmm0.f32[2]};
    float out[3];
    std::lock_guard lock(g_lock);
    HoldStep(&g_jobHold, in, hold, out);
    if (g_haveWalkIn) {
        const double gap = Distance(in, g_lastWalkIn);
        if (gap > g_siteGap && gap < kHoldJumpCm) g_siteGap = gap;
    }
    if (!(hold > 0.0f)) return;
    if (out[0] != in[0] || out[1] != in[1] || out[2] != in[2]) ++g_jobHeld;
    for (int i = 0; i < 3; ++i) ctx.xmm0.f32[i] = out[i];
}

unsigned long long U(uint64_t v) { return static_cast<unsigned long long>(v); }

}  // namespace

void OnWalkOrigin(SafetyHookContext& ctx) {
    if (!g_hooked.load(std::memory_order_acquire)) return;
    const float hold = g_holdCm.load(std::memory_order_relaxed);
    const bool probe = g_probe.load(std::memory_order_relaxed);
    if (!(hold > 0.0f) && !probe) return;
    const uintptr_t main = MainCamera();
    if (!main || static_cast<uintptr_t>(ctx.rax) != main) return;  // rax the camera (+0x78579A)
    const float in[3] = {ctx.xmm6.f32[0], ctx.xmm6.f32[1], ctx.xmm6.f32[2]};
    float out[3];
    std::lock_guard lock(g_lock);
    const bool fresh = !g_haveWalkIn || in[0] != g_lastWalkIn[0] || in[1] != g_lastWalkIn[1] ||
                       in[2] != g_lastWalkIn[2];
    HoldStep(&g_walkHold, in, hold, out);
    if (fresh) {
        g_sway.Add(in, out);  // once per new eye position (every set of a render reads the same)
        for (int i = 0; i < 3; ++i) g_lastWalkIn[i] = in[i];
        g_haveWalkIn = true;
    }
    if (!(hold > 0.0f)) return;
    if (fresh && (out[0] != in[0] || out[1] != in[1] || out[2] != in[2])) ++g_walkHeld;
    for (int i = 0; i < 3; ++i) ctx.xmm6.f32[i] = out[i];
}

void Hook(uintptr_t base, bool found) {
    g_base = base;
    if (found) {
        g_entryHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kWalkEntry), &OnEntry);
        g_occlusionHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kWalkOcclusion), &OnSetOcclusion);
        g_jobHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kJobOrigin), &OnJobOrigin);
        if (!g_entryHook || !g_occlusionHook || !g_jobHook) {
            g_entryHook = {};
            g_occlusionHook = {};
            g_jobHook = {};
        }
    }
    g_hooked.store(static_cast<bool>(g_jobHook), std::memory_order_release);
    Log("sync stereo: LOD flicker: the proxy walk's entry verdict (+0x%X), its sets' occlusion (+0x%X) and "
        "the cull job's origin (+0x%X) %s",
        kWalkEntry, kWalkOcclusion, kJobOrigin,
        g_hooked.load() ? "found and hooked: lod_probe= counts the verdicts' flips, lod_hold= holds the LOD origin "
                          "(the walk's through the fade hook +0x7857A1)"
        : found         ? "found but NOT hooked: lod_probe= and lod_hold= do nothing"
                        : "NOT found (other bytes): lod_probe= and lod_hold= do nothing");
}

void Unhook() {
    g_hooked.store(false, std::memory_order_release);
    g_entryHook = {};
    g_occlusionHook = {};
    g_jobHook = {};
}

void Apply(bool there, const std::string& text) {
    const Words w = ParseWords(there, text);
    {
        std::lock_guard lock(g_wordsLock);
        if (g_applied && SameWords(w, g_words)) return;
        g_words = w;
        g_applied = true;
    }
    g_holdCm.store(w.holdCm, std::memory_order_relaxed);
    g_probe.store(w.probe, std::memory_order_relaxed);
    Log("sync stereo: LOD flicker words: lod_hold=%.1f (%s), lod_probe=%d (%s)", w.holdCm,
        !g_hooked.load()   ? "its places were NOT found: nothing changes"
        : w.holdCm > 0.0f ? "the LOD origin follows the eye lazily: head sway and turns smaller than this no "
                            "longer move a LOD or range boundary"
                          : "the game's LOD origin (the eye)",
        w.probe ? 1 : 0,
        !g_hooked.load() ? "its places were NOT found: nothing counted"
        : w.probe        ? "the proxies' range and occlusion flips counted (`LOD flicker 10 s:`)"
                         : "not counted");
}

void Log10s() {
    if (!g_hooked.load(std::memory_order_acquire)) return;
    const float hold = g_holdCm.load(std::memory_order_relaxed);
    const bool probe = g_probe.load(std::memory_order_relaxed);
    if (!probe && !(hold > 0.0f)) return;
    FlipWindow e, s;
    VerdictTally et, st;
    Sway sway;
    uint64_t walkHeld, jobHeld, jobOther;
    double siteGap;
    {
        std::lock_guard lock(g_lock);
        e = g_entries.Take();
        s = g_sets.Take();
        et = g_entryTally;
        st = g_setTally;
        sway = g_sway;
        walkHeld = g_walkHeld;
        jobHeld = g_jobHeld;
        jobOther = g_jobOther;
        siteGap = g_siteGap;
        g_entryTally = {};
        g_setTally = {};
        g_sway.Restart();
        g_walkHeld = g_jobHeld = g_jobOther = 0;
        g_siteGap = 0.0;
    }
    const double net = sway.Net();
    Log("sync stereo: LOD flicker 10 s: lod_hold=%.1f cm; the LOD origin (the eye) moved %.1f cm in %llu steps "
        "(net %.1f cm, back and forth %.1f cm), the origin handed on %.1f cm (at most %.1f cm from the eye; "
        "walk renders held %llu, cull jobs held %llu, %llu on other cameras; the two culling positions at most "
        "%.2f cm apart) | proxy entries: %llu looked at, %llu range changes (%.1f/s), %llu of them back within "
        "1 s (%.1f/s), %llu of %llu entries flipped twice or more (the most %llu) | proxy sets' occlusion: %llu "
        "looked at, %llu changes (%.1f/s), %llu back within 1 s (%.1f/s), %llu of %llu sets flipped twice or "
        "more (the most %llu)",
        hold, sway.path, U(sway.steps), net, sway.path > net ? sway.path - net : 0.0, sway.heldPath, sway.worstGap,
        U(walkHeld), U(jobHeld), U(jobOther), siteGap, U(et.visits), U(et.changes), et.changes / 10.0,
        U(et.flips), et.flips / 10.0, U(e.flickered), U(e.live), U(e.worst), U(st.visits), U(st.changes),
        st.changes / 10.0, U(st.flips), st.flips / 10.0, U(s.flickered), U(s.live), U(s.worst));
}

}  // namespace tsv::syncstereo::lodflicker
