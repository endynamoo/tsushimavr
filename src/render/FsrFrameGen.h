#pragma once

// FSR frame generation per eye (fsr_framegen.txt, EXPERIMENTAL, docs/UPSCALE.md "FSR frame
// generation per eye"). The owner, 2026-12-14: "I want the FSR4 frame gen because we want vectors
// from the game". AMD's frame interpolation, run by the mod through the game's own
// amd_fidelityfx_dx12.dll (so the driver's FSR 4 / ML frame generation applies on a Radeon RX
// 9000), one context per eye, fed that eye's own image, depth, motion vectors and camera; the
// in-between image is shown through the mod's XR loop, never the game's swapchain proxy (the
// game's own frame generation stays held off in VR, render/FrameGenPolicy.h).
//
// The FG context is used without a swapchain: configured with FFX_FRAMEGENERATION_FLAG_NO_
// SWAPCHAIN_CONTEXT_NOTIFY ("the context should only run frame interpolation and not modify the
// swapchain"), then each real pair a prepare dispatch (depth, motion vectors, camera) and a
// frame-generation dispatch with the mod's own command list and output texture, as AMD's sample
// does when it does not use the swapchain's callback (samples/fsrapi/fsrapirendermodule.cpp).
//
// The layouts and constants below are from AMD's FidelityFX SDK v1.1.4 headers (ffx_api.h,
// ffx_api_types.h, ffx_framegeneration.h, dx12/ffx_api_dx12.h); MIT, the notice is in
// render/FfxApi.h. Only layouts and constants; AMD's DLL does the work and is never patched.
//
// No Windows or D3D12 code here: tests/fsr_framegen_selftest.cpp checks it.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>

#include "game/CameraMath.h"
#include "render/FfxApi.h"
#include "render/FrameGenPolicy.h"

namespace tsv::fsrfg {

inline constexpr const wchar_t* kSwitchFile = L"fsr_framegen.txt";

// --- AMD's constants (SDK v1.1.4) -------------------------------------------------------------
inline constexpr uint64_t kCreateBackendDx12 = 0x00000002u;           // FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12
inline constexpr uint64_t kPrepareCameraInfo = 0x0002000au;           // ..._DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE_CAMERAINFO

// FfxApiCreateContextFramegenerationFlags.
inline constexpr uint32_t kFgDisplayResMotionVectors = 1u << 1;
inline constexpr uint32_t kFgJitterCancellation = 1u << 2;
inline constexpr uint32_t kFgDepthInverted = 1u << 3;
inline constexpr uint32_t kFgDepthInfinite = 1u << 4;
// FfxApiDispatchFramegenerationFlags.
inline constexpr uint32_t kFlagDebugTearLines = 1u << 0;
inline constexpr uint32_t kFlagDebugResetIndicators = 1u << 1;
inline constexpr uint32_t kFlagDebugView = 1u << 2;
inline constexpr uint32_t kFlagNoSwapchainNotify = 1u << 3;

// FfxApiResourceState.
inline constexpr uint32_t kStateCommon = 1u << 0;
inline constexpr uint32_t kStateUav = 1u << 1;
inline constexpr uint32_t kStateComputeRead = 1u << 2;
inline constexpr uint32_t kStatePixelRead = 1u << 3;
inline constexpr uint32_t kStatePixelComputeRead = kStatePixelRead | kStateComputeRead;
inline constexpr uint32_t kStateCopySrc = 1u << 4;
inline constexpr uint32_t kStateCopyDest = 1u << 5;
inline constexpr uint32_t kStateIndirect = 1u << 6;
inline constexpr uint32_t kStatePresent = 1u << 7;
inline constexpr uint32_t kStateRenderTarget = 1u << 8;

// FfxApiResourceType / FfxApiResourceUsage.
inline constexpr uint32_t kTypeTexture2D = 2u;
inline constexpr uint32_t kUsageReadOnly = 0u;
inline constexpr uint32_t kUsageRenderTarget = 1u << 0;
inline constexpr uint32_t kUsageUav = 1u << 1;
inline constexpr uint32_t kUsageDepthTarget = 1u << 2;

// FfxApiSurfaceFormat (the ones the mod hands over).
inline constexpr uint32_t kFormatUnknown = 0u;
inline constexpr uint32_t kFormatRgba16Float = 4u;
inline constexpr uint32_t kFormatRg32Float = 6u;
inline constexpr uint32_t kFormatRgba8Unorm = 10u;
inline constexpr uint32_t kFormatRgba8Srgb = 12u;
inline constexpr uint32_t kFormatBgra8Unorm = 14u;
inline constexpr uint32_t kFormatBgra8Srgb = 15u;
inline constexpr uint32_t kFormatR11G11B10Float = 16u;
inline constexpr uint32_t kFormatRgb10A2Unorm = 17u;
inline constexpr uint32_t kFormatRg16Float = 18u;
inline constexpr uint32_t kFormatR32Float = 28u;

// DXGI_FORMAT numbers (dxgiformat.h) of the colour formats the mod's images come in, to AMD's.
inline uint32_t SurfaceFromDxgi(uint32_t dxgi) {
    switch (dxgi) {
        case 10: return kFormatRgba16Float;   // R16G16B16A16_FLOAT
        case 24: return kFormatRgb10A2Unorm;  // R10G10B10A2_UNORM
        case 26: return kFormatR11G11B10Float;
        case 27: case 28: return kFormatRgba8Unorm;  // R8G8B8A8_TYPELESS (read UNORM), UNORM
        case 29: return kFormatRgba8Srgb;
        case 87: case 90: return kFormatBgra8Unorm;  // B8G8R8A8_UNORM, _TYPELESS
        case 91: return kFormatBgra8Srgb;
        default: return kFormatUnknown;
    }
}

// AMD's resource state as D3D12_RESOURCE_STATES (d3d12.h numbers), as AMD's DX12 backend maps it.
inline uint32_t D3d12State(uint32_t ffxState) {
    if (ffxState == kStateCommon) return 0u;                       // COMMON
    uint32_t d = 0;
    if (ffxState & kStateUav) d |= 0x8u;                           // UNORDERED_ACCESS
    if (ffxState & kStateComputeRead) d |= 0x40u;                  // NON_PIXEL_SHADER_RESOURCE
    if (ffxState & kStatePixelRead) d |= 0x80u;                    // PIXEL_SHADER_RESOURCE
    if (ffxState & kStateCopySrc) d |= 0x800u;                     // COPY_SOURCE
    if (ffxState & kStateCopyDest) d |= 0x400u;                    // COPY_DEST
    if (ffxState & kStateIndirect) d |= 0x200u;                    // INDIRECT_ARGUMENT
    if (ffxState & kStateRenderTarget) d |= 0x4u;                  // RENDER_TARGET
    // PRESENT is COMMON (0) in D3D12.
    return d;
}

// The FG context's create flags from the game's upscale context's (FfxApiCreateContextUpscale-
// Flags: 1<<1 display-resolution motion vectors, 1<<2 jitter cancellation, 1<<3 depth inverted,
// 1<<4 infinite depth; the same bits in frame generation's). Never HDR: the images the mod
// shows are the game's final, tone-mapped picture.
inline uint32_t FgFlagsFromUpscale(uint32_t upscaleFlags) {
    return upscaleFlags & (kFgDisplayResMotionVectors | kFgJitterCancellation | kFgDepthInverted |
                           kFgDepthInfinite);
}

// --- AMD's layouts (x64) -----------------------------------------------------------------------

struct CreateBackendDx12 {
    ffx::Header header;
    void* device;  // ID3D12Device*
};

struct DispatchDescFrameGeneration {
    ffx::Header header;
    void* commandList;
    ffx::Resource presentColor;
    ffx::Resource outputs[4];
    uint32_t numGeneratedFrames;
    bool reset;
    uint32_t backbufferTransferFunction;  // 0: sRGB
    float minMaxLuminance[2];
    framegen::Rect2D generationRect;
    uint64_t frameID;
};

struct DispatchDescFrameGenerationPrepare {
    ffx::Header header;
    uint64_t frameID;
    uint32_t flags;
    void* commandList;
    ffx::Dimensions2D renderSize;
    ffx::FloatCoords2D jitterOffset;
    ffx::FloatCoords2D motionVectorScale;
    float frameTimeDelta;
    bool unusedReset;
    float cameraNear;
    float cameraFar;
    float cameraFovAngleVertical;
    float viewSpaceToMetersFactor;
    ffx::Resource depth;
    ffx::Resource motionVectors;
};

struct PrepareCameraInfo {
    ffx::Header header;
    float cameraPosition[3];
    float cameraUp[3];
    float cameraRight[3];
    float cameraForward[3];
};

static_assert(sizeof(CreateBackendDx12) == 24);
static_assert(offsetof(DispatchDescFrameGeneration, presentColor) == 24);
static_assert(offsetof(DispatchDescFrameGeneration, outputs) == 72);
static_assert(offsetof(DispatchDescFrameGeneration, numGeneratedFrames) == 264);
static_assert(offsetof(DispatchDescFrameGeneration, reset) == 268);
static_assert(offsetof(DispatchDescFrameGeneration, backbufferTransferFunction) == 272);
static_assert(offsetof(DispatchDescFrameGeneration, generationRect) == 284);
static_assert(offsetof(DispatchDescFrameGeneration, frameID) == 304);
static_assert(sizeof(DispatchDescFrameGeneration) == 312);
static_assert(offsetof(DispatchDescFrameGenerationPrepare, commandList) == 32);
static_assert(offsetof(DispatchDescFrameGenerationPrepare, renderSize) == 40);
static_assert(offsetof(DispatchDescFrameGenerationPrepare, frameTimeDelta) == 64);
static_assert(offsetof(DispatchDescFrameGenerationPrepare, cameraNear) == 72);
static_assert(offsetof(DispatchDescFrameGenerationPrepare, depth) == 88);
static_assert(offsetof(DispatchDescFrameGenerationPrepare, motionVectors) == 136);
static_assert(sizeof(DispatchDescFrameGenerationPrepare) == 184);
static_assert(sizeof(PrepareCameraInfo) == 64);

// A 2D texture's description for AMD.
inline ffx::Resource Texture(void* resource, uint32_t width, uint32_t height, uint32_t format,
                             uint32_t usage, uint32_t state) {
    ffx::Resource r{};
    r.resource = resource;
    r.description.type = kTypeTexture2D;
    r.description.format = format;
    r.description.width = width;
    r.description.height = height;
    r.description.depth = 1;
    r.description.mipCount = 1;
    r.description.flags = 0;
    r.description.usage = usage;
    r.state = state;
    return r;
}

// The camera for AMD from a game camera pose (CameraMath.h: rows forward, left, up, position cm).
inline PrepareCameraInfo CameraInfo(const float camera[16]) {
    PrepareCameraInfo c{};
    c.header.type = kPrepareCameraInfo;
    for (int i = 0; i < 3; ++i) {
        c.cameraForward[i] = camera[0 + i];
        c.cameraRight[i] = -camera[4 + i];
        c.cameraUp[i] = camera[8 + i];
        c.cameraPosition[i] = camera[12 + i];
    }
    return c;
}

// --- The switch --------------------------------------------------------------------------------

struct Settings {
    bool there = false;
    bool debug = false;      // debug=1: AMD's tear lines and reset marks on the made frames
    bool debugView = false;  // debug_view=1: AMD's debug view in the made frames
    bool only = false;       // only=1 (tests): the made frame shown for the whole pair's time
};

inline Settings Parse(bool there, const std::string& text) {
    Settings s;
    s.there = there;
    if (!there) return s;
    std::string lower;
    for (char c : text) lower += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    const auto word = [&](const char* key) {
        size_t at = 0;
        const std::string k(key);
        while ((at = lower.find(k, at)) != std::string::npos) {
            const bool start = at == 0 || lower[at - 1] == '\n' || lower[at - 1] == '\r' ||
                               lower[at - 1] == ' ' || lower[at - 1] == '\t';
            size_t v = at + k.size();
            while (v < lower.size() && (lower[v] == ' ' || lower[v] == '=' || lower[v] == '\t')) ++v;
            if (start && v < lower.size() && (lower[v] == '1' || lower.compare(v, 3, "yes") == 0)) {
                return true;
            }
            at += k.size();
        }
        return false;
    };
    s.debug = word("debug");
    s.debugView = word("debug_view");
    s.only = word("only");
    return s;
}

// --- Pacing ------------------------------------------------------------------------------------
//
// Each real pair N, the made frame is the moment between pair N-1 and pair N: it is shown first,
// for about half of the pair's time on the headset, then pair N. Real, made, real, made, at the
// headset's own rate (never lowered, never capped). The added latency is the made frame's time:
// pair N is shown that many headset frames later than it could be.

class Pacer {
public:
    // A headset frame. `newPair`: the game's newest pair is new this frame; `generated`: the made
    // frame for it is ready (the dispatches went through). Returns true when this frame shows the
    // made frame.
    bool Frame(bool newPair, bool generated, bool only = false) {
        ++sinceNew_;
        if (newPair) {
            if (havePair_) {
                const double k = static_cast<double>(sinceNew_);
                framesPerPair_ = framesPerPair_ <= 0.0 ? k : framesPerPair_ * 0.8 + k * 0.2;
            }
            havePair_ = true;
            sinceNew_ = 0;
            left_ = 0;
            if (generated && Worth()) {
                left_ = only ? 1000000 : MadeFrames();
                lastMade_ = only ? static_cast<uint32_t>(framesPerPair_ + 0.5) : left_;
            } else {
                lastMade_ = 0;
            }
        }
        if (left_ > 0) {
            --left_;
            return true;
        }
        return false;
    }

    // Generating is worth it when the pairs come slower than the headset's frames.
    bool Worth() const { return framesPerPair_ >= 1.8; }

    // Headset frames that show the made frame: half the pair's time rounded down (the added
    // latency kept low), at least one, and at least one frame for the real pair.
    uint32_t MadeFrames() const {
        if (framesPerPair_ <= 0.0) return 1;
        uint32_t m = static_cast<uint32_t>(framesPerPair_ * 0.5 + 0.1);
        if (m < 1) m = 1;
        const uint32_t whole = static_cast<uint32_t>(framesPerPair_ + 0.5);
        if (whole >= 2 && m > whole - 1) m = whole - 1;
        return m;
    }

    // A made frame that could not be made after all: the real pair from now on.
    void Cancel() {
        left_ = 0;
        lastMade_ = 0;
    }

    double FramesPerPair() const { return framesPerPair_; }
    uint32_t LastMade() const { return lastMade_; }  // made frames for the newest pair
    void Reset() { *this = Pacer(); }

private:
    double framesPerPair_ = 0.0;
    uint32_t sinceNew_ = 0;
    uint32_t left_ = 0;
    uint32_t lastMade_ = 0;
    bool havePair_ = false;
};

// The pose the made frame is shown with: halfway between the eye's last two images' poses.
inline cameramath::HeadSample Midway(const cameramath::HeadSample& a, const cameramath::HeadSample& b) {
    cameramath::HeadSample m;
    for (int i = 0; i < 3; ++i) m.position[i] = (a.position[i] + b.position[i]) * 0.5f;
    float dot = 0.0f;
    for (int i = 0; i < 4; ++i) dot += a.orientation[i] * b.orientation[i];
    const float sign = dot < 0.0f ? -1.0f : 1.0f;
    float n = 0.0f;
    for (int i = 0; i < 4; ++i) {
        m.orientation[i] = a.orientation[i] + sign * b.orientation[i];
        n += m.orientation[i] * m.orientation[i];
    }
    n = std::sqrt(n);
    if (n < 1.0e-6f) return b;
    for (float& v : m.orientation) v /= n;
    return m;
}

// `t` of the way from `a` to `b` (0.5: Midway): the positions mixed, the turns too (normalised).
inline cameramath::HeadSample Toward(const cameramath::HeadSample& a, const cameramath::HeadSample& b, float t) {
    cameramath::HeadSample m;
    for (int i = 0; i < 3; ++i) m.position[i] = a.position[i] + (b.position[i] - a.position[i]) * t;
    float dot = 0.0f;
    for (int i = 0; i < 4; ++i) dot += a.orientation[i] * b.orientation[i];
    const float sign = dot < 0.0f ? -1.0f : 1.0f;
    float n = 0.0f;
    for (int i = 0; i < 4; ++i) {
        m.orientation[i] = a.orientation[i] * (1.0f - t) + sign * b.orientation[i] * t;
        n += m.orientation[i] * m.orientation[i];
    }
    n = std::sqrt(n);
    if (n < 1.0e-6f) return b;
    for (float& v : m.orientation) v /= n;
    return m;
}

// --- The matched-pair decision (fix/fsr-framegen-2) --------------------------------------------
//
// Whether a headset frame may show a made frame, with one reason each way, so the log says which
// condition held (2026-12-14 12:00: "not a matched pair" was one line for six conditions). A
// matched pair: both eyes' images rendered from the head (vr), each with a pair id, the same id.
// A mono image (pair 0, the left and right being one image) is the game without native stereo's
// pairs: a menu, a cutscene, the camera not posed.

enum class Gate {
    Use,           // a matched pair from the head, FSR per eye running: made frames may show
    NoImage,       // no game image, or not from the head (a menu screen, the flat UI)
    Diagnostic,    // a projection test view
    Mono,          // one image for both eyes: native stereo's pairs are not running now
    OneEye,        // the eyes' images are of different pairs (or one is mono)
    Reproject,     // native stereo's middle-view warp makes both eyes
    Panel,         // the floating panel mode
    NoPerEye,      // FSR per eye is not running (upscale.txt `fsr per_eye`; the right eye's context)
    NoFfx          // AMD's entry points are not known (the game's FidelityFX import not seen)
};

struct GateIn {
    bool showVr = false;      // a game image from the head is shown (not a menu screen, the flat UI)
    bool diagnostic = false;  // a projection test view
    bool leftVr = false, rightVr = false;
    uint64_t leftPair = 0, rightPair = 0;  // each eye's image's pair id, 0 = mono
    bool reproject = false;
    bool panel = false;
    bool perEye = false;
    bool ffx = false;
};

inline Gate Decide(const GateIn& g) {
    if (!g.showVr || !g.leftVr || !g.rightVr) return Gate::NoImage;
    if (g.diagnostic) return Gate::Diagnostic;
    if (g.panel) return Gate::Panel;
    if (g.reproject) return Gate::Reproject;
    if (g.leftPair == 0 && g.rightPair == 0) return Gate::Mono;
    if (g.leftPair == 0 || g.rightPair == 0 || g.leftPair != g.rightPair) return Gate::OneEye;
    if (!g.perEye) return Gate::NoPerEye;
    if (!g.ffx) return Gate::NoFfx;
    return Gate::Use;
}

// The log line's reason (static strings: Why() compares them).
inline const char* GateWhy(Gate g) {
    switch (g) {
        case Gate::Use: return "in use: each eye's made frame between the real pairs";
        case Gate::NoImage: return "not used now: no game image from the head (a menu screen, the flat UI, none yet)";
        case Gate::Diagnostic: return "not used now: a projection test view";
        case Gate::Mono: return "not used now: one image for both eyes (native stereo's pairs are not running: a menu, "
                                "a cutscene, the camera not posed)";
        case Gate::OneEye: return "not used now: the eyes show images of different pairs";
        case Gate::Reproject: return "not used now: native stereo's middle-view warp makes both eyes";
        case Gate::Panel: return "not used now: the panel mode";
        case Gate::NoPerEye: return "not used now: FSR per eye is not running (upscale.txt `fsr per_eye` with native "
                                    "stereo; the right eye's FSR context must exist)";
        case Gate::NoFfx: return "not used now: AMD's entry points are not known (the game's FidelityFX calls not seen)";
    }
    return "not used now";
}

// --- The runtime's frame rate (fix/fsr-framegen-2) ---------------------------------------------
//
// The headset's own rate is the shortest frame period xrWaitFrame has given. A runtime with its
// own spacewarp (Virtual Desktop's Synchronous Spacewarp, 2026-12-14: 72 -> 36 Hz within seconds
// of the pairs starting) hands the app half of it: then a pair comes every frame the app gets and
// there is no frame between pairs to show a made one in. The mod never lowers or caps the rate;
// this only says so in the log.
class RateWatch {
public:
    void Note(uint64_t periodNs) {
        if (periodNs == 0) return;
        period_ = periodNs;
        if (shortest_ == 0 || periodNs < shortest_) shortest_ = periodNs;
    }
    uint64_t Period() const { return period_; }
    uint64_t Shortest() const { return shortest_; }
    double Hz() const { return period_ ? 1.0e9 / static_cast<double>(period_) : 0.0; }
    double HeadsetHz() const { return shortest_ ? 1.0e9 / static_cast<double>(shortest_) : 0.0; }
    // The runtime gives the app a fraction of the headset's frames (half, a third).
    bool Divided() const { return shortest_ && period_ >= shortest_ + shortest_ * 4 / 5; }

private:
    uint64_t period_ = 0;
    uint64_t shortest_ = 0;
};

// Whether the FG context must be made again for this dispatch: a render size larger than it was
// made for (the game's quality changed, as 2026-12-14 12:05:18 native AA -> Quality and back), a
// display size of its own, or other create flags (the game's upscale context made again).
inline bool NeedNewContext(ffx::Dimensions2D madeMax, ffx::Dimensions2D madeDisplay, uint32_t madeFlags,
                           ffx::Dimensions2D render, ffx::Dimensions2D display, uint32_t flags) {
    return render.width > madeMax.width || render.height > madeMax.height || display.width != madeDisplay.width ||
           display.height != madeDisplay.height || flags != madeFlags;
}

// The largest render size the FG context is made for: the game's upscale context's (its quality
// mode's), or the dispatch's when that is larger or not known.
inline ffx::Dimensions2D MaxRender(ffx::Dimensions2D game, ffx::Dimensions2D dispatch) {
    return {game.width > dispatch.width ? game.width : dispatch.width,
            game.height > dispatch.height ? game.height : dispatch.height};
}

// The game-thread inputs of one eye's FSR dispatch, kept for the headset's thread by a ticket
// (the eye's dispatch count): the present after a dispatch carries the dispatch's ticket.
inline constexpr uint32_t kRing = 4;

}  // namespace tsv::fsrfg
