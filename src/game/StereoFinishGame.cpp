// Native stereo, the last open items (StereoFinish.h, docs/NATIVE-STEREO.md B12-D), each off by
// default:
//   fog_history=1   each eye its own fog history
//   fog_rays=1      the right eye's fog from its own position
//   own_proxy=1     the right render its own proxy upload buffers
//   particle_eye=1  the GPU particles' camera at the right eye (with particles=1)
//   fog_composite=1 the right render's fog composite reads the right eye's own fog shadowing

#include "game/StereoFinishGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <iterator>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/StereoBuffers.h"

namespace tsv::syncstereo::finish {
namespace {

uintptr_t g_base = 0;
Places g_places;

safetyhook::MidHook g_fogEnterHook, g_fogLeaveHook;
std::atomic<bool> g_fogHooked{false};
safetyhook::MidHook g_fogRowsHook, g_fogOriginHook, g_fogSunHook, g_cascadeHook;
std::atomic<bool> g_raysHooked{false};
safetyhook::MidHook g_particlePositionHook, g_particleOriginHook;
std::atomic<bool> g_particlesHooked{false};
safetyhook::MidHook g_compositeHook;
std::atomic<bool> g_compositeHooked{false};
// fix/ship-flicker (2026-12-14): the composite's places found (the fog hooked too). Its hook is
// made only while fog_composite=1 and taken out at fog_composite=0: with the word at 0 nothing of
// ours sits in the composite's path (it was there read-only from 7f8abc7c on, the suspect of the
// owner's 16:20 shadow flicker).
bool g_compositeFound = false;

std::mutex g_wordsLock;
Words g_words;  // under g_wordsLock
bool g_applied = false;
std::atomic<bool> g_fogHistory{false};
std::atomic<bool> g_fogRays{false};
std::atomic<bool> g_ownProxy{false};
std::atomic<bool> g_particleEye{false};
std::atomic<bool> g_fogComposite{false};

// The second render (BeforeSecond .. AfterSecond), and the right eye's offset when folded.
std::atomic<bool> g_inSecond{false};
std::atomic<bool> g_folded{false};
std::atomic<float> g_d[3] = {};

// --- The fog's state ---------------------------------------------------------------------------------
// The right eye's six fog textures (made by the game's own +0x607730 on this block; Final and
// Light released again at once, only the four histories kept), in the game's slot order.
alignas(16) uint8_t g_fogBlock[kFogTextureCount][kTextureObject] = {};
std::atomic<bool> g_fogMade{false};
std::atomic<bool> g_fogFailed{false};
std::atomic<uint64_t> g_fogMadeFor{0};   // the game's four histories (a set's hash) when made
std::atomic<uint64_t> g_fogLastSeen{0};  // ... as the last pass saw them
std::atomic<int> g_lastP[2] = {-1, -1};  // each eye's parity at its last pass
std::atomic<uint32_t> g_rightLastCounter{0};

// The pass now running (one at a time: the left render's jobs are done before the second's).
std::atomic<DWORD> g_fogThread{0};
std::atomic<bool> g_fogSwapped{false};    // our histories swapped in for it
alignas(16) uint8_t g_fogSaved[4][kTextureObject] = {};  // the game's, while ours are in
std::atomic<bool> g_fogRaysNow{false};    // it is given the unfolded camera
std::atomic<int> g_fogPassP{0};           // the parity the running pass took

// The right render's fog pass as it left (fix/ns-canopy-light): its ShadowAccum pair in slot order,
// the frame counter and the parity it ran at. Written at its end, read by that render's composite
// (later, any thread): published by g_rightOutCounter (0 while being written).
alignas(16) uint8_t g_rightOut[2][kTextureObject] = {};
std::atomic<uint32_t> g_rightOutCounter{0};
std::atomic<int> g_rightOutP{0};

// --- The proxy buffers ---------------------------------------------------------------------------------
alignas(16) uint8_t g_proxy[kProxyBufferCount][stereobuf::kBufferObject] = {};
bool g_proxyMade = false;
bool g_proxyFailed = false;
stereobuf::ObjectSwap g_proxySwap[kProxyBufferCount];

// --- The counters (any thread) -----------------------------------------------------------------------------
struct Counts {
    std::atomic<uint64_t> fogLeft{0}, fogLeftSwaps{0}, fogRight{0}, fogRightSwaps{0};
    std::atomic<uint64_t> fogNoHistory{0}, fogStale{0}, fogRemade{0}, fogOther{0};
    std::atomic<uint64_t> raysRight{0}, raysCascades{0};
    std::atomic<uint64_t> proxyIn{0}, proxyBack{0}, proxyRefused{0}, proxyRemade{0};
    std::atomic<uint64_t> particlePositions{0}, particleOrigins{0}, particleOther{0};
    // The composite (counted with fog_history=1, the word or not: the probe of the canopy light).
    std::atomic<uint64_t> compositeLeft{0}, compositeRightOther{0}, compositeReplaced{0},
        compositeBadSlot{0}, compositeOtherCamera{0}, compositeOwnAlready{0};
};
Counts g_n;

// --- Memory, guarded ------------------------------------------------------------------------------

bool CopyGuarded(void* to, const void* from, size_t size) {
    __try {
        std::memcpy(to, from, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Read(uintptr_t at, void* out, size_t size) {
    if (at < 0x10000) return false;
    return CopyGuarded(out, reinterpret_cast<const void*>(at), size);
}

bool Write(uintptr_t at, const void* in, size_t size) {
    if (at < 0x10000) return false;
    return CopyGuarded(reinterpret_cast<void*>(at), in, size);
}

uintptr_t MainCamera() {
    uintptr_t main = 0;
    Read(g_base + kMainCamera, &main, sizeof(main));
    return main;
}

uint32_t Counter() {
    uint32_t c = 0;
    Read(g_base + kFrameCounter, &c, sizeof(c));
    return c;
}

unsigned long long Take(std::atomic<uint64_t>& n) {
    return static_cast<unsigned long long>(n.exchange(0, std::memory_order_relaxed));
}

void Offset(float d[3]) {
    for (int i = 0; i < 3; ++i) d[i] = g_d[i].load(std::memory_order_relaxed);
}

void AddOffset(safetyhook::Xmm& reg) {
    float d[3];
    Offset(d);
    float v[4];
    std::memcpy(v, reg.f32, sizeof(v));
    EyeOrigin(v, d);
    std::memcpy(reg.f32, v, sizeof(v));
}

// --- The fog -----------------------------------------------------------------------------------------

uintptr_t FogSlots() {
    return g_base + kAaObject + kFogHistory;
}

// The four history slots' pool handles (+0x10), as an order-free hash: the same textures in
// any order give the same value.
uint64_t HandleSet(const uint8_t (&slots)[4][kTextureObject]) {
    uint64_t sum = 0, x = 0;
    for (const auto& s : slots) {
        uint64_t h = 0;
        std::memcpy(&h, s + 0x10, 8);
        sum += h;
        x ^= h * 0x9E3779B97F4A7C15ull;
    }
    return sum ^ (x << 1);
}

bool Made(const uint8_t* object) {
    uint32_t v = 0;
    std::memcpy(&v, object + 4, 4);
    return (v >> 31) != 0;
}

void SwapPairs(uint8_t (&slots)[4][kTextureObject]) {
    uint8_t t[kTextureObject];
    for (int k = 0; k < 4; k += 2) {
        std::memcpy(t, slots[k], kTextureObject);
        std::memcpy(slots[k], slots[k + 1], kTextureObject);
        std::memcpy(slots[k + 1], t, kTextureObject);
    }
}

using MakeFog = void(__fastcall*)(uintptr_t);
using ReleaseTexture = void(__fastcall*)(void*);

// Game thread (BeforeSecond): the right eye's own textures, made by the game's own function on
// our block (it writes only this + 0xF030 .. + 0xF0EF; anything there already made it releases
// first, as it does for its own). Again when the game made its own again (a quality change).
void MakeFogTextures() {
    if (g_fogFailed.load(std::memory_order_relaxed)) return;
    uint8_t game[4][kTextureObject];
    if (!Read(FogSlots(), game, sizeof(game))) return;
    for (const auto& s : game) {
        if (!Made(s)) return;  // the game has none yet
    }
    const uint64_t set = HandleSet(game);
    if (g_fogMade.load(std::memory_order_acquire) &&
        g_fogMadeFor.load(std::memory_order_relaxed) == set) {
        return;
    }
    const bool again = g_fogMade.load(std::memory_order_relaxed);
    g_fogMade.store(false, std::memory_order_release);
    bool ok = true;
    __try {
        reinterpret_cast<MakeFog>(g_base + kFogMake)(reinterpret_cast<uintptr_t>(g_fogBlock) -
                                                     kFogTextures);
        // Final and Light are the game's own between the passes: ours are not used.
        for (int i = 0; i < 2; ++i) {
            if (Made(g_fogBlock[i])) {
                reinterpret_cast<ReleaseTexture>(g_base + kTextureRelease)(g_fogBlock[i]);
            }
            std::memset(g_fogBlock[i], 0, kTextureObject);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    for (int i = 2; ok && i < kFogTextureCount; ++i) ok = Made(g_fogBlock[i]);
    if (!ok) {
        g_fogFailed.store(true, std::memory_order_relaxed);
        Log("sync stereo: B12-D fog_history: the right eye's fog textures could NOT be made: off "
            "for this run");
        return;
    }
    g_fogMadeFor.store(set, std::memory_order_relaxed);
    g_lastP[1].store(-1, std::memory_order_relaxed);
    g_rightLastCounter.store(0, std::memory_order_relaxed);  // its first pass: no history
    g_fogMade.store(true, std::memory_order_release);
    if (again) g_n.fogRemade.fetch_add(1, std::memory_order_relaxed);
    Log("sync stereo: B12-D fog_history: the right eye's four fog history textures %s (the "
        "game's own +0x%X)",
        again ? "made again (the game made its own again)" : "made", kFogMake);
}

// +0x63C2A3 (kFogEnter): the fog pass starts; rcx is the camera.
void OnFogEnter(SafetyHookContext& ctx) {
    const bool history = g_fogHistory.load(std::memory_order_relaxed);
    bool rays = false;
    rays = g_fogRays.load(std::memory_order_relaxed);
    if (!history && !rays) return;
    const uintptr_t camera = static_cast<uintptr_t>(ctx.rcx);
    if (!camera || camera != MainCamera()) {
        g_n.fogOther.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const bool right = g_inSecond.load(std::memory_order_acquire);
    g_fogThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    g_fogRaysNow.store(rays && right && g_folded.load(std::memory_order_acquire),
                       std::memory_order_release);
    g_fogSwapped.store(false, std::memory_order_relaxed);
    if (!history) return;

    int32_t p = 0;
    uint8_t slots[4][kTextureObject];
    if (!Read(g_base + kFogParity, &p, sizeof(p)) || !Read(FogSlots(), slots, sizeof(slots))) {
        return;
    }
    p &= 1;
    g_fogPassP.store(p, std::memory_order_relaxed);
    // The game made its textures again: no eye's order is known any more.
    const uint64_t set = HandleSet(slots);
    if (g_fogLastSeen.exchange(set, std::memory_order_relaxed) != set) {
        g_lastP[0].store(-1, std::memory_order_relaxed);
        g_lastP[1].store(-1, std::memory_order_relaxed);
    }
    if (!right) {
        // The left eye: the game's own pair, laid out so that slot p holds its last write.
        if (FogSwapWanted(g_lastP[0].load(std::memory_order_relaxed), p)) {
            SwapPairs(slots);
            if (Write(FogSlots(), slots, sizeof(slots))) {
                g_n.fogLeftSwaps.fetch_add(1, std::memory_order_relaxed);
            }
        }
        g_lastP[0].store(p, std::memory_order_relaxed);
        g_n.fogLeft.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    // The right eye: its own pair swapped in for this pass.
    if (!g_fogMade.load(std::memory_order_acquire) ||
        g_fogMadeFor.load(std::memory_order_relaxed) != set) {
        g_n.fogStale.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    uint8_t ours[4][kTextureObject];
    std::memcpy(ours, g_fogBlock[2], sizeof(ours));
    if (FogSwapWanted(g_lastP[1].load(std::memory_order_relaxed), p)) {
        SwapPairs(ours);
        g_n.fogRightSwaps.fetch_add(1, std::memory_order_relaxed);
    }
    std::memcpy(g_fogSaved, slots, sizeof(slots));
    if (!Write(FogSlots(), ours, sizeof(ours))) return;
    std::memcpy(g_fogBlock[2], ours, sizeof(ours));
    g_fogSwapped.store(true, std::memory_order_release);
    g_lastP[1].store(p, std::memory_order_relaxed);
    // Its own history is good only when its last pass was the tick before (B5 rewinds the stamp
    // for the right eye in any case): else the pass starts it over, as the game's own stamp test
    // does for a frame it missed (+0x63D33E: the stamp other than counter - 1).
    const uint32_t counter = Counter();
    if (g_rightLastCounter.exchange(counter, std::memory_order_relaxed) != counter - 1) {
        const uint32_t none = counter + 1;
        Write(g_base + kFogStamp, &none, sizeof(none));
        g_n.fogNoHistory.fetch_add(1, std::memory_order_relaxed);
    }
    g_n.fogRight.fetch_add(1, std::memory_order_relaxed);
}

}  // namespace

bool FogOwnNow() {
    return g_fogSwapped.load(std::memory_order_acquire) &&
           g_fogThread.load(std::memory_order_relaxed) == GetCurrentThreadId();
}

namespace {

bool FogRaysHere() {
    return g_fogRaysNow.load(std::memory_order_acquire) &&
           g_fogThread.load(std::memory_order_relaxed) == GetCurrentThreadId();
}

// +0x63C4F5 (kFogRows): the inverse relative VP's rows in xmm11, xmm9, xmm12, xmm13.
void OnFogRows(SafetyHookContext& ctx) {
    if (!FogRaysHere()) return;
    float d[3];
    Offset(d);
    for (auto* reg : {&ctx.xmm11, &ctx.xmm9, &ctx.xmm12, &ctx.xmm13}) {
        float row[4];
        std::memcpy(row, reg->f32, sizeof(row));
        UnfoldInverseRow(row, d);
        std::memcpy(reg->f32, row, sizeof(row));
    }
    g_n.raysRight.fetch_add(1, std::memory_order_relaxed);
}

// +0x63CA89 (kFogOrigin): the origin in xmm8, to the constants.
void OnFogOrigin(SafetyHookContext& ctx) {
    if (FogRaysHere()) AddOffset(ctx.xmm8);
}

// +0x63CE28 (kFogSunOrigin): the origin in xmm1, to the sun's shadow set-up.
void OnFogSunOrigin(SafetyHookContext& ctx) {
    if (FogRaysHere()) AddOffset(ctx.xmm1);
}

// +0x64F27A (kCascadeOrigin): +0x64F260 read the camera's (r8) origin into xmm2; only for the
// fog pass running on this thread.
void OnCascadeOrigin(SafetyHookContext& ctx) {
    if (!FogRaysHere() || static_cast<uintptr_t>(ctx.r8) != MainCamera()) return;
    AddOffset(ctx.xmm2);
    g_n.raysCascades.fetch_add(1, std::memory_order_relaxed);
}


// +0x63D54B (kFogLeave): the pass is done; the game's textures back, ours kept as they are now.
void OnFogLeave(SafetyHookContext&) {
    if (g_fogThread.load(std::memory_order_relaxed) != GetCurrentThreadId()) return;
    g_fogRaysNow.store(false, std::memory_order_release);
    if (g_fogSwapped.exchange(false, std::memory_order_acq_rel)) {
        uint8_t ours[4][kTextureObject];
        if (Read(FogSlots(), ours, sizeof(ours))) {
            std::memcpy(g_fogBlock[2], ours, sizeof(ours));
            // fix/ns-canopy-light: what this render's composite should read.
            g_rightOutCounter.store(0, std::memory_order_release);
            std::memcpy(g_rightOut, ours, sizeof(g_rightOut));
            g_rightOutP.store(g_fogPassP.load(std::memory_order_relaxed), std::memory_order_relaxed);
            g_rightOutCounter.store(Counter(), std::memory_order_release);
        }
        Write(FogSlots(), g_fogSaved, sizeof(g_fogSaved));
    }
    g_fogThread.store(0, std::memory_order_relaxed);
}

// --- The fog's composite (fix/ns-canopy-light) ----------------------------------------------------------

// +0x741D93 (kCompositeRead): the composite loaded ShadowAccum[1 - p] into xmm0, xmm1; rcx is
// (1 - p) * 0x20, rbx the camera.
void OnCompositeRead(SafetyHookContext& ctx) {
    if (!g_fogHistory.load(std::memory_order_relaxed)) return;
    if (static_cast<uintptr_t>(ctx.rbx) != MainCamera()) {
        g_n.compositeOtherCamera.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const uint32_t counter = Counter();
    const uint32_t at = g_rightOutCounter.load(std::memory_order_acquire);
    const CompositeRead v = CompositeVerdict(at != 0, at, g_rightOutP.load(std::memory_order_relaxed),
                                             counter, static_cast<uint64_t>(ctx.rcx));
    if (v == CompositeRead::BadSlot) {
        g_n.compositeBadSlot.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (v == CompositeRead::NotOurs) {
        // The left render's (or a right render without its own fog pass).
        (g_inSecond.load(std::memory_order_acquire) ? g_n.compositeRightOther : g_n.compositeLeft)
            .fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const int slot = static_cast<int>(ctx.rcx >> 5);
    uint8_t loaded[kTextureObject];
    std::memcpy(loaded, ctx.xmm0.u8, 16);
    std::memcpy(loaded + 16, ctx.xmm1.u8, 16);
    if (std::memcmp(loaded, g_rightOut[slot], kTextureObject) == 0) {
        g_n.compositeOwnAlready.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (!g_fogComposite.load(std::memory_order_relaxed)) {
        g_n.compositeRightOther.fetch_add(1, std::memory_order_relaxed);  // the probe: the left eye's
        return;
    }
    std::memcpy(ctx.xmm0.u8, g_rightOut[slot], 16);
    std::memcpy(ctx.xmm1.u8, g_rightOut[slot] + 16, 16);
    g_n.compositeReplaced.fetch_add(1, std::memory_order_relaxed);
}

// --- The proxy buffers ---------------------------------------------------------------------------------

using BufferCtor = void*(__fastcall*)(void*);
using BufferAlloc = void(__fastcall*)(void*, int, int, int, int, int);

bool MakeProxy() {
    if (g_proxyMade) return true;
    if (g_proxyFailed) return false;
    bool ok = true;
    for (int i = 0; ok && i < kProxyBufferCount; ++i) {
        const ProxyBuffer& b = kProxyBuffers[i];
        __try {
            reinterpret_cast<BufferCtor>(g_base + kBufferCtor)(g_proxy[i]);
            reinterpret_cast<BufferAlloc>(g_base + kBufferAlloc)(g_proxy[i], b.stride, b.count,
                                                                  b.r9, b.flags, b.tag);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ok = false;
        }
        ok = ok && stereobuf::ReadU64(g_proxy[i]) != 0;
    }
    if (!ok) {
        g_proxyFailed = true;
        Log("sync stereo: B12-D own_proxy: the right render's proxy buffers could NOT be made: "
            "off for this run");
        return false;
    }
    g_proxyMade = true;
    Log("sync stereo: B12-D own_proxy: the right render's four proxy upload buffers made (%s, "
        "%s, %s, %s)",
        kProxyBuffers[0].name, kProxyBuffers[1].name, kProxyBuffers[2].name,
        kProxyBuffers[3].name);
    return true;
}

void ProxyIn() {
    if (!g_places.proxy || !g_ownProxy.load(std::memory_order_relaxed) || !MakeProxy()) return;
    for (int i = 0; i < kProxyBufferCount; ++i) {
        const uintptr_t at = g_base + kProxyObject + kProxyBuffers[i].offset;
        uint8_t slot[stereobuf::kBufferObject];
        if (!Read(at, slot, sizeof(slot))) {
            g_n.proxyRefused.fetch_add(1, std::memory_order_relaxed);
            continue;
        }
        if (stereobuf::InstallObject(slot, g_proxy[i], &g_proxySwap[i]) != stereobuf::Swap::Done) {
            g_n.proxyRefused.fetch_add(1, std::memory_order_relaxed);
            continue;
        }
        if (!Write(at, slot, sizeof(slot))) {
            g_proxySwap[i].installed = false;
            g_n.proxyRefused.fetch_add(1, std::memory_order_relaxed);
            continue;
        }
        g_n.proxyIn.fetch_add(1, std::memory_order_relaxed);
    }
}

void ProxyBack() {
    for (int i = 0; i < kProxyBufferCount; ++i) {
        if (!g_proxySwap[i].installed) continue;
        const uintptr_t at = g_base + kProxyObject + kProxyBuffers[i].offset;
        uint8_t slot[stereobuf::kBufferObject];
        if (!Read(at, slot, sizeof(slot))) {
            g_proxySwap[i].installed = false;
            continue;
        }
        if (stereobuf::RestoreObject(slot, g_proxy[i], &g_proxySwap[i])) {
            Write(at, slot, sizeof(slot));
            g_n.proxyBack.fetch_add(1, std::memory_order_relaxed);
        } else {
            g_n.proxyRemade.fetch_add(1, std::memory_order_relaxed);  // the game's own, left
        }
    }
}


// --- The particles -----------------------------------------------------------------------------------

bool ParticleHere(uintptr_t camera) {
    if (!g_particleEye.load(std::memory_order_relaxed) ||
        !g_inSecond.load(std::memory_order_acquire) || !g_folded.load(std::memory_order_acquire)) {
        return false;
    }
    if (camera != MainCamera()) {
        g_n.particleOther.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    return true;
}

// +0x74F36E (kParticlePosition): the camera's position row in xmm10 (r14 the camera).
void OnParticlePosition(SafetyHookContext& ctx) {
    if (!ParticleHere(static_cast<uintptr_t>(ctx.r14))) return;
    AddOffset(ctx.xmm10);
    g_n.particlePositions.fetch_add(1, std::memory_order_relaxed);
}

// +0x74F66E (kParticleOrigin): the camera's origin in xmm1.
void OnParticleOrigin(SafetyHookContext& ctx) {
    if (!ParticleHere(static_cast<uintptr_t>(ctx.r14))) return;
    AddOffset(ctx.xmm1);
    g_n.particleOrigins.fetch_add(1, std::memory_order_relaxed);
}


const char* State(bool hooked, bool on, const char* what) {
    return !hooked ? "its places were NOT found: nothing changes" : on ? what : "as before";
}

}  // namespace

void SetCompositeHook(bool want);

void Hook(uintptr_t base, const Places& places) {
    g_base = base;
    g_places = places;
    if (places.fog) {
        g_fogEnterHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kFogEnter), &OnFogEnter);
        g_fogLeaveHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kFogLeave), &OnFogLeave);
        const bool both = g_fogEnterHook && g_fogLeaveHook;
        if (!both) {
            g_fogEnterHook = {};
            g_fogLeaveHook = {};
        }
        g_fogHooked.store(both, std::memory_order_release);
    }
    Log("sync stereo: B12-D places: the fog pass (+0x%X, its textures +0x%X, its parity +0x%X) %s",
        kFogPass, kFogMake, kFogParity,
        g_fogHooked.load() ? "found and hooked" : places.fog ? "found but NOT hooked" : "NOT found");
    if (g_fogHooked.load()) {
        g_fogRowsHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kFogRows), &OnFogRows);
        g_fogOriginHook =
            safetyhook::create_mid(reinterpret_cast<void*>(base + kFogOrigin), &OnFogOrigin);
        g_fogSunHook =
            safetyhook::create_mid(reinterpret_cast<void*>(base + kFogSunOrigin), &OnFogSunOrigin);
        g_cascadeHook =
            safetyhook::create_mid(reinterpret_cast<void*>(base + kCascadeOrigin), &OnCascadeOrigin);
        const bool all = g_fogRowsHook && g_fogOriginHook && g_fogSunHook && g_cascadeHook;
        if (!all) {
            g_fogRowsHook = {};
            g_fogOriginHook = {};
            g_fogSunHook = {};
            g_cascadeHook = {};
        }
        g_raysHooked.store(all, std::memory_order_release);
    }
    Log("sync stereo: B12-D places: the fog's rays (+0x%X, +0x%X, +0x%X, the cascades' +0x%X) %s",
        kFogRows, kFogOrigin, kFogSunOrigin, kCascadeOrigin,
        g_raysHooked.load() ? "hooked" : "NOT hooked");
    g_compositeFound = g_fogHooked.load() && places.composite;
    Log("sync stereo: ns-canopy places: the fog's composite (+0x%X, its read of ShadowAccum[1 - p] "
        "+0x%X, its cut +0x%X) %s",
        kComposite, kCompositeRead, kCompositeCut,
        g_compositeFound   ? "found (hooked only while fog_composite=1)"
        : places.composite ? "found but the fog is NOT hooked (fog_composite= does nothing)"
                           : "NOT found (fog_composite= does nothing)");
    SetCompositeHook(g_fogComposite.load(std::memory_order_relaxed));  // words read before
    Log("sync stereo: B12-D places: the proxy upload buffers (+0x%X) %s", kProxyObject,
        places.proxy ? "found" : "NOT found");
    if (places.particles) {
        g_particlePositionHook = safetyhook::create_mid(
            reinterpret_cast<void*>(base + kParticlePosition), &OnParticlePosition);
        g_particleOriginHook = safetyhook::create_mid(
            reinterpret_cast<void*>(base + kParticleOrigin), &OnParticleOrigin);
        const bool all = g_particlePositionHook && g_particleOriginHook;
        if (!all) {
            g_particlePositionHook = {};
            g_particleOriginHook = {};
        }
        g_particlesHooked.store(all, std::memory_order_release);
    }
    Log("sync stereo: B12-D places: the particles' camera (+0x%X) %s", kParticleCamera,
        g_particlesHooked.load() ? "found and hooked"
        : places.particles       ? "found but NOT hooked"
                                 : "NOT found");
}

// fog_composite=: the composite's hook made at 1 and taken out at 0 (fix/ship-flicker).
void SetCompositeHook(bool want) {
    if (want == g_compositeHooked.load(std::memory_order_acquire) || !g_compositeFound) return;
    if (want) {
        g_compositeHook = safetyhook::create_mid(
            reinterpret_cast<void*>(g_base + kCompositeRead), &OnCompositeRead);
        g_compositeHooked.store(static_cast<bool>(g_compositeHook), std::memory_order_release);
        Log("sync stereo: ns-canopy: the fog composite's hook (+0x%X) %s", kCompositeRead,
            g_compositeHooked.load() ? "made (fog_composite=1)" : "FAILED to be made");
    } else {
        g_compositeHooked.store(false, std::memory_order_release);
        g_compositeHook = {};
        Log("sync stereo: ns-canopy: the fog composite's hook (+0x%X) taken out (fog_composite=0): "
            "the composite runs as the game's",
            kCompositeRead);
    }
}

void Unhook() {
    g_compositeHook = {};
    g_compositeHooked.store(false, std::memory_order_release);
    g_compositeFound = false;
    g_fogEnterHook = {};
    g_fogLeaveHook = {};
    g_fogHooked.store(false, std::memory_order_release);
    g_fogRowsHook = {};
    g_fogOriginHook = {};
    g_fogSunHook = {};
    g_cascadeHook = {};
    g_raysHooked.store(false, std::memory_order_release);
    g_particlePositionHook = {};
    g_particleOriginHook = {};
    g_particlesHooked.store(false, std::memory_order_release);
    g_places = {};
}

void Apply(bool there, const std::string& text) {
    const Words w = ParseWords(there, text);
    {
        std::lock_guard lock(g_wordsLock);
        if (g_applied && SameWords(w, g_words)) return;
        g_words = w;
    }
    g_applied = true;
    if (w.fogHistory != g_fogHistory.load(std::memory_order_relaxed)) {
        // A change: no eye's order is known, and the right eye's history starts over.
        g_lastP[0].store(-1, std::memory_order_relaxed);
        g_lastP[1].store(-1, std::memory_order_relaxed);
        g_rightLastCounter.store(0, std::memory_order_relaxed);
    }
    g_fogHistory.store(w.fogHistory, std::memory_order_relaxed);
    Log("sync stereo: B12-D words: fog_history=%d (%s)", w.fogHistory ? 1 : 0,
        State(g_fogHooked.load(), w.fogHistory, "each eye its own fog history"));
    g_fogRays.store(w.fogRays, std::memory_order_relaxed);
    Log("sync stereo: B12-D words: fog_rays=%d (%s)", w.fogRays ? 1 : 0,
        State(g_raysHooked.load(), w.fogRays, "the right eye's fog from its own position"));
    g_ownProxy.store(w.ownProxy, std::memory_order_relaxed);
    Log("sync stereo: B12-D words: own_proxy=%d (%s)", w.ownProxy ? 1 : 0,
        State(g_places.proxy, w.ownProxy, "the right render its own proxy upload buffers"));
    g_particleEye.store(w.particleEye, std::memory_order_relaxed);
    Log("sync stereo: B12-D words: particle_eye=%d (%s)", w.particleEye ? 1 : 0,
        State(g_particlesHooked.load(), w.particleEye,
              "the right eye's particles at its own position (needs particles=1)"));
    g_fogComposite.store(w.fogComposite, std::memory_order_relaxed);
    SetCompositeHook(w.fogComposite);
    Log("sync stereo: ns-canopy words: fog_composite=%d (%s)", w.fogComposite ? 1 : 0,
        !g_compositeFound ? "its places were NOT found: nothing changes"
        : !w.fogComposite ? "no hook in the fog composite: the right render's composite reads the "
                            "game's slot, the left eye's sun shadowing of the tick before (as before)"
        : !g_compositeHooked.load() ? "its hook could NOT be made: nothing changes"
        : !w.fogHistory           ? "needs fog_history=1: nothing changes without it"
                                  : "the right render's fog composite reads the sun shadowing its "
                                    "own fog pass wrote; its cut path sees no cut of ours");
}

void BeforeSecond(bool folded, const float d[3]) {
    if (folded && d) {
        for (int i = 0; i < 3; ++i) g_d[i].store(d[i], std::memory_order_relaxed);
    }
    g_folded.store(folded && d, std::memory_order_release);
    if (g_fogHooked.load(std::memory_order_acquire) && g_fogHistory.load(std::memory_order_relaxed)) {
        MakeFogTextures();
    }
    ProxyIn();
    g_inSecond.store(true, std::memory_order_release);
}

void AfterSecond() {
    g_inSecond.store(false, std::memory_order_release);
    g_folded.store(false, std::memory_order_release);
    ProxyBack();
}

void Log10s() {
    Counts& n = g_n;
    if (g_fogHistory.load()) {
        Log("sync stereo: B12-D 10 s: fog_history=1%s: %llu left passes (%llu laid out again), "
            "%llu right passes on their own textures (%llu laid out again, %llu started over), "
            "%llu not made yet or the game's remade, %llu made again, %llu on another camera",
            g_fogHooked.load() ? "" : " (NOT hooked)", Take(n.fogLeft), Take(n.fogLeftSwaps),
            Take(n.fogRight), Take(n.fogRightSwaps), Take(n.fogNoHistory), Take(n.fogStale),
            Take(n.fogRemade), Take(n.fogOther));
    }
    if (g_fogRays.load()) {
        Log("sync stereo: B12-D 10 s: fog_rays=1%s: %llu right passes unfolded (%llu cascade "
            "origins)",
            g_raysHooked.load() ? "" : " (NOT hooked)", Take(n.raysRight), Take(n.raysCascades));
    }
    if (g_ownProxy.load()) {
        Log("sync stereo: B12-D 10 s: own_proxy=1%s: %llu in, %llu back, %llu refused, %llu the "
            "game's remade",
            g_places.proxy ? "" : " (NOT found)", Take(n.proxyIn), Take(n.proxyBack),
            Take(n.proxyRefused), Take(n.proxyRemade));
    }
    if (g_fogHistory.load() && g_compositeHooked.load()) {
        Log("sync stereo: ns-canopy 10 s: fog_composite=%d: the fog composite's sun shadowing: %llu "
            "left renders (the left eye's own), %llu right renders given the right eye's own, %llu "
            "right renders reading the LEFT eye's (%s), %llu already the right eye's, %llu with an "
            "odd slot, %llu on another camera",
            g_fogComposite.load() ? 1 : 0, Take(n.compositeLeft), Take(n.compositeReplaced),
            Take(n.compositeRightOther),
            g_fogComposite.load() ? "no own fog pass this tick" : "the canopy light's cause",
            Take(n.compositeOwnAlready), Take(n.compositeBadSlot), Take(n.compositeOtherCamera));
    }
    if (g_particleEye.load()) {
        Log("sync stereo: B12-D 10 s: particle_eye=1%s: %llu positions, %llu origins, %llu on "
            "another camera",
            g_particlesHooked.load() ? "" : " (NOT hooked)", Take(n.particlePositions),
            Take(n.particleOrigins), Take(n.particleOther));
    }
}

}  // namespace tsv::syncstereo::finish
