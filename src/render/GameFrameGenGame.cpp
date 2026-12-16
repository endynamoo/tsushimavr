#include "render/GameFrameGenGame.h"

#include <windows.h>

#include <atomic>
#include <climits>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "game/ShadowMaskProbe.h"
#include "game/ShadowMaskProbeGame.h"
#include "game/SyncStereoGame.h"
#include "render/FsrFrameGen.h"
#include "render/ShaderSet.h"
#include "render/Upscale.h"

// game-fg: the game's own frame generation per eye (render/GameFrameGen.h).
namespace tsv::gamefg {
namespace {

ffx::PfnCreateContext g_create = nullptr;
ffx::PfnDestroyContext g_destroy = nullptr;
ffx::PfnConfigure g_configure = nullptr;
ffx::PfnQuery g_query = nullptr;
ffx::PfnDispatch g_dispatch = nullptr;

std::wstring g_dir;
bool g_native = false;  // native stereo `on` at start
bool g_perEye = false;  // FSR per eye at start

// One eye's made frames: the ring's textures, command lists and states.
struct Eye {
    RingState ring;
    ID3D12Resource* colour[kRing] = {};  // the eye's image, copied in at its capture (presentColor)
    ID3D12Resource* made[kRing] = {};    // AMD's output: the made frame
    ID3D12CommandAllocator* allocator[kRing] = {};
    ID3D12GraphicsCommandList* list[kRing] = {};
    uint64_t fence[kRing] = {};          // g.fence's value once the entry's list ran
    bool recording[kRing] = {};
    bool resetNext = true;
    bool loggedPrepare = false, loggedRecord = false, loggedCapture = false;
    // fix/vr-fg-refresh: the eye's own frame IDs (EyeFrameId), the last sent to its prepare and to
    // its dispatch, and whether the next prepare starts a fresh count (after unrouted calls).
    uint64_t lastPrepareId = 0, lastDispatchId = 0;
    bool freshIds = true;
    // shadow_hold= (render/FgShadowHold.h): the eye's last real image's shadow and camera, and per
    // entry the patch's constants and its own list (run right after AMD's, at AfterCapture).
    fgshadow::Footprint lastPrint;
    fgshadow::Camera lastCamera;
    bool haveLast = false;
    fgshadow::Constants hold[kRing];
    bool holdOn[kRing] = {};
    // fix/fg-riding: the eye's last two images' depths (the game's, copied at each capture; kept in
    // PIXEL_SHADER_RESOURCE), the newest at depthCur (-1: none), and per entry the two the patches read
    // (null: none) and the body hold's constants (render/FgBodyHold.h).
    ID3D12Resource* depth[2] = {};
    int depthCur = -1;
    bool depthValid[2] = {false, false};
    uint32_t depthW = 0, depthH = 0;
    DXGI_FORMAT depthFormat = DXGI_FORMAT_UNKNOWN;
    ID3D12Resource* depthNew[kRing] = {};
    ID3D12Resource* depthOld[kRing] = {};
    fgbody::Constants body[kRing];
    bool bodyOn[kRing] = {};
    ID3D12CommandAllocator* holdAllocator[kRing] = {};
    ID3D12GraphicsCommandList* holdList[kRing] = {};
};

struct State {
    std::mutex lock;
    Settings settings;
    std::string text;
    bool read = false;
    uint64_t lastRead = 0;
    // The contexts.
    ffx::Context game = nullptr;
    ffx::Context twin = nullptr;
    ffx::Dimensions2D display{};      // the game's FG context's display size
    uint32_t backBufferFormat = 0;    // AMD's surface format, as the game made it
    // The routing.
    upscale::EyeRouter router;
    PrepareFifo fifo;
    bool routingNow = false;   // the last prepare was routed to an eye
    // fix/fg-aa-switch-crash: the contexts' epoch, `closing` while the game's context ends, and the
    // game's FG on/off (render/GameFrameGen.h Lifecycle); list submissions in flight (AfterCapture).
    Lifecycle life;
    uint32_t inSubmit = 0;
    uint64_t lastRecordMs = 0;
    Mode mode = Mode::HoldOff;
    HoldWhy why = HoldWhy::NoGameContext;
    bool loggedMode = false;
    // The textures (both eyes the same size and format, the capture's slot texture's).
    ID3D12Device* device = nullptr;
    uint32_t width = 0, height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    ID3D12DescriptorHeap* heap = nullptr;  // 2 x kRing SRVs: eye * kRing + entry
    UINT srvSize = 0;
    ID3D12Fence* fence = nullptr;
    uint64_t fenceValue = 0;
    Eye eye[2];
    // shadow_hold=: the real images' views (shader-visible, eye * kRing + entry) and the made frames'
    // render targets; the patch's pipeline (made on the present's thread at its first use).
    ID3D12DescriptorHeap* holdSrv = nullptr;
    ID3D12DescriptorHeap* holdRtv = nullptr;
    UINT rtvSize = 0;
    ID3D12RootSignature* holdRoot = nullptr;
    ID3D12PipelineState* holdPso = nullptr;
    DXGI_FORMAT holdFormat = DXGI_FORMAT_UNKNOWN;
    bool holdFailed = false;  // the pipeline could not be made (logged once): no patches
    ID3D12PipelineState* bodyPso = nullptr;  // body_hold= (render/FgBodyHold.h)
    bool bodyFailed = false;
    bool loggedBody = false;
    bool loggedHold = false;
    // The 10 s line (cleared after each).
    uint64_t since = 0;
    struct Counts {
        uint32_t prepares[2] = {0, 0}, unrouted = 0, resets[2] = {0, 0}, frameByMod[2] = {0, 0};
        uint32_t recorded[2] = {0, 0}, unpaired = 0, noImage = 0, busy = 0, failed[2] = {0, 0}, sizeOff = 0;
        uint32_t passedOn = 0, captures[2] = {0, 0}, stale = 0, configures = 0, twinFailed = 0;
        uint32_t idSteps[2] = {0, 0}, idJumps[2] = {0, 0};  // dispatch IDs one up / not (AMD resets on a jump)
        uint32_t oldEpoch = 0, notRun = 0;  // recorded on contexts since ended or changed: dropped / not run
        double cpuMs = 0.0, cpuMost = 0.0;
        uint32_t cpuCount = 0;
        // shadow_hold=: made frames patched, and why not; his shadow's far end's move between an
        // eye's real images (what the made frame's motion vectors do not carry).
        uint32_t held[2] = {0, 0}, holdOff = 0, noCaster = 0, noSun = 0, notStanding = 0, noPipeline = 0;
        uint32_t heldRide = 0, rideOff = 0;  // of them riding (the horse's feet), and riding with shadow_hold=foot
        uint32_t gated = 0, rideNoDepth = 0;  // patches with the depth gate; in the saddle without the game's depth
        // body_hold=: made frames with the body's patch, of them in the saddle; without it: by the word,
        // no depth of the newer image, not known (camera), no pipeline; with no earlier depth (newer only).
        uint32_t body[2] = {0, 0}, bodyRide = 0, bodyOff = 0, bodyNoDepth = 0, bodyNoCamera = 0, bodyNoPipeline = 0;
        uint32_t bodyNoEarlier = 0, bodyNoPlane = 0, depthCopies = 0, depthFailed = 0;
        uint32_t farPart = 0;  // far_hold=: made frames whose far part comes from the newer image
        // fix/fg-holds-cuts: cuts between an eye's two images; made frames that were the newer image
        // whole at one; shadow patches left out at one.
        uint32_t cuts = 0, cutWhole = 0, holdCut = 0;
        double movedSum = 0.0, movedMost = 0.0;
        uint32_t movedCount = 0;
    } n;
};

State& S() {
    static State* s = new State;  // deliberately leaked: D3D and FFX objects are not ended from DllMain
    return *s;
}

// The capture's entry for this thread, from AtCapture to AfterCapture.
thread_local int t_eye = -1;
thread_local int t_entry = -1;
thread_local uint64_t t_ticket = 0;
thread_local uint32_t t_epoch = 0;

double QpcMs() {
    static const double perMs = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return static_cast<double>(f.QuadPart) / 1000.0;
    }();
    LARGE_INTEGER t{};
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) / perMs;
}

// real_only= (far flicker A/B), for the headset's thread (fsrfg).
std::atomic<int> g_realOnly{0};
// overlay_hold= (render/FgOverlayHold.h), for the headset's thread.
std::atomic<bool> g_overlayHold{true};

// Under the lock. game_fg.txt again at most once a second.
void ReadSwitch(State& s, bool force) {
    const uint64_t now = GetTickCount64();
    if (!force && s.read && now - s.lastRead < 1000) return;
    s.lastRead = now;
    bool on = false;
    const std::string text = g_dir.empty() ? std::string() : switches::SwitchText(g_dir, kSwitchFile, &on);
    if (s.read && on == s.settings.there && text == s.text) return;
    s.read = true;
    s.text = text;
    s.settings = Parse(on, text);
    Log("game fg: %s", on ? "game_fg.txt is there: the game's own frame generation runs per eye in VR when it is ON in "
                            "the game's menu (native stereo `on` and FSR per eye needed)"
                          : "no game_fg.txt: the game's frame generation is kept in passthrough in VR (no made frames)");
    if (on) Log("game fg: debug=%d debug_view=%d", s.settings.debug ? 1 : 0, s.settings.debugView ? 1 : 0);
    g_realOnly.store(s.settings.realOnly, std::memory_order_relaxed);
    g_overlayHold.store(s.settings.overlayHold, std::memory_order_relaxed);
    maskprobe::SetWanted(on && maskprobe::ParseWord(text));  // mask_probe=1 (read-only)
    if (on) {
        Log("game fg: shadow_hold=%s (%s)",
            !s.settings.shadowHold ? "0" : s.settings.shadowRide ? "1" : "foot",
            !s.settings.shadowHold ? "the made frames as AMD makes them (his shadow may go back and forth)"
            : s.settings.shadowRide
                ? "in each made frame, the patch of ground where his shadow is, on foot or with his horse's in the "
                  "saddle, comes from the newer real image, its camera's turn and move turned out (those shadows "
                  "have no motion vectors: AMD's made frame moved them with the ground, back and forth)"
                : "on foot only, as on 2026-12-15: in each made frame the patch where his shadow is comes from the "
                  "newer real image; in the saddle the made frames as AMD makes them");
        Log("game fg: body_hold=%d (%s)", s.settings.bodyHold ? 1 : 0,
            s.settings.bodyHold
                ? "in each made frame what is near in either real image and not the ground under him (his body, "
                  "the horse, what he holds, the creator's look) comes from the newer real image, turned to the "
                  "made frame's camera (`game fg: body hold 10 s:`)"
                : "his body and the horse in the made frames as AMD makes them (they doubled and warped riding)");
        Log("game fg: far_hold=%d (%s)", s.settings.farHold ? 1 : 0,
            s.settings.farHold
                ? "in each made frame what is 50 m or more away in both real images comes from the newer real image, "
                  "turned to the made frame's camera (far off the turn is the whole motion: no interpolation left "
                  "to warp a distant soft shadow, ridge or the sky)"
                : "the far part of the made frames as AMD makes it");
        Log("game fg: overlay_hold=%d (%s)", s.settings.overlayHold ? 1 : 0,
            s.settings.overlayHold
                ? "the mod's overlays (highlights, markers, gadget meshes, sparks, fire, the game's world prompts) "
                  "over a made frame halfway between where the eye's two real images have them, as the made "
                  "frame's world (`fg overlays 10 s:`)"
                : "the mod's overlays over a made frame where the newer real image has them (half a step ahead of "
                  "the made frame's world: back and forth at the headset's rate)");
    }
    if (on) {
        Log("game fg: real_only=%s (%s)", RealOnlyName(s.settings.realOnly),
            s.settings.realOnly == 0 ? "the made frames shown between each eye's real images"
                                     : "far flicker A/B: the made frames are still made but these eyes show their "
                                       "real images only (`far flicker 10 s:` counts them)");
    }
}

// Under the lock: the mode from what is known now, logged when it changes.
void Update(State& s) {
    ModeIn in;
    in.vr = true;
    in.switchOn = s.settings.there;
    in.native = g_native;
    in.perEye = g_perEye;
    in.gameContext = s.game != nullptr;
    in.twin = s.twin != nullptr;
    HoldWhy why = HoldWhy::None;
    const Mode mode = Choose(in, &why);
    if (s.loggedMode && mode == s.mode && why == s.why) return;
    s.loggedMode = true;
    s.mode = mode;
    s.why = why;
    if (mode == Mode::Route) {
        Log("game fg: PER EYE: the game's frame-generation context for the left eye, the twin for the right; each "
            "eye's prepare routed, the game's present-time generation recorded per eye and shown between that "
            "eye's own images in the headset; the proxy stays in passthrough (no made frames on the desktop)");
    } else {
        Log("game fg: held off in VR (passthrough, no made frames): %s", HoldText(why));
    }
    if (mode != Mode::Route) {
        s.fifo.Clear();
        s.routingNow = false;
        s.eye[0].freshIds = s.eye[1].freshIds = true;
    }
}

void LogProvider(ffx::Context* context, const char* who) {
    if (!g_query || !context || !*context) return;
    ffx::QueryGetProviderVersion query{};
    query.header.type = ffx::kQueryGetProviderVersion;
    if (g_query(context, &query.header) != ffx::kOk || !query.versionName) {
        Log("game fg: %s: the provider query failed", who);
        return;
    }
    char name[64]{};
    strncpy_s(name, query.versionName, _TRUNCATE);
    Log("game fg: %s is %s (provider 0x%llX)%s", who, name, static_cast<unsigned long long>(query.versionId),
        name[0] == '4' ? ": FSR 4 frame generation from the driver" : ": FSR 3.1 frame generation (the driver did not upgrade it)");
}

const char* EyeName(int eye) { return eye ? "right" : "left"; }

void Report(State& s) {
    const uint64_t now = GetTickCount64();
    if (!s.since) s.since = now;
    if (now - s.since < 10000) return;
    const double secs = static_cast<double>(now - s.since) / 1000.0;
    const State::Counts& n = s.n;
    const bool any = n.configures || n.prepares[0] || n.prepares[1] || n.passedOn;
    if (any) {
        Log("game fg: 10 s (%s, the game's FG %s): prepares left %u right %u (%.1f/s each), not routed %u, eye resets "
            "%u/%u, frame time from the mod %u/%u; generations recorded left %u right %u, failed %u/%u, without "
            "their prepare %u, no eye image yet %u, ring busy %u, size not the game's %u, sent on as the game's %u; "
            "captures left %u right %u, recorded but never captured %u; FIFO dropped %u; recording CPU avg %.2f ms, "
            "most %.2f ms; configures %u; the eyes' frame IDs at their dispatches: one up left %u right %u, a jump "
            "(AMD resets: the made frame is a copy of the new image) left %u right %u; from contexts since ended or "
            "changed: dropped %u, captured but not run %u",
            s.mode == Mode::Route ? "per eye" : "held off", s.life.fgOn ? "ON" : "off", n.prepares[0], n.prepares[1],
            (n.prepares[0] + n.prepares[1]) / 2.0 / secs, n.unrouted, n.resets[0], n.resets[1], n.frameByMod[0],
            n.frameByMod[1], n.recorded[0], n.recorded[1], n.failed[0], n.failed[1], n.unpaired, n.noImage, n.busy,
            n.sizeOff, n.passedOn, n.captures[0], n.captures[1], n.stale, s.fifo.TakeDropped(),
            n.cpuCount ? n.cpuMs / n.cpuCount : 0.0, n.cpuMost, n.configures, n.idSteps[0], n.idSteps[1],
            n.idJumps[0], n.idJumps[1], n.oldEpoch, n.notRun);
    }
    if (any && (n.held[0] || n.held[1] || n.holdOff || n.noCaster || n.noSun || n.notStanding || n.noPipeline ||
                n.rideOff || n.rideNoDepth)) {
        Log("game fg: shadow hold 10 s: shadow_hold=%s: made frames with his shadow's patch left %u right %u (%u of "
            "them in the saddle, with the horse's; %u kept off the horse, the rider and anything above the ground "
            "by the newer image's depth); without it: %u by shadow_hold=0, %u in the saddle by "
            "shadow_hold=foot, %u in the saddle without the game's depth, %u not known, %u no sun, %u not on the "
            "ground, %u no pipeline; his shadow's far end "
            "moved %.1f cm on average between an eye's real images (most %.1f, %u images): the made frame's motion "
            "vectors do not carry that",
            !s.settings.shadowHold ? "0" : s.settings.shadowRide ? "1" : "foot", n.held[0], n.held[1], n.heldRide,
            n.gated, n.holdOff, n.rideOff, n.rideNoDepth, n.noCaster, n.noSun, n.notStanding, n.noPipeline,
            n.movedCount ? n.movedSum / n.movedCount : 0.0, n.movedMost, n.movedCount);
    }
    if (any && (n.body[0] || n.body[1] || n.bodyOff || n.bodyNoDepth || n.bodyNoCamera || n.bodyNoPipeline ||
                n.cuts)) {
        Log("game fg: body hold 10 s: body_hold=%d far_hold=%d: made frames with the patch (what is near in either "
            "real image and not the ground, and what is far in both, from the newer one) left %u right %u (%u with "
            "the far part, %u in the saddle, %u with the newer image's depth only, %u without the ground plane); "
            "without it: %u by body_hold=0 and far_hold=0, %u no depth of the image (game_depth.txt or native "
            "stereo's copy), %u no camera, %u no pipeline; depths copied %u, failed %u; cuts between an eye's "
            "images (moved over 120 cm or turned over 25 deg: Genjutsu's swap, a blink, a teleport) %u, made "
            "frames that were the newer image whole there %u, shadow patches left out there %u",
            s.settings.bodyHold ? 1 : 0, s.settings.farHold ? 1 : 0, n.body[0], n.body[1], n.farPart, n.bodyRide,
            n.bodyNoEarlier, n.bodyNoPlane, n.bodyOff, n.bodyNoDepth, n.bodyNoCamera, n.bodyNoPipeline, n.depthCopies,
            n.depthFailed, n.cuts, n.cutWhole, n.holdCut);
    }
    s.n = State::Counts{};
    s.since = now;
}

ffx::Context* ContextFor(State& s, int eye) { return eye ? &s.twin : &s.game; }

// Under the lock: the entries recorded in another epoch (on contexts since ended, or before the
// game's FG went on or off) freed, never to run (render/GameFrameGen.h Lifecycle). Returns how many.
uint32_t DropOldEpochs(State& s) {
    uint32_t n = 0;
    for (Eye& e : s.eye) {
        const uint32_t d = DropOtherEpochs(e.ring, s.life.epoch);
        if (d) e.resetNext = true;
        n += d;
    }
    s.n.oldEpoch += n;
    return n;
}

// Under the lock: new contexts: each eye's routing, frame IDs and history start over.
void StartEyesOver(State& s) {
    s.router = upscale::EyeRouter{};
    s.fifo.Clear();
    s.routingNow = false;
    for (Eye& e : s.eye) {
        e.resetNext = true;
        e.lastPrepareId = e.lastDispatchId = 0;
        e.freshIds = true;
    }
}

// The longest the end of the game's context waits for the mod's own work on it (only at a context
// change: a quality setting, a resize; never in a running frame).
constexpr double kDrainMs = 1000.0;

struct DrainResult {
    bool done = false;     // nothing of the mod's in flight on the contexts any more
    uint32_t inFlight = 0; // recordings and list submissions seen in flight
    double cpuMs = 0.0;    // waited for them
    double gpuMs = 0.0;    // waited for the GPU to run the lists already submitted
    uint64_t fenceValue = 0;
};

// Not under the lock (after Lifecycle::Ending, so nothing new starts): waits until no recording or
// list submission is in flight, then until the GPU ran every list submitted so far. Bounded.
DrainResult Drain(State& s) {
    DrainResult d;
    const double t0 = QpcMs();
    ID3D12Fence* fence = nullptr;
    for (;;) {
        uint32_t busy = 0;
        {
            std::lock_guard lock(s.lock);
            for (const Eye& e : s.eye) {
                for (uint32_t k = 0; k < kRing; ++k) busy += e.recording[k] ? 1u : 0u;
            }
            busy += s.inSubmit;
            if (!busy) {
                fence = s.fence;
                d.fenceValue = s.fenceValue;
            }
        }
        if (busy > d.inFlight) d.inFlight = busy;
        if (!busy) break;
        if (QpcMs() - t0 > kDrainMs) {
            d.cpuMs = QpcMs() - t0;
            return d;
        }
        Sleep(1);
    }
    const double t1 = QpcMs();
    d.cpuMs = t1 - t0;
    if (fence && d.fenceValue && fence->GetCompletedValue() < d.fenceValue) {
        HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!event) return d;
        bool ok = SUCCEEDED(fence->SetEventOnCompletion(d.fenceValue, event));
        if (ok) {
            const double left = kDrainMs - d.cpuMs;
            ok = WaitForSingleObject(event, left > 1.0 ? static_cast<DWORD>(left) : 1u) == WAIT_OBJECT_0;
        }
        CloseHandle(event);
        d.gpuMs = QpcMs() - t1;
        if (!ok) return d;
    }
    d.done = true;
    return d;
}

// Not under the lock: the right eye's context ended once nothing of the mod's runs on it; when the
// wait ran out it is left alive (deliberately leaked: ending it under running GPU work would make
// the GPU read freed memory, the very hang this guards).
void EndTwin(ffx::Context twin, const void* memCb, const DrainResult& d, const char* why) {
    if (!twin || !g_destroy) {
        Log("game fg: %s: %u in flight waited %.1f ms, the GPU %.1f ms (the mod's lists up to %llu)%s", why,
            d.inFlight, d.cpuMs, d.gpuMs, static_cast<unsigned long long>(d.fenceValue),
            d.done ? "" : ": the wait RAN OUT");
        return;
    }
    if (!d.done) {
        Log("game fg: %s: the wait for the mod's work RAN OUT (%u in flight, %.1f ms; the GPU %.1f ms, lists up to "
            "%llu): the right eye's context is left alive (not ended under running work)",
            why, d.inFlight, d.cpuMs, d.gpuMs, static_cast<unsigned long long>(d.fenceValue));
        return;
    }
    ffx::Context ending = twin;
    const ffx::ReturnCode ended = g_destroy(&ending, memCb);
    Log("game fg: %s; the right eye's ended too (%u) after the mod's work on them was done (%u in flight waited "
        "%.1f ms, the GPU %.1f ms, the mod's lists up to %llu)",
        why, static_cast<unsigned>(ended), d.inFlight, d.cpuMs, d.gpuMs, static_cast<unsigned long long>(d.fenceValue));
}

// Under the lock: the textures, lists and views for both eyes at the slot texture's size and
// format (made again when they change; the old ones are left alive: the GPU may still use them).
bool EnsureTextures(State& s, ID3D12Device* device, const D3D12_RESOURCE_DESC& slot) {
    DXGI_FORMAT format = slot.Format;
    if (format == DXGI_FORMAT_R8G8B8A8_TYPELESS) format = DXGI_FORMAT_R8G8B8A8_UNORM;
    if (format == DXGI_FORMAT_B8G8R8A8_TYPELESS) format = DXGI_FORMAT_B8G8R8A8_UNORM;
    const uint32_t w = static_cast<uint32_t>(slot.Width), h = slot.Height;
    if (s.device == device && s.width == w && s.height == h && s.format == format) return true;
    for (Eye& e : s.eye) {
        for (uint32_t k = 0; k < kRing; ++k) {
            if (e.recording[k]) return false;  // a recording in flight on the other thread: next time
        }
    }
    if (!s.fence && FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&s.fence)))) return false;
    if (!s.heap) {
        D3D12_DESCRIPTOR_HEAP_DESC hd{};
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        hd.NumDescriptors = 2 * kRing;
        hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if (FAILED(device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&s.heap)))) return false;
        s.srvSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    }
    if (!s.holdSrv) {
        D3D12_DESCRIPTOR_HEAP_DESC hd{};
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        hd.NumDescriptors = 2 * 3 * kRing;  // per entry: the real image (t0), its depth (t1), the earlier depth (t2)
        hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if (FAILED(device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&s.holdSrv)))) return false;
    }
    if (!s.holdRtv) {
        D3D12_DESCRIPTOR_HEAP_DESC hd{};
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        hd.NumDescriptors = 2 * kRing;
        if (FAILED(device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&s.holdRtv)))) return false;
        s.rtvSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    }
    D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC own{};
    own.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    own.Width = w;
    own.Height = h;
    own.DepthOrArraySize = 1;
    own.MipLevels = 1;
    own.Format = format;
    own.SampleDesc = {1, 0};
    for (int eye = 0; eye < 2; ++eye) {
        Eye& e = s.eye[eye];
        for (uint32_t k = 0; k < kRing; ++k) {
            ID3D12Resource* colour = nullptr;
            ID3D12Resource* made = nullptr;
            own.Flags = D3D12_RESOURCE_FLAG_NONE;
            if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &own, D3D12_RESOURCE_STATE_COMMON,
                                                       nullptr, IID_PPV_ARGS(&colour)))) {
                return false;
            }
            // A render target too: the shadow hold's patch is drawn over it (shadow_hold=).
            own.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS | D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
            if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &own, D3D12_RESOURCE_STATE_COMMON,
                                                       nullptr, IID_PPV_ARGS(&made)))) {
                colour->Release();
                return false;
            }
            e.colour[k] = colour;
            e.made[k] = made;
            if (!e.holdAllocator[k]) {
                if (FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                          IID_PPV_ARGS(&e.holdAllocator[k]))) ||
                    FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, e.holdAllocator[k], nullptr,
                                                     IID_PPV_ARGS(&e.holdList[k])))) {
                    return false;
                }
                e.holdList[k]->Close();
            }
            e.holdOn[k] = false;
            if (!e.allocator[k]) {
                if (FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&e.allocator[k]))) ||
                    FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, e.allocator[k], nullptr,
                                                     IID_PPV_ARGS(&e.list[k])))) {
                    return false;
                }
                e.list[k]->Close();
            }
            D3D12_SHADER_RESOURCE_VIEW_DESC view{};
            view.Format = format;
            view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            view.Texture2D.MipLevels = 1;
            D3D12_CPU_DESCRIPTOR_HANDLE at = s.heap->GetCPUDescriptorHandleForHeapStart();
            at.ptr += static_cast<SIZE_T>(eye * kRing + k) * s.srvSize;
            device->CreateShaderResourceView(made, &view, at);
            D3D12_CPU_DESCRIPTOR_HANDLE real = s.holdSrv->GetCPUDescriptorHandleForHeapStart();
            real.ptr += static_cast<SIZE_T>(3 * (eye * kRing + k)) * s.srvSize;
            device->CreateShaderResourceView(colour, &view, real);
            D3D12_CPU_DESCRIPTOR_HANDLE target = s.holdRtv->GetCPUDescriptorHandleForHeapStart();
            target.ptr += static_cast<SIZE_T>(eye * kRing + k) * s.rtvSize;
            device->CreateRenderTargetView(made, nullptr, target);
            e.ring.state[k] = EntryState::Free;
        }
        e.resetNext = true;
    }
    const bool first = !s.device;
    s.device = device;
    s.width = w;
    s.height = h;
    s.format = format;
    Log("game fg: %s each eye's ring (%u entries): %ux%u, format %u%s", first ? "made" : "made again", kRing, w, h,
        static_cast<unsigned>(format),
        s.display.width == w && s.display.height == h ? ", the game's frame-generation display size"
                                                      : ": NOT the game's frame-generation display size (no generation "
                                                        "until they match)");
    return true;
}

// The patches' root constants: the larger of the two shaders' (each sets its own).
constexpr unsigned kHoldConstants = fgshadow::kConstants > fgbody::kConstants ? fgshadow::kConstants : fgbody::kConstants;

// Not under the lock, on the present's thread only: the shadow hold's pipeline for render targets of
// `format` (made once; again if the format changes). False when it cannot be made (logged once).
bool EnsureHoldPipeline(State& s, ID3D12Device* device, DXGI_FORMAT format) {
    if (s.holdPso && s.holdFormat == format) return true;
    if (s.holdFailed || !device || format == DXGI_FORMAT_UNKNOWN) return false;
    if (!s.holdRoot) {
        D3D12_DESCRIPTOR_RANGE range{};
        range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        range.NumDescriptors = 3;  // t0 the real image, t1 its depth, t2 the earlier image's (fix/fg-riding)
        range.BaseShaderRegister = 0;
        range.OffsetInDescriptorsFromTableStart = 0;
        D3D12_ROOT_PARAMETER parameters[2] = {};
        parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        parameters[0].Constants.ShaderRegister = 0;
        parameters[0].Constants.Num32BitValues = kHoldConstants;
        parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        parameters[1].DescriptorTable.NumDescriptorRanges = 1;
        parameters[1].DescriptorTable.pDescriptorRanges = &range;
        parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.MaxLOD = D3D12_FLOAT32_MAX;
        sampler.ShaderRegister = 0;
        sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC desc{};
        desc.NumParameters = 2;
        desc.pParameters = parameters;
        desc.NumStaticSamplers = 1;
        desc.pStaticSamplers = &sampler;
        ID3DBlob* blob = nullptr;
        HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, nullptr);
        if (SUCCEEDED(hr)) {
            hr = device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&s.holdRoot));
            blob->Release();
        }
        if (FAILED(hr)) {
            s.holdFailed = true;
            Log("game fg: shadow hold: the root signature could NOT be made (0x%08lX): no patch over his shadow",
                static_cast<unsigned long>(hr));
            return false;
        }
    }
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = s.holdRoot;
    // The newer real image over the made frame by the patch's weight (alpha). The alpha stays.
    D3D12_RENDER_TARGET_BLEND_DESC& blend = pso.BlendState.RenderTarget[0];
    blend.BlendEnable = TRUE;
    blend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
    blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    blend.BlendOp = D3D12_BLEND_OP_ADD;
    blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
    blend.DestBlendAlpha = D3D12_BLEND_ONE;
    blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    blend.LogicOp = D3D12_LOGIC_OP_NOOP;
    blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = format;
    pso.SampleDesc = {1, 0};
    ID3D12PipelineState* made = nullptr;
    shaders::Kind kind = shaders::Kind::Dxil;
    const char* step = "pipeline";
    const HRESULT hr = shaders::CreatePipeline(device, pso, "fg_shadow_hold", &made, &kind, &step);
    if (FAILED(hr) || !made) {
        s.holdFailed = true;
        Log("game fg: shadow hold: the pipeline could NOT be made (%s, 0x%08lX): no patch over his shadow", step,
            static_cast<unsigned long>(hr));
        return false;
    }
    // The body hold's, with the same root signature and blend (body_hold=, render/FgBodyHold.h).
    ID3D12PipelineState* body = nullptr;
    shaders::Kind bodyKind = shaders::Kind::Dxil;
    const char* bodyStep = "pipeline";
    const HRESULT bodyHr = shaders::CreatePipeline(device, pso, "fg_body_hold", &body, &bodyKind, &bodyStep);
    if (FAILED(bodyHr) || !body) {
        s.bodyFailed = true;
        Log("game fg: body hold: the pipeline could NOT be made (%s, 0x%08lX): no body patch", bodyStep,
            static_cast<unsigned long>(bodyHr));
    } else {
        s.bodyPso = body;
    }
    // The old ones are left alive (a list on the GPU may still use them).
    s.holdPso = made;
    s.holdFormat = format;
    Log("game fg: shadow hold: the patch's pipeline made (%s, format %u); the body hold's %s", shaders::KindName(kind),
        static_cast<unsigned>(format), s.bodyPso ? "too" : "NOT");
    return true;
}

// Under the lock: the eye's two depth textures like the game's copy `source` (made again when it
// changes; the old ones are left alive: the GPU may still read them). False when they cannot be made.
bool EnsureDepth(Eye& e, ID3D12Device* device, const D3D12_RESOURCE_DESC& source) {
    const uint32_t w = static_cast<uint32_t>(source.Width), h = source.Height;
    if (e.depth[0] && e.depth[1] && e.depthW == w && e.depthH == h && e.depthFormat == source.Format) return true;
    D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC own{};
    own.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    own.Width = w;
    own.Height = h;
    own.DepthOrArraySize = 1;
    own.MipLevels = 1;
    own.Format = source.Format;
    own.SampleDesc = {1, 0};
    own.Flags = D3D12_RESOURCE_FLAG_NONE;
    ID3D12Resource* made[2] = {};
    for (ID3D12Resource*& r : made) {
        if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &own,
                                                   D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr,
                                                   IID_PPV_ARGS(&r)))) {
            if (made[0]) made[0]->Release();
            return false;
        }
    }
    e.depth[0] = made[0];
    e.depth[1] = made[1];
    e.depthW = w;
    e.depthH = h;
    e.depthFormat = source.Format;
    e.depthCur = -1;
    e.depthValid[0] = e.depthValid[1] = false;
    Log("game fg: body hold: each image's depth kept for its made frame: %ux%u, format %u", w, h,
        static_cast<unsigned>(source.Format));
    return true;
}

}  // namespace

// --- The game's thread ----------------------------------------------------------------------------

void Install(const std::wstring& dir, bool native, bool perEye) {
    g_dir = dir;
    g_native = native;
    g_perEye = perEye;
    State& s = S();
    std::lock_guard lock(s.lock);
    ReadSwitch(s, true);
    Update(s);
}

void SetFfx(ffx::PfnCreateContext create, ffx::PfnDestroyContext destroy, ffx::PfnConfigure configure,
            ffx::PfnQuery query, ffx::PfnDispatch dispatch) {
    g_create = create;
    g_destroy = destroy;
    g_configure = configure;
    g_query = query;
    g_dispatch = dispatch;
}

void NoteGameCreate(ffx::Context game, ffx::Header* desc, const void* memCb) {
    if (!game || !desc || desc->type != framegen::kCreateFrameGen || !g_create) return;
    State& s = S();
    ffx::Context old = nullptr;
    bool make = false;
    uint32_t dropped = 0;
    {
        std::lock_guard lock(s.lock);
        ReadSwitch(s, true);
        old = s.twin;
        s.twin = nullptr;
        if (old) {
            // A new context with no end of the last one seen: the last twin's work is ended first.
            s.life.Ending();
            dropped = DropOldEpochs(s);
        }
        s.game = game;
        const auto* fg = reinterpret_cast<const framegen::CreateDescFrameGen*>(desc);
        s.display = fg->displaySize;
        s.backBufferFormat = fg->backBufferFormat;
        StartEyesOver(s);
        make = s.settings.there && g_native && g_perEye;
        Update(s);  // held off (no twin) until the twin is made below
    }
    if (old) {
        char why[160];
        snprintf(why, sizeof(why), "the game made a new frame-generation context without ending its last (%u recorded "
                 "generation(s) dropped, never run)", dropped);
        EndTwin(old, memCb, Drain(s), why);
    }
    ffx::Context twin = nullptr;
    if (make) {
        // The game's own description and chain (the DX12 backend's device), through the same DLL:
        // the same provider the driver gives the game's.
        const ffx::ReturnCode made = g_create(&twin, desc, memCb);
        if (made != ffx::kOk || !twin) {
            Log("game fg: the right eye's frame-generation context was NOT made (%u)", static_cast<unsigned>(made));
            twin = nullptr;
        } else {
            const auto* fg = reinterpret_cast<const framegen::CreateDescFrameGen*>(desc);
            Log("game fg: the right eye's frame-generation context made with the game's own description (display "
                "%ux%u, render up to %ux%u, format %u, flags 0x%X)",
                fg->displaySize.width, fg->displaySize.height, fg->maxRenderSize.width, fg->maxRenderSize.height,
                fg->backBufferFormat, fg->flags);
            LogProvider(&twin, "the right eye's frame generation");
        }
    }
    std::lock_guard lock(s.lock);
    s.twin = twin;
    s.life.Made();  // a new epoch: nothing recorded before runs on these contexts
    DropOldEpochs(s);
    StartEyesOver(s);
    Update(s);
    Log("game fg: new frame-generation contexts (epoch %u): each eye's ring, frame IDs and routing start over; "
        "routing resumes with both eyes' contexts (%s)",
        s.life.epoch, s.twin ? "the twin made" : "NO twin: held off");
}

void NoteGameDestroy(ffx::Context context, const void* memCb) {
    State& s = S();
    ffx::Context twin = nullptr;
    uint32_t dropped = 0;
    {
        std::lock_guard lock(s.lock);
        if (!context || context != s.game) return;
        twin = s.twin;
        s.twin = nullptr;
        s.game = nullptr;
        // Called before AMD's destroy of the game's context: from here nothing is recorded,
        // captured or run on it or the twin, and what was recorded on them never runs (the crash
        // at the Native AA switch: render/GameFrameGen.h Lifecycle).
        s.life.Ending();
        dropped = DropOldEpochs(s);
        StartEyesOver(s);
        Update(s);
    }
    // The game ends its context once its own GPU work is done; the mod's lists run on the present
    // queue at each eye's capture, so they are waited for here, before either context ends.
    const DrainResult d = Drain(s);
    char why[160];
    snprintf(why, sizeof(why), "the game ends its frame-generation context (%u recorded generation(s) dropped, never run)",
             dropped);
    EndTwin(twin, memCb, d, why);
}

bool Configure(ffx::Context* context, const framegen::ConfigureDescFrameGen& d, ffx::ReturnCode* out) {
    State& s = S();
    framegen::ConfigureDescFrameGen game, twin;
    ffx::Context twinContext = nullptr;
    bool on = false;
    {
        std::lock_guard lock(s.lock);
        ReadSwitch(s, false);
        Update(s);
        if (s.mode != Mode::Route || !context || *context != s.game) return false;
        on = d.frameGenerationEnabled != 0;
        if (s.life.Configure(on)) {
            // A new epoch: what was recorded before the change never runs; each eye starts over.
            const uint32_t dropped = DropOldEpochs(s);
            for (Eye& e : s.eye) e.resetNext = true;
            Log("game fg: the game's frame generation is %s%s (epoch %u, %u recorded generation(s) from before "
                "dropped)",
                on ? "ON" : "off", on ? ": per eye in VR (the proxy kept in passthrough)" : "", s.life.epoch, dropped);
        }
        ++s.n.configures;
        game = GameCopy(d, s.settings);
        twin = TwinCopy(d, s.settings);
        twinContext = s.twin;
        Report(s);
    }
    *out = g_configure(context, &game.header);
    if (on && twinContext) {
        const ffx::ReturnCode r = g_configure(&twinContext, &twin.header);
        if (r != ffx::kOk) {
            std::lock_guard lock(s.lock);
            ++s.n.twinFailed;
        }
    }
    return true;
}

bool Prepare(ffx::Context* context, const ffx::Header* desc, ffx::ReturnCode* out) {
    if (!desc || desc->type != framegen::kDispatchFrameGenPrepare || !g_dispatch) return false;
    const auto& p = *reinterpret_cast<const fsrfg::DispatchDescFrameGenerationPrepare*>(desc);
    State& s = S();
    const syncstereo::UpscaleMarks marks = syncstereo::Marks();
    upscale::RouteIn in;
    in.pairs = syncstereo::PairsPerTick();
    in.rightRenders = marks.rightRenders;
    in.ownPrev[0] = marks.ownPrev[0];
    in.ownPrev[1] = marks.ownPrev[1];
    in.rightOwnCut = marks.rightOwnCut;
    in.gameFrameMs = p.frameTimeDelta;
    in.nowMs = GetTickCount64();
    upscale::Route route;
    ffx::Context target = nullptr;
    bool first = false;
    uint64_t eyeId = 0;
    {
        std::lock_guard lock(s.lock);
        if (s.mode != Mode::Route || !context || *context != s.game) return false;
        in.twin = s.twin != nullptr;
        route = s.router.Next(in);
        if (!route.routed) {
            // Not native pairs now (a menu, a cutscene, the camera not posed): the game's own call on its
            // context; each eye starts over when the routing comes back (EyeRouter's fresh).
            ++s.n.unrouted;
            s.routingNow = false;
            s.fifo.Clear();
            s.eye[0].freshIds = s.eye[1].freshIds = true;
            return false;
        }
        s.routingNow = true;
        const int e = route.eye;
        ++s.n.prepares[e];
        if (route.reset) ++s.n.resets[e];
        if (route.frameByMod) ++s.n.frameByMod[e];
        eyeId = EyeFrameId(s.eye[e].lastPrepareId, p.frameID, s.eye[e].freshIds);
        s.eye[e].lastPrepareId = eyeId;
        s.eye[e].freshIds = false;
        s.fifo.Push({e, p.frameID, route.reset, eyeId});
        target = *ContextFor(s, e);
        first = !s.eye[e].loggedPrepare;
        s.eye[e].loggedPrepare = true;
    }
    // The game's prepare as it was (its depth, motion vectors, camera chained), with the eye's frame time.
    fsrfg::DispatchDescFrameGenerationPrepare copy = p;
    copy.frameTimeDelta = route.frameMs;
    copy.frameID = eyeId;  // the eye's own count: one up a prepare (EyeFrameId)
    *out = g_dispatch(&target, &copy.header);
    if (first) {
        Log("game fg: the first %s-eye prepare went to %s (%u): render %ux%u, frame %llu, jitter (%.3f, %.3f), mv "
            "scale (%.0f, %.0f), frame %.1f ms%s, camera info %s, the eye's own frame ID %llu, on thread %lu",
            EyeName(route.eye), route.eye ? "the twin" : "the game's context", static_cast<unsigned>(*out),
            p.renderSize.width, p.renderSize.height, static_cast<unsigned long long>(p.frameID), p.jitterOffset.x,
            p.jitterOffset.y, p.motionVectorScale.x, p.motionVectorScale.y, route.frameMs,
            route.frameByMod ? " (the mod's: the game's was not a frame's)" : "", p.header.next ? "chained" : "none",
            static_cast<unsigned long long>(eyeId), GetCurrentThreadId());
    }
    return true;
}

bool Generate(ffx::Context* context, const ffx::Header* desc, ffx::ReturnCode* out) {
    if (!desc || desc->type != framegen::kDispatchFrameGen || !g_dispatch) return false;
    const auto& g = *reinterpret_cast<const fsrfg::DispatchDescFrameGeneration*>(desc);
    State& s = S();
    const double t0 = QpcMs();
    int eye = -1, k = -1;
    bool reset = false;
    uint64_t eyeId = 0;
    ffx::Context target = nullptr;
    ID3D12Resource* colour = nullptr;
    ID3D12Resource* made = nullptr;
    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    uint32_t w = 0, h = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    Settings settings;
    uint32_t epoch = 0;
    {
        std::lock_guard lock(s.lock);
        if (s.mode != Mode::Route || !context || *context != s.game || !s.life.Open()) return false;
        if (!s.routingNow) {
            ++s.n.passedOn;  // not routing now: the game's call goes on (into the proxy's list, in passthrough)
            return false;
        }
        *out = ffx::kOk;  // handled from here on: the proxy's list stays empty (passthrough)
        Prepared p;
        if (!s.fifo.Pop(g.frameID, &p)) {
            ++s.n.unpaired;
            return true;
        }
        eye = p.eye;
        eyeId = p.eyeId;
        Eye& e = s.eye[eye];
        if (!s.device || !s.fence) {
            ++s.n.noImage;
            e.resetNext = true;
            return true;
        }
        if (s.width != s.display.width || s.height != s.display.height) {
            ++s.n.sizeOff;
            e.resetNext = true;
            return true;
        }
        s.n.oldEpoch += DropOtherEpochs(e.ring, s.life.epoch);  // never run on these contexts
        epoch = s.life.epoch;
        const uint64_t done = s.fence->GetCompletedValue();
        bool usable[kRing];
        for (uint32_t i = 0; i < kRing; ++i) usable[i] = !e.recording[i] && e.fence[i] <= done;
        k = PickFree(e.ring, usable);
        if (k < 0) {
            ++s.n.busy;
            e.resetNext = true;
            return true;
        }
        e.recording[k] = true;
        e.ring.state[k] = EntryState::Free;
        reset = g.reset || p.reset || e.resetNext;
        target = *ContextFor(s, eye);
        colour = e.colour[k];
        made = e.made[k];
        allocator = e.allocator[k];
        list = e.list[k];
        w = s.width;
        h = s.height;
        format = s.format;
        settings = s.settings;
    }
    // Recorded on the game's present call, so AMD's prepare-to-dispatch order holds for this context
    // (render/GameFrameGen.h); it runs at this eye's capture (AfterCapture).
    ffx::ReturnCode r = 1u;
    if (SUCCEEDED(allocator->Reset()) && SUCCEEDED(list->Reset(allocator, nullptr))) {
        fsrfg::DispatchDescFrameGeneration copy = g;
        copy.header.next = nullptr;
        copy.commandList = list;
        const uint32_t surface = fsrfg::SurfaceFromDxgi(static_cast<uint32_t>(format));
        copy.presentColor = fsrfg::Texture(colour, w, h, surface, fsrfg::kUsageReadOnly, fsrfg::kStateCommon);
        copy.outputs[0] = fsrfg::Texture(made, w, h, surface, fsrfg::kUsageUav, fsrfg::kStateCommon);
        for (int i = 1; i < 4; ++i) copy.outputs[i] = ffx::Resource{};
        copy.numGeneratedFrames = 1;
        copy.reset = reset;
        copy.generationRect = {0, 0, 0, 0};
        copy.frameID = eyeId;  // its prepare's (EyeFrameId): one up from the eye's last, so AMD interpolates
        r = g_dispatch(&target, &copy.header);
        list->Close();
    }
    *out = r;
    const double ms = QpcMs() - t0;
    bool first = false;
    {
        std::lock_guard lock(s.lock);
        Eye& e = s.eye[eye];
        e.recording[k] = false;
        if (r == ffx::kOk && s.life.epoch != epoch) {
            // The contexts changed while it was recorded: never run.
            e.ring.state[k] = EntryState::Free;
            e.resetNext = true;
            ++s.n.oldEpoch;
        } else if (r == ffx::kOk) {
            if (e.lastDispatchId) (eyeId == e.lastDispatchId + 1 ? s.n.idSteps : s.n.idJumps)[eye]++;
            e.lastDispatchId = eyeId;
            e.ring.state[k] = EntryState::Recorded;
            e.ring.ticket[k] = ++e.ring.next;
            e.ring.epoch[k] = epoch;
            e.resetNext = false;
            ++s.n.recorded[eye];
            s.lastRecordMs = GetTickCount64();
            first = !e.loggedRecord;
            e.loggedRecord = true;
        } else {
            e.ring.state[k] = EntryState::Free;
            e.resetNext = true;
            ++s.n.failed[eye];
        }
        s.n.cpuMs += ms;
        if (ms > s.n.cpuMost) s.n.cpuMost = ms;
        ++s.n.cpuCount;
        Report(s);
        (void)settings;
    }
    if (first || r != ffx::kOk) {
        static std::atomic<int> failLogs{0};
        if (first || failLogs.fetch_add(1) < 10) {
            Log("game fg: the %s eye's %s generation recorded (%u): frame %llu (the eye's own %llu), %ux%u, reset %d, "
                "the game's %u made frame(s) asked, its transfer %u, on thread %lu",
                EyeName(eye), first ? "first" : "a", static_cast<unsigned>(r),
                static_cast<unsigned long long>(g.frameID), static_cast<unsigned long long>(eyeId), w, h, reset ? 1 : 0, g.numGeneratedFrames,
                g.backbufferTransferFunction, GetCurrentThreadId());
        }
    }
    return true;
}

int RealOnly() { return g_realOnly.load(std::memory_order_relaxed); }

void Poll() {
    {
        State& s = S();
        std::lock_guard lock(s.lock);
        ReadSwitch(s, false);
    }
    maskprobe::Log10s();
}

bool OverlayHold() { return g_overlayHold.load(std::memory_order_relaxed); }

Mode CurrentMode() {
    State& s = S();
    std::lock_guard lock(s.lock);
    return s.mode;
}

bool Active() {
    State& s = S();
    std::lock_guard lock(s.lock);
    return s.mode == Mode::Route && s.life.fgOn && s.life.Open() && s.lastRecordMs && GetTickCount64() - s.lastRecordMs < 1000;
}

// --- The capture -------------------------------------------------------------------------------

uint64_t AtCapture(ID3D12Device* device, ID3D12GraphicsCommandList* list, ID3D12Resource* slotTexture,
                   D3D12_RESOURCE_STATES* slotState, int eye, const Image& image) {
    t_eye = t_entry = -1;
    t_ticket = 0;
    t_epoch = 0;
    if (!device || !list || !slotTexture || !slotState || eye < 0 || eye > 1) return 0;
    State& s = S();
    ID3D12Resource* colour = nullptr;
    uint64_t ticket = 0;
    bool first = false;
    bool wantHold = false;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    // fix/fg-riding: this image's depth copied into the eye's own (the newer of its two).
    ID3D12Resource* depthSource = static_cast<ID3D12Resource*>(image.depth);
    ID3D12Resource* depthTarget = nullptr;
    bool noEntry = false;
    {
        std::lock_guard lock(s.lock);
        if (s.mode != Mode::Route || !s.life.fgOn || !s.life.Open()) return 0;
        if (!EnsureTextures(s, device, slotTexture->GetDesc())) return 0;
        Eye& e = s.eye[eye];
        // The depths: the newest becomes the earlier one; none this time forgets both.
        const bool hadDepth = e.depthCur >= 0 && e.depthValid[e.depthCur];
        if (depthSource && EnsureDepth(e, device, depthSource->GetDesc())) {
            const int next = e.depthCur < 0 ? 0 : e.depthCur ^ 1;
            depthTarget = e.depth[next];
            e.depthCur = next;
            e.depthValid[next] = true;
            ++s.n.depthCopies;
        } else {
            if (depthSource) ++s.n.depthFailed;
            depthSource = nullptr;
            e.depthCur = -1;
            e.depthValid[0] = e.depthValid[1] = false;
        }
        ID3D12Resource* depthNow = depthTarget;
        ID3D12Resource* depthBefore = depthTarget && hadDepth ? e.depth[e.depthCur ^ 1] : nullptr;
        const bool haveBefore = e.haveLast;
        // shadow_hold=: this real image's shadow and camera; the made frame between the eye's last
        // image and this one gets the patch over both places of it (render/FgShadowHold.h).
        const fgshadow::Footprint print = fgshadow::Make(image.caster);
        fgshadow::Camera camera;
        std::memcpy(camera.m, image.camera, sizeof(camera.m));
        const bool cameraOk = image.cameraKnown && image.tanH > 0.01f && image.tanV > 0.01f;
        const fgshadow::Footprint before = e.haveLast ? e.lastPrint : fgshadow::Footprint();
        const fgshadow::Camera cameraBefore = e.lastCamera;
        if (print.ok && before.ok) {
            const double moved = fgshadow::Moved(before, print);
            s.n.movedSum += moved;
            if (moved > s.n.movedMost) s.n.movedMost = moved;
            ++s.n.movedCount;
        }
        e.lastPrint = cameraOk ? print : fgshadow::Footprint();
        e.lastCamera = camera;
        e.haveLast = cameraOk;
        uint32_t stale = 0;
        const int k = TakeForCapture(e.ring, s.life.epoch, &stale);  // this epoch's only
        s.n.stale += stale;
        if (stale) e.resetNext = true;
        if (k < 0) {
            noEntry = true;  // the depth copy is still recorded (the next made frame's earlier one)
        } else {
        e.holdOn[k] = false;
        e.bodyOn[k] = false;
        e.depthNew[k] = depthNow;
        e.depthOld[k] = depthBefore;
        // fix/fg-holds-cuts: a cut between the eye's two real images (FgShadowHold.h IsCut).
        const bool cut = cameraOk && haveBefore && fgshadow::IsCut(cameraBefore.m, camera.m);
        if (cut) ++s.n.cuts;
        if (!s.settings.shadowHold) {
            ++s.n.holdOff;
        } else if (cut) {
            ++s.n.holdCut;  // the capsule's two places are not one shadow's
        } else if (image.caster.riding && !s.settings.shadowRide) {
            ++s.n.rideOff;
        } else if (!MayHold(image.caster.riding, depthNow != nullptr)) {
            ++s.n.rideNoDepth;  // fix/fg-riding: the horse and the rider would warp without the depth gate
        } else if (!image.caster.known || !cameraOk) {
            ++s.n.noCaster;
        } else if (!image.caster.sunKnown) {
            ++s.n.noSun;
        } else if (!print.ok) {
            ++s.n.notStanding;
        } else if (s.holdFailed) {
            ++s.n.noPipeline;
        } else {
            fgshadow::DepthGate gate = image.depthGate;
            gate.on = gate.on && depthNow != nullptr;
            e.holdOn[k] = fgshadow::Build(before, cameraBefore, print, camera, image.tanH, image.tanV, 1.0f, &e.hold[k],
                                          gate);
            if (e.holdOn[k] && gate.on) ++s.n.gated;
            if (!e.holdOn[k]) ++s.n.notStanding;
            else if (image.caster.riding) ++s.n.heldRide;
        }
        // body_hold= and far_hold= (render/FgBodyHold.h): what is near and not the ground, and what is
        // far in both images, from the newer image.
        if (!s.settings.bodyHold && !s.settings.farHold) {
            ++s.n.bodyOff;
        } else if (!depthNow && !cut) {
            ++s.n.bodyNoDepth;
        } else if (!cameraOk || !haveBefore) {
            ++s.n.bodyNoCamera;
        } else if (s.bodyFailed) {
            ++s.n.bodyNoPipeline;
        } else {
            fgshadow::DepthGate gate = image.depthGate;
            gate.on = depthNow != nullptr;
            const bool plane = image.caster.known;
            // At a cut the whole made frame is the newer image, turned (no depth needed).
            e.bodyOn[k] = fgbody::Build(cameraBefore, camera, image.tanH, image.tanV, 1.0f, image.caster.riding, plane,
                                        image.caster.root[2], depthBefore != nullptr && !cut, gate, &e.body[k],
                                        s.settings.bodyHold, s.settings.farHold, cut);
            if (e.bodyOn[k] && s.settings.farHold && !cut) ++s.n.farPart;
            if (e.bodyOn[k] && cut) ++s.n.cutWhole;
            if (e.bodyOn[k]) {
                if (image.caster.riding) ++s.n.bodyRide;
                if (!depthBefore) ++s.n.bodyNoEarlier;
                if (!plane) ++s.n.bodyNoPlane;
            } else {
                ++s.n.bodyNoCamera;
            }
        }
        wantHold = e.holdOn[k] || e.bodyOn[k];
        format = s.format;
        colour = e.colour[k];
        ticket = e.ring.ticket[k];
        t_eye = eye;
        t_entry = k;
        t_ticket = ticket;
        t_epoch = s.life.epoch;
        ++s.n.captures[eye];
        first = !e.loggedCapture;
        e.loggedCapture = true;
        }
    }
    // The depth (render/GameDepthCopy.h keeps the game's copy in PIXEL_SHADER_RESOURCE; the eye's own
    // rest there too).
    if (depthSource && depthTarget) {
        D3D12_RESOURCE_BARRIER to[2] = {};
        for (D3D12_RESOURCE_BARRIER& b : to) {
            b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            b.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        }
        to[0].Transition.pResource = depthSource;
        to[0].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
        to[1].Transition.pResource = depthTarget;
        to[1].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
        list->ResourceBarrier(2, to);
        list->CopyResource(depthTarget, depthSource);
        for (D3D12_RESOURCE_BARRIER& b : to) {
            b.Transition.StateBefore = b.Transition.StateAfter;
            b.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        }
        list->ResourceBarrier(2, to);
    }
    if (noEntry) return 0;
    D3D12_RESOURCE_BARRIER before[2] = {};
    UINT n = 0;
    if (*slotState != D3D12_RESOURCE_STATE_COPY_SOURCE) {
        before[n].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        before[n].Transition.pResource = slotTexture;
        before[n].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        before[n].Transition.StateBefore = *slotState;
        before[n].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
        ++n;
    }
    before[n].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    before[n].Transition.pResource = colour;
    before[n].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    before[n].Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
    before[n].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
    ++n;
    list->ResourceBarrier(n, before);
    list->CopyResource(colour, slotTexture);
    D3D12_RESOURCE_BARRIER after{};
    after.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    after.Transition.pResource = colour;
    after.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    after.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
    after.Transition.StateAfter = D3D12_RESOURCE_STATE_COMMON;
    list->ResourceBarrier(1, &after);
    *slotState = D3D12_RESOURCE_STATE_COPY_SOURCE;
    if (first) {
        Log("game fg: the %s eye's first image taken for its generation (ticket %llu), on thread %lu", EyeName(eye),
            static_cast<unsigned long long>(ticket), GetCurrentThreadId());
    }
    // The patch's pipeline, made at its first use (the present's thread only touches it).
    if (wantHold && !EnsureHoldPipeline(s, device, format)) {
        std::lock_guard lock(s.lock);
        s.eye[eye].holdOn[t_entry] = false;
        s.eye[eye].bodyOn[t_entry] = false;
        ++s.n.noPipeline;
    }
    return ticket;
}

void AfterCapture(ID3D12CommandQueue* queue) {
    const int eye = t_eye, k = t_entry;
    const uint64_t ticket = t_ticket;
    const uint32_t epoch = t_epoch;
    t_eye = t_entry = -1;
    t_ticket = 0;
    t_epoch = 0;
    if (eye < 0 || k < 0 || !queue) return;
    State& s = S();
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12Fence* fence = nullptr;
    uint64_t value = 0;
    // shadow_hold=: the patch's own list, recorded here and run right after AMD's.
    bool hold = false;
    bool shadowOn = false, bodyOn = false;
    fgbody::Constants bodyConstants;
    fgshadow::Constants constants;
    ID3D12CommandAllocator* holdAllocator = nullptr;
    ID3D12GraphicsCommandList* holdList = nullptr;
    ID3D12Resource* made = nullptr;
    ID3D12Resource* colour = nullptr;
    D3D12_GPU_DESCRIPTOR_HANDLE realView{};
    D3D12_CPU_DESCRIPTOR_HANDLE target{};
    ID3D12DescriptorHeap* holdSrv = nullptr;
    ID3D12Resource* depthNew = nullptr;
    ID3D12Resource* depthOld = nullptr;
    D3D12_CPU_DESCRIPTOR_HANDLE depthView{};
    ID3D12Device* device = nullptr;
    uint32_t w = 0, h = 0;
    {
        std::lock_guard lock(s.lock);
        Eye& e = s.eye[eye];
        if (!MayRun(e.ring, k, ticket, epoch, s.life) || !e.list[k] || !s.fence) {
            // The contexts ended or changed since the capture took it: its list never runs (it holds
            // AMD's work on a context that may be gone); the headset shows the eye's real images.
            if (e.ring.state[k] == EntryState::Submitted && e.ring.ticket[k] == ticket) e.ring.state[k] = EntryState::Free;
            e.resetNext = true;
            ++s.n.notRun;
            return;
        }
        list = e.list[k];
        fence = s.fence;
        value = ++s.fenceValue;
        e.fence[k] = value;
        ++s.inSubmit;  // the end of the contexts waits for it (Drain)
        const bool ready = s.holdPso && s.holdRoot && s.holdSrv && s.holdRtv && e.holdList[k];
        shadowOn = ready && e.holdOn[k];
        bodyOn = ready && e.bodyOn[k] && s.bodyPso;  // at a cut without a depth: null views
        hold = shadowOn || bodyOn;
        e.holdOn[k] = false;
        e.bodyOn[k] = false;
        if (hold) {
            constants = e.hold[k];
            bodyConstants = e.body[k];
            holdAllocator = e.holdAllocator[k];
            holdList = e.holdList[k];
            made = e.made[k];
            colour = e.colour[k];
            holdSrv = s.holdSrv;
            realView = s.holdSrv->GetGPUDescriptorHandleForHeapStart();
            realView.ptr += static_cast<UINT64>(3 * (eye * kRing + k)) * s.srvSize;
            depthView = s.holdSrv->GetCPUDescriptorHandleForHeapStart();
            depthView.ptr += static_cast<SIZE_T>(3 * (eye * kRing + k) + 1) * s.srvSize;
            depthNew = e.depthNew[k];
            depthOld = e.depthOld[k];
            device = s.device;
            target = s.holdRtv->GetCPUDescriptorHandleForHeapStart();
            target.ptr += static_cast<SIZE_T>(eye * kRing + k) * s.rtvSize;
            w = s.width;
            h = s.height;
        }
    }
    // The entry's earlier lists ran (its fence was done when AMD's was recorded on it: Generate), so
    // its patch allocator may be reset now.
    if (hold && device) {
        // t1, t2: the newer and the earlier image's depths (the eye's own copies, R32, in
        // PIXEL_SHADER_RESOURCE), or null views (the constants then leave them out). The entry's
        // earlier lists ran, so its descriptors may be written now.
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = DXGI_FORMAT_R32_FLOAT;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.Texture2D.MipLevels = 1;
        device->CreateShaderResourceView(depthNew, &view, depthView);
        D3D12_CPU_DESCRIPTOR_HANDLE oldView = depthView;
        oldView.ptr += s.srvSize;
        device->CreateShaderResourceView(depthOld, &view, oldView);
    }
    if (hold && SUCCEEDED(holdAllocator->Reset()) && SUCCEEDED(holdList->Reset(holdAllocator, nullptr))) {
        D3D12_RESOURCE_BARRIER before[2] = {};
        before[0].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        before[0].Transition.pResource = made;
        before[0].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        before[0].Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
        before[0].Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        before[1] = before[0];
        before[1].Transition.pResource = colour;
        before[1].Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        holdList->ResourceBarrier(2, before);
        holdList->OMSetRenderTargets(1, &target, FALSE, nullptr);
        const D3D12_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h), 0.0f, 1.0f};
        const D3D12_RECT scissor{0, 0, static_cast<LONG>(w), static_cast<LONG>(h)};
        holdList->RSSetViewports(1, &viewport);
        holdList->RSSetScissorRects(1, &scissor);
        ID3D12DescriptorHeap* heaps[] = {holdSrv};
        holdList->SetDescriptorHeaps(1, heaps);
        holdList->SetGraphicsRootSignature(s.holdRoot);
        holdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        holdList->SetGraphicsRootDescriptorTable(1, realView);
        if (shadowOn) {
            holdList->SetPipelineState(s.holdPso);
            holdList->SetGraphicsRoot32BitConstants(0, fgshadow::kConstants, constants.v, 0);
            holdList->DrawInstanced(3, 1, 0, 0);
        }
        if (bodyOn) {  // after the shadow's: his body and the horse over the ground
            holdList->SetPipelineState(s.bodyPso);
            holdList->SetGraphicsRoot32BitConstants(0, fgbody::kConstants, bodyConstants.v, 0);
            holdList->DrawInstanced(3, 1, 0, 0);
        }
        D3D12_RESOURCE_BARRIER after[2] = {before[0], before[1]};
        for (D3D12_RESOURCE_BARRIER& b : after) {
            const D3D12_RESOURCE_STATES was = b.Transition.StateBefore;
            b.Transition.StateBefore = b.Transition.StateAfter;
            b.Transition.StateAfter = was;
        }
        holdList->ResourceBarrier(2, after);
        hold = SUCCEEDED(holdList->Close());
    } else {
        hold = false;
    }
    ID3D12CommandList* lists[] = {list, holdList};
    queue->ExecuteCommandLists(hold ? 2u : 1u, lists);
    queue->Signal(fence, value);
    if (hold) {
        std::lock_guard lock(s.lock);
        if (shadowOn) ++s.n.held[eye];
        if (bodyOn) ++s.n.body[eye];
        if (shadowOn && !s.loggedHold) {
            s.loggedHold = true;
            Log("game fg: shadow hold: the first made frame with his shadow's patch (the %s eye)", EyeName(eye));
        }
        if (bodyOn && !s.loggedBody) {
            s.loggedBody = true;
            Log("game fg: body hold: the first made frame with his body's patch (the %s eye)", EyeName(eye));
        }
    }
    std::lock_guard lock(s.lock);
    --s.inSubmit;
}

// --- The headset's thread --------------------------------------------------------------------------

bool Made(int eye, uint64_t ticket, ID3D12DescriptorHeap** heap, D3D12_GPU_DESCRIPTOR_HANDLE* srv) {
    if (eye < 0 || eye > 1 || !ticket) return false;
    State& s = S();
    std::lock_guard lock(s.lock);
    const int k = FindSubmitted(s.eye[eye].ring, ticket);
    if (k < 0 || !s.heap) return false;
    if (heap) *heap = s.heap;
    if (srv) {
        D3D12_GPU_DESCRIPTOR_HANDLE at = s.heap->GetGPUDescriptorHandleForHeapStart();
        at.ptr += static_cast<UINT64>(eye * kRing + k) * s.srvSize;
        *srv = at;
    }
    return true;
}

}  // namespace tsv::gamefg
