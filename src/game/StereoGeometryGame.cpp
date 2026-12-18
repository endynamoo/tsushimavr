// Native stereo, workstream B (StereoGeometry.h, docs/NATIVE-STEREO.md B12-B): the right eye's
// sun and moon query (sky_query=1) and each eye's own off-axis frustum (eye_frustum=1).

#include "game/StereoGeometryGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/LodFlickerGame.h"
#include "game/StereoProfile.h"
#include "game/StereoProfileGame.h"
#include "render/FsrFrameGenGame.h"
#include "render/GameFrameGenGame.h"
#include "render/UpscaleGame.h"
#include "xr/HeadTracking.h"

namespace tsv::syncstereo::geometry {
namespace {

uintptr_t g_base = 0;
safetyhook::MidHook g_skyHook;  // +0x7972A6, the sky query's hand-on (kSkyQueryHand)
std::atomic<bool> g_skyHooked{false};

std::mutex g_wordsLock;
Words g_words;  // under g_wordsLock
bool g_applied = false;
std::atomic<bool> g_skyQuery{false};
std::atomic<bool> g_eyeFrustum{false};
std::atomic<bool> g_occlusionOwn{false};
std::atomic<bool> g_fadeKeep{false};
std::atomic<bool> g_occlusionOff{false};  // B12-E
std::atomic<int> g_lodEye{kLodEyeOff};     // B12-F
std::atomic<float> g_lodScale{1.0f};      // B12-F
std::atomic<bool> g_lodScaleGiven{false};  // B13-profile: lod_scale= in native_stereo.txt
std::atomic<float> g_profileLod{1.0f};     // B13-profile: stereo_profile.txt's lod otherwise
std::atomic<int> g_lodAt{kLodAtWrite};     // far flicker: lod_at= (write by default since 2026-12-16)

// B12-F: the occlusion's camera paths (kLodSteady, kLodCurrent). Game thread only (frame view).
safetyhook::MidHook g_lodHooks[2];
std::atomic<bool> g_lodHooked{false};
LodCamera g_lodCams[2];        // each eye's last camera (its VP, origin, tick, parity)
LodChoice g_lodChoice;         // this render's (set at its first parity read)
LodCamera g_lodSource;         // ... and the camera it takes, copied then
uint32_t g_lodChoiceCounter = 0;
bool g_lodChoiceRight = false;
bool g_lodChoiceSet = false;
alignas(16) uint8_t g_lodFake[0x580] = {};  // what r12 points at instead of the camera
uintptr_t g_scaleCamera = 0;
ScaleTrack g_scaleTrack[3];
PairScales g_pairScales;  // fix/fg-pingpong-all: the left render's scales for the right one (PinToLeft)
SteadyBase g_steady[3];   // lod_steady=: the game's own scales held from moving in while pairs run
std::atomic<bool> g_lodSteady{true};
std::atomic<int> g_lodOnly{7};  // lod_only= (2026-12-16): which scales take lod_scale=
std::atomic<float> g_steadyBase{0.0f};  // +0x688's base as scaled (held or the game's), for the 10 s line
std::mutex g_scaleLock;  // g_scaleCamera, g_scaleTrack: the occlusion's hook and the callback's
// Far flicker (2026-12-15): the callback's end (lod_at=write) and two readers (the probe).
safetyhook::MidHook g_scalesEndHook;
safetyhook::MidHook g_rangeReadHooks[2];
std::atomic<bool> g_farHooked{false};
std::atomic<DWORD> g_occlusionThread{0};  // the thread of the last occlusion hook
std::atomic<float> g_scaleBase[3] = {};  // for the 10 s line
std::atomic<float> g_scaleNow[3] = {};

// 5. CPU occlusion (occlusion_own=1): the four reads of 1 - parity.
safetyhook::MidHook g_parityHooks[std::size(kParityReads)];
std::atomic<bool> g_occlusionHooked{false};
std::atomic<uint32_t> g_lastRight{0};    // the frame counter of the last second render
std::atomic<uint32_t> g_rightBefore{0};  // ... and of the one before it
// B12-E (occlusion_off=1): the cut word's test, sent to the cut path in pair ticks.
safetyhook::MidHook g_occlusionCutHook;
std::atomic<bool> g_occlusionCutHooked{false};

// 4. Object fades (fade_keep=1).
safetyhook::MidHook g_fadeHook;
std::atomic<bool> g_fadeHooked{false};
safetyhook::MidHook g_shadowFadeHook;           // B13 shadow fade (fade_keep=1 too)
std::atomic<bool> g_shadowFadeHooked{false};
std::atomic<uint8_t> g_ownCut{0};  // bit 0: we wrote the left eye's cut, bit 1 the right's

// The right eye's render (SetRight): its fold offset, cm.
std::atomic<bool> g_right{false};
std::atomic<float> g_d[3] = {};

// What each eye was last drawn with (eye_frustum=1): its tangents and the game's union.
struct Latch {
    std::atomic<bool> valid{false};
    std::atomic<float> tan[4] = {};
    std::atomic<float> unionH{0.0f};
    std::atomic<float> unionV{0.0f};
    std::atomic<uint64_t> tick{0};
};
Latch g_latch[2];
constexpr uint64_t kLatchFreshMs = 1000;  // an image older than this one: shown as before

// The 10 s counters (any thread).
struct Counts {
    std::atomic<uint64_t> skyRight{0};      // right-eye queries given back the fold
    std::atomic<uint64_t> skyOther{0};      // in the right render, on another camera
    std::atomic<uint64_t> skyLeft{0};       // outside the right render (left eye, as before)
    std::atomic<uint64_t> skyUnread{0};
    std::atomic<float> skyWorst{0.0f};      // the largest |c| given back (clip units)
    std::atomic<uint64_t> made[2] = {};     // VPs made the eye's own frustum
    std::atomic<uint64_t> notProduct{0};    // the VP was not slot 43's product of +0x140, +0x200
    std::atomic<uint64_t> noTangents{0};
    std::atomic<uint64_t> noProjection{0};  // the game's or the eye's projection not as expected
    std::atomic<uint64_t> shown[2] = {};    // images shown with their eye's frustum
    std::atomic<uint64_t> pinned[std::size(kParityReads)] = {};  // reads made the eye's own
    std::atomic<uint64_t> notReady{0};      // occlusion reads left as the game's (no pair before)
    std::atomic<uint64_t> fadeHidden{0};    // our own cuts hidden from the fade walk
    std::atomic<uint64_t> fadeGame{0};      // the game's own cuts, left as they are
    std::atomic<uint64_t> shadowFadeKept{0};  // B13: our cuts kept from zeroing the shadow fade
    std::atomic<uint64_t> shadowFadeGame{0};  // B13: the game's own cuts there, left
    std::atomic<uint64_t> occlCut[2] = {};  // B12-E: renders culled without the read-back
    std::atomic<uint64_t> occlKept{0};      // ... left as the game's (no pair the tick before)
    std::atomic<uint64_t> lodGiven[2] = {};  // B12-F: renders tested with the source's camera
    std::atomic<uint64_t> lodPinned{0};      // ... of them reading p, not 1 - p
    std::atomic<uint64_t> lodNoSource{0};    // pair renders without the source eye's camera
    std::atomic<uint64_t> lodNotPair{0};     // renders not a pair's (left as before)
    std::atomic<uint64_t> lodOtherCamera{0}; // r12 not the main camera
    std::atomic<uint64_t> scaleWrites{0};    // lod_scale= writes (the game's value changed)
    // Far flicker (2026-12-15).
    std::atomic<uint64_t> cbMain{0};         // +0x808C90 ran on the main camera
    std::atomic<uint64_t> cbOther{0};        // ... on another camera
    std::atomic<uint64_t> cbSameThread{0};   // ... (main) on the occlusion hook's thread
    std::atomic<uint64_t> cbScaled{0};       // ... (main) and lod_at=write wrote our scale there
    std::atomic<uint64_t> steadyHeld{0};     // renders whose game's own scale was below the held one (lod_steady)
    std::atomic<uint64_t> pairPinned{0};     // right renders' scales given the left render's of the tick
    std::atomic<uint64_t> pinDiffered{0};    // ... where the right render's own differed (both eyes' LOD apart)
    std::atomic<uint64_t> foundGame{0};      // occlusion hooks that found the game's own value
    std::atomic<uint64_t> occlRenders{0};    // occlusion hooks on the main camera
    std::atomic<uint64_t> seen[2][3] = {};   // readers (+0x809FE0, +0x80A020): ours, game's, other
};
Counts g_counts;

bool ReadBytes(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteBytes(uintptr_t address, const void* in, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(address), in, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void Worst(std::atomic<float>& worst, float value) {
    float now = worst.load(std::memory_order_relaxed);
    while (value > now && !worst.compare_exchange_weak(now, value, std::memory_order_relaxed)) {
    }
}

// +0x7972A6 (kSkyQueryHand): the sun's or moon's quad, its rows at [rsp+0x30..0x6F], about to
// be handed on; rbp is the camera. In the right eye's render the centre row gets back what the
// fold took, so the quad is a direction again, seen from the right eye.
void OnSkyHand(SafetyHookContext& ctx) {
    if (!g_skyQuery.load(std::memory_order_relaxed)) return;
    if (!g_right.load(std::memory_order_acquire)) {
        g_counts.skyLeft.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const uintptr_t camera = static_cast<uintptr_t>(ctx.rbp);
    uintptr_t main = 0;
    if (!ReadBytes(g_base + kMainCamera, &main, sizeof(main)) || !main || camera != main) {
        g_counts.skyOther.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    float rows[16], row[4];
    const uintptr_t at = static_cast<uintptr_t>(ctx.rsp) + kSkyCentreRow;
    if (!ReadBytes(camera + kViewProjRel, rows, sizeof(rows)) || !ReadBytes(at, row, sizeof(row))) {
        g_counts.skyUnread.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const float d[3] = {g_d[0].load(std::memory_order_relaxed),
                        g_d[1].load(std::memory_order_relaxed),
                        g_d[2].load(std::memory_order_relaxed)};
    float c[4];
    FoldTaken(rows, d, c);
    UnfoldCentre(row, c);
    if (!WriteBytes(at, row, sizeof(row))) {
        g_counts.skyUnread.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    g_counts.skyRight.fetch_add(1, std::memory_order_relaxed);
    Worst(g_counts.skyWorst, std::fmax(std::fmax(std::fabs(c[0]), std::fabs(c[1])), std::fabs(c[3])));
}

const char* LodEyeName(int mode) {
    return mode == kLodEyeLeft    ? "left"
           : mode == kLodEyeOwn   ? "own"
           : mode == kLodEyeRight ? "right"
                                  : "off";
}

uint32_t Counter() {
    uint32_t counter = 0;
    ReadBytes(g_base + kFrameCounter, &counter, sizeof(counter));
    return counter;
}

// B12-F lod_eye=: this render's choice, made at its first parity read (I == 0, where the
// register holds 1 - p). True when lod_eye= decides the reads of this render.
bool LodDecides(int I, uint32_t gameIndex, bool* pin) {
    const int mode = g_lodEye.load(std::memory_order_relaxed);
    const bool right = g_right.load(std::memory_order_acquire);
    const uint32_t counter = Counter();
    if (I == 0) {
        g_lodChoice = ChooseLod(mode, right, counter, g_lastRight.load(std::memory_order_relaxed),
                                (1u - gameIndex) & 1u, g_lodCams);
        g_lodSource = g_lodCams[g_lodChoice.source];
        g_lodChoiceCounter = counter;
        g_lodChoiceRight = right;
        g_lodChoiceSet = true;
        if (mode != kLodEyeOff && !g_lodChoice.active) {
            g_counts.lodNotPair.fetch_add(1, std::memory_order_relaxed);
        } else if (g_lodChoice.active && !g_lodChoice.have) {
            g_counts.lodNoSource.fetch_add(1, std::memory_order_relaxed);
        }
    }
    if (mode == kLodEyeOff || !g_lodChoiceSet || g_lodChoiceCounter != counter ||
        g_lodChoiceRight != right || !g_lodChoice.active) {
        return false;
    }
    *pin = g_lodChoice.have && g_lodChoice.pin;
    return true;
}

// One of the four `1 - [parity]` reads (kParityReads): the register holds 1 - p; with
// occlusion_own=1 and pairs in the tick before it becomes p, this eye's own read-back.
// lod_eye= (B12-F), when on in a pair tick, decides instead.
template <int I>
void OnParity(SafetyHookContext& ctx) {
    uintptr_t* reg = I == 2 ? &ctx.r15 : I == 3 ? &ctx.rdi : &ctx.rax;
    bool lodPin = false;
    if (LodDecides(I, static_cast<uint32_t>(*reg), &lodPin)) {  // B12-F: before occlusion_own
        if (lodPin) *reg = PinnedIndex(static_cast<uint32_t>(*reg), true);
        return;
    }
    if (!g_occlusionOwn.load(std::memory_order_relaxed)) return;
    const bool right = g_right.load(std::memory_order_acquire);
    if (!OwnDepthReady(Counter(), g_lastRight.load(std::memory_order_relaxed),
                       g_rightBefore.load(std::memory_order_relaxed), right)) {
        g_counts.notReady.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    *reg = PinnedIndex(static_cast<uint32_t>(*reg), true);
    g_counts.pinned[I].fetch_add(1, std::memory_order_relaxed);
}
constexpr void (*kParityHooks[])(SafetyHookContext&) = {&OnParity<0>, &OnParity<1>, &OnParity<2>,
                                                        &OnParity<3>};

// +0x9E5883 (kOcclusionCutTest), the test of the main camera's cut word: with occlusion_off=1,
// in both renders of a pair tick, the cut path (kOcclusionCutPath): the occlusion object sees
// no new depth read-back, so nothing is occlusion-culled in either eye (B12-E).
void OnOcclusionCut(SafetyHookContext& ctx) {
    if (!g_occlusionOff.load(std::memory_order_relaxed)) return;
    const bool right = g_right.load(std::memory_order_acquire);
    if (!CutOcclusion(true, right, Counter(), g_lastRight.load(std::memory_order_relaxed))) {
        g_counts.occlKept.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    ctx.rip = g_base + kOcclusionCutPath;
    g_counts.occlCut[right ? 1 : 0].fetch_add(1, std::memory_order_relaxed);
}

// B12-F lod_scale=: the main camera's three LOD distance scales, the game's value times x. The
// game writes them only when the settings change (+0x808C90): a value that is not ours is the
// game's new one.
float ScaleInForce() {
    return g_lodScaleGiven.load(std::memory_order_relaxed) ? g_lodScale.load(std::memory_order_relaxed)
                                                           : g_profileLod.load(std::memory_order_relaxed);
}

// Under g_scaleLock: scale k's value for this render, the right render of a pair tick getting the
// left render's (PinToLeft), and kept as written so the next look finds it as ours.
// Pairs run: the last second render was this tick or the one before.
bool PairsNow() {
    const uint32_t last = g_lastRight.load(std::memory_order_relaxed);
    return last != 0 && Counter() - last <= 2u;
}

// Under g_scaleLock: lod_steady='s held base for scale k (null: the game's own).
SteadyBase* SteadyFor(int k) { return g_lodSteady.load(std::memory_order_relaxed) ? &g_steady[k] : nullptr; }

// +0x688's base as scaled this render, and whether the game's own was held up.
void NoteSteady(float used, float game) {
    g_steadyBase.store(used, std::memory_order_relaxed);
    if (used > game * 1.0001f) g_counts.steadyHeld.fetch_add(1, std::memory_order_relaxed);
}

float Pin(int k, float want, bool count) {
    bool pinned = false, differed = false;
    const float v = PinToLeft(&g_pairScales, k, g_right.load(std::memory_order_acquire), Counter(), want, &pinned,
                              &differed);
    if (pinned) {
        g_scaleTrack[k].written = v;
        if (k == 0 && count) {
            g_counts.pairPinned.fetch_add(1, std::memory_order_relaxed);
            if (differed) g_counts.pinDiffered.fetch_add(1, std::memory_order_relaxed);
        }
    }
    return v;
}

void ApplyScale(uintptr_t camera) {
    std::lock_guard lock(g_scaleLock);
    g_occlusionThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    g_counts.occlRenders.fetch_add(1, std::memory_order_relaxed);
    if (camera != g_scaleCamera) {
        g_scaleCamera = camera;
        for (ScaleTrack& t : g_scaleTrack) t = {};
    }
    // B13-profile: native_stereo.txt's lod_scale= wins; without it, stereo_profile.txt's lod.
    const float scale = ScaleInForce();
    const int at = g_lodAt.load(std::memory_order_relaxed);
    bool game = false;
    for (int k = 0; k < 3; ++k) {
        float now = 0.0f;
        if (!ReadBytes(camera + kLodScaleAt[k], &now, sizeof(now)) || !(now > 0.0f)) continue;
        // Far flicker: the game wrote its own value since our last (+0x808C90 ran again).
        if (g_scaleTrack[k].have && now != g_scaleTrack[k].written) game = true;
        const float sk = (g_lodOnly.load(std::memory_order_relaxed) & (1 << k)) ? scale : 1.0f;  // lod_only=
        float want = NextScale(&g_scaleTrack[k], now, sk, SteadyFor(k), PairsNow());
        const bool here = at != kLodAtWrite || !g_farHooked.load();  // the mode in force writes and counts here
        if (k == 0 && sk > 0.0f && here) NoteSteady(want / sk, g_scaleTrack[0].base);
        want = Pin(k, want, here);
        if (want != now && WriteBytes(camera + kLodScaleAt[k], &want, sizeof(want))) {
            g_counts.scaleWrites.fetch_add(1, std::memory_order_relaxed);
        }
        g_scaleBase[k].store(g_scaleTrack[k].base, std::memory_order_relaxed);
        g_scaleNow[k].store(want, std::memory_order_relaxed);
    }
    if (game) g_counts.foundGame.fetch_add(1, std::memory_order_relaxed);
}

// Far flicker: +0x808DCC (kLodScalesEnd), the end of the camera's LOD-scale callback; rbx the
// camera. Counted always; with lod_at=write the main camera's three scales get ours here.
void OnScalesEnd(SafetyHookContext& ctx) {
    const uintptr_t camera = static_cast<uintptr_t>(ctx.rbx);
    uintptr_t main = 0;
    if (!ReadBytes(g_base + kMainCamera, &main, sizeof(main)) || !main || camera != main) {
        g_counts.cbOther.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    g_counts.cbMain.fetch_add(1, std::memory_order_relaxed);
    if (GetCurrentThreadId() == g_occlusionThread.load(std::memory_order_relaxed)) {
        g_counts.cbSameThread.fetch_add(1, std::memory_order_relaxed);
    }
    if (g_lodAt.load(std::memory_order_relaxed) != kLodAtWrite) return;
    std::lock_guard lock(g_scaleLock);
    if (camera != g_scaleCamera) {
        g_scaleCamera = camera;
        for (ScaleTrack& t : g_scaleTrack) t = {};
    }
    const float scale = ScaleInForce();
    for (int k = 0; k < 3; ++k) {
        float raw = 0.0f;
        if (!ReadBytes(camera + kLodScaleAt[k], &raw, sizeof(raw)) || !(raw > 0.0f)) continue;
        const float sk = (g_lodOnly.load(std::memory_order_relaxed) & (1 << k)) ? scale : 1.0f;  // lod_only=
        const float want = Pin(k, AtWrite(&g_scaleTrack[k], raw, sk, SteadyFor(k), PairsNow()), true);
        if (k == 0 && sk > 0.0f) NoteSteady(want / sk, raw);
        if (want != raw) WriteBytes(camera + kLodScaleAt[k], &want, sizeof(want));
        g_scaleBase[k].store(raw, std::memory_order_relaxed);
        g_scaleNow[k].store(want, std::memory_order_relaxed);
    }
    g_counts.cbScaled.fetch_add(1, std::memory_order_relaxed);
}

// Far flicker probe: +0x809FEF / +0x80A02F, the proxy walk's range scales read (rax the camera):
// whether the reader saw our scale or the game's own.
void SeenAt(SafetyHookContext& ctx, int site) {
    const uintptr_t camera = static_cast<uintptr_t>(ctx.rax);
    uintptr_t main = 0;
    if (!ReadBytes(g_base + kMainCamera, &main, sizeof(main)) || !main || camera != main) return;
    const int k = site;  // +0x688 then +0x68C
    float v = 0.0f;
    if (!ReadBytes(camera + kLodScaleAt[k], &v, sizeof(v))) return;
    const ScaleSeen seen = Seen(v, g_scaleBase[k].load(std::memory_order_relaxed),
                                g_scaleNow[k].load(std::memory_order_relaxed));
    g_counts.seen[site][static_cast<int>(seen)].fetch_add(1, std::memory_order_relaxed);
}
void OnRangeRead(SafetyHookContext& ctx) { SeenAt(ctx, 0); }
void OnRangeRead2(SafetyHookContext& ctx) { SeenAt(ctx, 1); }

// +0x9E5ACC (kLodSteady) and +0x9E5C3E (kLodCurrent): r12 is the main camera, read there only
// for the VP and origin the occlusion object is given. With lod_eye= on in a pair tick, r12
// points at a copy holding the camera that drew the read-back this render reads. Then this
// render's own camera is kept for the next renders, and lod_scale= is applied.
void OnLodCamera(SafetyHookContext& ctx) {
    const uintptr_t camera = static_cast<uintptr_t>(ctx.r12);
    uintptr_t main = 0;
    if (!ReadBytes(g_base + kMainCamera, &main, sizeof(main)) || !main || camera != main) {
        g_counts.lodOtherCamera.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const bool right = g_right.load(std::memory_order_acquire);
    const uint32_t counter = Counter();
    if (g_lodEye.load(std::memory_order_relaxed) != kLodEyeOff && g_lodChoiceSet &&
        g_lodChoiceCounter == counter && g_lodChoiceRight == right && g_lodChoice.active &&
        g_lodChoice.have) {
        float* f = reinterpret_cast<float*>(g_lodFake);
        std::memcpy(f + kPrevViewProj / 4, g_lodSource.vp, sizeof(g_lodSource.vp));
        std::memcpy(f + kViewProjRel / 4, g_lodSource.vp, sizeof(g_lodSource.vp));
        std::memcpy(f + kPrevOrigin / 4, g_lodSource.origin, sizeof(g_lodSource.origin));
        std::memcpy(f + kOrigin / 4, g_lodSource.origin, sizeof(g_lodSource.origin));
        ctx.r12 = reinterpret_cast<uintptr_t>(g_lodFake);
        g_counts.lodGiven[right ? 1 : 0].fetch_add(1, std::memory_order_relaxed);
        if (g_lodChoice.pin) g_counts.lodPinned.fetch_add(1, std::memory_order_relaxed);
    }
    LodCamera& own = g_lodCams[right ? 1 : 0];
    uint32_t parity = 0;
    if (ReadBytes(camera + kViewProjRel, own.vp, sizeof(own.vp)) &&
        ReadBytes(camera + kOrigin, own.origin, sizeof(own.origin)) &&
        ReadBytes(g_base + kParity, &parity, sizeof(parity))) {
        own.valid = true;
        own.right = right;
        own.counter = counter;
        own.parity = parity;
    } else {
        own.valid = false;
    }
    ApplyScale(camera);
}

// +0x7857A1 (kFadeCutKeep): cl is the camera's cut byte, rax the camera. With fade_keep=1 a cut
// we wrote (history_cut=) is hidden from the fade walk; the game's own cuts are left. xmm6 holds
// the camera's culling position +0x8C0 here: LOD flicker's lod_hold= and probe take it first.
void OnFadeCut(SafetyHookContext& ctx) {
    lodflicker::OnWalkOrigin(ctx);  // LOD flicker: xmm6 the walk's culling position (lod_hold=, the probe)
    if (!g_fadeKeep.load(std::memory_order_relaxed) || (ctx.rcx & 0xFF) == 0) return;
    uintptr_t main = 0;
    if (!ReadBytes(g_base + kMainCamera, &main, sizeof(main)) || !main ||
        static_cast<uintptr_t>(ctx.rax) != main) {
        return;
    }
    if (!OwnCut(g_ownCut.load(std::memory_order_acquire), g_right.load(std::memory_order_acquire))) {
        g_counts.fadeGame.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    ctx.rcx &= ~static_cast<uintptr_t>(0xFF);
    g_counts.fadeHidden.fetch_add(1, std::memory_order_relaxed);
}

// B13 shadow fade (StereoGeometry.h kShadowFadeCut): rbx the camera the shadow filter reads.
// With fade_keep=1 and the cut ours (history_cut=), the zeroing of the shadows' distance fade is
// skipped; the game's own cuts are left.
void OnShadowFadeCut(SafetyHookContext& ctx) {
    if (!g_fadeKeep.load(std::memory_order_relaxed)) return;
    const uintptr_t camera = static_cast<uintptr_t>(ctx.rbx);
    uint8_t cut = 0;
    uintptr_t main = 0;
    if (!ReadBytes(camera + kCutByte, &cut, sizeof(cut)) || cut == 0 ||
        !ReadBytes(g_base + kMainCamera, &main, sizeof(main)) || !main || camera != main) {
        return;
    }
    if (!OwnCut(g_ownCut.load(std::memory_order_acquire), g_right.load(std::memory_order_acquire))) {
        g_counts.shadowFadeGame.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    ctx.rip = g_base + kShadowFadeKeep;
    g_counts.shadowFadeKept.fetch_add(1, std::memory_order_relaxed);
}

unsigned long long Take(std::atomic<uint64_t>& n) {
    return static_cast<unsigned long long>(n.exchange(0, std::memory_order_relaxed));
}

}  // namespace

void HookSky(uintptr_t base, bool found) {
    g_base = base;
    if (found) {
        g_skyHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kSkyQueryHand), &OnSkyHand);
    }
    g_skyHooked.store(static_cast<bool>(g_skyHook), std::memory_order_release);
    Log("sync stereo: B12-B: the sky's sun and moon query (+0x%X, hand-on +0x%X) %s", kSkyQuery,
        kSkyQueryHand,
        g_skyHooked.load() ? "found and hooked: sky_query=1 gives the right eye its own"
        : found            ? "found but NOT hooked: sky_query= does nothing"
                           : "NOT found (other bytes): sky_query= does nothing");
}

void HookOcclusion(uintptr_t base, bool found) {
    g_base = base;
    bool all = found;
    if (found) {
        for (size_t i = 0; i < std::size(kParityReads); ++i) {
            g_parityHooks[i] = safetyhook::create_mid(
                reinterpret_cast<void*>(base + kParityReads[i].hook), kParityHooks[i]);
            all = all && static_cast<bool>(g_parityHooks[i]);
        }
        if (!all) {
            for (auto& h : g_parityHooks) h = {};
        }
        // B12-E: on its own, so occlusion_off= works even if a parity hook failed.
        g_occlusionCutHook = safetyhook::create_mid(
            reinterpret_cast<void*>(base + kOcclusionCutTest), &OnOcclusionCut);
    }
    g_occlusionHooked.store(all, std::memory_order_release);
    g_occlusionCutHooked.store(static_cast<bool>(g_occlusionCutHook), std::memory_order_release);
    Log("sync stereo: B12-B: the CPU occlusion's depth read-back (+0x%X, its four reads of the "
        "parity +0x%X) %s",
        kOcclusion, kParity,
        all     ? "found and hooked: occlusion_own=1 reads each eye's own"
        : found ? "found but NOT hooked: occlusion_own= does nothing"
                : "NOT found (other bytes): occlusion_own= does nothing");
    Log("sync stereo: B12-E: the CPU occlusion's cut path (test +0x%X, path +0x%X) %s",
        kOcclusionCutTest, kOcclusionCutPath,
        g_occlusionCutHooked.load() ? "found and hooked: occlusion_off=1 culls pair ticks "
                                      "without the depth read-back"
        : found                     ? "found but NOT hooked: occlusion_off= does nothing"
                                    : "NOT found (other bytes): occlusion_off= does nothing");
}

void HookLod(uintptr_t base, bool found) {
    g_base = base;
    if (found) {
        g_lodHooks[0] = safetyhook::create_mid(reinterpret_cast<void*>(base + kLodSteady), &OnLodCamera);
        g_lodHooks[1] = safetyhook::create_mid(reinterpret_cast<void*>(base + kLodCurrent), &OnLodCamera);
        if (!g_lodHooks[0] || !g_lodHooks[1]) {
            for (auto& h : g_lodHooks) h = {};
        }
    }
    g_lodHooked.store(static_cast<bool>(g_lodHooks[0]), std::memory_order_release);
    Log("sync stereo: B12-F: the occlusion's camera (+0x%X, +0x%X) and the camera's LOD scales "
        "(+0x%X: +0x688, +0x68C, +0x690) %s",
        kLodSteady, kLodCurrent, kLodScales,
        !g_lodHooked.load() ? (found ? "found but NOT hooked: lod_eye= and lod_scale= do nothing"
                                     : "NOT found (other bytes): lod_eye= and lod_scale= do nothing")
        : g_occlusionHooked.load()
            ? "found and hooked: lod_eye= gives both eyes one occlusion camera, lod_scale= "
              "scales the LOD distances"
            : "hooked, but the parity reads are not: lod_eye= does nothing, lod_scale= works");
}

void HookFarLod(uintptr_t base, bool found) {
    g_base = base;
    if (found && g_lodHooked.load()) {
        g_scalesEndHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kLodScalesEnd), &OnScalesEnd);
        g_rangeReadHooks[0] = safetyhook::create_mid(reinterpret_cast<void*>(base + kLodRangeRead), &OnRangeRead);
        g_rangeReadHooks[1] = safetyhook::create_mid(reinterpret_cast<void*>(base + kLodRangeRead2), &OnRangeRead2);
    }
    g_farHooked.store(static_cast<bool>(g_scalesEndHook), std::memory_order_release);
    Log("sync stereo: far flicker: the LOD scales' callback end (+0x%X) and the range reads (+0x%X, "
        "+0x%X) %s",
        kLodScalesEnd, kLodRangeRead, kLodRangeRead2,
        g_farHooked.load()
            ? (g_rangeReadHooks[0] && g_rangeReadHooks[1]
                   ? "found and hooked: lod_at=write applies lod_scale= where the game writes it; "
                     "the readers are counted (`far flicker 10 s:`)"
                   : "found and hooked (the range reads NOT hooked: not counted): lod_at=write works")
        : !g_lodHooked.load() ? "left alone: B12-F's places were not hooked, lod_at= does nothing"
        : found               ? "found but NOT hooked: lod_at= does nothing"
                              : "NOT found (other bytes): lod_at= does nothing");
}

void HookFades(uintptr_t base, bool found) {
    g_base = base;
    if (found) {
        g_fadeHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kFadeCutKeep), &OnFadeCut);
    }
    g_fadeHooked.store(static_cast<bool>(g_fadeHook), std::memory_order_release);
    // B13 shadow fade: the shadow filter's zeroing of the shadows' distance fade on a cut.
    {
        const auto* at = reinterpret_cast<const uint8_t*>(base + kShadowFadeBytesAt);
        const auto* zero = reinterpret_cast<const uint8_t*>(base + kShadowFadeZeroAt);
        const bool same = std::memcmp(at, kShadowFadeBytes, sizeof(kShadowFadeBytes)) == 0 &&
                          std::memcmp(zero, kShadowFadeZero, sizeof(kShadowFadeZero)) == 0;
        if (same) {
            g_shadowFadeHook =
                safetyhook::create_mid(reinterpret_cast<void*>(base + kShadowFadeCut), &OnShadowFadeCut);
        }
        g_shadowFadeHooked.store(static_cast<bool>(g_shadowFadeHook), std::memory_order_release);
        Log("sync stereo: B13: the shadow filter's distance fade on a cut (+0x%X) %s", kShadowFadeCut,
            g_shadowFadeHooked.load() ? "found and hooked: fade_keep=1 keeps it through our own cuts"
            : same                    ? "found but NOT hooked: fade_keep= leaves it"
                                      : "NOT found (other bytes): fade_keep= leaves it");
    }
    Log("sync stereo: B12-B: the object fades' cut (+0x%X, read at +0x%X) %s", kFadeWalk,
        kFadeCutKeep,
        g_fadeHooked.load() ? "found and hooked: fade_keep=1 hides our own cuts from it"
        : found             ? "found but NOT hooked: fade_keep= does nothing"
                            : "NOT found (other bytes): fade_keep= does nothing");
}

void NoteOwnCut(int phase) {
    g_ownCut.fetch_or(phase == 1 ? 2 : 1, std::memory_order_release);
}

void Unhook() {
    g_skyHook = {};
    g_skyHooked.store(false, std::memory_order_release);
    for (auto& h : g_parityHooks) h = {};
    g_occlusionHooked.store(false, std::memory_order_release);
    g_occlusionCutHook = {};
    g_occlusionCutHooked.store(false, std::memory_order_release);
    g_fadeHook = {};
    g_fadeHooked.store(false, std::memory_order_release);
    g_shadowFadeHook = {};
    g_shadowFadeHooked.store(false, std::memory_order_release);
    g_scalesEndHook = {};
    for (auto& h : g_rangeReadHooks) h = {};
    g_farHooked.store(false, std::memory_order_release);
    for (auto& h : g_lodHooks) h = {};
    g_lodHooked.store(false, std::memory_order_release);
}

void Apply(bool there, const std::string& text) {
    const Words w = ParseWords(there, text);
    {
        std::lock_guard lock(g_wordsLock);
        if (g_applied && SameWords(w, g_words)) return;
        g_words = w;
    }
    const bool first = !g_applied;
    g_applied = true;
    g_skyQuery.store(w.skyQuery, std::memory_order_relaxed);
    g_eyeFrustum.store(w.eyeFrustum, std::memory_order_relaxed);
    g_occlusionOwn.store(w.occlusionOwn, std::memory_order_relaxed);
    g_fadeKeep.store(w.fadeKeep, std::memory_order_relaxed);
    g_occlusionOff.store(w.occlusionOff, std::memory_order_relaxed);
    g_lodEye.store(w.lodEye, std::memory_order_relaxed);
    g_lodScale.store(w.lodScale, std::memory_order_relaxed);
    g_lodScaleGiven.store(w.lodScaleGiven, std::memory_order_relaxed);  // B13-profile
    g_lodAt.store(w.lodAt, std::memory_order_relaxed);                  // far flicker
    g_lodSteady.store(w.lodSteady, std::memory_order_relaxed);          // 2026-12-16
    g_lodOnly.store(w.lodOnly, std::memory_order_relaxed);              // lod_only= (2026-12-16)
    if (!w.eyeFrustum) {
        for (Latch& l : g_latch) l.valid.store(false, std::memory_order_relaxed);
    }
    Log("sync stereo: B12-B words: occlusion_own=%d (%s), fade_keep=%d (%s)",
        w.occlusionOwn ? 1 : 0,
        !g_occlusionHooked.load() ? "its places were NOT found: nothing changes"
        : w.occlusionOwn          ? "the CPU cull reads each eye's own depth"
                                  : "the CPU cull reads the last render's depth, as before",
        w.fadeKeep ? 1 : 0,
        !g_fadeHooked.load() ? "its place was NOT found: nothing changes"
        : w.fadeKeep         ? "our own cuts do not end object fades or the shadows' distance fade"
                             : "object fades as before");
    Log("sync stereo: B12-E words: occlusion_off=%d (%s)", w.occlusionOff ? 1 : 0,
        !g_occlusionCutHooked.load() ? "its place was NOT found: nothing changes"
        : w.occlusionOff             ? "pair ticks cull without the depth read-back: both eyes "
                                       "draw the same objects"
                                     : "the CPU occlusion as before");
    Log("sync stereo: B12-F words: lod_eye=%s (%s), lod_scale=%.2f (%s)",
        LodEyeName(w.lodEye),
        !(g_lodHooked.load() && g_occlusionHooked.load()) ? "its places were NOT found: nothing changes"
        : w.lodEye == kLodEyeLeft ? "both eyes' occlusion: the left eye's depth and its camera"
        : w.lodEye == kLodEyeRight
            ? "both eyes' occlusion: one depth and one camera (the last right eye's), one verdict"
        : w.lodEye == kLodEyeOwn  ? "each eye's occlusion: its own depth and its own camera"
                                  : "the occlusion's camera as before",
        w.lodScaleGiven ? w.lodScale : g_profileLod.load(),
        !g_lodHooked.load()       ? "its place was NOT found: nothing changes"
        : !w.lodScaleGiven        ? "not in the file: stereo_profile.txt's lod (B13-profile)"
        : w.lodScale == 1.0f      ? "the game's LOD distances"
                                  : "the camera's LOD distance scales times it");
    Log("sync stereo: LOD words: lod_steady=%d (%s)", w.lodSteady ? 1 : 0,
        w.lodSteady ? "while pairs run the game's own LOD scale is held at the highest it wrote since they began "
                      "(at most the flat game's 2.25): its world volumes no longer move every LOD distance in as "
                      "you walk; the right render of a pair gets the left render's scales"
                    : "the game's own LOD scale as it comes (its world volumes move every LOD distance); the right "
                      "render of a pair gets the left render's scales");
    Log("sync stereo: LOD words: lod_only=%s%s%s%s (the scales that take lod_scale=; the others keep the "
        "game's own)",
        (w.lodOnly & 1) ? "688 " : "", (w.lodOnly & 2) ? "68c " : "", (w.lodOnly & 4) ? "690" : "",
        w.lodOnly == 0 ? "none" : "");
    Log("sync stereo: far flicker words: lod_at=%s (%s)", LodAtName(w.lodAt),
        !g_farHooked.load()       ? "its place was NOT found: the scale is applied at the occlusion"
        : w.lodAt == kLodAtWrite  ? "lod_scale= applied where the game writes the scales: every "
                                    "reader in a render sees it"
                                  : "lod_scale= applied at the occlusion's camera, as before (readers "
                                    "before it in a render see the game's own)");
    Log("sync stereo: B12-B words: sky_query=%d (%s), eye_frustum=%d (%s)", w.skyQuery ? 1 : 0,
        !g_skyHooked.load() ? "its place was NOT found: nothing changes"
        : w.skyQuery        ? "the right eye's sun and moon query without the eye offset"
                            : "the query as before",
        w.eyeFrustum ? 1 : 0,
        w.eyeFrustum ? "each eye drawn and shown with its own off-axis frustum"
                     : "both eyes drawn with the union frustum, as before");
    if (first) {
        Log("sync stereo: B12-B: the fog's rays and the particles' camera are B12-D's "
            "(fog_rays=, particle_eye=)");
    }
}

void SetRight(bool folded, const float d[3]) {
    if (folded && d) {
        for (int i = 0; i < 3; ++i) g_d[i].store(d[i], std::memory_order_relaxed);
        g_rightBefore.store(g_lastRight.load(std::memory_order_relaxed), std::memory_order_relaxed);
        g_lastRight.store(Counter(), std::memory_order_relaxed);
        g_ownCut.fetch_and(static_cast<uint8_t>(~1u), std::memory_order_release);  // the left's is done
    } else {
        g_ownCut.store(0, std::memory_order_release);
    }
    g_right.store(folded && d, std::memory_order_release);
}

bool FrustumWanted() {
    return g_eyeFrustum.load(std::memory_order_relaxed);
}

void EyeFrustum(uintptr_t camera, int eye, float vp[16]) {
    if (eye < 0 || eye > 1) return;
    float projection[16], world[16];
    if (!ReadBytes(camera + kProjection, projection, sizeof(projection)) ||
        !ReadBytes(camera + kWorld, world, sizeof(world)) ||
        !(ProductError(vp, world, projection) <= kProductTolerance)) {
        g_counts.notProduct.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    float tan[4], own[16];
    if (!xr::EyeTangents(eye, tan)) {
        g_counts.noTangents.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (!EyeProjection(projection, tan, own) || !MixEyeColumns(vp, projection, own, vp)) {
        g_counts.noProjection.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    Latch& l = g_latch[eye];
    for (int i = 0; i < 4; ++i) l.tan[i].store(tan[i], std::memory_order_relaxed);
    l.unionH.store(1.0f / projection[0], std::memory_order_relaxed);
    l.unionV.store(1.0f / projection[5], std::memory_order_relaxed);
    l.tick.store(GetTickCount64(), std::memory_order_relaxed);
    l.valid.store(true, std::memory_order_release);
    g_counts.made[eye].fetch_add(1, std::memory_order_relaxed);
}

bool ShownEyeFrustum(int eye, float imageTanH, float imageTanV, float out[4]) {
    if (eye < 0 || eye > 1 || !g_eyeFrustum.load(std::memory_order_relaxed)) return false;
    const Latch& l = g_latch[eye];
    if (!l.valid.load(std::memory_order_acquire) ||
        GetTickCount64() - l.tick.load(std::memory_order_relaxed) > kLatchFreshMs) {
        return false;
    }
    float tan[4];
    for (int i = 0; i < 4; ++i) tan[i] = l.tan[i].load(std::memory_order_relaxed);
    if (!ShownTangents(tan, l.unionH.load(std::memory_order_relaxed),
                       l.unionV.load(std::memory_order_relaxed), imageTanH, imageTanV, out)) {
        return false;
    }
    g_counts.shown[eye].fetch_add(1, std::memory_order_relaxed);
    return true;
}

// B13-profile (StereoProfile.h).
void SetProfileLodScale(float scale) {
    if (!(scale >= kLodScaleMin && scale <= kLodScaleMax)) scale = 1.0f;
    g_profileLod.store(scale, std::memory_order_relaxed);
}

// Far flicker (2026-12-15, docs/NATIVE-STEREO.md "Far flicker: FG or LOD"): one line of what
// is in force for distant detail: the game's frame generation and real_only=, the LOD scale and
// where it is applied, what its readers saw, the profile's layers, and FSR's sharpening.
static void LogFarFlicker() {
    Counts& n = g_counts;
    uint64_t shown[2] = {}, hidden[2] = {};
    fsrfg::TakeMadeCounts(shown, hidden);
    const upscale::GameView game = upscale::Game();
    const upscale::Settings up = upscale::Current();
    const stereoprofile::Settings prof = stereoprofile::Current();
    const int realOnly = gamefg::RealOnly();
    unsigned long long seen[2][3];
    for (int i = 0; i < 2; ++i) {
        for (int j = 0; j < 3; ++j) seen[i][j] = Take(n.seen[i][j]);
    }
    const int at = g_lodAt.load();
    char sharpen[48];
    if (up.gameSharpen >= 0.0f) std::snprintf(sharpen, sizeof(sharpen), "game_sharpen %.2f", up.gameSharpen);
    else std::snprintf(sharpen, sizeof(sharpen), "game_sharpen not set (the game's 0.60)");
    Log("sync stereo: far flicker 10 s: frame gen: the game's %s, %s; made pairs shown left %llu right %llu, "
        "held back by real_only=%s left %llu right %llu | LOD: lod_scale x%.2f (%s) applied at %s%s: the "
        "game's callback ran %llu on the main camera (%llu on the occlusion's thread, %llu given our scale "
        "there), %llu on others; %llu of %llu renders found the game's own scale at the occlusion; range "
        "reads (+0x688) ours %llu, the game's %llu, other %llu; (+0x68C) ours %llu, the game's %llu, other "
        "%llu; +0x688 %.3f (lod_steady=%d: scaled from %.3f, the game's own held up in %llu renders) -> %.3f; "
        "right renders given the left render's scales %llu (their own differed "
        "in %llu: the eyes' LOD would have been apart) | profile %s: far %.2f, flowers %.2f, bushes %.2f, grass %.2f | FSR: %s, "
        "the mod's sharpen %.2f",
        game.frameGenSeen ? (game.frameGenPerEye ? "runs per eye" : "is seen but NOT per eye (held off)")
                          : "is not running (not seen made: off in its menu or by the launcher)",
        gamefg::Active() ? "made frames recorded" : "nothing made", static_cast<unsigned long long>(shown[0]),
        static_cast<unsigned long long>(shown[1]), gamefg::RealOnlyName(realOnly),
        static_cast<unsigned long long>(hidden[0]), static_cast<unsigned long long>(hidden[1]), ScaleInForce(),
        g_lodScaleGiven.load() ? "native_stereo.txt" : "stereo_profile.txt's lod", LodAtName(at),
        g_farHooked.load() ? "" : " (lod_at NOT hooked: occlusion)", Take(n.cbMain), Take(n.cbSameThread),
        Take(n.cbScaled), Take(n.cbOther), Take(n.foundGame), Take(n.occlRenders), seen[0][0], seen[0][1],
        seen[0][2], seen[1][0], seen[1][1], seen[1][2], g_scaleBase[0].load(), g_lodSteady.load() ? 1 : 0,
        g_steadyBase.load(), Take(n.steadyHeld), g_scaleNow[0].load(), Take(n.pairPinned), Take(n.pinDiffered),
        stereoprofile::InForce() ? "in force" : "NOT in force", prof.farLayer, prof.flowers, prof.bushes,
        prof.grass, sharpen, up.sharpen);
}

void Log10s() {
    Counts& n = g_counts;
    const float worst = n.skyWorst.exchange(0.0f, std::memory_order_relaxed);
    float tan[2][4] = {};
    for (int e = 0; e < 2; ++e) {
        for (int i = 0; i < 4; ++i) tan[e][i] = g_latch[e].tan[i].load(std::memory_order_relaxed);
    }
    Log("sync stereo: B12-B 10 s: sky_query=%d%s: %llu right-eye queries given back the fold "
        "(worst %.3g), %llu left, %llu on another camera, %llu unread; eye_frustum=%d: made "
        "left %llu right %llu, refused %llu not slot 43's product, %llu no tangents, %llu "
        "projection not as expected; shown left %llu right %llu; L (%.3f %.3f %.3f %.3f) "
        "R (%.3f %.3f %.3f %.3f)",
        g_skyQuery.load() ? 1 : 0, g_skyHooked.load() ? "" : " (NOT hooked)", Take(n.skyRight),
        worst, Take(n.skyLeft), Take(n.skyOther), Take(n.skyUnread), g_eyeFrustum.load() ? 1 : 0,
        Take(n.made[0]), Take(n.made[1]), Take(n.notProduct), Take(n.noTangents),
        Take(n.noProjection), Take(n.shown[0]), Take(n.shown[1]), tan[0][0], tan[0][1],
        tan[0][2], tan[0][3], tan[1][0], tan[1][1], tan[1][2], tan[1][3]);
    Log("sync stereo: B12-B 10 s: occlusion_own=%d%s: reads made the eye's own %llu %llu %llu "
        "%llu, %llu left as the game's (no pair the tick before); fade_keep=%d%s: %llu of our "
        "cuts hidden from the fades, %llu game cuts left; the shadows' distance fade%s: %llu of our "
        "cuts kept from zeroing it, %llu game cuts left",
        g_occlusionOwn.load() ? 1 : 0, g_occlusionHooked.load() ? "" : " (NOT hooked)",
        Take(n.pinned[0]), Take(n.pinned[1]), Take(n.pinned[2]), Take(n.pinned[3]),
        Take(n.notReady), g_fadeKeep.load() ? 1 : 0, g_fadeHooked.load() ? "" : " (NOT hooked)",
        Take(n.fadeHidden), Take(n.fadeGame), g_shadowFadeHooked.load() ? "" : " (NOT hooked)",
        Take(n.shadowFadeKept), Take(n.shadowFadeGame));
    Log("sync stereo: B12-E 10 s: occlusion_off=%d%s: culled without the read-back left %llu "
        "right %llu, %llu left as the game's (no pair the tick before)",
        g_occlusionOff.load() ? 1 : 0, g_occlusionCutHooked.load() ? "" : " (NOT hooked)",
        Take(n.occlCut[0]), Take(n.occlCut[1]), Take(n.occlKept));
    const int mode = g_lodEye.load();
    Log("sync stereo: B12-F 10 s: lod_eye=%s%s: occlusion tested with the %s camera: left %llu "
        "right %llu (%llu reading p), %llu pair renders without it, %llu renders not a pair's, "
        "%llu on another camera; lod_scale=%.2f: +0x688 %.3f -> %.3f, +0x68C %.3f -> %.3f, "
        "+0x690 %.3f -> %.3f, %llu writes",
        LodEyeName(mode), g_lodHooked.load() && g_occlusionHooked.load() ? "" : " (NOT hooked)",
        mode == kLodEyeOwn ? "eye's own" : mode == kLodEyeRight ? "last right eye's" : "left eye's", Take(n.lodGiven[0]), Take(n.lodGiven[1]),
        Take(n.lodPinned), Take(n.lodNoSource), Take(n.lodNotPair), Take(n.lodOtherCamera),
        g_lodScaleGiven.load() ? g_lodScale.load() : g_profileLod.load(), g_scaleBase[0].load(), g_scaleNow[0].load(), g_scaleBase[1].load(),
        g_scaleNow[1].load(), g_scaleBase[2].load(), g_scaleNow[2].load(), Take(n.scaleWrites));
    LogFarFlicker();
}

}  // namespace tsv::syncstereo::geometry
