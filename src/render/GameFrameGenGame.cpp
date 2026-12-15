#include "render/GameFrameGenGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "game/SyncStereoGame.h"
#include "render/FsrFrameGen.h"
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
    bool gameOn = false;       // the game's last configure asked for frame generation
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
    // The 10 s line (cleared after each).
    uint64_t since = 0;
    struct Counts {
        uint32_t prepares[2] = {0, 0}, unrouted = 0, resets[2] = {0, 0}, frameByMod[2] = {0, 0};
        uint32_t recorded[2] = {0, 0}, unpaired = 0, noImage = 0, busy = 0, failed[2] = {0, 0}, sizeOff = 0;
        uint32_t passedOn = 0, captures[2] = {0, 0}, stale = 0, configures = 0, twinFailed = 0;
        uint32_t idSteps[2] = {0, 0}, idJumps[2] = {0, 0};  // dispatch IDs one up / not (AMD resets on a jump)
        double cpuMs = 0.0, cpuMost = 0.0;
        uint32_t cpuCount = 0;
    } n;
};

State& S() {
    static State* s = new State;  // deliberately leaked: D3D and FFX objects are not ended from DllMain
    return *s;
}

// The capture's entry for this thread, from AtCapture to AfterCapture.
thread_local int t_eye = -1;
thread_local int t_entry = -1;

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
            "(AMD resets: the made frame is a copy of the new image) left %u right %u",
            s.mode == Mode::Route ? "per eye" : "held off", s.gameOn ? "ON" : "off", n.prepares[0], n.prepares[1],
            (n.prepares[0] + n.prepares[1]) / 2.0 / secs, n.unrouted, n.resets[0], n.resets[1], n.frameByMod[0],
            n.frameByMod[1], n.recorded[0], n.recorded[1], n.failed[0], n.failed[1], n.unpaired, n.noImage, n.busy,
            n.sizeOff, n.passedOn, n.captures[0], n.captures[1], n.stale, s.fifo.TakeDropped(),
            n.cpuCount ? n.cpuMs / n.cpuCount : 0.0, n.cpuMost, n.configures, n.idSteps[0], n.idSteps[1],
            n.idJumps[0], n.idJumps[1]);
    }
    s.n = State::Counts{};
    s.since = now;
}

ffx::Context* ContextFor(State& s, int eye) { return eye ? &s.twin : &s.game; }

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
            own.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
            if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &own, D3D12_RESOURCE_STATE_COMMON,
                                                       nullptr, IID_PPV_ARGS(&made)))) {
                colour->Release();
                return false;
            }
            e.colour[k] = colour;
            e.made[k] = made;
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
    {
        std::lock_guard lock(s.lock);
        ReadSwitch(s, true);
        old = s.twin;
        s.twin = nullptr;
        s.game = game;
        const auto* fg = reinterpret_cast<const framegen::CreateDescFrameGen*>(desc);
        s.display = fg->displaySize;
        s.backBufferFormat = fg->backBufferFormat;
        s.router = upscale::EyeRouter{};
        s.fifo.Clear();
        s.routingNow = false;
        for (Eye& e : s.eye) e.resetNext = true;
        make = s.settings.there && g_native && g_perEye;
    }
    if (old && g_destroy) {
        g_destroy(&old, memCb);
        Log("game fg: the game made a new frame-generation context; the right eye's last one ended");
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
    Update(s);
}

void NoteGameDestroy(ffx::Context context, const void* memCb) {
    State& s = S();
    ffx::Context twin = nullptr;
    {
        std::lock_guard lock(s.lock);
        if (!context || context != s.game) return;
        twin = s.twin;
        s.twin = nullptr;
        s.game = nullptr;
        s.fifo.Clear();
        s.routingNow = false;
        Update(s);
    }
    if (twin && g_destroy) {
        // The game ends its context when its GPU work is done; the twin's ran on the same queue.
        const ffx::ReturnCode ended = g_destroy(&twin, memCb);
        Log("game fg: the game ended its frame-generation context; the right eye's ended too (%u)",
            static_cast<unsigned>(ended));
    }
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
        if (on != s.gameOn) {
            Log("game fg: the game's frame generation is %s%s", on ? "ON" : "off",
                on ? ": per eye in VR (the proxy kept in passthrough)" : "");
        }
        s.gameOn = on;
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
    {
        std::lock_guard lock(s.lock);
        if (s.mode != Mode::Route || !context || *context != s.game) return false;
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
        if (r == ffx::kOk) {
            if (e.lastDispatchId) (eyeId == e.lastDispatchId + 1 ? s.n.idSteps : s.n.idJumps)[eye]++;
            e.lastDispatchId = eyeId;
            e.ring.state[k] = EntryState::Recorded;
            e.ring.ticket[k] = ++e.ring.next;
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

Mode CurrentMode() {
    State& s = S();
    std::lock_guard lock(s.lock);
    return s.mode;
}

bool Active() {
    State& s = S();
    std::lock_guard lock(s.lock);
    return s.mode == Mode::Route && s.gameOn && s.lastRecordMs && GetTickCount64() - s.lastRecordMs < 1000;
}

// --- The capture -------------------------------------------------------------------------------

uint64_t AtCapture(ID3D12Device* device, ID3D12GraphicsCommandList* list, ID3D12Resource* slotTexture,
                   D3D12_RESOURCE_STATES* slotState, int eye) {
    t_eye = t_entry = -1;
    if (!device || !list || !slotTexture || !slotState || eye < 0 || eye > 1) return 0;
    State& s = S();
    ID3D12Resource* colour = nullptr;
    uint64_t ticket = 0;
    bool first = false;
    {
        std::lock_guard lock(s.lock);
        if (s.mode != Mode::Route || !s.gameOn) return 0;
        if (!EnsureTextures(s, device, slotTexture->GetDesc())) return 0;
        Eye& e = s.eye[eye];
        uint32_t stale = 0;
        const int k = TakeForCapture(e.ring, &stale);
        s.n.stale += stale;
        if (stale) e.resetNext = true;
        if (k < 0) return 0;
        colour = e.colour[k];
        ticket = e.ring.ticket[k];
        t_eye = eye;
        t_entry = k;
        ++s.n.captures[eye];
        first = !e.loggedCapture;
        e.loggedCapture = true;
    }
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
    return ticket;
}

void AfterCapture(ID3D12CommandQueue* queue) {
    const int eye = t_eye, k = t_entry;
    t_eye = t_entry = -1;
    if (eye < 0 || k < 0 || !queue) return;
    State& s = S();
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12Fence* fence = nullptr;
    uint64_t value = 0;
    {
        std::lock_guard lock(s.lock);
        list = s.eye[eye].list[k];
        fence = s.fence;
        value = ++s.fenceValue;
        s.eye[eye].fence[k] = value;
    }
    if (!list || !fence) return;
    ID3D12CommandList* lists[] = {list};
    queue->ExecuteCommandLists(1, lists);
    queue->Signal(fence, value);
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
