// Native stereo by rendering twice per tick, in the game (SyncStereo.h, docs/NATIVE-STEREO.md
// part B). Phase 1: the places, checked by their bytes, and a read-only probe.

#include "game/SyncStereoGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SigScan.h"
#include "core/Signatures.h"
#include "game/CameraProbe.h"
#include "xr/HeadTracking.h"

namespace tsv::syncstereo {
namespace {

uintptr_t g_base = 0;
std::wstring g_dir;
Found g_found;
std::atomic<bool> g_installed{false};

std::mutex g_settingsLock;
Settings g_settings;  // under g_settingsLock
std::atomic<Mode> g_mode{Mode::Off};
uint64_t g_lastPoll = 0;  // game thread only (the frame end's hook)

safetyhook::MidHook g_endHook;       // where the tick's frame end returns
safetyhook::MidHook g_frustumHook;   // slot 43's first instruction
safetyhook::MidHook g_temporalHook;  // the temporal update's first instruction
safetyhook::MidHook g_prevHook;      // store-previous's first instruction

// Calls on the main camera since the last frame end.
std::atomic<uint32_t> g_frustumCalls{0};
std::atomic<uint32_t> g_temporalCalls{0};
std::atomic<uint32_t> g_prevCalls{0};
std::atomic<uintptr_t> g_mainCamera{0};  // the last main camera seen (validated)

// The probe's window and its summary (game thread only).
struct ProbeState {
    int left = 0;        // frames still to log in this window
    uint64_t seen = 0;   // frame ends since the last summary
    uint64_t logged = 0;
    uint64_t not3d = 0;  // frame ends outside a 3D world
    uint64_t noCamera = 0;
    uint32_t minFrustum = ~0u, maxFrustum = 0;
    uint32_t minTemporal = ~0u, maxTemporal = 0;
    uint32_t minPrev = ~0u, maxPrev = 0;
    uint64_t cuts = 0;
    float worstVp = 0.0f;  // the largest +0x430 mismatch seen
    uint64_t lastSummary = 0;
};
ProbeState g_probe;

// --- Memory ---------------------------------------------------------------------------------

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

bool ImageText(uintptr_t base, uint32_t* begin, uint32_t* size) {
    IMAGE_DOS_HEADER dos{};
    if (!ReadValue(base, &dos) || dos.e_magic != IMAGE_DOS_SIGNATURE) return false;
    IMAGE_NT_HEADERS64 nt{};
    const uintptr_t ntAt = base + static_cast<uint32_t>(dos.e_lfanew);
    if (!ReadValue(ntAt, &nt) || nt.Signature != IMAGE_NT_SIGNATURE) return false;
    const uintptr_t sections = ntAt + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
                               nt.FileHeader.SizeOfOptionalHeader;
    for (int i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER s{};
        if (!ReadValue(sections + i * sizeof(IMAGE_SECTION_HEADER), &s)) return false;
        if (std::memcmp(s.Name, ".text\0\0\0", 8) == 0) {
            *begin = s.VirtualAddress;
            *size = s.Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

// The main camera, when its class is one of the two known ones.
uintptr_t MainCamera() {
    uintptr_t camera = 0, vtable = 0;
    if (!ReadValue(g_base + kMainCamera, &camera) || !camera || !ReadValue(camera, &vtable)) {
        return 0;
    }
    return vtable == g_base + kCameraVtable || vtable == g_base + kCameraVtable2 ? camera : 0;
}

// --- The switch -------------------------------------------------------------------------------

std::string ReadSwitch(bool* there) {
    const std::wstring path = g_dir + L"native_stereo.txt";
    *there = GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    if (!*there) return {};
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

bool Same(const Settings& a, const Settings& b) {
    return a.there == b.there && a.mode == b.mode && a.probeFrames == b.probeFrames &&
           a.probeEvery == b.probeEvery && a.eyes == b.eyes && a.particles == b.particles;
}

void Apply(const Settings& s) {
    {
        std::lock_guard lock(g_settingsLock);
        g_settings = s;
    }
    g_mode.store(s.mode, std::memory_order_release);
    g_probe.left = s.mode == Mode::Probe ? s.probeFrames : 0;
    Log("sync stereo: native_stereo.txt %s: %s (probe_frames=%d probe_every=%d eyes=%d "
        "particles=%d)%s",
        s.there ? "is there" : "is gone", ModeName(s.mode), s.probeFrames, s.probeEvery,
        s.eyes ? 1 : 0, s.particles ? 1 : 0,
        s.mode == Mode::On ? ": the second render is not built yet on this branch, so `on` "
                             "only probes (docs/NATIVE-STEREO.md part B)"
                           : "");
    if (s.mode == Mode::On) g_probe.left = s.probeFrames;
}

void Poll(uint64_t now) {
    if (now - g_lastPoll < 500) return;
    g_lastPoll = now;
    bool there = false;
    const Settings s = ParseSwitch(there, ReadSwitch(&there));
    bool changed = false;
    {
        std::lock_guard lock(g_settingsLock);
        changed = !Same(s, g_settings);
    }
    if (changed) Apply(s);
}

Settings CurrentSettings() {
    std::lock_guard lock(g_settingsLock);
    return g_settings;
}

// --- The hooks --------------------------------------------------------------------------------

void CountIfMain(SafetyHookContext& ctx, std::atomic<uint32_t>& counter) {
    const uintptr_t camera = static_cast<uintptr_t>(ctx.rcx);
    if (camera && camera == g_mainCamera.load(std::memory_order_relaxed)) {
        counter.fetch_add(1, std::memory_order_relaxed);
    }
}

void OnFrustum(SafetyHookContext& ctx) {
    CountIfMain(ctx, g_frustumCalls);
}

void OnTemporal(SafetyHookContext& ctx) {
    CountIfMain(ctx, g_temporalCalls);
}

void OnStorePrev(SafetyHookContext& ctx) {
    CountIfMain(ctx, g_prevCalls);
}

struct CameraFields {
    float world[16];
    float projection[16];
    float viewProjRel[16];
    float origin[4];
    float prevOrigin[4];
    float cull[16];
    float nearFar[2];
    float fov;
    float aspect;
    float tan[2];
    float window[4];
    int32_t cut;
};

bool ReadCamera(uintptr_t c, CameraFields* f) {
    return ReadBytes(c + kWorld, f->world, sizeof(f->world)) &&
           ReadBytes(c + kProjection, f->projection, sizeof(f->projection)) &&
           ReadBytes(c + kViewProjRel, f->viewProjRel, sizeof(f->viewProjRel)) &&
           ReadBytes(c + kOrigin, f->origin, sizeof(f->origin)) &&
           ReadBytes(c + kPrevOrigin, f->prevOrigin, sizeof(f->prevOrigin)) &&
           ReadBytes(c + kCullWorld, f->cull, sizeof(f->cull)) &&
           ReadBytes(c + kNear, f->nearFar, sizeof(f->nearFar)) && ReadValue(c + kFov, &f->fov) &&
           ReadValue(c + kAspect, &f->aspect) && ReadBytes(c + kTanH, f->tan, sizeof(f->tan)) &&
           ReadBytes(c + kWindow, f->window, sizeof(f->window)) && ReadValue(c + kCut, &f->cut);
}

void Track(uint32_t value, uint32_t* low, uint32_t* high) {
    if (value < *low) *low = value;
    if (value > *high) *high = value;
}

// One frame of the probe: the camera's fields as the first render left them, and what each eye
// would be. Two lines.
void LogFrame(uint32_t frame, const CameraFields& f, uint32_t frustum, uint32_t temporal,
              uint32_t prev, float vpErr) {
    const float* p = f.projection;
    const float moved = std::sqrt((f.origin[0] - f.prevOrigin[0]) * (f.origin[0] - f.prevOrigin[0]) +
                                  (f.origin[1] - f.prevOrigin[1]) * (f.origin[1] - f.prevOrigin[1]) +
                                  (f.origin[2] - f.prevOrigin[2]) * (f.origin[2] - f.prevOrigin[2]));
    Log("sync stereo: probe frame %u: slot43 x%u temporal x%u store-prev x%u cut %d | pos "
        "(%.1f %.1f %.1f) fwd (%.3f %.3f %.3f) +0x550 (%.1f %.1f %.1f) moved %.2f cm +0x850 "
        "(%.1f %.1f %.1f) | P00 %.4f P11 %.4f P20 %+.5f P21 %+.5f P22 %.3g P32 %.3g P23 %+.0f | "
        "tanH %.4f tanV %.4f fov %.4f aspect %.4f near %.2f | window (%.4f %.4f %.4f %.4f) | "
        "+0x430 vs slot 43's product %.2e",
        frame, frustum, temporal, prev, f.cut, f.world[12], f.world[13], f.world[14], f.world[0],
        f.world[1], f.world[2], f.origin[0], f.origin[1], f.origin[2], moved, f.cull[12],
        f.cull[13], f.cull[14], p[0], p[5], p[8], p[9], p[10], p[14], p[11], f.tan[0], f.tan[1],
        f.fov, f.aspect, f.nearFar[0], f.window[0], f.window[1], f.window[2], f.window[3], vpErr);

    // The eyes: the middle view is the world matrix, or (stereo_on.txt's pairs) the eye drawn
    // moved back to the middle.
    const float half = xr::HalfIpdMetres() * 100.0f;
    const int drawn = camera::RenderedEye();
    float centre[16];
    std::memcpy(centre, f.world, sizeof(centre));
    if ((drawn == 0 || drawn == 1) && half > 0.0f) {
        const float back = drawn == 0 ? -half : half;
        for (int i = 0; i < 3; ++i) centre[12 + i] += f.world[4 + i] * back;
    }
    float eye[2][16], tan[2][4] = {}, proj[2][16];
    bool projOk[2] = {};
    for (int e = 0; e < 2; ++e) {
        EyeWorld(centre, e, half, eye[e]);
        projOk[e] = xr::EyeTangents(e, tan[e]) && EyeProjection(f.projection, tan[e], proj[e]);
    }
    float tanH = 0.0f, tanV = 0.0f;
    UnionTangents(tan[0], tan[1], &tanH, &tanV);
    // The right eye kept at the left's origin with its offset folded in: the same clip
    // coordinates as the true right eye for a point 5 m ahead (a check of the fold).
    const float d[3] = {eye[1][12] - eye[0][12], eye[1][13] - eye[0][13], eye[1][14] - eye[0][14]};
    float foldErr = -1.0f;
    if (projOk[1]) {
        float vpRight[16], folded[16], a[4], b[4];
        RelativeViewProj(eye[1], proj[1], vpRight);
        FoldOffset(vpRight, d, folded);
        const float ahead[3] = {eye[1][12] + 500.0f * eye[1][0] + 30.0f * eye[1][4],
                                eye[1][13] + 500.0f * eye[1][1] + 30.0f * eye[1][5],
                                eye[1][14] + 500.0f * eye[1][2] + 30.0f * eye[1][6]};
        Clip(vpRight, eye[1] + 12, ahead, a);
        Clip(folded, eye[0] + 12, ahead, b);
        foldErr = 0.0f;
        for (int j = 0; j < 4; ++j) foldErr = std::fmax(foldErr, std::fabs(a[j] - b[j]));
    }
    Log("sync stereo: probe frame %u eyes: drawn %d, half ipd %.2f cm | L (%.1f %.1f %.1f) R "
        "(%.1f %.1f %.1f) d (%.2f %.2f %.2f) | L tan (%.3f %.3f %.3f %.3f) P00 %.4f P11 %.4f "
        "P20 %+.4f P21 %+.4f%s | R tan (%.3f %.3f %.3f %.3f) P00 %.4f P11 %.4f P20 %+.4f P21 "
        "%+.4f%s | union tanH %.4f tanV %.4f | fold %.2e",
        frame, drawn, half, eye[0][12], eye[0][13], eye[0][14], eye[1][12], eye[1][13],
        eye[1][14], d[0], d[1], d[2], tan[0][0], tan[0][1], tan[0][2], tan[0][3],
        projOk[0] ? proj[0][0] : 0.0f, projOk[0] ? proj[0][5] : 0.0f,
        projOk[0] ? proj[0][8] : 0.0f, projOk[0] ? proj[0][9] : 0.0f,
        projOk[0] ? "" : " (no projection)", tan[1][0], tan[1][1], tan[1][2], tan[1][3],
        projOk[1] ? proj[1][0] : 0.0f, projOk[1] ? proj[1][5] : 0.0f,
        projOk[1] ? proj[1][8] : 0.0f, projOk[1] ? proj[1][9] : 0.0f,
        projOk[1] ? "" : " (no projection)", tanH, tanV, foldErr);
}

void Summary(uint64_t now) {
    ProbeState& s = g_probe;
    if (s.lastSummary == 0) s.lastSummary = now;
    if (now - s.lastSummary < 10000) return;
    s.lastSummary = now;
    Log("sync stereo: probe 10 s: %llu frame ends (%llu not in a 3D world, %llu without the "
        "camera), %llu logged; per frame slot43 %u-%u temporal %u-%u store-prev %u-%u; %llu "
        "cuts; +0x430 worst %.2e",
        static_cast<unsigned long long>(s.seen), static_cast<unsigned long long>(s.not3d),
        static_cast<unsigned long long>(s.noCamera), static_cast<unsigned long long>(s.logged),
        s.minFrustum == ~0u ? 0 : s.minFrustum, s.maxFrustum,
        s.minTemporal == ~0u ? 0 : s.minTemporal, s.maxTemporal,
        s.minPrev == ~0u ? 0 : s.minPrev, s.maxPrev, static_cast<unsigned long long>(s.cuts),
        s.worstVp);
    const uint64_t last = s.lastSummary;
    const int left = s.left;
    s = ProbeState{};
    s.lastSummary = last;
    s.left = left;
}

// Where the tick's frame end returns: the first render is complete (its CPU half), the camera
// holds what it drew with. Game thread.
void OnFrameEnd(SafetyHookContext&) {
    const uint64_t now = GetTickCount64();
    Poll(now);
    const uint32_t frustum = g_frustumCalls.exchange(0, std::memory_order_relaxed);
    const uint32_t temporal = g_temporalCalls.exchange(0, std::memory_order_relaxed);
    const uint32_t prev = g_prevCalls.exchange(0, std::memory_order_relaxed);
    const uintptr_t camera = MainCamera();
    g_mainCamera.store(camera, std::memory_order_relaxed);
    const Mode mode = g_mode.load(std::memory_order_acquire);
    if (mode == Mode::Off) return;
    ProbeState& s = g_probe;
    ++s.seen;
    uint8_t world = 0;
    if (!ReadValue(g_base + g_found.gameObject + g_found.worldModeAt, &world) || world < 2) {
        ++s.not3d;
        Summary(now);
        return;
    }
    CameraFields f{};
    if (!camera || !ReadCamera(camera, &f)) {
        ++s.noCamera;
        Summary(now);
        return;
    }
    Track(frustum, &s.minFrustum, &s.maxFrustum);
    Track(temporal, &s.minTemporal, &s.maxTemporal);
    Track(prev, &s.minPrev, &s.maxPrev);
    if (f.cut) ++s.cuts;
    float product[16];
    RelativeViewProj(f.world, f.projection, product);
    const float vpErr = MaxDiff(product, f.viewProjRel);
    s.worstVp = std::fmax(s.worstVp, vpErr);
    if (s.left > 0) {
        const Settings settings = CurrentSettings();
        uint32_t frame = 0;
        ReadValue(g_base + g_found.frameCounter, &frame);
        if (frame % static_cast<uint32_t>(settings.probeEvery) == 0) {
            LogFrame(frame, f, frustum, temporal, prev, vpErr);
            ++s.logged;
        }
        if (--s.left == 0) {
            Log("sync stereo: probe window done (%d frames); the 10 s summaries go on",
                settings.probeFrames);
        }
    }
    Summary(now);
}

// --- Finding the places -----------------------------------------------------------------------

// The only place of a target's generated signature in .text, or 0.
uint32_t BySignature(const char* name, uint32_t textBegin, uint32_t textSize) {
    for (const sigs::Signature& sig : sigs::kSignatures) {
        if (std::strcmp(sig.name, name) != 0) continue;
        sigs::Pattern p;
        size_t where[2] = {};
        if (sig.resolve != sigs::Resolve::Direct || !sigs::Parse(sig.pattern, p) ||
            sigs::FindAll(reinterpret_cast<const uint8_t*>(g_base + textBegin), textSize, p,
                          where, 1) != 1) {
            return 0;
        }
        return textBegin + static_cast<uint32_t>(where[0]) + static_cast<uint32_t>(sig.at);
    }
    return 0;
}

void LogFound(const Found& f, const bool (&moved)[kTargets]) {
    for (int i = 0; i < kTargets; ++i) {
        const TargetInfo& t = kTargetInfo[i];
        if (f.ok[i]) {
            Log("sync stereo: %s found %s (+0x%X)", t.name,
                moved[i] ? "by its signature" : "at its place", f.at[i]);
        } else {
            Log("sync stereo: %s NOT found (+0x%X has other bytes, and no single match of its "
                "signature has them)",
                t.name, t.rva);
        }
    }
    Log("sync stereo: links: slot 43 calls SetViewProjFrustum %s, the projection calls the "
        "window's matrix %s, the tick calls frame begin %s, the world's mode %s, frame end %s, "
        "both with one object %s",
        f.frustumCallsSetViewProj ? "yes" : "NO", f.rebuildCallsWindow ? "yes" : "NO",
        f.tickCallsFrameBegin ? "yes" : "NO", f.tickCallsWorldMode ? "yes" : "NO",
        f.tickCallsFrameEnd ? "yes" : "NO", f.tickArgsAgree ? "yes" : "NO");
    Log("sync stereo: from the code: frame counter +0x%X%s, render frame +0x%X%s, the game "
        "+0x%X%s, world mode at +0x%X, frame end returns to +0x%X, frame begin to +0x%X, "
        "SetViewProjFrustum to +0x%X",
        f.frameCounter, f.frameCounter == kFrameCounter ? "" : " (moved)", f.renderFrame,
        f.renderFrame == kRenderFrame ? "" : " (moved)", f.gameObject,
        f.gameObject == kGameObject ? "" : " (moved)", f.worldModeAt, f.frameEndReturn,
        f.frameBeginReturn, f.viewProjReturn);
}

}  // namespace

void Install(uintptr_t base, const std::wstring& dir) {
    if (g_installed.exchange(true)) return;
    g_base = base;
    g_dir = dir;
    bool there = false;
    const std::string text = ReadSwitch(&there);
    const Settings s = ParseSwitch(there, text);
    if (s.mode == Mode::Off) {
        if (there) {
            Log("sync stereo: off (native_stereo.txt has no probe or on word at start; no hooks)");
        }
        return;
    }
    uint32_t textBegin = 0, textSize = 0;
    if (!base || !ImageText(base, &textBegin, &textSize)) {
        Log("sync stereo: NOT installed (the game's .text not read)");
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (rva < textBegin ||
            static_cast<uint64_t>(rva) + size > static_cast<uint64_t>(textBegin) + textSize) {
            return nullptr;
        }
        return reinterpret_cast<const uint8_t*>(base + rva);
    };
    uint32_t places[kTargets];
    bool moved[kTargets] = {};
    for (int i = 0; i < kTargets; ++i) places[i] = kTargetInfo[i].rva;
    Found f = Follow(places, fetch);
    bool retry = false;
    for (int i = 0; i < kTargets; ++i) {
        if (f.ok[i]) continue;
        const uint32_t at = BySignature(kTargetInfo[i].name, textBegin, textSize);
        if (at && at != places[i]) {
            places[i] = at;
            moved[i] = true;
            retry = true;
        }
    }
    if (retry) f = Follow(places, fetch);
    for (int i = 0; i < kTargets; ++i) moved[i] = moved[i] && f.ok[i];
    LogFound(f, moved);
    // Both camera classes take slot 43 from the same place.
    uintptr_t slot1 = 0, slot2 = 0;
    ReadValue(base + kCameraVtable + kFrustumSlot * 8, &slot1);
    ReadValue(base + kCameraVtable2 + kFrustumSlot * 8, &slot2);
    const bool slots = f.ok[kTFrustum] && slot1 == base + f.at[kTFrustum] &&
                       slot2 == base + f.at[kTFrustum];
    Log("sync stereo: camera vtables +0x%X and +0x%X slot %d %s", kCameraVtable, kCameraVtable2,
        kFrustumSlot, slots ? "are slot 43 (found)" : "are NOT slot 43 as found");
    g_found = f;
    if (!f.ProbeOk() || !slots) {
        Log("sync stereo: NOT installed: a place above was not found; the game renders as before");
        return;
    }
    // The settings first: the frame end's hook may run as soon as it is made.
    g_lastPoll = GetTickCount64();
    Apply(s);
    g_frustumHook = safetyhook::create_mid(reinterpret_cast<void*>(base + f.at[kTFrustum]),
                                           &OnFrustum);
    g_temporalHook = safetyhook::create_mid(reinterpret_cast<void*>(base + f.at[kTTemporal]),
                                            &OnTemporal);
    g_prevHook = safetyhook::create_mid(reinterpret_cast<void*>(base + f.at[kTStorePrev]),
                                        &OnStorePrev);
    // Last, so that the counters are there when it first reads them.
    g_endHook = safetyhook::create_mid(reinterpret_cast<void*>(base + f.frameEndReturn),
                                       &OnFrameEnd);
    if (!g_endHook) {
        g_frustumHook = {};
        g_temporalHook = {};
        g_prevHook = {};
        g_mode.store(Mode::Off, std::memory_order_release);
        Log("sync stereo: NOT installed: the frame end's hook failed");
        return;
    }
    Log("sync stereo: hooked (frame end +0x%X, slot 43 %s, temporal %s, store-prev %s)",
        f.frameEndReturn, g_frustumHook ? "yes" : "NO", g_temporalHook ? "yes" : "NO",
        g_prevHook ? "yes" : "NO");
}

Mode CurrentMode() {
    return g_mode.load(std::memory_order_acquire);
}

}  // namespace tsv::syncstereo
