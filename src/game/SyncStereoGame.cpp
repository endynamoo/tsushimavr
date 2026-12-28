// Native stereo by rendering twice per tick, in the game (SyncStereo.h, docs/NATIVE-STEREO.md
// part B). Phase 1: the places, checked by their bytes, and a read-only probe. Phase 2 (`on`):
// the second render, right after the tick's frame end, with the clock frozen.

#include "game/SyncStereoGame.h"
#include "core/SwitchFiles.h"

#include <windows.h>
#include <d3d12.h>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SigScan.h"
#include "core/Signatures.h"
#include "feature/Feature.h"
#include "game/CameraProbe.h"
#include "game/InGameMenuGame.h"  // ns-pairs-drop: the VR menu up (Unposed)
#include "game/StereoBuffersGame.h"  // B12-A
#include "game/StereoFinishGame.h"  // B12-D
#include "game/StereoArtifactsGame.h"  // B13
#include "game/StereoGeometryGame.h"  // B12-B, workstream B
#include "game/LodFlicker.h"  // LOD flicker: the places
#include "game/LodFlickerGame.h"  // LOD flicker: lod_hold=, lod_probe=
#include "game/StereoHistoryGame.h"  // B12-C
#include "game/StereoHistory.h"  // fix/ns-hang-jobs: kHangBailOutMs
#include "game/StereoPerfGame.h"  // B13: the frame rate
#include "game/StereoPassCutGame.h"  // B13-cut: cut_pass=
#include "game/StereoAsyncGame.h"  // ns-async: jobs_help=, gather_log=
#include "game/StereoShadowProbeGame.h"  // ns-right-radius: shadow_probe=
#include "game/StereoSharedShadowsGame.h"  // ns-shared-shadows: tile_left=
#include "platform/CrashGuard.h"
#include "platform/ExitGuard.h"
#include "platform/Probe.h"
#include "xr/DebugPanelLayer.h"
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

// --- Phase 2 state ---
// The second render's calls, resolved once at install (game thread reads them).
struct Call {
    uintptr_t fn = 0;
    uintptr_t rcx = 0;       // the argument, or the global to read it from (kLoadArg)
    uintptr_t rdx = 0;
    uint8_t flags = 0;       // StepFlag, and kFromContext
};
constexpr uint8_t kFromContext = 0x80;  // rdx = [the context global] at the time of the call
constexpr int kMostCalls = 80;
Call g_calls[kMostCalls];
int g_callCount = 0;
Call g_tail[4];
int g_tailCount = 0;
Plan g_plan;
std::atomic<bool> g_planOk{false};
std::atomic<bool> g_broken{false};       // a fault or an anomaly: never again this run, and
                                         // the camera goes back to alternating eyes
char g_brokenWhy[160] = "";              // why (game thread writes it once, before g_broken)
std::atomic<int> g_phase{0};             // 1 while the second render runs
std::atomic<bool> g_eyes{false};         // eyes=1
std::atomic<bool> g_particles{false};    // particles=1
std::atomic<bool> g_eyeHistory{false};   // eye_history=1
std::atomic<bool> g_aaTemporal{false};   // the game's AA or upscaler is temporal (SetGameAa)
std::atomic<bool> g_aaKnown{false};
std::atomic<bool> g_perEyeUpscale{false};  // the right eye's own FSR context exists (UpscaleGame)
std::atomic<uint64_t> g_rightRenders{0};   // right-eye second renders started
// ns-pairs-drop: the right render (its g_rightRenders number) whose cut is ours only (history_cut=,
// the game had none): FSR per eye keeps that eye's history (upscale::RouteIn::rightOwnCut).
std::atomic<uint64_t> g_rightOwnCutAt{0};
std::atomic<bool> g_ownPrev[2] = {false, false};  // each eye's last temporal update: its own bank
char g_aaName[96] = "?";                 // its name (written once, before g_aaKnown)
NoPairWatch g_noPair;                    // game thread
uint64_t g_lastPoses = 0;                // camera::MainPoses() at the last frame end
MainSkips g_lastSkips;                   // ns-pairs-drop: camera::MainSkips() at the last frame end
std::atomic<int> g_waitMs{3};            // wait_ms=
std::atomic<uint32_t> g_posesInSecond{0};  // the camera hook's SetPose calls in second renders
std::atomic<bool> g_foldOn{false};       // the second render folds the eye offset in
float g_foldOffset[3] = {};              // right - left, cm (game thread)
std::atomic<int32_t> g_leftCut{0};       // the first render's cut word
std::atomic<bool> g_grassDeferred{false};
std::atomic<bool> g_cutNext{false};      // a camera cut for the next tick (a change of mode)
safetyhook::MidHook g_foldHook;   // SetViewProjFrustum's first instruction
safetyhook::MidHook g_grassHook;  // frame end's grass release
safetyhook::MidHook g_flipHook;   // the scheduler's flip reading jobs made (+0x4D89E2)
safetyhook::MidHook g_shadowFrameHook;  // frame view's call of the shadow frame (kShadowFrameSite)
std::atomic<bool> g_shadowFrameLeft{true};  // shadow_frame=left: the second render skips it
std::atomic<bool> g_shadowFrameHooked{false};
std::atomic<uint32_t> g_shadowFrameSkips{0};  // second renders that kept the left eye's (10 s)
// 2026-12-11 (B11): gpu_wait=, skin_wait=, history_cut= (Settings).
std::atomic<bool> g_gpuWait{false};
std::atomic<bool> g_skinWait{false};
std::atomic<uint8_t> g_historyCut{0};
bool g_skinFound = false;          // the bone job's list checked in the exe (CheckSkinList)
uint64_t g_eclAtFrameEnd = 0;      // probe::ExecuteCalls() as the frame end's hook began
// The fence for gpu_wait (game thread).
struct GpuFence {
    ID3D12Fence* fence = nullptr;
    ID3D12CommandQueue* queue = nullptr;  // the queue it was made for (compared only)
    HANDLE event = nullptr;
    UINT64 value = 0;
    bool broken = false;
};
GpuFence g_gpu;
// The sun's cascades (SyncStereo.h kCascadeFitDone, kCascadeSubmit). Game thread only.
safetyhook::MidHook g_cascadeFitHook;     // after frame view's four fits
safetyhook::MidHook g_cascadeSubmitHook;  // where a cascade is put on the list to draw
safetyhook::MidHook g_cascadeDrawHook;    // fix/ns-hang-jobs: a cascade's draw (kCascadeDraw)
KeptCascades g_keptCascades;              // fix/ns-hang-jobs: left off this second render's list
std::atomic<uint32_t> g_cascadeDrawsSkipped{0};  // fix/ns-hang-jobs: their draws skipped (10 s;
                                                 // the draw may run on a job's thread)
std::atomic<bool> g_cascadesHooked{false};
std::atomic<bool> g_cascadesLeft{true};     // cascades=left
std::atomic<bool> g_shadowMapsLeft{false};  // shadow_maps=left, in force
std::atomic<bool> g_shadowMapsAsked{false};  // fix/ns-shadowmaps-2: asked (and refused)
bool ShadowMapsAsked() { return g_shadowMapsAsked.load(std::memory_order_relaxed); }
CascadeShot g_leftCascades;   // the first render's fit, this tick
CascadeShot g_rightCascades;  // the second render's own fit
struct CascadeStats {
    uint32_t compared = 0;     // second renders whose fit was compared with the left's
    uint32_t differed = 0;     // of them, with a cascade that differed
    uint32_t cascades = 0;     // cascades compared
    uint32_t cascadesOff = 0;  // of them, different
    uint32_t restored = 0;     // cascades put back to the left's
    uint32_t unmatched = 0;    // views not the same objects in both renders
    uint32_t noLeft = 0;       // second renders without the left's fit of this tick
    uint32_t mapsKept = 0;     // sun cascades not drawn again (shadow_maps=left)
    uint32_t keptFull = 0;      // fix/ns-hang-jobs: drawn after all (the kept list was full)
    uint32_t allKept = 0;      // B13 shadow_all=1: of them, kept by it (the sun's too without
                               // shadow_maps=left)
    uint32_t allDrawn = 0;     // B13 shadow_all=1: shadow cascades drawn again all the same (no
                               // one fit this tick: cascades=each, or no left fit)
    float worst = 0.0f;
    CascadeDiff worstAt;
};
CascadeStats g_cascadeStats;  // 10 s, game thread
std::atomic<uint32_t> g_flipSeq{0};     // flips seen
std::atomic<uint32_t> g_madeAtFlip{0};  // jobs made as the last flip read it
uint32_t g_lastFlipSeq = 0;             // game thread: g_flipSeq at the last frame end
std::atomic<bool> g_paused{false};      // the second render paused (Backoff): the eyes alternate
Backoff g_backoff;                      // game thread
// For the debug panel (CurrentStatus): the second renders run since start, the pause's end (ms,
// GetTickCount64) and why (a VerdictName literal).
std::atomic<uint64_t> g_secondRendersRun{0};
std::atomic<uint64_t> g_pauseUntil{0};
std::atomic<const char*> g_pauseWhy{nullptr};

// Each eye's camera as its last render left it: put back as the previous camera before that
// eye's temporal update, so each eye's motion is measured against its own last image.
struct EyeBank {
    bool valid = false;
    float pose[16];
    float world[16];
    float viewProj[16];
    float viewProjUnjittered[16];
    float origin[4];
    float fov;
};
EyeBank g_bank[2];  // game thread

struct SecondStats {
    uint64_t ran = 0, busy = 0, faults = 0;
    uint64_t running = 0, open = 0, noFlip = 0, noClock = 0;  // busy's reasons, and no clock
    uint64_t waited = 0;  // ticks whose jobs were still running at first and finished in wait_ms
    double ms = 0.0, worstMs = 0.0;
    double waitMs = 0.0, worstWaitMs = 0.0;  // the time spent waiting for the jobs
    // gpu_wait=1: the left eye's GPU work waited for.
    uint64_t gpuWaits = 0, gpuTimeouts = 0, gpuCouldNot = 0, submitsAfterEnd = 0;
    double gpuMs = 0.0, gpuWorstMs = 0.0;
    // The bone job's list: ticks with objects not ready, of them skipped (skin_wait=1), unread.
    uint64_t skinNotReady = 0, skinSkipped = 0, skinUnread = 0;
    uint64_t cutsLeft = 0, cutsRight = 0;  // history_cut= cuts written
    uint64_t lastLog = 0;
    bool first = true;
};
SecondStats g_second;  // game thread

// The frame rate and the health of `on` (game thread).
struct RateStats {
    uint64_t since = 0;            // GetTickCount64 at the window's start
    uint64_t frameEnds = 0;        // all ticks
    uint64_t notVr = 0;            // with the eyes: 3D ticks whose first render was no left eye
    uint64_t notPosed = 0;         // of those, ticks the camera hook did not pose (a menu, pause)
    uint64_t unposed[kUnposedCount] = {};  // ns-pairs-drop: notPosed by why (Unposed)
    uint64_t presents0 = 0;        // probe::FrameIndex() at the start
    uint64_t headsetFrames0 = 0, headsetPairs0 = 0;
};
RateStats g_rate;
HealthWindow g_health;
HealthJudge g_judge;
uint64_t g_healthPresents = 0;   // probe::FrameIndex() at the last frame end
uint64_t g_healthFrames0 = 0, g_healthPairs0 = 0;
bool g_lastWanted = false;       // the last tick wanted a second render (its presents count)

// The crash guard: native_stereo_try.txt is there while the second render is in its first
// stretch of a start (kGuardClearRuns second renders). Found at the next start, DecideGuard
// (SyncStereo.h) says whether it counts: a retry once, then a failure that is told (Fail).
uint64_t g_guardSince = 0;  // game thread: when the file was written, 0 = not written
bool g_guardCleared = false;
int g_guardTries = 1;               // what this start's guard writes as tries=
uint64_t g_guardRuns0 = 0;          // g_secondRendersRun when it was written
void ClearGuard(const char* why);

// No silent fall-back (SyncStereo.h): `on` that cannot run is told, then the game closes,
// or with `on fallback` the eyes alternate for the run.
std::atomic<bool> g_fallbackWord{false};  // native_stereo.txt says `on fallback`
std::atomic<bool> g_failed{false};        // Fail ran (once a run)
// fix/ns-hang-jobs: the hang guard (HangFallBack, HangBailOut; once a run each).
std::atomic<bool> g_hangFellBack{false};
std::atomic<bool> g_hangBailedOut{false};
std::atomic<uint64_t> g_hangSince{0};  // GetTickCount64 when the hung render began (about)
bool g_hangReturnTold = false;         // game thread
bool g_hooksMade = false;                 // Install made the frame end's hook
PairStall g_stall;                        // game thread
void Fail(const char* why);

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

void WarnEyeHistory();

std::string ReadSwitch(bool* there) {
    const std::wstring path = g_dir + L"native_stereo.txt";
    *there = switches::SwitchOnAt(path);
    if (!*there) return {};
    switches::Stream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

bool Same(const Settings& a, const Settings& b) {
    return a.there == b.there && a.mode == b.mode && a.probeFrames == b.probeFrames &&
           a.probeEvery == b.probeEvery && a.eyes == b.eyes && a.particles == b.particles &&
           a.fallback == b.fallback && a.eyeHistory == b.eyeHistory && a.waitMs == b.waitMs &&
           a.shadowFrameLeft == b.shadowFrameLeft && a.gpuWait == b.gpuWait &&
           a.skinWait == b.skinWait && a.historyCut == b.historyCut &&
           a.cascadesLeft == b.cascadesLeft && a.shadowMapsLeft == b.shadowMapsLeft;
}

void Apply(const Settings& s) {
    Settings before;
    {
        std::lock_guard lock(g_settingsLock);
        before = g_settings;
        g_settings = s;
    }
    g_mode.store(s.mode, std::memory_order_release);
    g_fallbackWord.store(s.fallback, std::memory_order_relaxed);
    g_probe.left = s.mode == Mode::Probe ? s.probeFrames : 0;
    Log("sync stereo: native_stereo.txt %s: %s (probe_frames=%d probe_every=%d eyes=%d "
        "particles=%d eye_history=%d wait_ms=%d shadow_frame=%s cascades=%s shadow_maps=%s)%s%s",
        s.there ? "is there" : "is gone", ModeName(s.mode), s.probeFrames, s.probeEvery,
        s.eyes ? 1 : 0, s.particles ? 1 : 0, s.eyeHistory ? 1 : 0, s.waitMs,
        s.shadowFrameLeft ? "left" : "each", s.cascadesLeft ? "left" : "each",
        s.shadowMapsLeft ? "left" : "each",
        s.mode == Mode::On && !g_planOk.load()
            ? ": the second render's calls were not all found, so `on` only probes"
            : "",
        s.mode == Mode::On && g_planOk.load() && !g_broken.load()
            ? (s.eyes ? ": BOTH EYES rendered in each tick (the left by the first render, the "
                        "right by the second)"
                      : ": the first gate, the same camera rendered twice a tick")
            : (s.mode == Mode::On && g_broken.load() ? ": off for this run, the eyes alternate"
                                                     : ""));
    if (s.mode == Mode::On) g_probe.left = s.probeFrames;
    g_eyes.store(s.eyes, std::memory_order_relaxed);
    g_particles.store(s.particles, std::memory_order_relaxed);
    g_eyeHistory.store(s.eyeHistory, std::memory_order_relaxed);
    if (s.eyeHistory != before.eyeHistory) WarnEyeHistory();
    g_waitMs.store(s.waitMs, std::memory_order_relaxed);
    g_shadowFrameLeft.store(s.shadowFrameLeft, std::memory_order_relaxed);
    g_gpuWait.store(s.gpuWait, std::memory_order_relaxed);
    g_skinWait.store(s.skinWait, std::memory_order_relaxed);
    g_historyCut.store(s.historyCut, std::memory_order_relaxed);
    if (s.gpuWait != before.gpuWait || s.skinWait != before.skinWait ||
        s.historyCut != before.historyCut || !before.there) {
        Log("sync stereo: B11 words: gpu_wait=%d (%s), skin_wait=%d (%s), history_cut=%s (%s)",
            s.gpuWait ? 1 : 0,
            s.gpuWait ? "the right eye waits for the left eye's GPU work" : "no wait, as before",
            s.skinWait ? 1 : 0,
            !g_skinFound ? "the bone job's list was NOT found: not checked"
            : s.skinWait ? "a tick with skinning not ready has no second render"
                         : "skinning not ready only counted",
            HistoryCutName(s.historyCut),
            s.historyCut == static_cast<uint8_t>(HistoryCut::Right)
                ? "a camera cut before each right eye: its temporal passes start over"
            : s.historyCut == static_cast<uint8_t>(HistoryCut::Both)
                ? "a camera cut before each eye: no temporal history at all"
                : "the game's histories as before");
    }
    if (s.shadowFrameLeft != before.shadowFrameLeft || !before.there) {
        Log("sync stereo: shadow frame: %s%s",
            s.shadowFrameLeft ? "the right eye keeps the left eye's (shadow_frame=left)"
                              : "each eye makes its own, the old way (shadow_frame=each)",
            g_shadowFrameHooked.load() ? "" : " (its call was NOT found: each eye makes its own)");
    }
    g_cascadesLeft.store(s.cascadesLeft, std::memory_order_relaxed);
    // fix/ns-shadowmaps-2: shadow_maps=left is refused (SyncStereo.h kLeaveCascadesOutSafe).
    g_shadowMapsAsked.store(s.shadowMapsLeft, std::memory_order_relaxed);
    g_shadowMapsLeft.store(LeavesCascadesOut(s.shadowMapsLeft), std::memory_order_relaxed);
    if (s.cascadesLeft != before.cascadesLeft || s.shadowMapsLeft != before.shadowMapsLeft ||
        !before.there) {
        Log("sync stereo: sun cascades: %s; sun shadow maps: %s%s",
            s.cascadesLeft ? "the right eye's put back to the left eye's fit (cascades=left)"
                           : "each eye's own fit (cascades=each)",
            LeavesCascadesOut(s.shadowMapsLeft)
                ? "the right eye samples the left eye's, not drawn again (shadow_maps=left)"
            : s.shadowMapsLeft
                ? "shadow_maps=left REFUSED: leaving the sun's cascades out of the second render "
                  "crashed its frame end (2026-12-14 10:17 and 11:38); drawn again for the right "
                  "eye, from the same fit as the left eye's (cascades=left)"
                : "drawn again for the right eye (shadow_maps=each)",
            g_cascadesHooked.load() ? "" : " (their places were NOT found: each eye its own)");
    }
    g_health = HealthWindow{};
    g_judge = HealthJudge{};
    g_backoff = Backoff{};
    g_paused.store(false, std::memory_order_relaxed);
    if (before.mode == Mode::On && s.mode != Mode::On) ClearGuard("`on` was turned off");
    g_stall.Reset();
    // `on` asked in the run (the hooks were made for `probe`) when its calls were not found.
    if (g_hooksMade && s.mode == Mode::On && before.mode != Mode::On && !g_planOk.load()) {
        Fail("its calls were not all found in this build of the game");
    }
    // A change of mode or eyes: no history crosses it (the banks, and a camera cut, as the
    // game's set cut +0x806D80 makes one: the word at least 1, the byte 1).
    g_bank[0].valid = false;
    g_bank[1].valid = false;
    if ((before.mode == Mode::On) != (s.mode == Mode::On) ||
        (s.mode == Mode::On && before.eyes != s.eyes)) {
        g_cutNext.store(true, std::memory_order_relaxed);
    }
}

void Poll(uint64_t now) {
    if (now - g_lastPoll < 500) return;
    g_lastPoll = now;
    bool there = false;
    const std::string text = ReadSwitch(&there);
    const Settings s = ParseSwitch(there, text);
    stereobuf::OnWords(there, text);  // B12-A: own_streams=, own_light=, view_bank=
    geometry::Apply(there, text);  // B12-B's words (logged when they change)
    lodflicker::Apply(there, text);  // LOD flicker: lod_hold=, lod_probe=
    finish::Apply(there, text);  // B12-D: fog_history=, fog_rays=, own_proxy=, particle_eye=
    artifacts::Apply(there, text);  // B13: noise_hold=
    passcut::Apply(there, text);  // B13-cut: cut_pass=
    shadowprobe::Apply(there, text);  // ns-right-radius: shadow_probe=
    sharedshadows::Apply(there, text);  // ns-shared-shadows: tile_left=
    stereohistory::OnText(text, now);  // B12-C: its words and its 10 s line
    stereoperf::OnWords(there, text);  // B13: shadow_all=, perf_log=
    nsasync::Apply(there, text);  // ns-async: jobs_help=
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

bool SecondWanted() {
    return g_mode.load(std::memory_order_acquire) == Mode::On &&
           g_planOk.load(std::memory_order_acquire) && !g_broken.load(std::memory_order_relaxed) &&
           !g_paused.load(std::memory_order_relaxed);
}

// The retry's alert (Install), taken down when the crash guard goes (ClearGuard).
constexpr const char* kTryingAgainTitle = "NATIVE STEREO: TRYING AGAIN";

std::wstring GuardPath() {
    return g_dir + L"native_stereo_try.txt";
}

void ClearGuard(const char* why) {
    if (g_guardSince == 0 || g_guardCleared) return;
    g_guardCleared = true;
    DeleteFileW(GuardPath().c_str());
    Log("sync stereo: the crash guard (native_stereo_try.txt) removed: %s", why);
    xr::debugpanellayer::ClearAlert(kTryingAgainTitle);  // the retry's alert, if still up
}

void WriteGuard() {
    if (g_guardSince != 0) return;
    g_guardSince = GetTickCount64();
    const HANDLE file = CreateFileW(GuardPath().c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        Log("sync stereo: the crash guard (native_stereo_try.txt) could NOT be written");
        return;
    }
    g_guardRuns0 = g_secondRendersRun.load(std::memory_order_relaxed);
    const std::string text = GuardText(g_guardTries, crash::Started());
    DWORD written = 0;
    WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    CloseHandle(file);
}

// Turns the second render off for the rest of the run; the camera goes back to alternating eyes.
void FallBack(const char* why) {
    if (g_broken.load()) return;
    snprintf(g_brokenWhy, sizeof(g_brokenWhy), "%s", why);
    g_broken.store(true);
    g_bank[0].valid = g_bank[1].valid = false;
    g_cutNext.store(true, std::memory_order_relaxed);
    Log("sync stereo: FALLING BACK to alternating eyes (AER) for this run: %s. The game renders "
        "once a tick again and the probe's summaries go on; restart the game to try `on` again",
        why);
    ClearGuard("the second render stopped on its own");
}

// The game's own window (top level, visible, this process's).
HWND GameWindow() {
    struct Find {
        HWND found = nullptr;
    } find;
    EnumWindows(
        [](HWND window, LPARAM param) -> BOOL {
            DWORD process = 0;
            GetWindowThreadProcessId(window, &process);
            if (process != GetCurrentProcessId() || !IsWindowVisible(window) ||
                GetWindow(window, GW_OWNER)) {
                return TRUE;
            }
            reinterpret_cast<Find*>(param)->found = window;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&find));
    return find.found;
}

std::wstring Wide(const std::string& text) {
    if (text.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n);
    return out;
}

std::wstring g_boxText;  // written once by Fail, before the box's thread starts

DWORD WINAPI BoxThread(void*) {
    MessageBoxW(nullptr, g_boxText.c_str(), L"Genk\u014D: Fallen Tsushima - native stereo",
                MB_OK | MB_ICONERROR | MB_TOPMOST | MB_SETFOREGROUND | MB_SYSTEMMODAL);
    return 0;
}

// Fail's close: the headset's message for kAlertMs (QuitDue), then WM_CLOSE to the game's
// window (its own close: its saves, ExitGuard); if the process still runs kCloseWaitMs later,
// it ends here (marked closed: the failure is told, not a crash).
DWORD WINAPI CloseThread(void*) {
    const uint64_t start = GetTickCount64();
    while (!QuitDue(xr::debugpanellayer::AlertShownMs(), GetTickCount64() - start)) {
        if (exitguard::Exiting()) return 0;
        Sleep(100);
    }
    if (exitguard::Exiting()) return 0;
    HWND window = GameWindow();
    const bool sent = window && PostMessageW(window, WM_CLOSE, 0, 0);
    Log("sync stereo: closing the game (native stereo failed): %s",
        sent ? "WM_CLOSE sent to the game's window" : "the game's window was NOT found");
    LogFlush();
    const uint64_t closeAt = GetTickCount64();
    while (GetTickCount64() - closeAt < (sent ? kCloseWaitMs : 0)) {
        if (exitguard::Exiting()) return 0;
        Sleep(100);
    }
    if (exitguard::Exiting()) return 0;
    Log("sync stereo: the game did not close in %llu s: the process ends here",
        static_cast<unsigned long long>((GetTickCount64() - closeAt) / 1000));
    LogFlush();
    crash::MarkExited();
    TerminateProcess(GetCurrentProcess(), 1);
    return 0;
}

void WriteFailure(const std::string& why, bool fallback) {
    Failure f;
    f.there = true;
    SYSTEMTIME t{};
    GetLocalTime(&t);
    char when[32];
    snprintf(when, sizeof(when), "%04u-%02u-%02u %02u:%02u:%02u", t.wYear, t.wMonth, t.wDay,
             t.wHour, t.wMinute, t.wSecond);
    f.when = when;
    f.reason = why;
    f.fallback = fallback;
    const std::string text = FailureText(f);
    const HANDLE file = CreateFileW((g_dir + kFailedFile).c_str(), GENERIC_WRITE, 0, nullptr,
                                    CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        Log("sync stereo: native_stereo_failed.txt could NOT be written");
        return;
    }
    DWORD written = 0;
    WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    CloseHandle(file);
}

// `on` cannot run (SyncStereo.h, no silent fall-back): the second render stops for the run (the
// eyes alternate meanwhile), the reason goes to native_stereo_failed.txt for the launcher, and
// the player is told in the headset; then the game closes (with a message box too), or with
// `on fallback` the run goes on in AER. Once a run; any thread.
void Fail(const char* why) {
    if (g_failed.exchange(true)) return;
    const bool fallback = StepOnFail(g_fallbackWord.load(std::memory_order_relaxed)) == FailStep::FallBack;
    FallBack(why);
    // The next start tries again (the guard told its story here).
    DeleteFileW(GuardPath().c_str());
    WriteFailure(why, fallback);
    const std::string message = FailMessage(why, fallback);
    Log("sync stereo: NATIVE STEREO FAILED: %s; %s", why,
        fallback ? "`on fallback`: the eyes alternate (AER) for the rest of this run"
                 : "the player is told (the headset, a message box) and the game closes");
    LogFlush();
    xr::debugpanellayer::ShowAlert("NATIVE STEREO FAILED", message, fallback ? kAlertMs : 0);
    if (fallback) return;
    g_boxText = Wide(message);
    if (HANDLE box = CreateThread(nullptr, 0, &BoxThread, nullptr, 0, nullptr)) CloseHandle(box);
    if (HANDLE closer = CreateThread(nullptr, 0, &CloseThread, nullptr, 0, nullptr)) {
        CloseHandle(closer);
    } else {
        Log("sync stereo: the close's thread could NOT start: the eyes alternate until the game "
            "is closed");
    }
}

// Two bad windows in a row (Health): pause the second render and try again later (Backoff,
// SyncStereo.h), or, when the retries are used up, fall back for the run.
void Pause(Verdict v, uint64_t now) {
    if (g_broken.load()) return;
    const uint64_t ms = g_backoff.Fall(v, now);
    if (ms == 0) {
        char why[160];
        snprintf(why, sizeof(why), "%s (after %d pauses)", VerdictName(v), kMostPauses);
        Fail(why);
        return;
    }
    g_pauseUntil.store(now + ms, std::memory_order_relaxed);
    g_pauseWhy.store(VerdictName(v), std::memory_order_relaxed);
    g_paused.store(true, std::memory_order_relaxed);
    g_bank[0].valid = g_bank[1].valid = false;
    g_cutNext.store(true, std::memory_order_relaxed);
    Log("sync stereo: PAUSED for %llu s (pause %d): %s. The eyes alternate (AER) meanwhile; "
        "then the second render tries again",
        static_cast<unsigned long long>(ms / 1000), g_backoff.pauses, VerdictName(v));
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

bool ReadBank(uintptr_t c, EyeBank* b) {
    b->valid = ReadBytes(c + kPose, b->pose, sizeof(b->pose)) &&
               ReadBytes(c + kWorld, b->world, sizeof(b->world)) &&
               ReadBytes(c + kViewProjRel, b->viewProj, sizeof(b->viewProj)) &&
               ReadBytes(c + kViewProjRel + 0x40, b->viewProjUnjittered,
                         sizeof(b->viewProjUnjittered)) &&
               ReadBytes(c + kOrigin, b->origin, sizeof(b->origin)) && ReadValue(c + kFov, &b->fov);
    return b->valid;
}

// What store-previous (+0x808A40) would have written from this eye's last camera.
void WriteBankAsPrevious(uintptr_t c, const EyeBank& b) {
    WriteBytes(c + kPrevBlock, b.pose, sizeof(b.pose));
    WriteBytes(c + kPrevBlock + 0x40, b.world, sizeof(b.world));
    WriteBytes(c + kPrevViewProj, b.viewProj, sizeof(b.viewProj));
    WriteBytes(c + kPrevViewProj + 0x40, b.viewProjUnjittered, sizeof(b.viewProjUnjittered));
    WriteBytes(c + kPrevOrigin, b.origin, sizeof(b.origin));
    WriteBytes(c + kPrevFov, &b.fov, sizeof(b.fov));
}

void OnTemporal(SafetyHookContext& ctx) {
    CountIfMain(ctx, g_temporalCalls);
    const uintptr_t camera = static_cast<uintptr_t>(ctx.rcx);
    if (!camera || camera != g_mainCamera.load(std::memory_order_relaxed) || !SecondWanted()) {
        return;
    }
    const int phase = g_phase.load(std::memory_order_relaxed);
    if (phase == 0) {
        int32_t cut = 0;
        ReadValue(camera + kCut, &cut);
        g_leftCut.store(cut, std::memory_order_relaxed);
        // history_cut=both: the left eye's temporal passes start over too (B11).
        if (CutsBefore(g_historyCut.load(std::memory_order_relaxed), 0)) {
            const int32_t word = cut > 1 ? cut : 1;
            const uint8_t byte = 1;
            WriteBytes(camera + kCut, &word, sizeof(word));
            WriteBytes(camera + kCutByte, &byte, sizeof(byte));
            geometry::NoteOwnCut(0);  // B12-B: fade_keep=
            {  // B13-cut: cut_pass=
                uint32_t tick = 0;
                ReadValue(g_base + g_found.frameCounter, &tick);
                passcut::NoteOwnCut(0, cut, tick);
            }
            ++g_second.cutsLeft;
        }
    }
    // eye_history=1: each eye measured against its own last camera. Off (the default), the
    // previous camera is the last render's, the other eye's, which is what the game's one TAA
    // history texture holds: its reprojection stays consistent (as with alternating eyes).
    // With a temporal AA the game's one history texture holds the other eye's image: banked
    // cameras would reproject it as this eye's last one (6 cm of doubling), so it is not used
    // then (SetGameAa warns).
    // FSR per eye: each eye's FSR context holds that eye's own last image, so the banks are
    // what its motion vectors must measure against (docs/UPSCALE.md "FSR 4 per eye").
    const bool perEye = g_perEyeUpscale.load(std::memory_order_relaxed);
    const bool bank = (perEye || (g_eyeHistory.load(std::memory_order_relaxed) &&
                                  !g_aaTemporal.load(std::memory_order_relaxed))) &&
                      g_bank[phase].valid;
    // B12-C history_keep=left / history_eyes=1: the eye's temporal targets hold its own last
    // image, so its temporal update gets its own last camera.
    const bool ownPrev =
        !bank && g_bank[phase].valid && stereohistory::OwnPreviousCamera(phase);
    if (ownPrev) WriteBankAsPrevious(camera, g_bank[phase]);
    if (bank) WriteBankAsPrevious(camera, g_bank[phase]);
    g_ownPrev[phase ? 1 : 0].store(bank || ownPrev, std::memory_order_release);
}

// SetViewProjFrustum's first instruction: in the second render, from slot 43 on the main
// camera, the right eye's offset goes into the relative VP (r8, slot 43's own stack copy).
void OnSetViewProj(SafetyHookContext& ctx) {
    const int phase = g_phase.load(std::memory_order_relaxed);
    const bool fold = phase == 1 && g_foldOn.load(std::memory_order_relaxed);
    // B12-B (eye_frustum=1): each eye of a pair its own off-axis frustum, the left in the first
    // render of a pair tick, the right in the folded second render.
    const bool frustum = geometry::FrustumWanted() &&
                         (phase == 1 ? fold
                                     : SecondWanted() && g_eyes.load(std::memory_order_relaxed));
    if (!fold && !frustum) {
        return;
    }
    const uintptr_t camera = static_cast<uintptr_t>(ctx.rcx);
    uintptr_t from = 0;
    if (!camera || camera != g_mainCamera.load(std::memory_order_relaxed) ||
        !ReadValue(ctx.rsp, &from) || from != g_base + g_found.viewProjReturn) {
        return;
    }
    float vp[16];
    if (!ReadBytes(static_cast<uintptr_t>(ctx.r8), vp, sizeof(vp))) return;
    if (frustum) geometry::EyeFrustum(camera, phase == 1 ? 1 : 0, vp);  // B12-B
    if (fold) FoldOffset(vp, g_foldOffset, vp);
    WriteBytes(static_cast<uintptr_t>(ctx.r8), vp, sizeof(vp));
}

bool World3d() {
    uint8_t world = 0;
    return ReadValue(g_base + g_found.gameObject + g_found.worldModeAt, &world) && world >= 2;
}

// Frame end's grass release: skipped in the first render's frame end when a second render
// will follow; that one's frame end releases them.
void OnGrass(SafetyHookContext& ctx) {
    if (g_phase.load(std::memory_order_relaxed) != 0 || !SecondWanted()) return;
    uintptr_t from = 0;
    if (!ReadValue(ctx.rsp + kFrameEndFrame, &from) || from != g_base + g_found.frameEndReturn ||
        !World3d()) {
        return;
    }
    g_grassDeferred.store(true, std::memory_order_relaxed);
    ctx.rip = g_base + kGrassAfter;
}

// Frame view's call of the shadow frame (SyncStereo.h kShadowFrameSite): skipped in the second
// render with shadow_frame=left, so the right eye draws with the left eye's frame.
bool SkipShadowFrame() {
    return g_shadowFrameHooked.load(std::memory_order_relaxed) &&
           g_shadowFrameLeft.load(std::memory_order_relaxed);
}

void OnShadowFrame(SafetyHookContext& ctx) {
    if (g_phase.load(std::memory_order_relaxed) != 1 || !SkipShadowFrame()) return;
    g_shadowFrameSkips.fetch_add(1, std::memory_order_relaxed);
    ctx.rip = g_base + kShadowFrameAfter;
}

// After frame view's four cascade fits (SyncStereo.h kCascadeFitDone). The first render keeps
// its fit; the second compares its own with it and, with cascades=left, puts the left's back.
void OnCascadeFitDone(SafetyHookContext&) {
    if (!SecondWanted()) return;
    uint32_t counter = 0;
    ReadValue(g_base + g_found.frameCounter, &counter);
    const auto read = [](uintptr_t at, void* out, size_t n) { return ReadBytes(at, out, n); };
    if (g_phase.load(std::memory_order_relaxed) == 0) {
        TakeCascades(g_base, counter, read, &g_leftCascades);
        shadowprobe::FitDone(0, counter);  // ns-right-radius
        return;
    }
    shadowprobe::FitDone(1, counter);  // ns-right-radius (the drawn flags: never restored below)
    CascadeStats& st = g_cascadeStats;
    if (!g_leftCascades.valid || g_leftCascades.counter != counter) {
        ++st.noLeft;
        return;
    }
    TakeCascades(g_base, counter, read, &g_rightCascades);
    const CascadeDiff d = CompareCascades(g_leftCascades, g_rightCascades);
    ++st.compared;
    st.cascades += static_cast<uint32_t>(d.compared);
    st.cascadesOff += static_cast<uint32_t>(d.differing);
    st.unmatched += static_cast<uint32_t>(d.unmatched);
    if (d.differing) {
        ++st.differed;
        if (d.worst > st.worst || st.worstAt.view < 0) {
            st.worst = std::fmax(st.worst, d.worst);
            st.worstAt = d;
        }
    }
    if (d.differing && g_cascadesLeft.load(std::memory_order_relaxed)) {
        const auto write = [](uintptr_t at, const void* in, size_t n) {
            return WriteBytes(at, in, n);
        };
        st.restored += static_cast<uint32_t>(RestoreCascades(g_leftCascades, g_rightCascades, write));
    }
}

// Where a cascade is put on the list of views to draw (SyncStereo.h kCascadeSubmit; rbp is the
// cascade, al +0x64CB50's answer). shadow_maps=left: the sun's are not drawn again in the
// second render.
void OnCascadeSubmit(SafetyHookContext& ctx) {
    const bool all = stereoperf::ShadowAll();  // B13 shadow_all=1
    if (g_phase.load(std::memory_order_relaxed) != 1 ||
        (!g_shadowMapsLeft.load(std::memory_order_relaxed) && !all) || (ctx.rax & 0xFF) == 0) {
        return;
    }
    uintptr_t view = 0;
    if (!ReadValue(static_cast<uintptr_t>(ctx.rbp) + kCascadeView, &view)) return;
    bool keep = g_shadowMapsLeft.load(std::memory_order_relaxed) && KeepsLeftMap(g_base, view);
    if (!keep && all) {
        // B13: every shadow view, only while both eyes have one fit this tick (cascades=left put
        // the right eye's back to the left eye's, taken in this tick's first render).
        uint32_t counter = 0;
        ReadValue(g_base + g_found.frameCounter, &counter);
        const bool leftFit = g_leftCascades.valid && g_leftCascades.counter == counter;
        keep = stereoperf::IsShadowView(view) && leftFit &&
               g_cascadesLeft.load(std::memory_order_relaxed);
        if (keep) ++g_cascadeStats.allKept;
        else ++g_cascadeStats.allDrawn;
    }
    if (!keep) return;
    // fix/ns-hang-jobs: left off the list only when its draw is skipped too (OnCascadeDraw).
    if (!g_keptCascades.Add(static_cast<uintptr_t>(ctx.rbp))) {
        ++g_cascadeStats.keptFull;
        return;
    }
    ctx.rax &= ~static_cast<uintptr_t>(0xFF);
    ++g_cascadeStats.mapsKept;
}

// fix/ns-hang-jobs: a cascade's draw (SyncStereo.h kCascadeDraw, rcx = the cascade). One that
// this second render left off the list has no prepared draw object: its draw returns at once.
void OnCascadeDraw(SafetyHookContext& ctx) {
    if (g_phase.load(std::memory_order_relaxed) != 1 ||
        !g_keptCascades.Has(static_cast<uintptr_t>(ctx.rcx))) {
        return;
    }
    ctx.rip = g_base + kCascadeDrawRet;
    g_cascadeDrawsSkipped.fetch_add(1, std::memory_order_relaxed);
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

// --- Phase 2: the second render ---------------------------------------------------------------

using GameFn = void(__fastcall*)(uintptr_t, uintptr_t);
const char* g_callNames[kMostCalls] = {};
const char* g_tailNames[4] = {};
std::atomic<const char*> g_stepNow{""};  // B13: the call running now, for the hang watch

// fix/ns-shadowmaps-2: the last fault RunCalls caught (the 11:38 frame end fault was caught
// without its address, and the dump no longer had it). Game thread only.
struct CaughtFault {
    uint32_t code = 0;
    uintptr_t at = 0;      // the instruction
    uintptr_t target = 0;  // an access violation's address
    int access = -1;       // 0 read, 1 write, 8 execute
};
CaughtFault g_caughtFault;

int KeepFault(EXCEPTION_POINTERS* info) {
    g_caughtFault = CaughtFault{};
    if (info && info->ExceptionRecord) {
        const EXCEPTION_RECORD* r = info->ExceptionRecord;
        g_caughtFault.code = r->ExceptionCode;
        g_caughtFault.at = reinterpret_cast<uintptr_t>(r->ExceptionAddress);
        if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2) {
            g_caughtFault.access = static_cast<int>(r->ExceptionInformation[0]);
            g_caughtFault.target = static_cast<uintptr_t>(r->ExceptionInformation[1]);
        }
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

// " (code at GhostOfTsushima.exe+0x..., reading 0x...)" for the last caught fault.
std::string CaughtFaultText() {
    const CaughtFault& f = g_caughtFault;
    if (!f.code) return {};
    const bool inGame = g_base && f.at >= g_base && f.at - g_base < 0x4000000;
    char text[160];
    int n = snprintf(text, sizeof(text), " (0x%08X at %s0x%llX", f.code,
                     inGame ? "GhostOfTsushima.exe+" : "",
                     static_cast<unsigned long long>(inGame ? f.at - g_base : f.at));
    if (n > 0 && n < static_cast<int>(sizeof(text)) && f.access >= 0) {
        n += snprintf(text + n, sizeof(text) - n, ", %s 0x%llX",
                      f.access == 1 ? "writing" : f.access == 8 ? "executing" : "reading",
                      static_cast<unsigned long long>(f.target));
    }
    if (n > 0 && n < static_cast<int>(sizeof(text)) - 1) snprintf(text + n, sizeof(text) - n, ")");
    return text;
}

// Runs the calls in order; false, with the index of the call, if one faulted. Plain data only
// (structured exceptions). B13: each call's time goes to `clock` at `first` + its index.
bool RunCalls(const Call* calls, int count, bool particles, bool timeMoves, bool world3d,
              int* at, stereoperf::StepClock* clock, int first,
              const char* const* names = nullptr, uintptr_t particleCamera = 0) {
    __try {
        for (int i = 0; i < count; ++i) {
            *at = i;
            const Call& c = calls[i];
            if (names) g_stepNow.store(names[i] ? names[i] : "?", std::memory_order_relaxed);
            // B13 particle_camera=1: in place of the particle step, only its camera's constants
            // (+0x74F2F0 on the step's own particle system), never the step's simulation.
            if ((c.flags & kParticles) && particleCamera) {
                if (names) g_stepNow.store("38 particles' camera only", std::memory_order_relaxed);
                reinterpret_cast<GameFn>(particleCamera)(c.rcx, 0);
                continue;
            }
            if ((c.flags & kAudio) || ((c.flags & kParticles) && !particles) ||
                ((c.flags & kTimeMoves) && !timeMoves) || ((c.flags & kWorld3d) && !world3d)) {
                continue;
            }
            uintptr_t rcx = c.rcx;
            if (c.flags & kLoadArg) {
                rcx = *reinterpret_cast<const uintptr_t*>(c.rcx);
                if (!rcx) continue;
            }
            const uintptr_t rdx =
                (c.flags & kFromContext) ? *reinterpret_cast<const uintptr_t*>(c.rdx) : c.rdx;
            LARGE_INTEGER a{}, b{};
            const uint64_t cycles = stereoperf::StepCycles();
            QueryPerformanceCounter(&a);
            reinterpret_cast<GameFn>(c.fn)(rcx, rdx);
            QueryPerformanceCounter(&b);
            clock->Add(first + i, b.QuadPart - a.QuadPart);
            if (cycles) clock->AddBusy(first + i, b.QuadPart - a.QuadPart, stereoperf::StepCycles() - cycles);
        }
        *at = -1;
        if (names) g_stepNow.store("", std::memory_order_relaxed);
        return true;
    } __except (KeepFault(GetExceptionInformation())) {
        if (names) g_stepNow.store("", std::memory_order_relaxed);
        return false;
    }
}

bool CallRelease(uintptr_t fn, uintptr_t grass) {
    __try {
        reinterpret_cast<GameFn>(fn)(grass, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The grass buffers the first render's frame end kept, when no second render takes them.
void ReleaseDeferredGrass() {
    if (g_grassDeferred.exchange(false, std::memory_order_relaxed)) {
        CallRelease(g_base + kGrassRelease, g_base + kGrass);
    }
}

double Ms(const LARGE_INTEGER& a, const LARGE_INTEGER& b) {
    LARGE_INTEGER f{};
    QueryPerformanceFrequency(&f);
    return f.QuadPart ? 1000.0 * static_cast<double>(b.QuadPart - a.QuadPart) / f.QuadPart : 0.0;
}

enum class Second : uint8_t { Ran, Busy, NotVr, NoClock, Fault };

// The sun's cascades for the 10 s line, then cleared: how often the right eye's own fit differed
// from the left eye's, by how much and where, what was put back and what was kept.
std::string CascadeLine() {
    CascadeStats& st = g_cascadeStats;
    if (!g_cascadesHooked.load(std::memory_order_relaxed)) {
        st = CascadeStats{};
        return "; sun cascades: their places NOT found (each eye its own)";
    }
    char where[96] = "";
    if (st.worstAt.view >= 0) {
        snprintf(where, sizeof(where), " (view %d cascade %d, %s +0x%X)", st.worstAt.view,
                 st.worstAt.cascade, st.worstAt.inCamera ? "its camera" : "the cascade",
                 st.worstAt.offset);
    }
    // B13 shadow_all=1: the cascades it kept among those not drawn again.
    char all[160] = "";
    if (stereoperf::ShadowAll() || st.allKept || st.allDrawn) {
        snprintf(all, sizeof(all),
                 "; shadow_all=%d: %u kept by it, %u drawn again all the "
                 "same (no one fit in that tick)",
                 stereoperf::ShadowAll() ? 1 : 0, st.allKept, st.allDrawn);
    }
    char line[640];  // fix/ns-hang-jobs: 560 -> 640 (the draws skipped)
    snprintf(line, sizeof(line),
             "; sun cascades %s: %u second renders compared, %u with a fit that differed from "
             "the left eye's (%u of %u cascades, worst %.3g%s), %u cascades put back, %u views "
             "not matched, %u without the left's fit; sun maps %s (%u cascades not drawn again, "
             "%u of their draws skipped, %u drawn as the kept list was full)%s",
             g_cascadesLeft.load() ? "left" : "each", st.compared, st.differed, st.cascadesOff,
             st.cascades, st.worst, where, st.restored, st.unmatched, st.noLeft,
             g_shadowMapsLeft.load()   ? "left"
             : ShadowMapsAsked()       ? "each (shadow_maps=left refused)"
                                       : "each",
             st.mapsKept,
             g_cascadeDrawsSkipped.exchange(0, std::memory_order_relaxed),
             st.keptFull, all);
    st = CascadeStats{};
    return line;
}

// Every 10 s while `on`: the frame rate, the second render's cost and the headset's share of
// pairs.
void SecondSummary(uint64_t now) {
    SecondStats& st = g_second;
    RateStats& r = g_rate;
    const uint64_t presents = probe::FrameIndex();
    uint64_t frames = 0, pairs = 0;
    xr::ShownCounts(&frames, &pairs);
    if (r.since == 0) {
        r = RateStats{};
        r.since = now;
        r.presents0 = presents;
        r.headsetFrames0 = frames;
        r.headsetPairs0 = pairs;
        return;
    }
    const uint64_t span = now - r.since;
    if (span < 10000) return;
    const uint64_t hf = frames - r.headsetFrames0, hp = pairs - r.headsetPairs0;
    const bool eyes = g_eyes.load(std::memory_order_relaxed);
    const auto u = [](uint64_t v) { return static_cast<unsigned long long>(v); };
    const uint64_t asked = st.ran + st.busy + st.noClock;
    char state[200] = "";
    if (g_broken.load()) {
        snprintf(state, sizeof(state), "; OFF for this run: %s", g_brokenWhy);
    } else if (g_paused.load()) {
        snprintf(state, sizeof(state), "; PAUSED for %llu s more (pause %d), the eyes alternate",
                 u(g_backoff.until > now ? (g_backoff.until - now + 999) / 1000 : 0),
                 g_backoff.pauses);
    }
    // ns-pairs-drop: the ticks not posed, by why.
    char unposed[320] = "";
    {
        size_t at = 0;
        for (int i = 0; i < kUnposedCount && at < sizeof(unposed); ++i) {
            if (r.unposed[i] == 0) continue;
            const int n = snprintf(unposed + at, sizeof(unposed) - at, "%s%llu %s", at ? ", " : ": ",
                                   u(r.unposed[i]), UnposedName(static_cast<Unposed>(i)));
            if (n > 0) at += static_cast<size_t>(n);
        }
    }
    // Ticks are the game's 3D-world ticks with the camera found (menus and loading are not
    // counted; their presents are).
    Log("sync stereo: second render 10 s: %.1f 3D ticks/s, %.1f second renders/s = %.1f %s/s "
        "(each eye %.1f fps), %.1f presents/s; of %llu asked: ran %llu (avg %.2f ms, worst %.2f "
        "ms on the game's thread), skipped %llu (%llu jobs still running after %d ms, %llu a job "
        "opened after frame end, %llu no scheduler flip seen), %llu no clock; jobs waited for in "
        "%llu (avg %.2f ms, worst %.2f ms); %llu not a pair's left eye (%llu of them the camera not "
        "posed%s); headset %.1f fps, %.0f%% of them pairs; "
        "SetPose in the second render %u; shadow frame %s (%u kept the left eye's)%s%s",
        PerSecond(r.frameEnds, span), PerSecond(st.ran, span), PerSecond(st.ran, span),
        eyes ? "pairs" : "repeats", eyes ? PerSecond(st.ran, span) : PerSecond(r.frameEnds, span),
        PerSecond(presents - r.presents0, span), u(asked), u(st.ran),
        st.ran ? st.ms / st.ran : 0.0, st.worstMs, u(st.busy), u(st.running), g_waitMs.load(),
        u(st.open), u(st.noFlip), u(st.noClock), u(st.waited),
        st.waited ? st.waitMs / st.waited : 0.0, st.worstWaitMs, u(r.notVr), u(r.notPosed),
        unposed, PerSecond(hf, span),
        hf ? 100.0 * static_cast<double>(hp) / static_cast<double>(hf) : 0.0,
        g_posesInSecond.exchange(0, std::memory_order_relaxed),
        !g_shadowFrameHooked.load() ? "not found"
        : g_shadowFrameLeft.load() ? "left"
                                   : "each",
        g_shadowFrameSkips.exchange(0, std::memory_order_relaxed), state, CascadeLine().c_str());
    // B11's words, on a line of its own.
    Log("sync stereo: B11 10 s: gpu_wait=%d: waited %llu (avg %.2f ms, worst %.2f ms, %llu ran out "
        "at %u ms, %llu could not wait), %.1f submits per wait after frame end; skin_wait=%d: %llu "
        "ticks with skinning not ready (%llu skipped), %llu list unread%s; history_cut=%s: cuts %llu "
        "left, %llu right",
        g_gpuWait.load() ? 1 : 0, u(st.gpuWaits), st.gpuWaits ? st.gpuMs / st.gpuWaits : 0.0,
        st.gpuWorstMs, u(st.gpuTimeouts), kGpuWaitMostMs, u(st.gpuCouldNot),
        st.gpuWaits + st.gpuCouldNot
            ? static_cast<double>(st.submitsAfterEnd) / static_cast<double>(st.gpuWaits + st.gpuCouldNot)
            : 0.0,
        g_skinWait.load() ? 1 : 0, u(st.skinNotReady), u(st.skinSkipped), u(st.skinUnread),
        g_skinFound ? "" : " (its list NOT found)", HistoryCutName(g_historyCut.load()),
        u(st.cutsLeft), u(st.cutsRight));
    geometry::Log10s();  // B12-B's words, on a line of their own
    lodflicker::Log10s();  // LOD flicker: the verdicts' flips and the origin's sway
    finish::Log10s();  // B12-D, while one of its words is on
    stereoperf::Log10s(g_callNames, g_callCount, g_tailNames, g_tailCount);  // B13
    artifacts::Log10s();  // B13, while one of its words is on
    passcut::Log10s();  // B13-cut, while our cuts are written or cut_pass= is narrowed
    nsasync::Log10s();  // ns-async, while jobs_help= or gather_log= is on
    shadowprobe::Log10s();  // ns-right-radius, while shadow_probe=1
    sharedshadows::Log10s();  // ns-shared-shadows, while tile_left=1
    st.ran = st.busy = st.running = st.open = st.noFlip = st.noClock = st.waited = 0;
    st.ms = st.worstMs = st.waitMs = st.worstWaitMs = 0.0;
    st.gpuWaits = st.gpuTimeouts = st.gpuCouldNot = st.submitsAfterEnd = 0;
    st.gpuMs = st.gpuWorstMs = 0.0;
    st.skinNotReady = st.skinSkipped = st.skinUnread = st.cutsLeft = st.cutsRight = 0;
    r = RateStats{};
    r.since = now;
    r.presents0 = presents;
    r.headsetFrames0 = frames;
    r.headsetPairs0 = pairs;
}

// The health window (Judge, SyncStereo.h): counted per tick; the presents since the last frame
// end belong to the last tick's renders.
void Health(uint64_t now, bool wanted, Second result) {
    const uint64_t presents = probe::FrameIndex();
    if (g_lastWanted) {
        g_health.presents += presents - g_healthPresents;
    }
    g_healthPresents = presents;
    g_lastWanted = wanted;
    if (!wanted) return;
    if (g_health.ticks == 0) xr::ShownCounts(&g_healthFrames0, &g_healthPairs0);
    ++g_health.ticks;
    if (result == Second::Ran) ++g_health.ran;
    if (result == Second::Busy) ++g_health.busy;
    if (g_health.ticks < 300) return;  // a window of 300 wanted ticks (5 s at 60)
    uint64_t frames = 0, pairs = 0;
    xr::ShownCounts(&frames, &pairs);
    g_health.headsetFrames = frames - g_healthFrames0;
    g_health.headsetPairs = pairs - g_healthPairs0;
    const bool eyes = g_eyes.load(std::memory_order_relaxed);
    const Verdict v = Judge(g_health, eyes);
    const bool fall = g_judge.Add(v);
    if (v == Verdict::Good) g_backoff.Good();
    if (v != Verdict::Good && v != Verdict::Wait) {
        Log("sync stereo: health: %s (ticks %llu, ran %llu, skipped %llu, presents %llu, headset "
            "%llu frames, %llu pairs)%s",
            VerdictName(v), static_cast<unsigned long long>(g_health.ticks),
            static_cast<unsigned long long>(g_health.ran),
            static_cast<unsigned long long>(g_health.busy),
            static_cast<unsigned long long>(g_health.presents),
            static_cast<unsigned long long>(g_health.headsetFrames),
            static_cast<unsigned long long>(g_health.headsetPairs),
            fall ? "; the second time in a row" : "; once more and it pauses");
    }
    if (fall) Pause(v, now);
    g_health = HealthWindow{};
}

// The first render's jobs, after its frame end (JobsAfterFlip, SyncStereo.h): every command
// context the scheduler's flip submitted is closed. Only `Running` is waited for (up to wait_ms);
// the time waited goes to *waited (ms, 0 when it was done at once).
Jobs JobsAfterFrameEnd(double* waited) {
    *waited = 0.0;
    const uint32_t seq = g_flipSeq.load(std::memory_order_acquire);
    const bool flipped = seq != g_lastFlipSeq;
    g_lastFlipSeq = seq;
    const uint32_t madeAtFlip = g_madeAtFlip.load(std::memory_order_relaxed);
    const uintptr_t scheduler = g_base + kScheduler;
    const int waitMs = g_waitMs.load(std::memory_order_relaxed);
    LARGE_INTEGER f{}, t0{}, t{};
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    for (;;) {
        uint32_t made = 0, done = 0;
        if (!ReadValue(scheduler + kJobsMade, &made) || !ReadValue(scheduler + kJobsDone, &done)) {
            return Jobs::NoFlip;
        }
        const Jobs j = JobsAfterFlip(flipped, madeAtFlip, made, done);
        QueryPerformanceCounter(&t);
        if (j != Jobs::Running) {
            if (t.QuadPart != t0.QuadPart) *waited = Ms(t0, t);
            return j;
        }
        if (waitMs <= 0 || !f.QuadPart || (t.QuadPart - t0.QuadPart) * 1000 >= f.QuadPart * waitMs) {
            return j;
        }
        SwitchToThread();
    }
}

// The scheduler's flip in frame end (+0x4D89E2, rdi = the scheduler): what it is about to submit.
void OnFlip(SafetyHookContext& ctx) {
    const uintptr_t scheduler = static_cast<uintptr_t>(ctx.rdi);
    if (scheduler != g_base + kScheduler) return;
    uint32_t made = 0;
    if (!ReadValue(scheduler + kJobsMade, &made)) return;
    g_madeAtFlip.store(made, std::memory_order_relaxed);
    g_flipSeq.fetch_add(1, std::memory_order_release);
}

// gpu_wait=1 (B11): a fence signalled on the game's present queue and waited for, at most
// kGpuWaitMostMs: the GPU has then done the left eye's work submitted so far. The ms waited, or
// -1 when it could not wait (no queue yet, no fence). Game thread.
double WaitLeftGpu(bool* timedOut) {
    *timedOut = false;
    ID3D12CommandQueue* queue = probe::PresentQueue();
    if (!queue || g_gpu.broken) return -1.0;
    if (!g_gpu.fence || g_gpu.queue != queue) {
        if (g_gpu.fence) {
            g_gpu.fence->Release();
            g_gpu.fence = nullptr;
        }
        ID3D12Device* device = nullptr;
        HRESULT hr = queue->GetDevice(IID_PPV_ARGS(&device));
        if (SUCCEEDED(hr) && device) {
            hr = device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_gpu.fence));
            device->Release();
        }
        if (!g_gpu.event) g_gpu.event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (FAILED(hr) || !g_gpu.fence || !g_gpu.event) {
            g_gpu.broken = true;
            Log("sync stereo: gpu_wait: its fence could NOT be made (0x%08lX): no wait this run",
                static_cast<unsigned long>(hr));
            return -1.0;
        }
        g_gpu.queue = queue;
        g_gpu.value = 0;
        Log("sync stereo: gpu_wait: a fence made on the game's present queue");
    }
    const UINT64 value = ++g_gpu.value;
    if (FAILED(queue->Signal(g_gpu.fence, value))) return -1.0;
    if (g_gpu.fence->GetCompletedValue() >= value) return 0.0;
    LARGE_INTEGER t0{}, t{};
    QueryPerformanceCounter(&t0);
    const uint64_t start = GetTickCount64();
    // An event left signalled by an earlier wait that ran out can end a wait early: the value
    // is checked again.
    while (g_gpu.fence->GetCompletedValue() < value) {
        const uint64_t spent = GetTickCount64() - start;
        if (spent >= kGpuWaitMostMs) {
            *timedOut = true;
            break;
        }
        if (FAILED(g_gpu.fence->SetEventOnCompletion(value, g_gpu.event))) return -1.0;
        WaitForSingleObject(g_gpu.event, static_cast<DWORD>(kGpuWaitMostMs - spent));
    }
    QueryPerformanceCounter(&t);
    return Ms(t0, t);
}

// The bone job's list now (SkinState, SyncStereo.h).
Skin SkinNow(int* notReady) {
    *notReady = 0;
    if (!g_skinFound) return Skin::Unread;
    uintptr_t list = 0;
    int32_t count = 0;
    if (!ReadValue(g_base + kSkinList, &list) || !ReadValue(g_base + kSkinCount, &count)) {
        return Skin::Unread;
    }
    return SkinState(
        count, list, [](uintptr_t at, uintptr_t* v) { return ReadValue(at, v); },
        [](uintptr_t at, uint8_t* v) { return ReadValue(at, v); }, notReady);
}

// Right after the first render's frame end: the second render, with the clock frozen. Game
// thread, inside the tick.
Second RunSecond(uintptr_t camera, uint64_t now) {
    SecondStats& st = g_second;
    const int64_t perfEntry = stereoperf::Now();  // B13
    // The left eye's camera as this render left it, for its next temporal update.
    ReadBank(camera, &g_bank[0]);
    const bool eyes = g_eyes.load(std::memory_order_relaxed);
    const float half = xr::HalfIpdMetres() * 100.0f;
    // With the eyes, only a tick whose first render was a pair's left eye gets a second render
    // (menus, cutscenes and the panel render once, as before).
    if (eyes && (half <= 0.0f || !camera::SecondEyeWaiting())) {
        g_bank[1].valid = false;
        ReleaseDeferredGrass();
        return Second::NotVr;
    }
    double waited = 0.0;
    const Jobs jobs = JobsAfterFrameEnd(&waited);
    if (jobs != Jobs::Done) {
        ++st.busy;
        if (jobs == Jobs::Running) ++st.running;
        if (jobs == Jobs::Open) ++st.open;
        if (jobs == Jobs::NoFlip) ++st.noFlip;
        g_bank[1].valid = false;
        ReleaseDeferredGrass();
        return Second::Busy;
    }
    if (waited > 0.0) {
        ++st.waited;
        st.waitMs += waited;
        st.worstWaitMs = std::fmax(st.worstWaitMs, waited);
    }
    // Skinning (B11): counted always; with skin_wait=1 a tick not ready has no second render.
    {
        int notReady = 0;
        const Skin skin = SkinNow(&notReady);
        if (skin == Skin::NotReady) ++st.skinNotReady;
        if (skin == Skin::Unread && g_skinFound) ++st.skinUnread;
        if (!SkinAllows(skin, g_skinWait.load(std::memory_order_relaxed))) {
            ++st.skinSkipped;
            ++st.busy;
            g_bank[1].valid = false;
            ReleaseDeferredGrass();
            return Second::Busy;
        }
    }
    // The left eye's GPU work (B11, gpu_wait=1).
    if (g_gpuWait.load(std::memory_order_relaxed)) {
        st.submitsAfterEnd += probe::ExecuteCalls() - g_eclAtFrameEnd;
        bool timedOut = false;
        const double gpuMs = WaitLeftGpu(&timedOut);
        if (gpuMs < 0.0) {
            ++st.gpuCouldNot;
        } else {
            ++st.gpuWaits;
            st.gpuMs += gpuMs;
            st.gpuWorstMs = std::fmax(st.gpuWorstMs, gpuMs);
            if (timedOut) ++st.gpuTimeouts;
        }
    }
    float clock[kClockFloats];
    if (!ReadBytes(g_base + kGameClock, clock, sizeof(clock))) {
        ++st.noClock;
        ReleaseDeferredGrass();
        return Second::NoClock;
    }
    uint32_t counter = 0;
    ReadValue(g_base + g_found.frameCounter, &counter);

    // The right eye: the left eye's origin kept, its offset folded in at slot 43, and its view
    // recorded for the image this render presents (the headset's matched pairs).
    bool fold = false;
    if (eyes) {
        float world[16];
        if (!ReadBytes(camera + kWorld, world, sizeof(world))) {
            ++st.noClock;
            ReleaseDeferredGrass();
            return Second::NoClock;
        }
        for (int i = 0; i < 3; ++i) g_foldOffset[i] = -2.0f * half * world[4 + i];
        fold = camera::RecordSecondEye();
        if (!fold) {
            ReleaseDeferredGrass();
            return Second::NotVr;
        }
    }
    g_foldOn.store(fold, std::memory_order_relaxed);
    geometry::SetRight(fold, g_foldOffset);  // B12-B: the sky query's right eye
    passcut::Render(1);  // B13-cut
    shadowprobe::Render(1);  // ns-right-radius

    // The clock frozen, as the game's own frozen tick has it.
    float frozen[kClockFloats];
    std::memcpy(frozen, clock, sizeof(frozen));
    FreezeClock(frozen);
    for (const int i : kFrozenIndices) {
        WriteBytes(g_base + kGameClock + i * sizeof(float), &frozen[i], sizeof(float));
    }
    // The history stamps the first render set to this frame: back to the frame before (not the
    // shadow mask's when the shadow frame is the left eye's: SyncStereo.h kShadowFrameSite).
    const bool skipShadowFrame = SkipShadowFrame();
    for (const Stamp& stamp : kStamps) {
        if (!RewindsStamp(stamp, skipShadowFrame)) continue;
        const uintptr_t at = stamp.stampAt ? g_base + stamp.stamp : g_base + kAaObject + stamp.stamp;
        uint32_t value = 0;
        if (ReadValue(at, &value)) {
            const uint32_t rewound = RewoundStamp(value, counter);
            if (rewound != value) WriteBytes(at, &rewound, sizeof(rewound));
        }
    }
    // A camera cut in the first render is one in the second too.
    int32_t cut = 0;
    const int32_t leftCut = g_leftCut.load(std::memory_order_relaxed);
    bool ownCutOnly = false;  // ns-pairs-drop
    if (CutsBefore(g_historyCut.load(std::memory_order_relaxed), 1)) {
        // history_cut=right|both (B11): the right eye's temporal passes start over.
        ReadValue(camera + kCut, &cut);
        ownCutOnly = cut == 0 && leftCut == 0;
        const int32_t word = cut > 1 ? cut : 1;
        const uint8_t byte = 1;
        WriteBytes(camera + kCut, &word, sizeof(word));
        WriteBytes(camera + kCutByte, &byte, sizeof(byte));
        geometry::NoteOwnCut(1);  // B12-B: fade_keep=
        passcut::NoteOwnCut(1, cut != 0 ? cut : leftCut, counter);  // B13-cut: a game cut stays
        ++st.cutsRight;
    } else if (ReadValue(camera + kCut, &cut) && cut == 0 && leftCut != 0) {
        WriteBytes(camera + kCut, &leftCut, sizeof(leftCut));
    }

    WriteGuard();
    LARGE_INTEGER t0{}, t1{};
    QueryPerformanceCounter(&t0);
    if (fold) {
        // ns-pairs-drop: marked before the count moves, so the router reads both together.
        if (ownCutOnly) {
            g_rightOwnCutAt.store(g_rightRenders.load(std::memory_order_relaxed) + 1,
                                  std::memory_order_relaxed);
        }
        g_rightRenders.fetch_add(1, std::memory_order_release);  // upscale::EyeRouter
    }
    stereobuf::BeforeSecond();  // B12-A
    finish::BeforeSecond(fold, g_foldOffset);  // B12-D
    artifacts::BeforeSecond(counter);  // B13: pairs run (noise_hold=)
    sharedshadows::BeforeSecond();  // ns-shared-shadows: tile_left=
    g_keptCascades.Clear();  // fix/ns-hang-jobs
    g_phase.store(1, std::memory_order_relaxed);
    stereohistory::RightBegin(camera, fold);  // B12-C history_eyes=1: the right eye's own targets
    {
        // fix/ns-right-fsr-missing: our cut is kept from the passes whose history is this eye's own.
        passcut::OwnHistories own;
        const int groups = fold ? stereohistory::RightOwnGroups() : 0;
        own.fsr = fold && g_perEyeUpscale.load(std::memory_order_relaxed);
        own.taa = (groups & 1) != 0;
        own.screenEffect = (groups & 2) != 0;
        passcut::OwnHistoriesNow(own);
    }
    int at = -1;
    const char* where = "";
    const int64_t perfCalls0 = stereoperf::Now();  // B13
    bool ok = RunCalls(g_tail, g_tailCount, false, true, true, &at, stereoperf::Steps(),
                       stereoperf::kTailFirst, g_tailNames);
    if (!ok) {
        where = at >= 0 ? g_tailNames[at] : "?";
    } else {
        // B13: particle_camera=1 runs only the particles' camera in place of their step (and
        // wins over particles=1, whose full step in the second render hung on 2026-12-14).
        const uintptr_t particleCamera = artifacts::ParticleCameraFn();
        ok = RunCalls(g_calls, g_callCount,
                      g_particles.load(std::memory_order_relaxed) && !particleCamera,
                      frozen[10] != 0.0f, World3d(), &at, stereoperf::Steps(), 0, g_callNames,
                      particleCamera);
        if (!ok) where = at >= 0 ? g_callNames[at] : "?";
    }
    const int64_t perfCalls1 = stereoperf::Now();  // B13
    stereohistory::RightEnd();  // B12-C: the game's targets back for the left eye
    g_phase.store(0, std::memory_order_relaxed);
    if (g_hangFellBack.load(std::memory_order_acquire) && !g_hangReturnTold) {
        // fix/ns-hang-jobs: the hung render came back: the rest of FallBack's work, here on the
        // game thread (its bank and guard are this thread's).
        g_hangReturnTold = true;
        g_bank[0].valid = g_bank[1].valid = false;
        Log("sync stereo: HANG GUARD: the hung second render returned after %llu ms (%s): "
            "alternating eyes (AER) for the rest of this run",
            static_cast<unsigned long long>(GetTickCount64() - g_hangSince.load()),
            ok ? "its calls all ran" : "a call FAULTED");
        ClearGuard("the hung second render returned: AER for the rest of this run");
    }
    stereobuf::AfterSecond();  // B12-A
    finish::AfterSecond();  // B12-D
    artifacts::AfterSecond(counter);  // B13: fog_still=
    sharedshadows::AfterSecond();  // ns-shared-shadows
    g_foldOn.store(false, std::memory_order_relaxed);
    geometry::SetRight(false, nullptr);  // B12-B
    passcut::Render(0);  // B13-cut
    shadowprobe::Render(0);  // ns-right-radius
    for (const int i : kFrozenIndices) {
        WriteBytes(g_base + kGameClock + i * sizeof(float), &clock[i], sizeof(float));
    }
    QueryPerformanceCounter(&t1);
    g_grassDeferred.store(false, std::memory_order_relaxed);  // the second frame end took them
    if (!ok) {
        char why[160];
        snprintf(why, sizeof(why), "the second render FAULTED in call %s", where ? where : "?");
        // fix/ns-shadowmaps-2: where it faulted, for the log (the player's message stays short).
        Log("sync stereo: the second render's fault in call %s:%s", where ? where : "?",
            CaughtFaultText().c_str());
        ++st.faults;
        Fail(why);
        return Second::Fault;
    }
    ReadBank(camera, &g_bank[1]);
    stereoperf::SecondRan(perfEntry, t0.QuadPart, perfCalls0, perfCalls1, t1.QuadPart);  // B13
    const double ms = Ms(t0, t1);
    ++st.ran;
    g_secondRendersRun.fetch_add(1, std::memory_order_relaxed);
    st.ms += ms;
    st.worstMs = std::fmax(st.worstMs, ms);
    if (st.first) {
        st.first = false;
        Log("sync stereo: the second render ran for the first time (frame %u, %d calls, %.2f ms, "
            "%s)",
            counter, g_callCount + g_tailCount, ms,
            fold ? "the right eye folded in: both eyes in this tick" : "the same camera as the first");
    }
    if (g_guardSince != 0 && !g_guardCleared &&
        g_secondRendersRun.load(std::memory_order_relaxed) - g_guardRuns0 >= kGuardClearRuns) {
        // B12-C hang_guard=1: the guard stays for the whole run.
        if (stereohistory::ClearsGuardNow()) {
            ClearGuard("the second render held (its first stretch of second renders ran)");
        } else {
            g_guardCleared = true;
        }
        // `on` works: an earlier failure's note is no longer news.
        if (DeleteFileW((g_dir + kFailedFile).c_str())) {
            Log("sync stereo: native_stereo_failed.txt removed: `on` held this time");
        }
    }
    return Second::Ran;
}

// A camera cut after a change of mode, read by the next tick's temporal update (and TAA).
void CutIfAsked(uintptr_t camera) {
    if (!camera || !g_cutNext.exchange(false, std::memory_order_relaxed)) return;
    int32_t cut = 0;
    if (ReadValue(camera + kCut, &cut)) {
        const int32_t word = cut > 1 ? cut : 1;
        const uint8_t byte = 1;
        WriteBytes(camera + kCut, &word, sizeof(word));
        WriteBytes(camera + kCutByte, &byte, sizeof(byte));
    }
}

// Ticks without a pair while the game's AA is temporal: a WARNING once per 10 s
// (NoPairWatch, SyncStereo.h). Game thread.
void WatchNoPair(NoPair why, uint64_t now) {
    g_noPair.Add(why, now);
    if (!g_noPair.Due(now, g_aaTemporal.load(std::memory_order_relaxed))) return;
    char reasons[400] = "";
    size_t at = 0;
    for (int i = 1; i < static_cast<int>(std::size(g_noPair.counts)); ++i) {
        if (g_noPair.counts[i] == 0 || at >= sizeof(reasons)) continue;
        const int n = snprintf(reasons + at, sizeof(reasons) - at, "%s%llu %s", at ? ", " : "",
                               static_cast<unsigned long long>(g_noPair.counts[i]),
                               NoPairName(static_cast<NoPair>(i)));
        if (n > 0) at += static_cast<size_t>(n);
    }
    Log("sync stereo: WARNING: %llu of %llu 3D ticks in the last %llu s had no pair (%s) while the "
        "game's AA is temporal (%s): its one history then takes the eyes one after the other and "
        "blends them (a doubled, soft picture); SMAA has no history",
        static_cast<unsigned long long>(g_noPair.Missing()),
        static_cast<unsigned long long>(g_noPair.ticks),
        static_cast<unsigned long long>((now - g_noPair.since) / 1000), reasons, g_aaName);
    g_noPair.Clear(now);
}

void WarnEyeHistory() {
    if (g_perEyeUpscale.load(std::memory_order_relaxed)) return;  // per eye: the banks are right
    if (!g_aaKnown.load(std::memory_order_acquire) || !g_aaTemporal.load(std::memory_order_relaxed) ||
        !g_eyeHistory.load(std::memory_order_relaxed) || g_mode.load() != Mode::On) {
        return;
    }
    Log("sync stereo: WARNING: eye_history=1 is NOT used: the game's AA (%s) is temporal, and its "
        "one history texture holds the other eye's image; each eye's own last camera would "
        "reproject it as this eye's (6 cm of doubling). Take eye_history out of "
        "native_stereo.txt, or set SMAA",
        g_aaName);
}

// Where the tick's frame end returns: the first render is complete (its CPU half), the camera
// holds what it drew with. Game thread.
void OnFrameEnd(SafetyHookContext&) {
    stereoperf::FrameEndEntry(stereoperf::Now());  // B13
    nsasync::FrameEnd();  // ns-async: the thread that may run jobs in step 46
    const uint64_t now = GetTickCount64();
    g_eclAtFrameEnd = probe::ExecuteCalls();
    bool healthDone = false;
    Poll(now);
    stereobuf::AtFrameEnd(now);  // B12-A: the game's streams and buffers back after the last tick
    const uint32_t frustum = g_frustumCalls.exchange(0, std::memory_order_relaxed);
    const uint32_t temporal = g_temporalCalls.exchange(0, std::memory_order_relaxed);
    const uint32_t prev = g_prevCalls.exchange(0, std::memory_order_relaxed);
    const uintptr_t camera = MainCamera();
    g_mainCamera.store(camera, std::memory_order_relaxed);
    const Mode mode = g_mode.load(std::memory_order_acquire);
    // Whether the camera hook posed the main view in this tick's first render.
    const uint64_t poses = camera::MainPoses();
    const bool posed = poses != g_lastPoses;
    g_lastPoses = poses;
    // ns-pairs-drop: why not, when not (the camera hook's unposed counts since the last frame end).
    MainSkips skips;
    camera::MainSkips(&skips.menu, &skips.cutscene, &skips.unreadable, &skips.warp);
    const Unposed unposedWhy = UnposedWhy(skips, g_lastSkips, ingamemenu::Shown());
    g_lastSkips = skips;
    if (g_backoff.Resume(now) && !g_broken.load()) {
        g_paused.store(false, std::memory_order_relaxed);
        g_health = HealthWindow{};
        g_judge = HealthJudge{};
        g_bank[0].valid = g_bank[1].valid = false;
        g_cutNext.store(true, std::memory_order_relaxed);
        g_lastFlipSeq = g_flipSeq.load(std::memory_order_acquire);
        Log("sync stereo: the pause is over: the second render tries again (pause %d so far)",
            g_backoff.pauses);
    }
    if (mode == Mode::Off) {
        ReleaseDeferredGrass();
        CutIfAsked(camera);
        return;
    }
    ProbeState& s = g_probe;
    ++s.seen;
    CameraFields f{};
    if (!World3d()) {
        ++s.not3d;
        g_bank[0].valid = g_bank[1].valid = false;  // no history across menus and loading
    } else if (!camera || !ReadCamera(camera, &f)) {
        ++s.noCamera;
        g_bank[0].valid = g_bank[1].valid = false;
    } else {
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
        NoPair why = NoPair::None;
        if (mode == Mode::On && SecondWanted()) {
            const Second result = RunSecond(camera, now);
            if (result == Second::NotVr) {
                ++g_rate.notVr;
                if (!posed) {
                    ++g_rate.notPosed;
                    ++g_rate.unposed[static_cast<int>(unposedWhy)];  // ns-pairs-drop
                }
            }
            why = result == Second::Ran     ? NoPair::None
                  : result == Second::NotVr ? (posed ? NoPair::NotLeft : NoPair::NotPosed)
                  : result == Second::Fault ? NoPair::Off
                                            : NoPair::Skipped;
            ++g_rate.frameEnds;
            Health(now, result != Second::NotVr && result != Second::NoClock, result);
            healthDone = true;
            SecondSummary(now);
        } else if (mode == Mode::On && g_paused.load(std::memory_order_relaxed)) {
            why = NoPair::Paused;
            ++g_rate.frameEnds;
            SecondSummary(now);
        } else if (mode == Mode::On) {
            why = NoPair::Off;
        }
        if (mode == Mode::On && g_eyes.load(std::memory_order_relaxed)) WatchNoPair(why, now);
        if (mode == Mode::On && !g_failed.load(std::memory_order_relaxed) && g_stall.Add(why, now)) {
            char text[200];
            snprintf(text, sizeof(text), "the pairs stopped for %llu s in play (%s)",
                     static_cast<unsigned long long>(kStallMs / 1000), NoPairName(why));
            Fail(text);
        }
    }
    if (!healthDone) Health(now, false, Second::NotVr);
    ReleaseDeferredGrass();
    CutIfAsked(camera);
    Summary(now);
}

// --- The exe file ---------------------------------------------------------------------------------

struct ExeFile {
    HANDLE file = INVALID_HANDLE_VALUE;
    HANDLE mapping = nullptr;
    const uint8_t* view = nullptr;
    FileText text;
};

bool MapExe(ExeFile* e) {
    wchar_t path[MAX_PATH * 2] = {};
    const DWORD n = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    if (n == 0 || n >= std::size(path)) return false;
    e->file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                          nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (e->file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(e->file, &size) || size.QuadPart <= 0) return false;
    e->mapping = CreateFileMappingW(e->file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!e->mapping) return false;
    e->view = static_cast<const uint8_t*>(MapViewOfFile(e->mapping, FILE_MAP_READ, 0, 0, 0));
    if (!e->view) return false;
    return TextOfFile(e->view, static_cast<size_t>(size.QuadPart), &e->text);
}

void UnmapExe(ExeFile* e) {
    if (e->view) UnmapViewOfFile(e->view);
    if (e->mapping) CloseHandle(e->mapping);
    if (e->file != INVALID_HANDLE_VALUE) CloseHandle(e->file);
    *e = ExeFile{};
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
    g_fallbackWord.store(s.fallback, std::memory_order_relaxed);
    uint32_t textBegin = 0, textSize = 0;
    if (!base || !ImageText(base, &textBegin, &textSize)) {
        Log("sync stereo: NOT installed (the game's .text not read)");
        if (s.mode == Mode::On) Fail("the game's code could not be read");
        return;
    }
    const auto fetchMemory = [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (rva < textBegin ||
            static_cast<uint64_t>(rva) + size > static_cast<uint64_t>(textBegin) + textSize) {
            return nullptr;
        }
        return reinterpret_cast<const uint8_t*>(base + rva);
    };
    // The places are checked in the exe file's own bytes (FileText, SyncStereo.h): the mod's
    // other hooks change the first bytes of some of them in memory.
    ExeFile exe;
    const bool fromFile = MapExe(&exe) && exe.text.rva == textBegin &&
                          exe.text.virtualSize == textSize;
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        return fromFile ? FetchText(exe.text, rva, size) : fetchMemory(rva, size);
    };
    Log("sync stereo: the places are checked in %s",
        fromFile ? "the exe file's bytes (the mod's own hooks change some of them in memory)"
                 : "memory (the exe file could not be read as the running image)");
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
    if (fromFile) {
        // Which of them another hook (the mod's own) changed in memory: their callers still go
        // through that hook, as the game's own calls do.
        std::string changed;
        for (int i = 0; i < kTargets; ++i) {
            if (!f.ok[i]) continue;
            const uint8_t* file = fetch(f.at[i], 16);
            const uint8_t* memory = fetchMemory(f.at[i], 16);
            if (file && memory && std::memcmp(file, memory, 16) != 0) {
                char one[96];
                snprintf(one, sizeof(one), "%s%s +0x%X", changed.empty() ? "" : ", ",
                         kTargetInfo[i].name, f.at[i]);
                changed += one;
            }
        }
        Log("sync stereo: in memory, %s", changed.empty()
                                              ? "every place is as in the file"
                                              : ("hooked first by the mod: " + changed).c_str());
    }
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
        UnmapExe(&exe);
        Log("sync stereo: NOT installed: a place above was not found; the game renders as before");
        if (s.mode == Mode::On) Fail("its places were not found in this build of the game");
        return;
    }
    // Phase 2: every call of the second render, checked in the tick's bytes.
    g_plan = CheckPlan(f, fetch);
    const bool shadowFrameFound = CheckShadowFrame(fetch);
    g_skinFound = CheckSkinList(fetch);
    Log("sync stereo: the bone job's list (+0x%X, count +0x%X, ready byte +0x%X) %s", kSkinList,
        kSkinCount, kSkinReadyAt,
        g_skinFound ? "found: skinning not ready is counted (skin_wait=1 skips such ticks)"
                    : "NOT found: skin_wait= does nothing");
    const bool cascadesFound = CheckCascades(fetch);
    const stereobuf::Places buffersFound = stereobuf::CheckPlaces(fetch);  // B12-A
    const bool skyFound = geometry::CheckSkyQuery(fetch);  // B12-B
    const bool occlusionFound = geometry::CheckOcclusion(fetch);
    const bool fadesFound = geometry::CheckFades(fetch);
    const bool lodFound = geometry::CheckLod(fetch);  // B12-F
    const bool farLodFound = geometry::CheckFarLod(fetch);  // far flicker (lod_at=)
    const bool lodFlickerFound = lodflicker::CheckPlaces(fetch);  // LOD flicker (lod_hold=, lod_probe=)
    const finish::Places finishFound = finish::CheckPlaces(fetch);  // B12-D
    const artifacts::Places artifactsFound = artifacts::CheckPlaces(fetch);  // B13
    const uint64_t passCutFound = passcut::CheckSites(fetch);  // B13-cut
    const nsasync::Places asyncFound = nsasync::CheckPlaces(fetch);  // ns-async
    const shadowprobe::Places probeFound = shadowprobe::CheckPlaces(fetch);  // ns-right-radius
    const sharedshadows::Places sharedFound = sharedshadows::CheckPlaces(fetch);  // ns-shared-shadows
    UnmapExe(&exe);
    if (g_plan.ok) {
        const auto add = [&](const Step& step, Call* list, const char** names, int* count) {
            Call c;
            c.fn = base + step.target;
            c.flags = step.flags;
            if (step.argAt) c.rcx = base + step.arg;
            if (step.edx != Edx::None) c.rdx = step.edxValue;
            if (step.ctxAt) {
                c.rdx = base + kContext;
                c.flags |= kFromContext;
            }
            names[*count] = step.name;
            list[(*count)++] = c;
        };
        add(kBeginStep, g_calls, g_callNames, &g_callCount);
        for (const Step& step : kPrepSteps) add(step, g_calls, g_callNames, &g_callCount);
        for (const Step& step : kRenderSteps) add(step, g_calls, g_callNames, &g_callCount);
        for (const Step& step : kTailSteps) add(step, g_tail, g_tailNames, &g_tailCount);
        g_foldHook = safetyhook::create_mid(reinterpret_cast<void*>(base + f.at[kTSetViewProj]),
                                            &OnSetViewProj);
        g_grassHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kGrassSite), &OnGrass);
        g_flipHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kFlipRead), &OnFlip);
        g_planOk.store(g_foldHook && g_grassHook && g_flipHook, std::memory_order_release);
        // The shadow frame's skip (kShadowFrameSite): optional; without it each eye makes its
        // own, as before.
        if (shadowFrameFound) {
            g_shadowFrameHook = safetyhook::create_mid(
                reinterpret_cast<void*>(base + kShadowFrameSite), &OnShadowFrame);
        }
        g_shadowFrameHooked.store(static_cast<bool>(g_shadowFrameHook), std::memory_order_release);
        // The sun's cascades (kCascadeFitDone, kCascadeSubmit): optional, both or neither;
        // without them each eye fits and draws its own, as before.
        if (cascadesFound) {
            g_cascadeFitHook = safetyhook::create_mid(
                reinterpret_cast<void*>(base + kCascadeFitDone), &OnCascadeFitDone);
            // fix/ns-hang-jobs: the draw's hook first, so a cascade is never left off the list
            // without its draw skipped too.
            g_cascadeDrawHook = safetyhook::create_mid(
                reinterpret_cast<void*>(base + kCascadeDraw), &OnCascadeDraw);
            g_cascadeSubmitHook = safetyhook::create_mid(
                reinterpret_cast<void*>(base + kCascadeSubmit), &OnCascadeSubmit);
            if (!g_cascadeFitHook || !g_cascadeSubmitHook || !g_cascadeDrawHook) {
                g_cascadeSubmitHook = {};
                g_cascadeFitHook = {};
                g_cascadeDrawHook = {};
            }
        }
        g_cascadesHooked.store(static_cast<bool>(g_cascadeFitHook), std::memory_order_release);
        geometry::HookSky(base, skyFound);  // B12-B: optional; without it the query as before
        geometry::HookOcclusion(base, occlusionFound);
        geometry::HookFades(base, fadesFound);
        geometry::HookLod(base, lodFound);  // B12-F: after HookOcclusion (its parity reads)
        geometry::HookFarLod(base, farLodFound);  // far flicker: after HookLod (lod_at=, the probe)
        lodflicker::Hook(base, lodFlickerFound && fadesFound);  // LOD flicker: the walk's origin via the fade hook
        finish::Hook(base, finishFound);  // B12-D: optional; without it each part as before
        artifacts::Hook(base, artifactsFound);  // B13: optional; without it the game's noise
        passcut::Hook(base, passCutFound);  // B13-cut: optional; without it cut_pass= does nothing
        passcut::SetFogOwnQuery(&finish::FogOwnNow);  // fix/ns-right-fsr-missing
        nsasync::Hook(base, asyncFound, there, text);  // ns-async: optional; without it as the game
        shadowprobe::Hook(base, probeFound);  // ns-right-radius: read-only, optional
        sharedshadows::Hook(base, sharedFound);  // ns-shared-shadows: optional
        Log("sync stereo: the sun's cascades (fits +0x%X, list +0x%X, draw +0x%X) %s",
            kCascadeFitDone, kCascadeSubmit, kCascadeDraw,
            g_cascadesHooked.load() ? "found and hooked: cascades=left puts the right eye's fit "
                                      "back to the left eye's, shadow_maps=left keeps the left "
                                      "eye's maps (a cascade left off the list is not drawn "
                                      "either)"
            : cascadesFound        ? "found but NOT hooked: each eye its own"
                                   : "NOT found: each eye its own");
        stereobuf::Prepare(base, buffersFound);  // B12-A
        Log("sync stereo: the shadow frame's call (+0x%X -> +0x%X) %s", kShadowFrameSite,
            kShadowFrame,
            g_shadowFrameHooked.load() ? "found and hooked: shadow_frame=left skips it in the "
                                         "second render"
                                       : "NOT found or NOT hooked: each eye makes its own");
        Log("sync stereo: the second render's %d calls and checks found (%d steps, %d stamps, the "
            "scheduler and its flip, the grass release)%s",
            g_callCount + g_tailCount, g_plan.steps, static_cast<int>(std::size(kStamps)),
            g_planOk.load() ? "" : ", but a hook FAILED: `on` only probes");
    } else {
        Log("sync stereo: the second render NOT available: %s (%s); `on` only probes",
            g_plan.failed, g_plan.why);
    }
    // The crash guard (SyncStereo.h DecideGuard): the last start's second render did not get
    // through its first stretch. It counts only when it was the last start's, and that start
    // did not close normally; then this start tries once more, and the one after fails.
    GuardCall guardCall = GuardCall::Run;
    {
        bool guardThere = false;
        const std::string guardText = switches::ReadFile(GuardPath(), &guardThere);
        if (guardThere) {
            GuardInput in;
            in.guard = ParseGuard(true, guardText);
            const progress::Progress& last = crash::Previous();
            in.lastStarted = last.started;
            in.lastFound = !last.started.empty();
            in.lastExited = last.exited;
            in.lastCrashed = last.crashed;
            guardCall = DecideGuard(in);
            DeleteFileW(GuardPath().c_str());
            g_guardTries = NextTries(guardCall, in.guard.tries);
            Log("sync stereo: native_stereo_try.txt was there (tries=%d, from the start of %s; the "
                "last start: %s, %s%s): %s",
                in.guard.tries, in.guard.started.empty() ? "?" : in.guard.started.c_str(),
                in.lastFound ? in.lastStarted.c_str() : "no record",
                in.lastExited ? "closed normally" : "did NOT close normally",
                in.lastCrashed ? ", crashed" : "", GuardCallName(guardCall));
        }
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
        g_planOk.store(false);
        g_frustumHook = {};
        g_temporalHook = {};
        g_prevHook = {};
        g_foldHook = {};
        g_grassHook = {};
        g_flipHook = {};
        g_shadowFrameHook = {};
        g_shadowFrameHooked.store(false);
        g_cascadeSubmitHook = {};
        g_cascadeFitHook = {};
        g_cascadeDrawHook = {};  // fix/ns-hang-jobs
        g_cascadesHooked.store(false);
        lodflicker::Unhook();  // LOD flicker (before the fade hook that calls it)
        geometry::Unhook();  // B12-B
        finish::Unhook();  // B12-D
        artifacts::Unhook();  // B13
        passcut::Unhook();  // B13-cut
        nsasync::Unhook();  // ns-async
        shadowprobe::Unhook();  // ns-right-radius
        sharedshadows::Unhook();  // ns-shared-shadows
        g_mode.store(Mode::Off, std::memory_order_release);
        Log("sync stereo: NOT installed: the frame end's hook failed");
        if (s.mode == Mode::On) Fail("its hook on the game's frame could not be made");
        return;
    }
    g_hooksMade = true;
    if (s.mode == Mode::On && !g_planOk.load()) {
        char why[200];
        snprintf(why, sizeof(why), "its calls were not all found in this build of the game (%s)",
                 g_plan.ok ? "a hook could not be made" : g_plan.failed);
        Fail(why);
    } else if (s.mode == Mode::On && guardCall == GuardCall::Fail) {
        char why[200];
        snprintf(why, sizeof(why),
                 "it stopped while starting at the last %d starts (a crash, a hang or a forced "
                 "close)",
                 kGuardMostTries);
        Fail(why);
    } else if (s.mode == Mode::On && guardCall == GuardCall::Retry) {
        xr::debugpanellayer::ShowAlert(
            kTryingAgainTitle,
            "The last start stopped while native stereo was starting (a crash, a hang or a forced "
            "close). Trying again now. If it stops again, the game will tell you and close.",
            kAlertMs);
    }
    Log("sync stereo: hooked (frame end +0x%X, slot 43 %s, temporal %s, store-prev %s)",
        f.frameEndReturn, g_frustumHook ? "yes" : "NO", g_temporalHook ? "yes" : "NO",
        g_prevHook ? "yes" : "NO");
    // B12-C (StereoHistoryGame.cpp): per-eye TAA history, present keying, pace, hang guard.
    if (s.mode == Mode::On && g_planOk.load()) stereohistory::Install(base, dir, text);
    if (s.mode == Mode::On && g_planOk.load()) stereoperf::Install(base);  // B13: the frame rate
}

Mode CurrentMode() {
    return g_mode.load(std::memory_order_acquire);
}

bool OnePerTick() {
    return SecondWanted() && !g_eyes.load(std::memory_order_relaxed);
}

bool PairsPerTick() {
    return SecondWanted() && g_eyes.load(std::memory_order_relaxed);
}

bool FallbackPairs() {
    return g_mode.load(std::memory_order_acquire) == Mode::On &&
           g_eyes.load(std::memory_order_relaxed) &&
           (g_broken.load(std::memory_order_relaxed) || g_paused.load(std::memory_order_relaxed) ||
            !g_planOk.load(std::memory_order_acquire));
}

Status CurrentStatus() {
    Status s;
    s.mode = g_mode.load(std::memory_order_acquire);
    s.eyes = g_eyes.load(std::memory_order_relaxed);
    s.planOk = g_planOk.load(std::memory_order_acquire);
    s.broken = g_broken.load(std::memory_order_acquire);
    // g_brokenWhy is written once, before g_broken.
    if (s.broken) snprintf(s.why, sizeof(s.why), "%s", g_brokenWhy);
    s.paused = !s.broken && g_paused.load(std::memory_order_relaxed);
    if (s.paused) {
        const uint64_t until = g_pauseUntil.load(std::memory_order_relaxed);
        const uint64_t now = GetTickCount64();
        s.pauseLeftS = until > now ? static_cast<uint32_t>((until - now + 999) / 1000) : 0;
        const char* why = g_pauseWhy.load(std::memory_order_relaxed);
        snprintf(s.why, sizeof(s.why), "%s", why ? why : "");
    }
    s.secondRenders = g_secondRendersRun.load(std::memory_order_relaxed);
    return s;
}

void SetGameAa(bool temporal, const char* name) {
    if (g_aaKnown.load(std::memory_order_acquire)) return;
    snprintf(g_aaName, sizeof(g_aaName), "%s", name ? name : "?");
    g_aaTemporal.store(temporal, std::memory_order_relaxed);
    g_aaKnown.store(true, std::memory_order_release);
    WarnEyeHistory();
}

bool InSecondRender() {
    return g_phase.load(std::memory_order_relaxed) == 1;
}

const char* SecondRenderStep() {
    const char* s = g_stepNow.load(std::memory_order_relaxed);
    return s ? s : "";
}

void NoteSecondRenderPose() {
    g_posesInSecond.fetch_add(1, std::memory_order_relaxed);
}

// fix/ns-hang-jobs: the hang guard (SyncStereoGame.h). Not FallBack(): the bank and the crash
// guard are the game thread's, and it is still inside the render (RunSecond finishes them if it
// returns); the crash guard file stays meanwhile, so a forced close counts at the next start.
void HangFallBack(uint64_t ms, const char* step) {
    if (g_hangFellBack.load(std::memory_order_acquire)) return;
    g_hangSince.store(GetTickCount64() - ms);
    char why[160];
    snprintf(why, sizeof(why), "the second render hung (%llu ms in its call %s)",
             static_cast<unsigned long long>(ms), step && *step ? step : "?");
    if (!g_broken.load()) {
        snprintf(g_brokenWhy, sizeof(g_brokenWhy), "%s", why);
        g_broken.store(true);
    }
    g_cutNext.store(true, std::memory_order_relaxed);
    g_hangFellBack.store(true, std::memory_order_release);
    Log("sync stereo: HANG GUARD: %s: FALLING BACK to alternating eyes (AER) for the rest of this "
        "run, from when it returns (no second render starts again); if it has not returned at "
        "%llu s the game is closed and native_stereo_failed.txt tells the next start",
        why, static_cast<unsigned long long>(stereohistory::kHangBailOutMs / 1000));
    LogFlush();
    xr::debugpanellayer::ShowAlert(
        "NATIVE STEREO HUNG",
        std::string("The second eye's render stopped (") + why +
            "). The eyes alternate (AER) for the rest of this session once it returns.",
        kAlertMs);
}

void HangBailOut(uint64_t ms, const char* step) {
    if (g_hangBailedOut.exchange(true)) return;
    HangFallBack(ms, step);
    char why[160];
    snprintf(why, sizeof(why), "the second render hung %llu s in its call %s and never returned",
             static_cast<unsigned long long>(ms / 1000), step && *step ? step : "?");
    g_failed.store(true);  // Fail's once: this is the run's failure
    DeleteFileW(GuardPath().c_str());  // the failure note tells the next start instead
    WriteFailure(why, false);
    const std::string message = FailMessage(why, false);
    Log("sync stereo: HANG GUARD: %s: NATIVE STEREO FAILED; the game is closed (the game's thread "
        "cannot be got back), the player told in the headset; native_stereo_failed.txt tells the "
        "next start",
        why);
    LogFlush();
    xr::debugpanellayer::ShowAlert("NATIVE STEREO FAILED", message, 0);
    if (HANDLE closer = CreateThread(nullptr, 0, &CloseThread, nullptr, 0, nullptr)) {
        CloseHandle(closer);
    } else {
        Log("sync stereo: HANG GUARD: the close's thread could NOT start: the game stays hung");
        LogFlush();
    }
}

void SetPerEyeUpscale(bool on) {
    artifacts::SetPerEyeTemporal(on);  // fix/ns-soft-shadows: noise_hold= only without it
    if (g_perEyeUpscale.exchange(on, std::memory_order_relaxed) == on) return;
    Log("sync stereo: upscaler per eye (FSR, XeSS or DLSS) %s: each eye's previous camera is %s", on ? "on" : "off",
        on ? "banked (its own last camera), as each eye's upscaler keeps its own history"
           : "as eye_history= and the game's AA say");
}

UpscaleMarks Marks() {
    UpscaleMarks m;
    m.rightRenders = g_rightRenders.load(std::memory_order_acquire);
    m.rightOwnCut = m.rightRenders != 0 &&
                    g_rightOwnCutAt.load(std::memory_order_relaxed) == m.rightRenders;  // ns-pairs-drop
    m.ownPrev[0] = g_ownPrev[0].load(std::memory_order_acquire);
    m.ownPrev[1] = g_ownPrev[1].load(std::memory_order_acquire);
    return m;
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "syncstereo"; }
    // Optional (SyncStereo.h): native stereo's probe and second render, only with a word in
    // native_stereo.txt at start; every place checked by its bytes first.
    bool Install(const feature::InstallCtx& c) override {
        syncstereo::Install(c.base, c.dir);
        return true;
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::syncstereo
