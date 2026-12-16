#include "render/FsrFrameGenGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "render/FgOverlayHold.h"
#include "render/FsrFrameGen.h"
#include "render/GameDepthCopy.h"
#include "render/GameFrameGenGame.h"  // game-fg
#include "render/UpscaleGame.h"

namespace tsv::fsrfg {
namespace {

// --- Both threads ---------------------------------------------------------------------------------

std::wstring g_dir;
std::atomic<bool> g_on{false};
std::atomic<uint32_t> g_upscaleFlags{0};
std::atomic<bool> g_haveFlags{false};
// fix/fsr-framegen-2: the game's upscale context's largest render size (its quality mode) and how
// many times the game made that context (each time, the FG contexts are made again).
std::atomic<uint32_t> g_upscaleMaxW{0}, g_upscaleMaxH{0};
std::atomic<uint32_t> g_upscaleGeneration{0};
ffx::PfnCreateContext g_create = nullptr;
ffx::PfnDestroyContext g_destroy = nullptr;
ffx::PfnConfigure g_configure = nullptr;
ffx::PfnQuery g_query = nullptr;
ffx::PfnDispatch g_dispatch = nullptr;

// One eye's copy of one FSR dispatch's inputs (game thread writes, headset thread reads).
struct Entry {
    uint64_t ticket = 0;
    bool ok = false;
    ID3D12Resource* mv = nullptr;
    D3D12_RESOURCE_STATES mvState = D3D12_RESOURCE_STATE_COPY_DEST;
    uint32_t mvFormat = kFormatUnknown;  // AMD's, as the game described it
    uint32_t mvWidth = 0, mvHeight = 0;
    gamedepth::DepthCopy* depth = nullptr;
    ffx::Dimensions2D renderSize{};
    ffx::FloatCoords2D jitter{};
    ffx::FloatCoords2D mvScale{};
    float frameMs = 0.0f;
    float nearPlane = 0.0f, farPlane = 0.0f, fov = 0.0f, toMetres = 0.0f;
};

struct Ring {
    std::mutex lock;
    uint64_t ticket = 0;
    uint32_t sincePresent = 0;
    Entry e[kRing];
};
Ring g_ring[2];

// The game thread's counts for the 10 s line.
std::atomic<uint32_t> g_copies{0}, g_copyFails{0}, g_presentsOne{0}, g_presentsOther{0};
std::atomic<bool> g_loggedCopy{false}, g_loggedStateless{false};

D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* r, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = r;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = before;
    b.Transition.StateAfter = after;
    return b;
}

constexpr D3D12_RESOURCE_STATES kReadState = static_cast<D3D12_RESOURCE_STATES>(
    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);

bool CopyMotion(ID3D12Device* device, ID3D12GraphicsCommandList* list, Entry& e, const ffx::Resource& mv) {
    auto* source = static_cast<ID3D12Resource*>(mv.resource);
    if (!source) return false;
    const D3D12_RESOURCE_DESC desc = source->GetDesc();
    if (desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || desc.SampleDesc.Count != 1) return false;
    if (e.mv) {
        const D3D12_RESOURCE_DESC have = e.mv->GetDesc();
        if (have.Width != desc.Width || have.Height != desc.Height || have.Format != desc.Format) {
            e.mv = nullptr;  // left alive: the headset's thread may still read it (a size change is rare)
        }
    }
    if (!e.mv) {
        D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT};
        D3D12_RESOURCE_DESC own{};
        own.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        own.Width = desc.Width;
        own.Height = desc.Height;
        own.DepthOrArraySize = 1;
        own.MipLevels = 1;
        own.Format = desc.Format;
        own.SampleDesc = {1, 0};
        if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &own,
                                                   D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                   IID_PPV_ARGS(&e.mv)))) {
            e.mv = nullptr;
            return false;
        }
        e.mvState = D3D12_RESOURCE_STATE_COPY_DEST;
    }
    const auto state = static_cast<D3D12_RESOURCE_STATES>(D3d12State(mv.state));
    D3D12_RESOURCE_BARRIER before[2];
    UINT n = 0;
    if (state != D3D12_RESOURCE_STATE_COPY_SOURCE) before[n++] = Transition(source, state, D3D12_RESOURCE_STATE_COPY_SOURCE);
    if (e.mvState != D3D12_RESOURCE_STATE_COPY_DEST) before[n++] = Transition(e.mv, e.mvState, D3D12_RESOURCE_STATE_COPY_DEST);
    if (n) list->ResourceBarrier(n, before);
    list->CopyResource(e.mv, source);
    D3D12_RESOURCE_BARRIER after[2];
    n = 0;
    if (state != D3D12_RESOURCE_STATE_COPY_SOURCE) after[n++] = Transition(source, D3D12_RESOURCE_STATE_COPY_SOURCE, state);
    after[n++] = Transition(e.mv, D3D12_RESOURCE_STATE_COPY_DEST, kReadState);
    list->ResourceBarrier(n, after);
    e.mvState = kReadState;
    e.mvWidth = static_cast<uint32_t>(desc.Width);
    e.mvHeight = desc.Height;
    e.mvFormat = mv.description.format;
    return true;
}

// --- The headset's thread -------------------------------------------------------------------------

struct EyeFg {
    ffx::Context context = nullptr;
    bool tried = false;
    bool ok = false;
    uint64_t frameId = 0;
    bool reset = true;
    uint64_t lastTicket = 0;
    ID3D12Resource* output = nullptr;
    uint32_t width = 0, height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    cameramath::HeadSample previous, last, middle;
    bool havePrevious = false;
    // fix/fg-pingpong-all (render/FgOverlayHold.h): the earlier image's view (its overlays and
    // camera), and where the made frame is between it and the newer one (0.5, or later when the
    // headset's thread missed a pair: FgOverlayHold.h MadeAt).
    capture::RenderedView before;
    bool haveBefore = false;
    float madeAt = 0.5f;
    bool made = false;  // this pair's made frame was dispatched
    // fix/fsr-framegen-2: what the context was made for (made again when these change).
    ffx::Dimensions2D madeMax{}, madeDisplay{};
    uint32_t madeFlags = 0, madeGeneration = 0;
    float lastFrameMs = 0.0f;  // the last frame time from the game's dispatch that was real
};

struct Xr {
    Settings settings;
    std::string text;
    bool read = false;
    uint64_t lastRead = 0;
    EyeFg eye[2];
    Pacer pacer;
    uint64_t lastSequence = 0;
    bool pending = false;  // a new pair to generate for in Record
    capture::Frame frames[2];
    uint32_t gapLater = 0, gapLost = 0;  // pairs the headset's thread missed: made frame later / not held
    bool showing = false;
    // game-fg: the made frames come from the game's own frame generation per eye
    // (render/GameFrameGenGame.h): already made at each eye's capture; this file paces and shows them.
    bool game = false;
    bool loggedGame = false;
    ID3D12Device* device = nullptr;
    ID3D12DescriptorHeap* heap = nullptr;
    UINT srvSize = 0;
    uint64_t displayPeriodNs = 0;
    RateWatch rate;  // fix/fsr-framegen-2: the runtime's period against the headset's own
    const char* lastWhy = "";
    uint64_t lastWhyTick = 0;
    double qpcPerMs = 0.0;
    // The 10 s line.
    uint64_t since = 0;
    // frames10: every headset frame with the switch there (fix/fsr-framegen-2: it counted only
    // the frames that showed a matched pair, so "19.9 headset frames/s" was half a 36 Hz loop's);
    // usable10: of them, the ones that showed a matched pair.
    uint32_t usable10 = 0;
    uint32_t frames10 = 0, pairs = 0, shownMade = 0, made = 0, failed = 0, noInputs = 0, skippedFast = 0;
    uint32_t shownPairs = 0;  // pairs whose made frame was shown at least once (fix/vr-fg-refresh)
    double addedMsSum = 0.0;
    uint32_t addedCount = 0;
    double cpuMsSum = 0.0, cpuMsMost = 0.0;
    uint32_t cpuCount = 0;
};

Xr& X() {
    static Xr* x = new Xr;  // deliberately leaked: D3D and FFX objects are not ended from DllMain
    return *x;
}

void ReadSwitch(Xr& x, const std::wstring& dir, bool force) {
    const uint64_t now = GetTickCount64();
    if (!force && x.read && now - x.lastRead < 1000) return;
    x.lastRead = now;
    bool on = false;
    const std::string text = switches::SwitchText(dir, kSwitchFile, &on);
    if (x.read && on == x.settings.there && text == x.text) return;
    x.read = true;
    x.text = text;
    x.settings = Parse(on, text);
    g_on.store(on, std::memory_order_release);
    if (!on) {
        Log("fsr framegen: no fsr_framegen.txt: no frames made (EXPERIMENTAL)");
    } else {
        Log("fsr framegen: fsr_framegen.txt is there (EXPERIMENTAL): AMD's frame generation per eye from the "
            "game's own motion vectors and depth, shown between the real pairs in the headset; debug=%d "
            "debug_view=%d only=%d. Needs upscale.txt `fsr per_eye` with native stereo",
            x.settings.debug ? 1 : 0, x.settings.debugView ? 1 : 0, x.settings.only ? 1 : 0);
    }
}

void Why(Xr& x, const char* why) {
    const uint64_t now = GetTickCount64();
    if (std::strcmp(why, x.lastWhy) == 0) return;
    if (x.lastWhyTick && now - x.lastWhyTick < 2000) return;
    x.lastWhy = why;
    x.lastWhyTick = now;
    Log("fsr framegen: %s", why);
}

void Report(Xr& x) {
    const uint64_t now = GetTickCount64();
    if (!x.since) {
        x.since = now;
        return;
    }
    if (now - x.since < 10000) return;
    const double s = static_cast<double>(now - x.since) / 1000.0;
    if (x.frames10) {
        const double period = static_cast<double>(x.displayPeriodNs) / 1.0e6;
        // fix/fsr-framegen-2: the runtime's rate against the headset's, and whether it divided it.
        char rate[200];
        snprintf(rate, sizeof(rate), "the runtime gives %.1f Hz of the headset's %.1f Hz%s", x.rate.Hz(),
                 x.rate.HeadsetHz(),
                 x.rate.Divided() ? " (DIVIDED by the runtime's own spacewarp, e.g. Virtual Desktop's SSW: a "
                                    "pair every frame the mod gets, nothing to put between)"
                                  : "");
        Log("fsr framegen: 10 s (made by %s): %s; %.1f real pairs/s, %.1f made pairs/s, %.1f headset frames/s (%.1f/s of "
            "them a matched pair) of which %.1f/s showed a made frame; added latency avg %.1f ms (the real pair %.2f headset frames later, %.1f ms "
            "a frame); %.2f headset frames a pair; the dispatches' CPU time avg %.2f ms, most %.2f ms; failed "
            "%u, no inputs %u (ticket not found), pairs at the headset's rate (nothing made) %u; game "
            "thread: %u copies (%u failed), presents with one dispatch before %u, with another count %u",
            x.game ? "the game's frame generation per eye (game fg)" : "the mod's own (fsr_framegen.txt)", rate,
            x.pairs / s, x.made / s, x.frames10 / s, x.usable10 / s, x.shownMade / s,
            x.addedCount ? x.addedMsSum / x.addedCount : 0.0,
            x.addedCount && period > 0.0 ? x.addedMsSum / x.addedCount / period : 0.0, period,
            x.pacer.FramesPerPair(), x.cpuCount ? x.cpuMsSum / x.cpuCount : 0.0, x.cpuMsMost, x.failed,
            x.noInputs, x.skippedFast, g_copies.exchange(0), g_copyFails.exchange(0),
            g_presentsOne.exchange(0), g_presentsOther.exchange(0));
        // fix/vr-fg-refresh: what the eye sees change a second, against the loop and the headset.
        // One made frame a real pair (FSR 3.1 frame generation), so at most twice the real pairs,
        // and never more than the loop's rate (the `xr refresh: 10 s:` line says what holds it).
        const double loopRate = x.frames10 / s;
        const double headsetHz = x.rate.HeadsetHz();
        Log("fsr framegen: 10 s: the picture changed %.1f times a second per eye (%.1f real + %.1f made); the loop "
            "ran %.1f/s of the headset's %.1f Hz%s",
            (x.pairs + x.shownPairs) / s, x.pairs / s, x.shownPairs / s, loopRate, headsetHz,
            headsetHz > 0.0 && loopRate < headsetHz * 0.95
                ? ": the LOOP is under the headset's rate, so it caps the picture (see `xr refresh: 10 s:`)"
                : "");
    }
    x.since = now;
    x.usable10 = 0;
    x.frames10 = x.pairs = x.shownMade = x.made = x.failed = x.noInputs = x.skippedFast = x.shownPairs = 0;
    x.addedMsSum = x.cpuMsSum = x.cpuMsMost = 0.0;
    x.addedCount = x.cpuCount = 0;
}

void LogProvider(ffx::Context* context, int eye) {
    if (!g_query) return;
    ffx::QueryGetProviderVersion query{};
    query.header.type = ffx::kQueryGetProviderVersion;
    const ffx::ReturnCode r = g_query(context, &query.header);
    if (r != ffx::kOk || !query.versionName) {
        Log("fsr framegen: the %s eye's frame generation: the provider query failed (%u)", eye ? "right" : "left",
            static_cast<unsigned>(r));
        return;
    }
    char name[64]{};
    strncpy_s(name, query.versionName, _TRUNCATE);
    Log("fsr framegen: the %s eye's frame generation is %s (provider 0x%llX)%s", eye ? "right" : "left", name,
        static_cast<unsigned long long>(query.versionId),
        name[0] == '4' ? ": FSR 4 from the driver" : ": not FSR 4 (FSR 3.1 frame generation, the driver's "
                                                      "switch is off, or the card is not a Radeon RX 9000)");
}

// The frame-generation providers the DLL (and the driver) offer, asked once; the FSR 4 one when
// there is one (FrameGenPolicy.h PickFsr4). 0 when there is none: the DLL's default.
struct Providers {
    bool asked = false;
    uint64_t fsr4 = 0;
    char fsr4Name[64]{};
};
Providers g_providers;

uint64_t Fsr4Provider(ID3D12Device* device) {
    if (g_providers.asked) return g_providers.fsr4;
    g_providers.asked = true;
    if (!g_query) return 0;
    uint64_t count = 0;
    framegen::QueryGetVersions q{};
    q.header.type = framegen::kQueryGetVersions;
    q.createDescType = framegen::kCreateFrameGen;
    q.device = device;
    q.outputCount = &count;
    ffx::ReturnCode r = g_query(nullptr, &q.header);
    if (r != ffx::kOk || count == 0) {
        Log("fsr framegen: the frame-generation providers could not be listed (%u, %llu): the DLL's default",
            static_cast<unsigned>(r), static_cast<unsigned long long>(count));
        return 0;
    }
    constexpr uint64_t kMax = 16;
    uint64_t ids[kMax]{};
    const char* names[kMax]{};
    if (count > kMax) count = kMax;
    q.versionIds = ids;
    q.versionNames = names;
    r = g_query(nullptr, &q.header);
    if (r != ffx::kOk) {
        Log("fsr framegen: the frame-generation providers could not be listed (%u): the DLL's default",
            static_cast<unsigned>(r));
        return 0;
    }
    std::string list;
    for (uint64_t i = 0; i < count; ++i) {
        char one[96];
        snprintf(one, sizeof(one), "%s%s (0x%llX)", i ? ", " : "", names[i] ? names[i] : "?",
                 static_cast<unsigned long long>(ids[i]));
        list += one;
    }
    const int pick = framegen::PickFsr4(names, count);
    if (pick >= 0) {
        g_providers.fsr4 = ids[pick];
        strncpy_s(g_providers.fsr4Name, names[pick], _TRUNCATE);
    }
    Log("fsr framegen: frame-generation providers offered: %s; %s", list.c_str(),
        pick >= 0 ? "the FSR 4 one is asked for" : "no FSR 4 among them (the driver's FSR 4 frame generation is not "
                                                   "offered to this game now): the DLL's default");
    return g_providers.fsr4;
}

bool MakeOutput(Xr& x, EyeFg& f, int eye, ID3D12Resource* colour) {
    const D3D12_RESOURCE_DESC desc = colour->GetDesc();
    DXGI_FORMAT format = desc.Format;
    if (format == DXGI_FORMAT_R8G8B8A8_TYPELESS) format = DXGI_FORMAT_R8G8B8A8_UNORM;
    if (format == DXGI_FORMAT_B8G8R8A8_TYPELESS) format = DXGI_FORMAT_B8G8R8A8_UNORM;
    if (f.output && f.width == desc.Width && f.height == desc.Height && f.format == format) return true;
    if (!x.heap) {
        D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
        heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        heapDesc.NumDescriptors = 2;
        heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if (FAILED(x.device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&x.heap)))) return false;
        x.srvSize = x.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    }
    D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC own{};
    own.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    own.Width = desc.Width;
    own.Height = desc.Height;
    own.DepthOrArraySize = 1;
    own.MipLevels = 1;
    own.Format = format;
    own.SampleDesc = {1, 0};
    own.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    ID3D12Resource* output = nullptr;
    if (FAILED(x.device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &own,
                                                 D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr,
                                                 IID_PPV_ARGS(&output)))) {
        return false;
    }
    f.output = output;  // the old one (a size change) is left alive: the GPU may still read it
    f.width = static_cast<uint32_t>(desc.Width);
    f.height = desc.Height;
    f.format = format;
    D3D12_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = format;
    view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    view.Texture2D.MipLevels = 1;
    D3D12_CPU_DESCRIPTOR_HANDLE at = x.heap->GetCPUDescriptorHandleForHeapStart();
    at.ptr += static_cast<SIZE_T>(eye) * x.srvSize;
    x.device->CreateShaderResourceView(output, &view, at);
    return true;
}

bool MakeContext(Xr& x, EyeFg& f, int eye, const Entry& e, ID3D12Resource* colour) {
    const D3D12_RESOURCE_DESC desc = colour->GetDesc();
    // fix/fsr-framegen-2: made again for a larger render size (the game's quality changed), another
    // display size, other flags, or a new upscale context of the game's. The old context is left
    // alive (the GPU may still run its work; a quality change is rare), as the old textures are.
    const ffx::Dimensions2D display{static_cast<uint32_t>(desc.Width), desc.Height};
    const uint32_t flags = FgFlagsFromUpscale(g_upscaleFlags.load(std::memory_order_relaxed));
    const uint32_t generation = g_upscaleGeneration.load(std::memory_order_relaxed);
    const ffx::Dimensions2D gameMax{g_upscaleMaxW.load(std::memory_order_relaxed),
                                    g_upscaleMaxH.load(std::memory_order_relaxed)};
    if (f.tried && f.ok &&
        (NeedNewContext(f.madeMax, f.madeDisplay, f.madeFlags, e.renderSize, display, flags) ||
         generation != f.madeGeneration)) {
        Log("fsr framegen: the %s eye's frame-generation context is made again: render %ux%u (made for up to "
            "%ux%u), display %ux%u (made for %ux%u), flags 0x%X (0x%X), the game's upscale context %u (%u)",
            eye ? "right" : "left", e.renderSize.width, e.renderSize.height, f.madeMax.width, f.madeMax.height,
            display.width, display.height, f.madeDisplay.width, f.madeDisplay.height, flags, f.madeFlags,
            generation, f.madeGeneration);
        f.tried = false;
        f.ok = false;
        f.context = nullptr;
        f.reset = true;
    }
    if (f.tried) return f.ok;
    f.tried = true;
    CreateBackendDx12 backend{};
    backend.header.type = kCreateBackendDx12;
    backend.device = x.device;
    framegen::CreateDescFrameGen create{};
    create.header.type = framegen::kCreateFrameGen;
    create.header.next = &backend.header;
    create.flags = flags;
    create.displaySize = display;
    // The motion vectors and depth at the render size, the image at the display size (FSR upscaling,
    // as 1792x1920 -> 2688x2880 at Quality): the largest render size of the game's quality mode.
    create.maxRenderSize = MaxRender(gameMax, e.renderSize);
    f.madeMax = create.maxRenderSize;
    f.madeDisplay = display;
    f.madeFlags = flags;
    f.madeGeneration = generation;
    create.backBufferFormat = SurfaceFromDxgi(static_cast<uint32_t>(desc.Format));
    // FSR 4 when the driver offers it (fix/game-fg-holdoff): chained in front of the backend.
    framegen::OverrideVersion version{};
    const uint64_t fsr4 = Fsr4Provider(x.device);
    if (fsr4) {
        version.header.type = framegen::kDescOverrideVersion;
        version.header.next = &backend.header;
        version.versionId = fsr4;
        create.header.next = &version.header;
    }
    ffx::ReturnCode made = g_create ? g_create(&f.context, &create.header, nullptr) : 1u;
    if (fsr4 && (made != ffx::kOk || !f.context)) {
        Log("fsr framegen: the %s eye's FSR 4 frame generation (%s) was not made (%u): the DLL's default instead",
            eye ? "right" : "left", g_providers.fsr4Name, static_cast<unsigned>(made));
        f.context = nullptr;
        create.header.next = &backend.header;
        made = g_create(&f.context, &create.header, nullptr);
    }
    f.ok = made == ffx::kOk && f.context;
    Log("fsr framegen: the %s eye's frame-generation context %s (%u): display %ux%u, render up to %ux%u, "
        "format %u, flags 0x%X%s, on thread %lu",
        eye ? "right" : "left", f.ok ? "made" : "was NOT made", static_cast<unsigned>(made),
        create.displaySize.width, create.displaySize.height, create.maxRenderSize.width,
        create.maxRenderSize.height, create.backBufferFormat, create.flags,
        g_haveFlags.load() ? " (from the game's upscale context)" : " (the game's upscale flags not seen)",
        GetCurrentThreadId());
    if (f.ok) LogProvider(&f.context, eye);
    return f.ok;
}

// One eye's prepare and frame-generation dispatches. False when something did not go through.
bool Generate(Xr& x, int eye, ID3D12GraphicsCommandList* list) {
    EyeFg& f = x.eye[eye];
    const capture::Frame& frame = x.frames[eye];
    ID3D12Resource* colour = capture::SlotTexture(frame.slot);
    if (!colour) return false;
    Entry e;
    ID3D12Resource* depth = nullptr;
    {
        Ring& ring = g_ring[eye];
        std::lock_guard lock(ring.lock);
        const Entry& at = ring.e[frame.fgTicket % kRing];
        if (frame.fgTicket == 0 || at.ticket != frame.fgTicket || !at.ok) {
            ++x.noInputs;
            return false;
        }
        e.ticket = at.ticket;
        e.mv = at.mv;
        e.mvFormat = at.mvFormat;
        e.mvWidth = at.mvWidth;
        e.mvHeight = at.mvHeight;
        e.renderSize = at.renderSize;
        e.jitter = at.jitter;
        e.mvScale = at.mvScale;
        e.frameMs = at.frameMs;
        e.nearPlane = at.nearPlane;
        e.farPlane = at.farPlane;
        e.fov = at.fov;
        e.toMetres = at.toMetres;
        depth = at.depth ? at.depth->Texture() : nullptr;
    }
    if (!depth || !e.mv) {
        ++x.noInputs;
        return false;
    }
    if (!MakeContext(x, f, eye, e, colour) || !MakeOutput(x, f, eye, colour)) return false;
    // fix/fsr-framegen-2: a dispatch's frame time under 1 ms (the right eye's first, 0.1 ms) is not a
    // frame's: the eye's last real one, else the other eye's.
    if (e.frameMs >= 1.0f) {
        f.lastFrameMs = e.frameMs;
    } else {
        e.frameMs = f.lastFrameMs >= 1.0f ? f.lastFrameMs : x.eye[eye ^ 1].lastFrameMs;
    }
    if (f.lastTicket == 0 || e.ticket != f.lastTicket + 1) f.reset = true;
    f.lastTicket = e.ticket;
    ++f.frameId;
    const uint32_t flags = kFlagNoSwapchainNotify | (x.settings.debug ? kFlagDebugTearLines | kFlagDebugResetIndicators : 0u) |
                           (x.settings.debugView ? kFlagDebugView : 0u);

    framegen::ConfigureDescFrameGen config{};
    config.header.type = framegen::kConfigureFrameGen;
    config.frameGenerationEnabled = 1;
    config.flags = flags;
    config.frameID = f.frameId;
    const ffx::ReturnCode configured = g_configure(&f.context, &config.header);

    DispatchDescFrameGenerationPrepare prepare{};
    prepare.header.type = framegen::kDispatchFrameGenPrepare;
    PrepareCameraInfo camera{};
    if (frame.view.cameraKnown) {
        camera = CameraInfo(frame.view.camera);
        prepare.header.next = &camera.header;
    }
    prepare.frameID = f.frameId;
    prepare.flags = flags;
    prepare.commandList = list;
    prepare.renderSize = e.renderSize;
    prepare.jitterOffset = e.jitter;
    prepare.motionVectorScale = e.mvScale;
    prepare.frameTimeDelta = e.frameMs;
    prepare.cameraNear = e.nearPlane;
    prepare.cameraFar = e.farPlane;
    prepare.cameraFovAngleVertical = e.fov;
    prepare.viewSpaceToMetersFactor = e.toMetres;
    {
        // The mod's copy of the depth plane (R32_TYPELESS, read as R32_FLOAT), as GameDepthCopy leaves it.
        const D3D12_RESOURCE_DESC dd = depth->GetDesc();
        prepare.depth = Texture(depth, static_cast<uint32_t>(dd.Width), dd.Height, kFormatR32Float, kUsageReadOnly,
                                kStatePixelRead);
    }
    prepare.motionVectors = Texture(e.mv, e.mvWidth, e.mvHeight, e.mvFormat, kUsageReadOnly, kStatePixelComputeRead);
    const ffx::ReturnCode prepared = g_dispatch(&f.context, &prepare.header);

    const D3D12_RESOURCE_DESC cd = colour->GetDesc();
    DispatchDescFrameGeneration generate{};
    generate.header.type = framegen::kDispatchFrameGen;
    generate.commandList = list;
    generate.presentColor = Texture(colour, static_cast<uint32_t>(cd.Width), cd.Height,
                                    SurfaceFromDxgi(static_cast<uint32_t>(cd.Format)), kUsageReadOnly, kStatePixelRead);
    generate.outputs[0] = Texture(f.output, f.width, f.height, SurfaceFromDxgi(static_cast<uint32_t>(f.format)),
                                  kUsageUav, kStatePixelRead);
    generate.numGeneratedFrames = 1;
    generate.reset = f.reset;
    generate.backbufferTransferFunction = 0;  // sRGB
    generate.minMaxLuminance[0] = 0.0f;
    generate.minMaxLuminance[1] = 1.0f;
    generate.frameID = f.frameId;
    const ffx::ReturnCode generated = g_dispatch(&f.context, &generate.header);
    const bool ok = configured == ffx::kOk && prepared == ffx::kOk && generated == ffx::kOk;
    static bool loggedFirst[2] = {false, false};
    if (!loggedFirst[eye] || !ok) {
        static uint32_t failLogs = 0;
        if (!loggedFirst[eye] || failLogs++ < 10) {
            Log("fsr framegen: the %s eye's %s made frame: configure %u, prepare %u, generate %u (render %ux%u "
                "-> display %ux%u (%s), mv %ux%u format %u scale (%.0f, %.0f), jitter (%.3f, %.3f), near %.2f far %.0f fov %.3f, "
                "metres %.4f, frame %.1f ms, camera %s, reset %d)",
                eye ? "right" : "left", loggedFirst[eye] ? "a" : "first", static_cast<unsigned>(configured),
                static_cast<unsigned>(prepared), static_cast<unsigned>(generated), e.renderSize.width,
                e.renderSize.height, static_cast<unsigned>(cd.Width), cd.Height,
                e.renderSize.width < cd.Width ? "FSR upscaling: depth and motion vectors at the render size"
                                              : "native AA",
                e.mvWidth, e.mvHeight, e.mvFormat, e.mvScale.x, e.mvScale.y, e.jitter.x,
                e.jitter.y, e.nearPlane, e.farPlane, e.fov, e.toMetres, e.frameMs,
                frame.view.cameraKnown ? "given" : "not known", f.reset ? 1 : 0);
        }
        loggedFirst[eye] = true;
    }
    f.reset = !ok;
    return ok;
}

}  // namespace

// --- The game's thread ------------------------------------------------------------------------------

void Install(const std::wstring& dir) {
    g_dir = dir;
    ReadSwitch(X(), dir, true);
}

void SetFfx(ffx::PfnCreateContext create, ffx::PfnDestroyContext destroy, ffx::PfnConfigure configure,
            ffx::PfnQuery query, ffx::PfnDispatch dispatch) {
    g_create = create;
    g_destroy = destroy;
    g_configure = configure;
    g_query = query;
    g_dispatch = dispatch;
}

void NoteUpscaleCreate(uint32_t flags, ffx::Dimensions2D maxRenderSize) {
    g_upscaleMaxW.store(maxRenderSize.width, std::memory_order_relaxed);
    g_upscaleMaxH.store(maxRenderSize.height, std::memory_order_relaxed);
    g_upscaleGeneration.fetch_add(1, std::memory_order_relaxed);
    g_upscaleFlags.store(flags, std::memory_order_relaxed);
    g_haveFlags.store(true, std::memory_order_relaxed);
}

void NoteUpscaleDispatch(int eye, const ffx::DispatchDescUpscale& up) {
    if (!g_on.load(std::memory_order_acquire) || eye < 0 || eye > 1 || !up.commandList) return;
    if (up.motionVectors.state == 0 || up.depth.state == 0) {
        if (!g_loggedStateless.exchange(true)) {
            Log("fsr framegen: the game's dispatch gives no state for its depth or motion vectors: not copied");
        }
        return;
    }
    auto* list = static_cast<ID3D12GraphicsCommandList*>(up.commandList);
    ID3D12Device* device = nullptr;
    if (FAILED(list->GetDevice(IID_PPV_ARGS(&device))) || !device) return;
    Ring& ring = g_ring[eye];
    std::lock_guard lock(ring.lock);
    const uint64_t ticket = ++ring.ticket;
    ++ring.sincePresent;
    Entry& e = ring.e[ticket % kRing];
    e.ticket = ticket;
    if (!e.depth) e.depth = new gamedepth::DepthCopy;  // kept for the run (the GPU reads it later)
    const bool mv = CopyMotion(device, list, e, up.motionVectors);
    const bool depth = e.depth->Record(device, list, static_cast<ID3D12Resource*>(up.depth.resource),
                                       static_cast<D3D12_RESOURCE_STATES>(D3d12State(up.depth.state)));
    device->Release();
    e.ok = mv && depth;
    e.renderSize = up.renderSize;
    e.jitter = up.jitterOffset;
    e.mvScale = up.motionVectorScale;
    e.frameMs = up.frameTimeDelta;
    e.nearPlane = up.cameraNear;
    e.farPlane = up.cameraFar;
    e.fov = up.cameraFovAngleVertical;
    e.toMetres = up.viewSpaceToMetersFactor;
    (e.ok ? g_copies : g_copyFails).fetch_add(1, std::memory_order_relaxed);
    if (!g_loggedCopy.exchange(true)) {
        Log("fsr framegen: the first copy of the %s eye's inputs %s (motion vectors %s, depth %s; render %ux%u, "
            "motion vectors state 0x%X, depth state 0x%X), on thread %lu",
            eye ? "right" : "left", e.ok ? "recorded" : "FAILED", mv ? "copied" : "not copied",
            depth ? "copied" : "not copied", up.renderSize.width, up.renderSize.height, up.motionVectors.state,
            up.depth.state, GetCurrentThreadId());
    }
}

uint64_t TicketAtPresent(int eye) {
    if (!g_on.load(std::memory_order_acquire) || eye < 0 || eye > 1) return 0;
    Ring& ring = g_ring[eye];
    std::lock_guard lock(ring.lock);
    if (ring.ticket) (ring.sincePresent == 1 ? g_presentsOne : g_presentsOther).fetch_add(1, std::memory_order_relaxed);
    ring.sincePresent = 0;
    return ring.ticket;
}

// --- The headset's thread --------------------------------------------------------------------------

// Far flicker (2026-12-15): the game's made pairs per eye, shown or held back by real_only=.
namespace {
std::atomic<uint64_t> g_madeShownPairs[2] = {};
std::atomic<uint64_t> g_madeHidden[2] = {};
}  // namespace

void TakeMadeCounts(uint64_t shown[2], uint64_t hidden[2]) {
    for (int eye = 0; eye < 2; ++eye) {
        shown[eye] = g_madeShownPairs[eye].exchange(0, std::memory_order_relaxed);
        hidden[eye] = g_madeHidden[eye].exchange(0, std::memory_order_relaxed);
    }
}

void Frame(ID3D12Device* device, const std::wstring& dir, GateIn gate, const capture::Frame frames[2],
           uint64_t displayPeriodNs) {
    Xr& x = X();
    x.showing = false;
    x.pending = false;
    ReadSwitch(x, dir, false);
    // game-fg: the game's own frame generation per eye is THE frame generation when it runs; the
    // mod's own (fsr_framegen.txt) waits meanwhile.
    const bool game = gamefg::Active();
    if (game != x.game) {
        x.game = game;
        x.pacer.Reset();
        for (EyeFg& f : x.eye) f.havePrevious = false;
        Log("fsr framegen: the made frames now come from %s", game ? "the game's own frame generation per eye (game fg)"
                                                                    : "the mod's own path (fsr_framegen.txt), or none");
    }
    Report(x);
    if (!x.settings.there && !x.game) {
        x.pacer.Reset();
        return;
    }
    x.device = device;
    x.displayPeriodNs = displayPeriodNs;
    x.rate.Note(displayPeriodNs);
    ++x.frames10;
    // fix/fsr-framegen-2: one decision with its own reason (render/FsrFrameGen.h Decide).
    gate.perEye = upscale::Game().perEye;
    gate.ffx = g_dispatch != nullptr;
    const Gate decided = Decide(gate);
    if (decided != Gate::Use) {
        x.pacer.Reset();
        for (EyeFg& f : x.eye) {
            f.reset = true;
            f.havePrevious = false;
        }
        Why(x, GateWhy(decided));
        return;
    }
    ++x.usable10;
    const bool newPair = frames[1].sequence != x.lastSequence;
    if (newPair) {
        x.lastSequence = frames[1].sequence;
        ++x.pairs;
        for (int eye = 0; eye < 2; ++eye) {
            EyeFg& f = x.eye[eye];
            f.previous = f.last;
            f.last = frames[eye].view.head;
            // game-fg: the made frame is AMD's halfway between the eye's last two images; when the
            // headset's thread missed a pair, the one it has is further back (FgOverlayHold.h MadeAt).
            f.haveBefore = f.havePrevious;
            if (f.havePrevious) f.before = x.frames[eye].view;
            const float at = f.havePrevious && x.game ? fgoverlay::MadeAt(f.before.pair, frames[eye].view.pair) : 0.5f;
            if (f.havePrevious && x.game) {
                if (at < 0.0f) ++x.gapLost;
                else if (at > 0.5f) ++x.gapLater;
            }
            f.haveBefore = f.haveBefore && at >= 0.0f;
            f.madeAt = at >= 0.0f ? at : 0.5f;
            f.middle = f.havePrevious ? Toward(f.previous, f.last, f.madeAt) : f.last;
            f.havePrevious = true;
            f.made = false;
            x.frames[eye] = frames[eye];
        }
    }
    // Made when the pair is new, both eyes have an earlier image, and the pairs come slower
    // than the headset (Pacer::Worth); the dispatches are recorded in Record, this frame.
    const bool worth = x.pacer.Worth() || x.pacer.FramesPerPair() <= 0.0;
    if (newPair && !worth) ++x.skippedFast;
    if (!worth) {
        // fix/fsr-framegen-2: the reason the 12:00-12:07 run made nothing while pairs ran.
        Why(x, x.rate.Divided()
                   ? "nothing made now: the runtime gives the mod only part of the headset's frames (its own "
                     "spacewarp, e.g. Virtual Desktop's Synchronous Spacewarp), so a pair comes every frame the "
                     "mod gets; with SSW off in Virtual Desktop the frames between pairs are made by FSR"
                   : "nothing made now: the pairs come every headset frame");
    }
    x.pending = newPair && worth && x.eye[0].havePrevious && x.eye[1].havePrevious;
    if (x.game) {
        // game-fg: both eyes' made frames were made at their captures (the slots' fence covers them).
        bool both = false;
        if (x.pending) {
            both = gamefg::Made(0, frames[0].fgGame, nullptr, nullptr) && gamefg::Made(1, frames[1].fgGame, nullptr, nullptr);
            for (EyeFg& f : x.eye) f.made = both;
            // Far flicker A/B (game_fg.txt real_only=): made, but this eye shows its real image.
            const int realOnly = gamefg::RealOnly();
            for (int eye = 0; eye < 2 && both; ++eye) {
                if (!gamefg::ShowMade(realOnly, eye)) {
                    x.eye[eye].made = false;
                    g_madeHidden[eye].fetch_add(1, std::memory_order_relaxed);
                } else {
                    g_madeShownPairs[eye].fetch_add(1, std::memory_order_relaxed);
                }
            }
            if (both) {
                ++x.made;
            } else {
                ++x.noInputs;
            }
            if (both && !x.loggedGame) {
                x.loggedGame = true;
                Log("fsr framegen: the first made pair from the game's frame generation shown (tickets %llu/%llu)",
                    static_cast<unsigned long long>(frames[0].fgGame), static_cast<unsigned long long>(frames[1].fgGame));
            }
        }
        x.pending = both;
        x.showing = x.pacer.Frame(newPair, both, false);
        if (newPair && x.showing) ++x.shownPairs;
        if (newPair && both) {
            x.addedMsSum += static_cast<double>(x.pacer.LastMade()) * static_cast<double>(displayPeriodNs) / 1.0e6;
            ++x.addedCount;
        }
        x.pending = false;  // nothing to record on the headset's list
        if (x.showing) ++x.shownMade;
        if (worth) Why(x, GateWhy(Gate::Use));
        return;
    }
    x.showing = x.pacer.Frame(newPair, x.pending, x.settings.only);
    if (newPair && x.showing) ++x.shownPairs;
    if (newPair && x.pending) {
        const double added = static_cast<double>(x.pacer.LastMade()) * static_cast<double>(displayPeriodNs) / 1.0e6;
        x.addedMsSum += added;
        ++x.addedCount;
    }
    if (x.showing) ++x.shownMade;
    if (worth) Why(x, GateWhy(Gate::Use));
}

void Record(ID3D12GraphicsCommandList* list) {
    Xr& x = X();
    if (!x.pending || !list) return;
    x.pending = false;
    if (x.qpcPerMs <= 0.0) {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        x.qpcPerMs = static_cast<double>(f.QuadPart) / 1000.0;
    }
    LARGE_INTEGER a{}, b{};
    QueryPerformanceCounter(&a);
    bool ok = true;
    for (int eye = 0; eye < 2; ++eye) {
        x.eye[eye].made = Generate(x, eye, list);
        ok = ok && x.eye[eye].made;
    }
    QueryPerformanceCounter(&b);
    const double ms = static_cast<double>(b.QuadPart - a.QuadPart) / x.qpcPerMs;
    x.cpuMsSum += ms;
    if (ms > x.cpuMsMost) x.cpuMsMost = ms;
    ++x.cpuCount;
    if (ok) {
        ++x.made;
    } else {
        ++x.failed;
        x.pacer.Cancel();
        x.showing = false;
    }
}

bool Shown(int eye, ID3D12DescriptorHeap** heap, D3D12_GPU_DESCRIPTOR_HANDLE* srv) {
    Xr& x = X();
    if (!x.showing || eye < 0 || eye > 1 || !x.eye[eye].made) return false;
    if (x.game) return gamefg::Made(eye, x.frames[eye].fgGame, heap, srv);  // game-fg
    if (!x.heap) return false;
    *heap = x.heap;
    D3D12_GPU_DESCRIPTOR_HANDLE at = x.heap->GetGPUDescriptorHandleForHeapStart();
    at.ptr += static_cast<UINT64>(eye) * x.srvSize;
    *srv = at;
    return true;
}

bool ShowingMade(int eye) {
    Xr& x = X();
    return x.showing && eye >= 0 && eye <= 1 && x.eye[eye].made;
}

const capture::RenderedView* MadeBefore(int eye, float* t) {
    Xr& x = X();
    if (!ShowingMade(eye) || !x.eye[eye].haveBefore) return nullptr;
    if (t) *t = x.eye[eye].madeAt;
    return &x.eye[eye].before;
}

void TakeGapCounts(uint32_t* later, uint32_t* lost) {
    Xr& x = X();
    *later = x.gapLater;
    *lost = x.gapLost;
    x.gapLater = x.gapLost = 0;
}

cameramath::HeadSample ShownHead(int eye, const cameramath::HeadSample& image) {
    Xr& x = X();
    // Asked before Record on a new pair's frame: `pending` stands for the dispatches to come.
    if (!x.showing || eye < 0 || eye > 1 || !(x.pending || x.eye[eye].made)) return image;
    return x.eye[eye].middle;
}

}  // namespace tsv::fsrfg
