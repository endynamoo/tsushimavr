#pragma once

// The game's frame generation in VR (docs/UPSCALE.md "Frame generation in VR",
// captures/FRAMEGEN-RESEARCH.md stage 1). The rules, without Windows code, so
// upscale_selftest can check them; render/UpscaleGame.cpp applies them in its FidelityFX watch.
//
// FSR 3.1 frame generation puts a proxy in front of the game's swapchain; the proxy presents a
// made-up frame between each two of the game's, from AMD's own thread. The mod counts every
// present as one game frame and pairs the eyes by that count (AER), so a made-up frame, which is
// half a left eye and half a right eye, breaks the eyes, the HUD and the frame-rate cap. AMD's
// documented way out: the frame-generation configure call with frameGenerationEnabled = false
// leaves the proxy in pass-through (one present per game frame, the swapchain kept). In VR the
// mod sends the game's own call on with that one field false, in a copy; anything that does not
// read as AMD's layout goes on untouched, with the reason logged.
//
// Layouts from AMD's FidelityFX SDK 1.1.x headers (ffx_framegeneration.h, dx12/ffx_api_dx12.h;
// MIT, see render/FfxApi.h for the notice). Only the layouts; the game's own DLL does the work.

#include <cstddef>
#include <cstdint>

#include "render/FfxApi.h"

namespace tsv::framegen {

inline constexpr uint64_t kEffectFrameGen = 0x00020000u;            // FFX_API_EFFECT_ID_FRAMEGENERATION
inline constexpr uint64_t kCreateFrameGen = 0x00020001u;            // ..._CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION
inline constexpr uint64_t kConfigureFrameGen = 0x00020002u;         // ..._CONFIGURE_DESC_TYPE_FRAMEGENERATION
inline constexpr uint64_t kDispatchFrameGen = 0x00020003u;          // ..._DISPATCH_DESC_TYPE_FRAMEGENERATION
inline constexpr uint64_t kDispatchFrameGenPrepare = 0x00020004u;   // ..._DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE
inline constexpr uint64_t kConfigureFrameGenKeyValue = 0x00020006u; // ..._CONFIGURE_DESC_TYPE_FRAMEGENERATION_KEYVALUE
inline constexpr uint64_t kCreateFrameGenHudless = 0x00020009u;     // ..._CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION_HUDLESS
inline constexpr uint64_t kEffectSwapchain = 0x00030000u;           // FFX_API_EFFECT_ID_FRAMEGENERATIONSWAPCHAIN_DX12
inline constexpr uint64_t kSwapchainWrap = 0x00030001u;             // ..._FRAMEGENERATIONSWAPCHAIN_WRAP_DX12
inline constexpr uint64_t kSwapchainNew = 0x00030005u;              // ..._FRAMEGENERATIONSWAPCHAIN_NEW_DX12
inline constexpr uint64_t kSwapchainForHwnd = 0x00030006u;          // ..._FRAMEGENERATIONSWAPCHAIN_FOR_HWND_DX12

struct Rect2D {
    int32_t left;
    int32_t top;
    int32_t width;
    int32_t height;
};

// ffxCreateContextDescFrameGeneration.
struct CreateDescFrameGen {
    ffx::Header header;
    uint32_t flags;
    ffx::Dimensions2D displaySize;
    ffx::Dimensions2D maxRenderSize;
    uint32_t backBufferFormat;
};

// ffxConfigureDescFrameGeneration. The SDK's bools are read here as bytes, so a byte that is
// not 0 or 1 (another layout) is seen, not undefined.
struct ConfigureDescFrameGen {
    ffx::Header header;
    void* swapChain;
    void* presentCallback;
    void* presentCallbackUserContext;
    void* frameGenerationCallback;
    void* frameGenerationCallbackUserContext;
    uint8_t frameGenerationEnabled;
    uint8_t allowAsyncWorkloads;
    ffx::Resource hudLessColor;
    uint32_t flags;
    uint8_t onlyPresentGenerated;
    Rect2D generationRect;
    uint64_t frameID;
};

// The layouts as the 64-bit SDK has them (x64 MSVC packing).
static_assert(sizeof(CreateDescFrameGen) == 40);
static_assert(offsetof(ConfigureDescFrameGen, swapChain) == 16);
static_assert(offsetof(ConfigureDescFrameGen, frameGenerationEnabled) == 56);
static_assert(offsetof(ConfigureDescFrameGen, allowAsyncWorkloads) == 57);
static_assert(offsetof(ConfigureDescFrameGen, hudLessColor) == 64);
static_assert(offsetof(ConfigureDescFrameGen, flags) == 112);
static_assert(offsetof(ConfigureDescFrameGen, onlyPresentGenerated) == 116);
static_assert(offsetof(ConfigureDescFrameGen, generationRect) == 120);
static_assert(offsetof(ConfigureDescFrameGen, frameID) == 136);
static_assert(sizeof(ConfigureDescFrameGen) == 144);

// A FidelityFX create description's name, for the log; null when it is not frame generation's.
inline const char* CreateName(uint64_t type) {
    switch (type) {
        case kCreateFrameGen: return "frame generation";
        case kCreateFrameGenHudless: return "frame generation (HUD-less)";
        case kSwapchainWrap: return "frame-generation swapchain (wrapping the game's)";
        case kSwapchainNew: return "frame-generation swapchain (new)";
        case kSwapchainForHwnd: return "frame-generation swapchain (for the window)";
        default: return nullptr;
    }
}

enum class Verdict {
    NotFrameGen,  // another call: untouched
    Flat,         // not in VR: the game's frame generation works as it is
    AlreadyOff,   // the game asked for it off: sent on as it is
    HoldOff,      // the game asked for it on in VR: sent on in a copy with it false
    Unknown,      // does not read as AMD's layout: in VR NOT sent on (the reason is in `why`)
};

struct Decision {
    Verdict verdict = Verdict::NotFrameGen;
    const char* why = "";
    // HoldOff / AlreadyOff with a generation rectangle that is neither empty nor a picture's
    // (fix/game-fg-holdoff: the game's calls after its first carry one, 2026-12-14 log). The
    // rectangle is not part of the layout check: the type is AMD's fixed ABI (a new field would
    // be a new chained type, not a changed struct), and the copy sends the rectangle empty.
    bool oddRect = false;
};

inline bool RectEmpty(const Rect2D& r) { return r.left == 0 && r.top == 0 && r.width == 0 && r.height == 0; }
inline bool RectPicture(const Rect2D& r) {
    return r.left >= 0 && r.top >= 0 && r.width > 0 && r.height > 0 && r.width <= 16384 && r.height <= 16384 &&
           r.left <= 16384 && r.top <= 16384;
}

// One configure call. `vr`: the mod runs in VR (not flat_mode.txt). The checks that the call
// is AMD's frame-generation configure as the header has it: the type, the three bools only
// 0 or 1, a swapchain, the flags in the low byte (AMD's few debug and reset flags). The
// generation rectangle is only noted (oddRect): the game fills it with something that is not
// a picture's after its first call, and frame generation off does not read it.
//
// Unknown in VR: the caller does NOT send the call on (render/UpscaleGame.cpp). AMD's proxy
// starts in passthrough and keeps the last configure it got (a held-off one, or none), so a call
// that cannot be read can never turn frame generation on in VR. Flat play is never touched.
inline Decision Decide(bool vr, const ffx::Header* header, const ConfigureDescFrameGen* d) {
    if (!header || header->type != kConfigureFrameGen) return {Verdict::NotFrameGen, ""};
    if (!vr) return {Verdict::Flat, ""};
    if (!d) return {Verdict::Unknown, "no description"};
    if (d->frameGenerationEnabled > 1 || d->allowAsyncWorkloads > 1 || d->onlyPresentGenerated > 1) {
        return {Verdict::Unknown, "a yes/no field is not 0 or 1 (another SDK layout?)"};
    }
    if (!d->swapChain) return {Verdict::Unknown, "no swapchain in it"};
    if (d->flags > 0xFFu) return {Verdict::Unknown, "unknown flags (another SDK layout?)"};
    const bool oddRect = !RectEmpty(d->generationRect) && !RectPicture(d->generationRect);
    if (!d->frameGenerationEnabled) return {Verdict::AlreadyOff, "", oddRect};
    return {Verdict::HoldOff, "", oddRect};
}

// The copy that goes on in place of the game's: the same, with frame generation false (AMD's
// pass-through), and a rectangle that is not a picture's sent empty (AMD's default: the whole
// image). The chain (header.next) is the game's.
inline ConfigureDescFrameGen HeldOff(const ConfigureDescFrameGen& d) {
    ConfigureDescFrameGen copy = d;
    copy.frameGenerationEnabled = 0;
    if (!RectEmpty(copy.generationRect) && !RectPicture(copy.generationRect)) copy.generationRect = {0, 0, 0, 0};
    return copy;
}

// --- Our own per-eye frame generation: FSR 4 when the driver offers it -----------------------
//
// ffxQuery FFX_API_QUERY_DESC_TYPE_GET_VERSIONS lists the providers for a create type; the
// create picks one with a chained FFX_API_DESC_TYPE_OVERRIDE_VERSION (ffx_api.h, SDK 1.1.x).
inline constexpr uint64_t kQueryGetVersions = 4u;     // FFX_API_QUERY_DESC_TYPE_GET_VERSIONS
inline constexpr uint64_t kDescOverrideVersion = 5u;  // FFX_API_DESC_TYPE_OVERRIDE_VERSION

struct QueryGetVersions {
    ffx::Header header;
    uint64_t createDescType;
    void* device;
    uint64_t* outputCount;
    uint64_t* versionIds;
    const char** versionNames;
};

struct OverrideVersion {
    ffx::Header header;
    uint64_t versionId;
};

static_assert(sizeof(QueryGetVersions) == 56);
static_assert(sizeof(OverrideVersion) == 24);

// The provider to ask for: the first whose name is FSR 4's ("4.x"), -1 for none (the default).
inline int PickFsr4(const char* const* names, uint64_t count) {
    if (!names) return -1;
    for (uint64_t i = 0; i < count; ++i) {
        if (names[i] && names[i][0] == '4' && (names[i][1] == '.' || names[i][1] == 0)) return static_cast<int>(i);
    }
    return -1;
}

// --- Where the frame-rate cap waits --------------------------------------------------------
//
// The cap (xr/FpsCap.h) sleeps the presenting thread just before each present. With the
// proxy, even in pass-through, the presents can come from AMD's thread: sleeping that thread
// paces AMD's queue, not the game. Then the cap waits on the game's own thread instead, at its
// frame-generation configure call, but only when that call comes once per present (measured):
// waiting twice a frame would halve the rate. The cap's rate is never changed here.

enum class PaceAt { Present, GameThread };

struct PaceIn {
    bool frameGenSeen = false;       // the game's frame-generation configure calls arrive
    bool presentOnGameThread = true; // the last present came from the thread that makes them
    uint32_t presents = 0;           // in the last window
    uint32_t configures = 0;         // frame-generation configure calls in the same window
};

inline constexpr uint32_t kPaceWindow = 120;  // presents a window

inline PaceAt ChoosePace(const PaceIn& in) {
    if (!in.frameGenSeen || in.presentOnGameThread) return PaceAt::Present;
    if (in.presents < kPaceWindow) return PaceAt::Present;
    // Once a frame: within 10% of one configure call per present.
    const uint64_t c = in.configures, p = in.presents;
    if (c * 10 < p * 9 || c * 10 > p * 11) return PaceAt::Present;
    return PaceAt::GameThread;
}

}  // namespace tsv::framegen
