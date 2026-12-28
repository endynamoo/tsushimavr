#include "xr/HudLayer.h"
#include "game/HudNoticesGame.h"
#include "core/SwitchFiles.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>
#include <vector>

#include "common/Log.h"
#include "game/ItemBannerGame.h"
#include "render/ShaderSet.h"
#include "xr/GameHud.h"
#include "xr/HudHealth.h"
#include "xr/HudLayout.h"
#include "xr/HudMoves.h"
#include "xr/HudSingle.h"
#include "xr/BodyFollow.h"
#include "xr/LayerStall.h"
#include "xr/VrUi.h"

namespace tsv::xr::hudlayer {
namespace {

// shaders/hud.hlsl's cbuffer: info, mask, extra, tint, fit, src, compose, cutAt and cutAdd (the
// single quad's rectangle and composite), health (game_hud.txt health: xr/HudHealth.h), moveOut,
// moveA, moveB and moveC (game_hud.txt top_band_down, top_right_in and region_to: xr/HudMoves.h). 56
// numbers and the two tables: 58 of the root signature's 64.
constexpr UINT kConstants = 56;
constexpr int kSrc = 20;      // src's first number
constexpr int kCompose = 24;  // compose's (x: the composite's height)
constexpr int kCutAt = 28;
constexpr int kCutAdd = 32;
constexpr int kHealth = 36;   // x: 1 with game_hud.txt health; y: the game's image's width over its height
constexpr int kMoveOut = 40;  // x: 1 in the eyes' own draw (it leaves the moved rectangles out)
constexpr int kMoveA = 44;    // the top band's rectangle where the game drew it, when moved (else 0 0 0 0)
constexpr int kMoveB = 48;    // the pick-ups' at the right
constexpr int kMoveC = 52;    // a place's name
static_assert(kConstants + 2 <= 64, "the root signature holds the numbers and its two tables");
// The single quad's rectangle and composite (`plan`), or the whole image as it is (null: every
// pass but the single quad's).
void SetSource(float* constants, const hudsingle::Plan* plan) {
    const float whole[4] = {0.0f, 0.0f, 1.0f, 1.0f};
    const hudsingle::Compose identity;
    const hudsingle::Compose& c = plan ? plan->compose : identity;
    for (int i = 0; i < 4; ++i) {
        constants[kSrc + i] = plan ? plan->src[i] : whole[i];
        constants[kCompose + i] = i == 0 ? c.height : 0.0f;
        constants[kCutAt + i] = c.cutAt[i];
        constants[kCutAdd + i] = c.cutAdd[i];
    }
}
void FullSource(float* constants) { SetSource(constants, nullptr); }

// The single flat quad (xr/HudSingle.h, vr_ui.txt hud_layout single): the headset (SetHeadset,
// once the views are located), the plan the HUD's image was made for, and the last one logged.
hudsingle::Headset g_headset;
bool g_headsetKnown = false;
hudsingle::Plan g_plan;
hudsingle::Plan g_planLogged;
// The session's rows with UI (hud_compose auto: the composite leaves out the rest), from the UI's
// map; the runs left out now (EmptyRuns), logged when they change.
hudsingle::RowsSeen g_rows;
hudsingle::Run g_runs[hudsingle::kMostCuts];
int g_runCount = 0;
float g_rowsSinceLog = 0.0f;
// The game's HUD coming and going (HudSingle.h Presence): the linger's held copies of the runtime's
// image (a ring of kHeldSlots at its size: one written, one waiting for its reading, one held), an
// SRV each in a heap of their own, and the pipeline that draws one under the live image.
hudsingle::Presence g_presence;
constexpr int kHeldSlots = 3;
ID3D12Resource* g_held[kHeldSlots] = {};
ID3D12DescriptorHeap* g_heldSrvHeap = nullptr;
int g_heldSlot = -1;     // the whole image held (-1: none)
int g_pendingSlot = -1;  // copied at the last map drawing, waiting for its reading
int g_copySlot = -1;     // to copy this frame (after the runtime's image is drawn)
ID3D12PipelineState* g_lingerPso = nullptr;
bool g_lingerTried = false;
LARGE_INTEGER g_lastRecord{};
bool g_comeRound = false;  // place the anchor in front of the head at the next Layers
hudsingle::HeadLead g_lead;  // the single quad's lean towards the head (vr_ui.txt hud_head_follow)
float g_leadSinceLog = 0.0f;

std::wstring g_dir;
XrSwapchain g_swapchain = XR_NULL_HANDLE;
std::vector<XrSwapchainImageD3D12KHR> g_images;
uint32_t g_width = 0;
uint32_t g_height = 0;
uint32_t g_mips = 1;  // the sharp image's levels (R6: vr_ui.txt `hud_texture sharp`; g_inner's)
ID3D12Device* g_device = nullptr;
XrSession g_session = XR_NULL_HANDLE;
uint32_t g_eyeWidth = 0, g_eyeHeight = 0;
std::atomic<uint32_t> g_gameWidth{0}, g_gameHeight{0};  // SetGameSize
bool g_chainSharp = false;  // the swapchain was made for the sharp image
bool g_chainFailed = false; // making the wanted one failed: not tried again for that size
vrui::HudImage g_chainWanted;
ID3D12DescriptorHeap* g_rtvHeap = nullptr;  // an RTV for each swapchain image (one level each)
UINT g_rtvSize = 0;
ID3D12RootSignature* g_root = nullptr;
ID3D12PipelineState* g_pso = nullptr;
// R6's mip chain: each level of the mod's own texture (g_inner) drawn from the one above
// (shaders/hud_mip.hlsl), with an SRV for each level and one for the whole chain (the last
// pass into the runtime's one-level image), in a heap of its own. The runtime never gets a
// mip chain: on Virtual Desktop one showed the HUD split in half and flipped (2026-12-15).
ID3D12DescriptorHeap* g_mipSrvHeap = nullptr;
ID3D12Resource* g_inner = nullptr;               // the sharp HUD is drawn here, at the game's size
ID3D12DescriptorHeap* g_innerRtvHeap = nullptr;  // an RTV for each of its levels
uint32_t g_innerWidth = 0, g_innerHeight = 0;
float g_lod = 0.0f;  // where the last pass samples the chain (vrui::SharpHudImage)
UINT g_srvSize = 0;
ID3D12RootSignature* g_mipRoot = nullptr;
ID3D12PipelineState* g_mipPso = nullptr;
bool g_mipTried = false;
// R10: the subtitles' own follow (vr_ui.txt `subtitles own`).
bodyfollow::Follower g_subtitles;
// The same shader over the eyes (RecordEyes): premultiplied over the world. Made the first
// time it is needed; a failure is not tried again.
ID3D12PipelineState* g_eyePso = nullptr;
bool g_eyeTried = false;
DXGI_FORMAT g_format = DXGI_FORMAT_UNKNOWN;
bool g_ready = false;

bool g_acquired = false;  // an image is held until Release()
bool g_drawn = false;     // ... and was drawn this frame
bool g_kept = false;      // the last drawing (NewDrawing) made one: Keep may show it again
uint32_t g_index = 0;     // the acquired image's index (hud.txt snapshot: DrawnImage)

hud::Settings g_settings;
hud::Anchor g_anchor;
bool Single() { return g_settings.layout == hud::kLayoutSingle; }
// vr_ui.txt (xr/VrUi.h): the base under hud.txt; the fight flag from the world UI's FightHold.
vrui::Settings g_vrUi;
std::atomic<bool> g_fight{false};
LARGE_INTEGER g_lastLayer{};
float g_promptShare = 0.0f;  // the prompt line's share in the image Record drew
bool g_bannerOn = false;     // the banner's own quad (hud::BannerPart) in the image Record drew
bool g_popupOn = false;      // the pop-ups' own quad (hud::PopupPart)
bool g_cardOn = false;       // a card on its own quad (hud::CardPart), held by g_hold

// The probe (bout 266): the seams' sums drawn into a 1 x 1 float target, copied to a readback
// ring and read kProbeSlots - 1 frames later, so the CPU can hold the regions (hud::CrossHold)
// where the shader alone would move them each frame. Made the first time; a failure leaves the
// frame-by-frame regions and the card in the eyes, as before.
constexpr int kProbeSlots = 4;
constexpr UINT64 kProbeStride = D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT;  // 512
ID3D12Resource* g_probeTarget = nullptr;
ID3D12Resource* g_probeReadback = nullptr;
const float* g_probeMapped = nullptr;
ID3D12DescriptorHeap* g_probeRtvHeap = nullptr;
ID3D12PipelineState* g_probePso = nullptr;
bool g_probeTried = false;
uint64_t g_probeFrames = 0;
hud::CrossHold g_hold;
// The UI's map (HudLayout.h UiMap; hud.txt ui_map): a kMapCols x kMapRows float target drawn once a
// second, copied to one of two readback slots and read at the next drawing (a second later).
constexpr UINT64 kMapRowPitch = D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;  // 256 bytes a row
constexpr UINT64 kMapSlotBytes =
    ((kMapRowPitch * hud::kMapRows + D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT - 1) /
     D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT) * D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT;
static_assert(hud::kMapCols * sizeof(float) <= kMapRowPitch, "a map row fits its pitch");
ID3D12Resource* g_mapTarget = nullptr;
ID3D12Resource* g_mapReadback = nullptr;
const unsigned char* g_mapMapped = nullptr;
ID3D12DescriptorHeap* g_mapRtvHeap = nullptr;
ID3D12PipelineState* g_mapPso = nullptr;
bool g_mapTried = false;
uint64_t g_mapDraws = 0;
LARGE_INTEGER g_mapLast{};
float g_mapSinceLog = 0.0f;
hud::UiMap g_map;
hud::NoticeHold g_notice;  // a notice that never goes (the probe's banner region)
int g_heldBits = 0;  // what Record gave the shader (extra.w), for the eyes too
LARGE_INTEGER g_lastProbe{};

// The banner and the pop-ups get quads of their own with the parts and the split's pair (with
// the key alone the sky would show on them), and a scale above 0.
bool BannerWanted(bool haveBeforeUi) {
    return g_settings.layout == 1 && haveBeforeUi && g_settings.bannerScale > 0.0f;
}
bool PopupWanted(bool haveBeforeUi) {
    return g_settings.layout == 1 && haveBeforeUi && g_settings.popupScale > 0.0f;
}

bool g_floating = true;  // the floating UI is on: the HUD is shown without hud.txt
bool g_fileThere = false;  // hud.txt

// game_hud.txt (xr/GameHud.h): which of the game's HUD the headset shows. Read on the render
// thread (Wanted, GameHudMode), looked at once a second, logged at load and on each change.
gamehud::Mode g_gameHud = gamehud::Mode::Health;
bool HealthOnly() { return g_gameHud == gamehud::Mode::Health; }
// game_hud.txt top_band_down, top_right_in (xr/HudMoves.h): where the eyes show the area's name and
// the pick-ups. Set with the mode (PollGameHud); read by RecordEyes on the render thread, as the mode.
hudmoves::Settings g_moveSettings;
hudmoves::Moves g_moves = hudmoves::Make(hudmoves::Settings{});
// game_hud.txt cut_ink, cut_bar (xr/HudHealth.h GateShare): the single quad's tight cutouts. Set with
// the mode (PollGameHud), read by every pass (SetHealth).
float g_cutInk = hudhealth::kCutInk, g_cutBar = hudhealth::kCutBar;
// RecordEyes' draws of the moved rectangles since the last 10 s line, and the eyes' draws without
// them (the quad holds the whole image then, or nothing is moved).
uint64_t g_moveDraws[hudmoves::kMoves] = {};
uint64_t g_eyeDraws = 0, g_eyeDrawsUnmoved = 0;
uint64_t g_moveLogAt = 0;
float ImageWidthOverHeight() {
    return hudhealth::WidthOverHeight(g_gameWidth.load(std::memory_order_relaxed),
                                      g_gameHeight.load(std::memory_order_relaxed));
}
// shaders/hud.hlsl `health`, for every pass (the quads' and the eyes').
void SetHealth(float* constants) {
    constants[kHealth] = HealthOnly() ? 1.0f : 0.0f;
    constants[kHealth + 1] = ImageWidthOverHeight();
    constants[kHealth + 2] = g_cutInk;  // the gates act on the single quad's pass only (shaders/hud.hlsl quadCut)
    constants[kHealth + 3] = g_cutBar;
}

// A place's name being shown elsewhere now (game_hud.txt region_to): only while the game has one up,
// with the health rectangles, whose edge it lies across.
hudmoves::Move RegionNow() {
    if (!Single() || !HealthOnly() || !hudnotice::RegionNameUp()) return hudmoves::Move{};
    return hudmoves::RegionMove(g_moveSettings.regionU, g_moveSettings.regionV, g_moveSettings.titleScale);
}
// Left out of this pass, where the game drew it.
void LeaveRegion(float* constants, const hudmoves::Move& region) {
    if (!region.on) return;
    constants[kMoveOut + 1] = 1.0f;
    constants[kMoveC + 0] = region.src.u0;
    constants[kMoveC + 1] = region.src.v0;
    constants[kMoveC + 2] = region.src.u1;
    constants[kMoveC + 3] = region.src.v1;
}

void PollGameHud() {
    static uint64_t lastCheck = 0;
    static FILETIME lastWrite{};
    static bool lastThere = false;
    static bool read = false;
    const uint64_t now = GetTickCount64();
    if (read && now - lastCheck < 1000) return;
    lastCheck = now;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const bool there = !g_dir.empty() &&
                       GetFileAttributesExW((g_dir + L"game_hud.txt").c_str(),
                                            GetFileExInfoStandard, &data) != 0;
    const bool changed = !read || there != lastThere ||
                         (there && CompareFileTime(&data.ftLastWriteTime, &lastWrite) != 0);
    lastThere = there;
    lastWrite = there ? data.ftLastWriteTime : FILETIME{};
    // The run's override counts too (core/SwitchFiles.h): read at load even with no file.
    if (!changed) return;
    read = true;
    const gamehud::Config config = gamehud::Parse(switches::SwitchText(g_dir, L"game_hud.txt"));
    const gamehud::Mode before = g_gameHud;
    g_gameHud = config.mode;
    Log("game hud: %s (game_hud.txt %s%s): %s", gamehud::Name(g_gameHud),
        there ? "there" : "not there", config.unknown ? ", a word not understood" : "",
        gamehud::Describe(g_gameHud));
    if (before != g_gameHud) g_anchor = hud::Anchor{};
    const float eyeLine = g_moveSettings.eyeLineV;  // the headset's (RecordEyes), not a word
    g_moveSettings = config.moves;
    g_moveSettings.eyeLineV = eyeLine;
    g_moves = hudmoves::Make(g_moveSettings);
    char moves[400];
    hudmoves::Describe(g_moves, g_moveSettings, moves, sizeof(moves));
    Log("game hud: in the eyes out of a fight (game_hud.txt top_band_down %.2f, top_right_in %.1f, title_scale "
        "%.2f): %s",
        hudmoves::BandDown(g_moveSettings.topBandDown), hudmoves::RightIn(g_moveSettings.topRightIn),
        hudmoves::TitleScale(g_moveSettings.titleScale), moves);
    const hudmoves::Move region =
        hudmoves::RegionMove(g_moveSettings.regionU, g_moveSettings.regionV, g_moveSettings.titleScale);
    if (region.on) {
        Log("game hud: a place's name (u %.2f-%.2f v %.2f-%.2f where the game draws it) drawn at u %.2f-%.2f v "
            "%.2f-%.2f, %.2f of its size (game_hud.txt region_to %.2f %.2f, title_scale)",
            region.src.u0, region.src.u1, region.src.v0, region.src.v1, region.dst.u0, region.dst.u1, region.dst.v0,
            region.dst.v1, region.scale, g_moveSettings.regionU, g_moveSettings.regionV);
    } else {
        Log("game hud: a place's name where the game draws it (game_hud.txt region_to 0 0)");
    }
    g_cutInk = config.cutInk;
    g_cutBar = config.cutBar;
    char rects[400];
    int n = 0;
    for (const hudhealth::Rect& r : hudhealth::kKeep) {
        if (n < 0 || n >= static_cast<int>(sizeof(rects))) break;
        n += std::snprintf(rects + n, sizeof(rects) - n, "%s%s u %.2f-%.2f %s %.3f-%.3f (%s)", n ? "; " : "", r.name,
                           r.u0, r.u1, r.bottom ? "widths up" : "v", r.a, r.b,
                           r.gate == hudhealth::Gate::Cover ? "cover" : r.gate == hudhealth::Gate::Ink ? "ink" : "all");
    }
    Log("game hud: the quad's tight cutouts (game_hud.txt cut_ink %.2f, cut_bar %.2f; 0: none): %s", g_cutInk, g_cutBar,
        rects);
}

// The shaders: shaders/hud.hlsl (render/ShaderSet.h), DXIL built with the mod. They used to be
// compiled here from HLSL to DXBC at run time, with a branch, which is what a tester's NVIDIA
// driver overflowed its compiler's stack on (2026-12-03).
bool CreatePipeline(DXGI_FORMAT format) {
    HRESULT hr = S_OK;
    ID3DBlob* error = nullptr;
    // t0: the game's image; t1: the same from before its UI pass (render/HudSplit.h), in a
    // table of its own because the two are not next to each other in the heap; b0: 16 numbers.
    // All seen by the vertex shader too: it finds the wash (HudLayout.h FitWash) once for the
    // image, at its probes.
    D3D12_DESCRIPTOR_RANGE ranges[2]{};
    ranges[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    ranges[0].NumDescriptors = 1;
    ranges[0].BaseShaderRegister = 0;
    ranges[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    ranges[1].NumDescriptors = 1;
    ranges[1].BaseShaderRegister = 1;
    D3D12_ROOT_PARAMETER parameter[3]{};
    parameter[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameter[0].DescriptorTable.NumDescriptorRanges = 1;
    parameter[0].DescriptorTable.pDescriptorRanges = &ranges[0];
    parameter[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    parameter[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter[1].Constants.ShaderRegister = 0;
    parameter[1].Constants.Num32BitValues = kConstants;
    parameter[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    parameter[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameter[2].DescriptorTable.NumDescriptorRanges = 1;
    parameter[2].DescriptorTable.pDescriptorRanges = &ranges[1];
    parameter[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 3;
    rootDesc.pParameters = parameter;
    rootDesc.NumStaticSamplers = 1;
    rootDesc.pStaticSamplers = &sampler;
    ID3DBlob* signature = nullptr;
    hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature,
                                     &error);
    if (FAILED(hr) || FAILED(hr = g_device->CreateRootSignature(
                                 0, signature->GetBufferPointer(), signature->GetBufferSize(),
                                 IID_PPV_ARGS(&g_root)))) {
        Log("hud: root signature failed (0x%08X)", static_cast<unsigned>(hr));
        if (error) error->Release();
        if (signature) signature->Release();
        return false;
    }
    signature->Release();

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_root;
    pso.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = format;
    pso.SampleDesc = {1, 0};
    shaders::Kind kind = shaders::Kind::Dxil;
    const char* step = "pipeline";
    hr = shaders::CreatePipeline(g_device, pso, "hud", &g_pso, &kind, &step);
    if (FAILED(hr)) {
        Log("hud: %s failed (0x%08X)", step, static_cast<unsigned>(hr));
        return false;
    }
    Log("hud: pipeline ready (shaders %s)", shaders::KindName(kind));
    return true;
}

// hud.hlsl's pipeline again, blending its premultiplied output over the eye: the world stays
// where the UI drew nothing, and the eye's alpha is kept.
bool CreateEyePipeline() {
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_root;
    D3D12_RENDER_TARGET_BLEND_DESC& blend = pso.BlendState.RenderTarget[0];
    blend.BlendEnable = TRUE;
    blend.SrcBlend = D3D12_BLEND_ONE;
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
    pso.RTVFormats[0] = g_format;
    pso.SampleDesc = {1, 0};
    shaders::Kind kind = shaders::Kind::Dxil;
    const char* step = "pipeline";
    const HRESULT hr = shaders::CreatePipeline(g_device, pso, "hud", &g_eyePso, &kind, &step);
    if (FAILED(hr)) {
        Log("hud: the eyes' UI %s failed (0x%08X): the eyes stay without the game's UI", step,
            static_cast<unsigned>(hr));
        g_eyePso = nullptr;
        return false;
    }
    Log("hud: the eyes' UI pipeline ready (shaders %s)", shaders::KindName(kind));
    return true;
}

// R6: the mip chain's pipeline (shaders/hud_mip.hlsl): one SRV table, the level to sample, and
// a linear sampler.
bool CreateMipPipeline() {
    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    range.BaseShaderRegister = 0;
    D3D12_ROOT_PARAMETER parameters[2]{};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[0].DescriptorTable.NumDescriptorRanges = 1;
    parameters[0].DescriptorTable.pDescriptorRanges = &range;
    parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[1].Constants = {0, 0, 2};  // b0: the level to sample (lod), and the share (fade)
    parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 2;
    rootDesc.pParameters = parameters;
    rootDesc.NumStaticSamplers = 1;
    rootDesc.pStaticSamplers = &sampler;
    ID3DBlob* signature = nullptr;
    ID3DBlob* error = nullptr;
    HRESULT hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &error);
    if (SUCCEEDED(hr)) {
        hr = g_device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
                                           IID_PPV_ARGS(&g_mipRoot));
    }
    if (error) error->Release();
    if (signature) signature->Release();
    if (FAILED(hr)) {
        Log("hud: the mip chain's root signature failed (0x%08X): one level", static_cast<unsigned>(hr));
        g_mipRoot = nullptr;
        return false;
    }
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_mipRoot;
    pso.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = g_format;
    pso.SampleDesc = {1, 0};
    shaders::Kind kind = shaders::Kind::Dxil;
    const char* step = "pipeline";
    hr = shaders::CreatePipeline(g_device, pso, "hud_mip", &g_mipPso, &kind, &step);
    if (FAILED(hr)) {
        Log("hud: the mip chain's %s failed (0x%08X): one level", step, static_cast<unsigned>(hr));
        g_mipPso = nullptr;
        g_mipRoot->Release();
        g_mipRoot = nullptr;
        return false;
    }
    Log("hud: the mip chain's pipeline ready (shaders %s)", shaders::KindName(kind));
    return true;
}

// The linger's pipeline (HudSingle.h Presence): hud_mip.hlsl on the mip chain's root, blending a held
// copy UNDER the live image (premultiplied: dst + src * (1 - dst.a)), so whatever the game still
// draws stays on top. Made the first time it is needed; a failure leaves the HUD without a linger.
bool CreateLingerPipeline() {
    if (!g_mipRoot) return false;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_mipRoot;
    D3D12_RENDER_TARGET_BLEND_DESC& blend = pso.BlendState.RenderTarget[0];
    blend.BlendEnable = TRUE;
    blend.SrcBlend = D3D12_BLEND_INV_DEST_ALPHA;
    blend.DestBlend = D3D12_BLEND_ONE;
    blend.BlendOp = D3D12_BLEND_OP_ADD;
    blend.SrcBlendAlpha = D3D12_BLEND_INV_DEST_ALPHA;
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
    pso.RTVFormats[0] = g_format;
    pso.SampleDesc = {1, 0};
    shaders::Kind kind = shaders::Kind::Dxil;
    const char* step = "pipeline";
    const HRESULT hr = shaders::CreatePipeline(g_device, pso, "hud_mip", &g_lingerPso, &kind, &step);
    if (FAILED(hr)) {
        Log("hud: the linger's %s failed (0x%08X): the HUD goes when the game fades it", step,
            static_cast<unsigned>(hr));
        g_lingerPso = nullptr;
        return false;
    }
    Log("hud: the linger's pipeline ready (shaders %s)", shaders::KindName(kind));
    return true;
}

void DestroyHeld() {
    for (ID3D12Resource*& r : g_held) {
        if (r) r->Release();
        r = nullptr;
    }
    if (g_heldSrvHeap) g_heldSrvHeap->Release();
    g_heldSrvHeap = nullptr;
    g_heldSlot = g_pendingSlot = g_copySlot = -1;
    g_presence.lingering = false;
    g_presence.armed = false;
}

// The linger's copies at the runtime image's size and format (the swapchain's own texture format,
// typeless or not: CopyResource needs it; the SRVs read it as g_format). False (none kept) on failure.
bool MakeHeld() {
    DestroyHeld();
    if (g_images.empty() || !g_images[0].texture) return false;
    D3D12_RESOURCE_DESC desc = g_images[0].texture->GetDesc();
    desc.Flags = D3D12_RESOURCE_FLAG_NONE;
    desc.MipLevels = 1;
    desc.DepthOrArraySize = 1;
    desc.SampleDesc = {1, 0};
    desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    desc.Alignment = 0;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    for (ID3D12Resource*& r : g_held) {
        if (FAILED(g_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                     D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr,
                                                     IID_PPV_ARGS(&r)))) {
            r = nullptr;
            Log("hud: the linger's copies (%ux%u) failed: the HUD goes when the game fades it", g_width, g_height);
            DestroyHeld();
            return false;
        }
    }
    D3D12_DESCRIPTOR_HEAP_DESC srvDesc{};
    srvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    srvDesc.NumDescriptors = kHeldSlots;
    srvDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(g_device->CreateDescriptorHeap(&srvDesc, IID_PPV_ARGS(&g_heldSrvHeap)))) {
        g_heldSrvHeap = nullptr;
        Log("hud: the linger's SRV heap failed: the HUD goes when the game fades it");
        DestroyHeld();
        return false;
    }
    g_srvSize = g_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    D3D12_CPU_DESCRIPTOR_HANDLE srv = g_heldSrvHeap->GetCPUDescriptorHandleForHeapStart();
    for (ID3D12Resource* r : g_held) {
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = g_format;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.Texture2D.MipLevels = 1;
        g_device->CreateShaderResourceView(r, &view, srv);
        srv.ptr += g_srvSize;
    }
    return true;
}

// The swapchain and its views; the pipelines stay.
void DestroyChain() {
    g_kept = false;  // a new chain has no released image to show again
    DestroyHeld();
    if (g_swapchain != XR_NULL_HANDLE) {
        xrDestroySwapchain(g_swapchain);
        layerstall::Chains().Destroy(layerstall::Chain::Hud);
        g_swapchain = XR_NULL_HANDLE;
    }
    g_images.clear();
    if (g_rtvHeap) {
        g_rtvHeap->Release();
        g_rtvHeap = nullptr;
    }
    if (g_mipSrvHeap) {
        g_mipSrvHeap->Release();
        g_mipSrvHeap = nullptr;
    }
    if (g_innerRtvHeap) {
        g_innerRtvHeap->Release();
        g_innerRtvHeap = nullptr;
    }
    if (g_inner) {
        g_inner->Release();
        g_inner = nullptr;
    }
    g_width = g_height = 0;
    g_innerWidth = g_innerHeight = 0;
    g_lod = 0.0f;
    g_mips = 1;
    g_ready = false;
}

// R6: the mod's own texture at `image`'s drawn size and levels, an RTV for each level, an SRV for
// each level and one for the whole chain. False (and nothing kept) when any of it fails.
bool MakeInner(const vrui::HudImage& image) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = image.width;
    desc.Height = image.height;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = static_cast<UINT16>(image.mips);
    desc.Format = g_format;
    desc.SampleDesc = {1, 0};
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE clear{};
    clear.Format = g_format;
    HRESULT hr = g_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                   D3D12_RESOURCE_STATE_RENDER_TARGET, &clear,
                                                   IID_PPV_ARGS(&g_inner));
    if (FAILED(hr)) {
        Log("hud: the sharp image's texture (%ux%u, %u levels) failed (0x%08X)", image.width, image.height,
            image.mips, static_cast<unsigned>(hr));
        g_inner = nullptr;
        return false;
    }
    D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{};
    rtvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    rtvDesc.NumDescriptors = image.mips;
    D3D12_DESCRIPTOR_HEAP_DESC srvDesc{};
    srvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    srvDesc.NumDescriptors = image.mips + 1;
    srvDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(g_device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&g_innerRtvHeap))) ||
        FAILED(g_device->CreateDescriptorHeap(&srvDesc, IID_PPV_ARGS(&g_mipSrvHeap)))) {
        Log("hud: the sharp image's descriptor heaps failed");
        if (g_innerRtvHeap) g_innerRtvHeap->Release();
        g_innerRtvHeap = nullptr;
        g_mipSrvHeap = nullptr;
        g_inner->Release();
        g_inner = nullptr;
        return false;
    }
    g_rtvSize = g_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    g_srvSize = g_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = g_innerRtvHeap->GetCPUDescriptorHandleForHeapStart();
    D3D12_CPU_DESCRIPTOR_HANDLE srv = g_mipSrvHeap->GetCPUDescriptorHandleForHeapStart();
    for (uint32_t m = 0; m <= image.mips; ++m) {
        if (m < image.mips) {
            D3D12_RENDER_TARGET_VIEW_DESC view{};
            view.Format = g_format;
            view.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
            view.Texture2D.MipSlice = m;
            g_device->CreateRenderTargetView(g_inner, &view, rtv);
            rtv.ptr += g_rtvSize;
        }
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = g_format;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.Texture2D.MostDetailedMip = m < image.mips ? m : 0;  // the last: the whole chain
        view.Texture2D.MipLevels = m < image.mips ? 1 : image.mips;
        g_device->CreateShaderResourceView(g_inner, &view, srv);
        srv.ptr += g_srvSize;
    }
    g_innerWidth = image.width;
    g_innerHeight = image.height;
    g_mips = image.mips;
    g_lod = image.lod;
    return true;
}

// The runtime's swapchain at `image`'s swap size with ONE level and an RTV for each image; for the
// sharp image also the mod's own texture it is filled from (MakeInner). Without the mip
// pipeline or that texture, the sharp image is drawn straight into the swapchain (one level).
bool MakeChain(const vrui::HudImage& image, bool sharp) {
    DestroyChain();
    if (!image.swapWidth || !image.swapHeight) return false;
    if ((sharp || Single()) && !g_mipTried) {  // the single quad's linger uses it too
        g_mipTried = true;
        CreateMipPipeline();
    }
    XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    info.format = static_cast<int64_t>(g_format);
    info.sampleCount = 1;
    info.width = image.swapWidth;
    info.height = image.swapHeight;
    info.faceCount = 1;
    info.arraySize = 1;
    info.mipCount = 1;
    XrResult result = xrCreateSwapchain(g_session, &info, &g_swapchain);
    if (XR_FAILED(result)) {
        Log("hud: swapchain failed (%d)", static_cast<int>(result));
        g_swapchain = XR_NULL_HANDLE;
        return false;
    }
    layerstall::Chains().Create(layerstall::Chain::Hud);
    uint32_t count = 0;
    result = xrEnumerateSwapchainImages(g_swapchain, 0, &count, nullptr);
    if (XR_SUCCEEDED(result) && count) {
        g_images.assign(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
        result = xrEnumerateSwapchainImages(g_swapchain, count, &count,
                                            reinterpret_cast<XrSwapchainImageBaseHeader*>(g_images.data()));
    }
    if (XR_FAILED(result) || !count) {
        Log("hud: swapchain images failed (%d)", static_cast<int>(result));
        DestroyChain();
        return false;
    }
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    heapDesc.NumDescriptors = count;
    if (FAILED(g_device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&g_rtvHeap)))) {
        Log("hud: RTV heap failed");
        DestroyChain();
        return false;
    }
    g_rtvSize = g_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = g_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    for (const XrSwapchainImageD3D12KHR& im : g_images) {
        D3D12_RENDER_TARGET_VIEW_DESC desc{};
        desc.Format = g_format;
        desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        g_device->CreateRenderTargetView(im.texture, &desc, rtv);
        rtv.ptr += g_rtvSize;
    }
    const bool inner = sharp && g_mipPso && image.width && image.height && MakeInner(image);
    g_width = image.swapWidth;
    g_height = image.swapHeight;
    g_chainSharp = sharp;
    g_ready = true;
    if (Single() && g_vrUi.hudLinger > 0.0f && g_mipRoot) {
        if (!g_lingerTried) {
            g_lingerTried = true;
            CreateLingerPipeline();
        }
        if (g_lingerPso && MakeHeld()) {
            Log("hud: the linger ready: %d copies of %ux%u (vr_ui.txt hud_linger %.1f s)", kHeldSlots, g_width,
                g_height, g_vrUi.hudLinger);
        }
    }
    if (inner) {
        Log("hud: layer ready %ux%u format=%d images=%u, one level (vr_ui.txt hud_texture sharp: drawn at the "
            "game's %ux%u with %u levels of the mod's own, sampled at level %.2f into the runtime's image)",
            g_width, g_height, static_cast<int>(g_format), count, g_innerWidth, g_innerHeight, g_mips, g_lod);
    } else if (sharp) {
        Log("hud: layer ready %ux%u format=%d images=%u (vr_ui.txt hud_texture sharp without its mip chain: "
            "drawn straight into the runtime's image)",
            g_width, g_height, static_cast<int>(g_format), count);
    } else {
        Log("hud: layer ready %ux%u format=%d images=%u (on with the floating UI or hud.txt)", g_width, g_height,
            static_cast<int>(g_format), count);
    }
    return true;
}

// The image vr_ui.txt asks for: made, or made again when that changes (the game's size, the
// switch). Not while an image is held.
void KeepChain() {
    if (g_acquired || !g_root || g_session == XR_NULL_HANDLE) return;
    const bool sharp = vrui::SharpHud(g_vrUi);
    vrui::HudImage want;
    if (Single()) {
        // The single quad: sized from the headset first, then the game's UI image (HudSingle.h).
        // It waits for both: the views' fov (SetHeadset) and the game's first image.
        if (!g_headsetKnown) return;
        hudsingle::Input in = hudsingle::FromSettings(g_vrUi, g_gameWidth.load(std::memory_order_relaxed),
                                                      g_gameHeight.load(std::memory_order_relaxed), g_headset);
        in.distance = g_settings.distance;  // hud.txt has the last word on these two
        in.tiltDeg = g_settings.tilt;
        // hud_compose auto without hud_gaps: the rows the session never had UI in (of the whole
        // image: only with the whole image as the source).
        const bool wholeSource = in.src[0] == 0.0f && in.src[1] == 0.0f && in.src[2] == 1.0f && in.src[3] == 1.0f;
        // game_hud.txt health (xr/HudHealth.h): the rows of its keep rectangles only, from the first
        // frame; the bottom edge (the health bar) stays where the whole image's was.
        const bool health = HealthOnly();
        in.keepBottom = health;
        if (g_vrUi.hudComposeAuto && in.runCount == 0 && wholeSource) {
            if (health) {
                in.runCount = hudhealth::Runs(hudhealth::WidthOverHeight(in.gameWidth, in.gameHeight), in.runs,
                                              hudsingle::kMostCuts);
            } else {
                for (int i = 0; i < g_runCount; ++i) in.runs[i] = g_runs[i];
                in.runCount = g_runCount;
            }
        }
        const hudsingle::Plan plan = hudsingle::Make(in);
        if (!plan.ok) return;
        g_plan = plan;
        if (!hudsingle::SamePlan(plan, g_planLogged)) {
            g_planLogged = plan;
            char compose[256];
            if (plan.compose.on) {
                int n = std::snprintf(compose, sizeof(compose), "a composite %.3f of the source's height, 1:1, "
                                      "leaving out %s:", plan.compose.height,
                                      health ? "the rows of no health-only rectangle (game_hud.txt health; "
                                               "its bottom edge kept)"
                                             : "the rows never with UI");
                for (int i = 0; i < plan.compose.cuts && n > 0 && n < static_cast<int>(sizeof(compose)); ++i) {
                    n += std::snprintf(compose + n, sizeof(compose) - n, " v %.3f-%.3f", plan.compose.left[i].v0,
                                       plan.compose.left[i].v1);
                }
            } else {
                std::snprintf(compose, sizeof(compose), "the source whole, undistorted (%s)",
                              !g_vrUi.hudComposeAuto ? "hud_compose whole"
                              : health && in.runCount == 0 ? "no rows to leave out on this image's shape"
                              : in.runCount == 0      ? "no rows to leave out yet: the UI's map needs 30 s of HUD"
                                                      : "the rows to leave out are too few");
            }
            Log("hud: one flat quad (vr_ui.txt hud_layout single): source u %.3f-%.3f v %.3f-%.3f of the game's "
                "%ux%u (%.0fx%.0f px, %.3f:1), %.1f x %.1f deg (%s) at %.2f m (%.2f x %.2f m), tilt %.0f deg; "
                "edges side %.1f top %.1f bottom %.1f, corners %.1f deg (limit %.1f: %s); small text about %.2f "
                "deg (%s 0.6); the runtime's image %ux%u for %.1f px/deg, drawn at %ux%u with %u levels "
                "sampled at %.2f (%s); %s",
                plan.src[0], plan.src[2], plan.src[1], plan.src[3], in.gameWidth, in.gameHeight, plan.srcWidthPx,
                plan.srcHeightPx, plan.srcWidthPx / plan.srcHeightPx, plan.widthDeg, plan.heightDeg,
                plan.autoSize ? "auto: the widest in the limit" : "hud_width_deg/hud_height_deg", plan.distance,
                plan.widthM, plan.heightM, plan.tiltDeg, plan.sideDeg, plan.topDeg, plan.bottomDeg, plan.cornerDeg,
                plan.edgeLimitDeg, plan.edgesOk ? "all within" : "PAST IT", plan.textDeg,
                plan.textOk ? "at least" : "under", plan.image.swapWidth, plan.image.swapHeight, plan.pxPerDeg,
                plan.image.width, plan.image.height, plan.image.mips, plan.image.lod,
                sharp ? "hud_texture sharp" : "hud_texture old: drawn straight at the runtime's size",
                compose);
        }
        want = plan.image;
    } else {
        want = sharp ? vrui::SharpHudImage(g_gameWidth.load(std::memory_order_relaxed),
                                           g_gameHeight.load(std::memory_order_relaxed), g_eyeWidth, g_eyeHeight)
                     : vrui::OldHudImage(g_eyeWidth, g_eyeHeight);
    }
    if (!want.width) return;  // the sharp image waits for the game's first image
    const bool same = want.width == g_chainWanted.width && want.height == g_chainWanted.height &&
                      want.mips == g_chainWanted.mips && want.swapWidth == g_chainWanted.swapWidth &&
                      want.swapHeight == g_chainWanted.swapHeight && sharp == g_chainSharp;
    if (same && (g_ready || g_chainFailed)) return;
    if (g_ready) {
        Log("hud: the HUD's image changes from %ux%u to %ux%u (drawn at %ux%u, %u levels)%s", g_width, g_height,
            want.swapWidth, want.swapHeight, want.width, want.height, want.mips,
            sharp ? " (vr_ui.txt hud_texture sharp)" : " (as before)");
    }
    g_chainWanted = want;
    g_chainSharp = sharp;
    g_chainFailed = !MakeChain(want, sharp);
    g_anchor = hud::Anchor{};
}

void DestroyProbe() {
    if (g_probeReadback && g_probeMapped) g_probeReadback->Unmap(0, nullptr);
    g_probeMapped = nullptr;
    if (g_probeReadback) g_probeReadback->Release();
    g_probeReadback = nullptr;
    if (g_probeTarget) g_probeTarget->Release();
    g_probeTarget = nullptr;
    if (g_probeRtvHeap) g_probeRtvHeap->Release();
    g_probeRtvHeap = nullptr;
    if (g_probePso) g_probePso->Release();
    g_probePso = nullptr;
    g_probeFrames = 0;
    g_hold = hud::CrossHold{};
    g_notice = hud::NoticeHold{};
    g_heldBits = 0;
    g_lastProbe.QuadPart = 0;
}

void DestroyMap() {
    if (g_mapReadback && g_mapMapped) g_mapReadback->Unmap(0, nullptr);
    g_mapMapped = nullptr;
    if (g_mapReadback) g_mapReadback->Release();
    g_mapReadback = nullptr;
    if (g_mapTarget) g_mapTarget->Release();
    g_mapTarget = nullptr;
    if (g_mapRtvHeap) g_mapRtvHeap->Release();
    g_mapRtvHeap = nullptr;
    if (g_mapPso) g_mapPso->Release();
    g_mapPso = nullptr;
    g_mapDraws = 0;
    g_mapLast.QuadPart = 0;
    g_mapSinceLog = 0.0f;
    g_map.Reset();
}

bool CreateMap() {
    const DXGI_FORMAT format = DXGI_FORMAT_R32_FLOAT;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = hud::kMapCols;
    desc.Height = hud::kMapRows;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = format;
    desc.SampleDesc = {1, 0};
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    HRESULT hr = g_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                   D3D12_RESOURCE_STATE_RENDER_TARGET, nullptr,
                                                   IID_PPV_ARGS(&g_mapTarget));
    if (SUCCEEDED(hr)) {
        heap.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC buffer{};
        buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        buffer.Width = kMapSlotBytes * 2;
        buffer.Height = 1;
        buffer.DepthOrArraySize = 1;
        buffer.MipLevels = 1;
        buffer.SampleDesc = {1, 0};
        buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        hr = g_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer,
                                               D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                               IID_PPV_ARGS(&g_mapReadback));
    }
    void* mapped = nullptr;
    if (SUCCEEDED(hr)) hr = g_mapReadback->Map(0, nullptr, &mapped);
    if (SUCCEEDED(hr)) {
        g_mapMapped = static_cast<const unsigned char*>(mapped);
        D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
        heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        heapDesc.NumDescriptors = 1;
        hr = g_device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&g_mapRtvHeap));
    }
    if (SUCCEEDED(hr)) {
        g_device->CreateRenderTargetView(g_mapTarget, nullptr, g_mapRtvHeap->GetCPUDescriptorHandleForHeapStart());
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
        pso.pRootSignature = g_root;
        pso.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        pso.SampleMask = UINT_MAX;
        pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        pso.RasterizerState.DepthClipEnable = TRUE;
        pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pso.NumRenderTargets = 1;
        pso.RTVFormats[0] = format;
        pso.SampleDesc = {1, 0};
        shaders::Kind kind = shaders::Kind::Dxil;
        const char* step = "pipeline";
        hr = shaders::CreatePipeline(g_device, pso, "hud", &g_mapPso, &kind, &step);
        if (FAILED(hr)) g_mapPso = nullptr;
    }
    if (FAILED(hr)) {
        Log("hud: the UI's map failed (0x%08X): no map in the log", static_cast<unsigned>(hr));
        DestroyMap();
        return false;
    }
    Log("hud: the UI's map ready (%dx%d cells, read once a second, logged every %.0f s; ui_map = 0 in hud.txt "
        "leaves it out)",
        hud::kMapCols, hud::kMapRows, hud::kMapLogS);
    return true;
}

// The UI's map for this frame, once a second: the last drawing read (a second old, done on the
// GPU), then a new one drawn and copied. Every kMapLogS s the map and the parts' cut edges are
// logged. The root signature, heaps and tables are set; the caller sets its own target after.
// One reading of the UI's map for the single quad: the session's rows (the composite), and the
// HUD coming and going (the linger, the come-round). The image copied with this reading
// (g_pendingSlot) is held when the reading says it was whole.
void ReadSingle(const float* cells, int stride) {
    int lit = 0;
    bool wash = false;
    float intensity = hudsingle::Intensity(cells, stride, &lit, &wash);  // the wash: the whole image's
    // game_hud.txt health (xr/HudHealth.h): the HUD is what the quad keeps. Only the kept share of
    // each cell counts for its presence (the linger, the come-round); its composite is its own
    // rectangles' rows (KeepChain), so the session's rows are not gathered.
    static float weights[hud::kMapRows * hud::kMapCols];
    static float weightsFor = -1.0f;
    static float kept[hud::kMapRows * hud::kMapCols];
    if (HealthOnly() && cells && stride >= hud::kMapCols) {
        const float wh = ImageWidthOverHeight();
        if (wh != weightsFor) {
            weightsFor = wh;
            for (int r = 0; r < hud::kMapRows; ++r) {
                for (int c = 0; c < hud::kMapCols; ++c) weights[r * hud::kMapCols + c] = hudhealth::CellKeep(r, c, wh);
            }
        }
        for (int r = 0; r < hud::kMapRows; ++r) {
            for (int c = 0; c < hud::kMapCols; ++c) {
                kept[r * hud::kMapCols + c] = cells[r * stride + c] * weights[r * hud::kMapCols + c];
            }
        }
        cells = kept;
        stride = hud::kMapCols;
        intensity = hudsingle::Intensity(cells, stride, nullptr, nullptr);
    }
    if (!HealthOnly() &&
        (g_rows.Add(cells, stride) || (g_rows.readings == hudsingle::kLeastReadings && !wash))) {
        hudsingle::Run runs[hudsingle::kMostCuts];
        const int n = hudsingle::EmptyRuns(g_rows, runs, hudsingle::kMostCuts);
        bool same = n == g_runCount;
        for (int i = 0; same && i < n; ++i) same = runs[i].v0 == g_runs[i].v0 && runs[i].v1 == g_runs[i].v1;
        if (!same) {
            char text[160];
            int k = 0;
            text[0] = '\0';
            for (int i = 0; i < n && k >= 0 && k < static_cast<int>(sizeof(text)); ++i) {
                k += std::snprintf(text + k, sizeof(text) - k, " v %.2f-%.2f", runs[i].v0, runs[i].v1);
            }
            Log("hud: the single quad's composite leaves out%s%s (rows never with UI in %d readings; a row once "
                "seen stays; vr_ui.txt hud_compose whole keeps the whole image)",
                n ? text : " nothing", n ? "" : " (UI in every part of the image)", g_rows.readings);
            for (int i = 0; i < n; ++i) g_runs[i] = runs[i];
            g_runCount = n;
        }
    }
    if (wash) {
        g_pendingSlot = -1;  // its copy is a menu, a fade or a wash: never held
        return;
    }
    const hudsingle::Presence::Step step =
        g_presence.Reading(intensity, hudsingle::kMapEverSingleS, g_vrUi.hudLinger);
    if (step.hold && g_pendingSlot >= 0) g_heldSlot = g_pendingSlot;
    if (step.lingerStart) {
        Log("hud: the game fades its HUD (intensity %.1f of a peak %.1f): the last whole image held %.1f s "
            "(vr_ui.txt hud_linger; linger %d)",
            intensity, g_presence.peak, g_vrUi.hudLinger, g_presence.lingers);
    }
    if (step.lingerBack) Log("hud: the game's HUD is back (intensity %.1f): the held image let go", intensity);
    if (step.comeRound) {
        g_comeRound = true;
        Log("hud: the game's HUD is back after %.1f s with nothing on the quad: it comes round in front of the "
            "head (%d)",
            hudsingle::kAbsentS, g_presence.rounds);
    }
}

void MapUi(ID3D12GraphicsCommandList* list, const float constants[kConstants]) {
    if (!g_settings.uiMap) return;
    if (!g_mapTried) {
        g_mapTried = true;
        CreateMap();
    }
    if (!g_mapPso) return;
    LARGE_INTEGER frequency{}, now{};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    if (g_mapLast.QuadPart != 0) {
        const float dt = static_cast<float>(static_cast<double>(now.QuadPart - g_mapLast.QuadPart) /
                                            static_cast<double>(frequency.QuadPart));
        if (dt < (Single() ? hudsingle::kMapEverSingleS : hud::kMapEverS)) return;
        g_mapSinceLog += dt < 5.0f ? dt : 5.0f;
    }
    g_mapLast = now;
    const int slot = static_cast<int>(g_mapDraws % 2);
    if (g_mapDraws >= 1) {
        const int last = 1 - slot;
        const float* cells = reinterpret_cast<const float*>(g_mapMapped + last * kMapSlotBytes);
        const int stride = static_cast<int>(kMapRowPitch / sizeof(float));
        g_map.Add(cells, stride);
        if (Single()) ReadSingle(cells, stride);
    }
    // The single quad's linger: this frame's runtime image is copied (end of Record) for the
    // reading drawn now, into a slot that is neither held nor waiting.
    g_copySlot = -1;
    if (Single() && g_heldSrvHeap && g_lingerPso) {
        for (int i = 0; i < kHeldSlots; ++i) {
            if (i != g_heldSlot && i != g_pendingSlot) {
                g_copySlot = i;
                break;
            }
        }
        g_pendingSlot = g_copySlot;
    }
    if (g_mapSinceLog >= hud::kMapLogS && g_map.readings > 0) {
        g_mapSinceLog = 0.0f;
        char text[hud::kMapCols * hud::kMapRows / 4 + hud::kMapRows];
        hud::MapText(g_map, text, sizeof(text));
        Log("hud: the UI's map (%ux%u image, %d readings; '#' UI most of the time, ':' often, '.' at times; rows "
            "top to bottom): %s",
            g_gameWidth.load(std::memory_order_relaxed), g_gameHeight.load(std::memory_order_relaxed),
            g_map.readings, text);
        float l0 = 0, l1 = 0, r0 = 0, r1 = 0, m0 = 0, m1 = 0;
        hud::MapRowsWithUi(g_map, 0.0f, 0.32f, hud::kMapCutLeast, &l0, &l1);
        hud::MapRowsWithUi(g_map, 0.68f, 1.0f, hud::kMapCutLeast, &r0, &r1);
        hud::MapRowsWithUi(g_map, 0.32f, 0.68f, hud::kMapCutLeast, &m0, &m1);
        Log("hud: the UI's rows (v, UI at least %.0f%% of the time): left band %.2f-%.2f, middle %.2f-%.2f, right "
            "band %.2f-%.2f (-1: none)",
            100.0f * hud::kMapCutLeast, l0, l1, m0, m1, r0, r1);
        // The single flat quad's research (docs/VR-UI-SINGLE-QUAD.md): the UI's box and the
        // hollow middle a cropped source rectangle could leave out.
        const hud::MapExtent box = hud::MapBox(g_map, hud::kMapCutLeast);
        const hud::MapExtent any = hud::MapBox(g_map, 1.0e-6f);
        Log("hud: the UI's box (UI at least %.0f%% of the time): u %.2f-%.2f v %.2f-%.2f, its empty rows v "
            "%.2f-%.2f; UI ever: u %.2f-%.2f v %.2f-%.2f, empty rows v %.2f-%.2f (-1: none; image %ux%u)",
            100.0f * hud::kMapCutLeast, box.u0, box.u1, box.v0, box.v1, box.gap0, box.gap1, any.u0, any.u1,
            any.v0, any.v1, any.gap0, any.gap1, g_gameWidth.load(std::memory_order_relaxed),
            g_gameHeight.load(std::memory_order_relaxed));
        if (g_settings.uiMapFull) {
            char full[hud::kMapCols * hud::kMapRows + hud::kMapRows];
            hud::MapTextFull(g_map, full, sizeof(full));
            Log("hud: the UI's full map (%dx%d cells, one a character, rows top to bottom; hud.txt ui_map_full): %s",
                hud::kMapCols, hud::kMapRows, full);
        }
        const hud::Part* parts = hud::Parts();
        const hud::Part* more[] = {&hud::PromptPart(), &hud::BannerPart(), &hud::PopupPart()};
        int cuts = 0;
        for (int i = 0; i < hud::kParts + 3; ++i) {
            const hud::Part& p = i < hud::kParts ? parts[i] : *more[i - hud::kParts];
            const hud::Cut cut = hud::MapCut(g_map, p);
            if (cut.share < 0.25f) continue;
            ++cuts;
            Log("hud: the UI's map: the %s part (u %.2f-%.2f v %.2f-%.2f) cuts UI in two along its %s edge "
                "(%.0f%% of it)",
                p.name, p.u0, p.u1, p.v0, p.v1, cut.edge, 100.0f * cut.share);
        }
        if (!cuts) Log("hud: the UI's map: no part cuts UI in two");
        // game_hud.txt top_band_down, top_right_in (xr/HudMoves.h): the UI inside each moved rectangle
        // and just outside it (an element the rectangle cuts in two: 'spill').
        if (g_moves.Any()) {
            const hudmoves::Rect* rects[hudmoves::kMoves] = {&g_moveSettings.topBand, &g_moveSettings.topRight};
            hudmoves::MapFit fit[hudmoves::kMoves];
            for (int i = 0; i < hudmoves::kMoves; ++i) fit[i] = hudmoves::MapOver(g_map, *rects[i]);
            // A title that would not fit: UI on the map just outside a moved rectangle (the part outside
            // stays where the game drew it, so the title shows cut in two). The map counts any UI at any
            // time, so a marker passing by counts too: a hint for the rectangle words, not proof. (A place's
            // name is not looked at: the bar and the pips lie next to its rectangle by design.)
            for (int i = 0; i < hudmoves::kMoves; ++i) {
                const hudmoves::MapFit& f = fit[i];
                if (!f.spill || !f.lit) continue;
                char sides[80];
                hudmoves::SpillSides(f, sides, sizeof(sides));
                Log("hud: a title may not fit its rectangle: %s (u %.2f-%.2f v %.2f-%.2f) has UI in %d of %d map cells "
                    "just outside it (%s; the part outside is not moved: game_hud.txt %s)",
                    hudmoves::MoveName(i), rects[i]->u0, rects[i]->u1, rects[i]->v0, rects[i]->v1, f.spill, f.ring,
                    sides, i == 0 ? "top_band_rect" : "top_right_rect");
            }
            Log("hud: the moved rectangles on the UI's map: %s (u %.2f-%.2f v %.2f-%.2f) UI in %d of %d cells (u "
                "%.2f-%.2f v %.2f-%.2f), spill %d of %d cells round it; %s (u %.2f-%.2f v %.2f-%.2f) UI in %d of %d "
                "cells (u %.2f-%.2f v %.2f-%.2f), spill %d of %d (-1: none)",
                hudmoves::MoveName(0), rects[0]->u0, rects[0]->u1, rects[0]->v0, rects[0]->v1, fit[0].lit,
                fit[0].cells, fit[0].u0, fit[0].u1, fit[0].v0, fit[0].v1, fit[0].spill, fit[0].ring,
                hudmoves::MoveName(1), rects[1]->u0, rects[1]->u1, rects[1]->v0, rects[1]->v1, fit[1].lit,
                fit[1].cells, fit[1].u0, fit[1].u1, fit[1].v0, fit[1].v1, fit[1].spill, fit[1].ring);
        }
        // game_hud.txt health (xr/HudHealth.h): the map's rows that meet its rectangles, the rectangles
        // drawn in, so a run shows whether each element falls inside its own.
        if (HealthOnly()) {
            char rects[hud::kMapRows * (hud::kMapCols + 1) + 1];
            int first = -1, last = -1;
            hudhealth::MapRectsText(g_map, ImageWidthOverHeight(), rects, sizeof(rects), &first, &last);
            Log("hud: game_hud.txt health's rectangles on the UI's map (rows %d-%d of %d, one character a cell, "
                "rows split by '|'; kept: '#' UI often, '+' at times, 'k' none; dropped: 'X' UI, 'd' none; the "
                "eyes out of a fight: ':' UI, '.' none): %s",
                first, last, hud::kMapRows, rects);
        }
        // The single quad (HudSingle.h): the session's rows with UI and the runs left out.
        if (Single()) {
            int uiRows = 0;
            for (bool b : g_rows.ui) uiRows += b ? 1 : 0;
            Log("hud: the single quad's rows: %d readings (%d a menu, a fade or a wash, skipped), %d of %d map rows "
                "with UI this session, %d run(s) left out; the HUD %s (%d lingers, %d times come round)",
                g_rows.readings, g_rows.skipped, uiRows, hud::kMapRows, g_runCount, g_presence.present ? "up" : "not drawn by the game", g_presence.lingers,
                g_presence.rounds);
        }
        g_map.Reset();
    }
    ++g_mapDraws;
    float map[kConstants];
    std::memcpy(map, constants, sizeof(map));
    FullSource(map);
    map[7] = 4.0f;   // mask.w: the map
    map[11] = 0.0f;  // extra.w: nothing held
    map[17] = 1.0f / hud::kMapCols;
    map[18] = 1.0f / hud::kMapRows;
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = g_mapRtvHeap->GetCPUDescriptorHandleForHeapStart();
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    D3D12_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(hud::kMapCols), static_cast<float>(hud::kMapRows), 0.0f,
                            1.0f};
    D3D12_RECT scissor{0, 0, hud::kMapCols, hud::kMapRows};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    list->SetGraphicsRoot32BitConstants(1, kConstants, map, 0);
    list->SetPipelineState(g_mapPso);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->DrawInstanced(3, 1, 0, 0);
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = g_mapTarget;
    barrier.Transition.Subresource = 0;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    list->ResourceBarrier(1, &barrier);
    D3D12_TEXTURE_COPY_LOCATION dst{};
    dst.pResource = g_mapReadback;
    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint.Offset = static_cast<UINT64>(slot) * kMapSlotBytes;
    dst.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R32_FLOAT;
    dst.PlacedFootprint.Footprint.Width = hud::kMapCols;
    dst.PlacedFootprint.Footprint.Height = hud::kMapRows;
    dst.PlacedFootprint.Footprint.Depth = 1;
    dst.PlacedFootprint.Footprint.RowPitch = static_cast<UINT>(kMapRowPitch);
    D3D12_TEXTURE_COPY_LOCATION src{};
    src.pResource = g_mapTarget;
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    src.SubresourceIndex = 0;
    list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    list->ResourceBarrier(1, &barrier);
}

bool CreateProbe() {
    const DXGI_FORMAT format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = 1;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = format;
    desc.SampleDesc = {1, 0};
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    HRESULT hr = g_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                   D3D12_RESOURCE_STATE_RENDER_TARGET, nullptr,
                                                   IID_PPV_ARGS(&g_probeTarget));
    if (SUCCEEDED(hr)) {
        heap.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC buffer{};
        buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        buffer.Width = kProbeStride * kProbeSlots;
        buffer.Height = 1;
        buffer.DepthOrArraySize = 1;
        buffer.MipLevels = 1;
        buffer.SampleDesc = {1, 0};
        buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        hr = g_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer,
                                               D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                               IID_PPV_ARGS(&g_probeReadback));
    }
    void* mapped = nullptr;
    if (SUCCEEDED(hr)) hr = g_probeReadback->Map(0, nullptr, &mapped);
    if (SUCCEEDED(hr)) {
        g_probeMapped = static_cast<const float*>(mapped);
        D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
        heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        heapDesc.NumDescriptors = 1;
        hr = g_device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&g_probeRtvHeap));
    }
    if (SUCCEEDED(hr)) {
        g_device->CreateRenderTargetView(g_probeTarget, nullptr,
                                         g_probeRtvHeap->GetCPUDescriptorHandleForHeapStart());
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
        pso.pRootSignature = g_root;
        pso.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        pso.SampleMask = UINT_MAX;
        pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        pso.RasterizerState.DepthClipEnable = TRUE;
        pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pso.NumRenderTargets = 1;
        pso.RTVFormats[0] = format;
        pso.SampleDesc = {1, 0};
        shaders::Kind kind = shaders::Kind::Dxil;
        const char* step = "pipeline";
        hr = shaders::CreatePipeline(g_device, pso, "hud", &g_probePso, &kind, &step);
        if (FAILED(hr)) g_probePso = nullptr;
    }
    if (FAILED(hr)) {
        Log("hud: the card's probe failed (0x%08X): regions move frame by frame, cards stay in "
            "the eyes", static_cast<unsigned>(hr));
        DestroyProbe();
        return false;
    }
    Log("hud: the card's probe ready (held %d frames late)", kProbeSlots - 1);
    return true;
}

// The probe's draw and copy for this frame, and the hold from kProbeSlots - 1 frames ago:
// the held bits for the shader (extra.w). The root signature, heaps and tables are set.
int Probe(ID3D12GraphicsCommandList* list, const float constants[kConstants]) {
    if (!g_probeTried) {
        g_probeTried = true;
        CreateProbe();
    }
    if (!g_probePso) return 0;
    LARGE_INTEGER frequency{}, now{};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    float dt = 0.0f;
    if (g_lastProbe.QuadPart != 0) {
        dt = static_cast<float>(static_cast<double>(now.QuadPart - g_lastProbe.QuadPart) /
                                static_cast<double>(frequency.QuadPart));
    }
    g_lastProbe = now;
    const int slot = static_cast<int>(g_probeFrames % kProbeSlots);
    if (g_probeFrames >= kProbeSlots - 1) {
        // The oldest slot: written kProbeSlots - 1 frames ago (the GPU is done with it by then).
        const int oldest = static_cast<int>((g_probeFrames + 1) % kProbeSlots);
        const float* sums = g_probeMapped + oldest * (kProbeStride / sizeof(float));
        const float banner = sums[0] == sums[0] ? sums[0] : 0.0f;
        const float popup = sums[1] == sums[1] ? sums[1] : 0.0f;
        const int before = g_hold.held;
        g_hold.Update(hud::Crossings(banner, popup), dt, g_settings.cardHold,
                      g_settings.cardFrames);
        if ((before & hud::kCrossCard) != (g_hold.held & hud::kCrossCard)) {
            Log("hud: a card %s (pop-ups' crossings %.1f, banner's %.1f)",
                (g_hold.held & hud::kCrossCard) ? "held on its own quad" : "gone (held time over)",
                popup, banner);
        }
        // A notice that never goes (HudLayout.h NoticeHold): the banner region's cover and
        // signature, the same picture for notice_max s.
        const float cover = sums[2] == sums[2] ? sums[2] : 0.0f;
        const float weighted = sums[3] == sums[3] ? sums[3] : 0.0f;
        const bool wasOff = g_notice.off;
        const float ageBefore = g_notice.age;
        g_notice.Update(cover, weighted, dt, g_settings.noticeMax);
        // For the next session's reading (2026-12-10: it never fired, and nothing said why): once
        // every 30 s, what the probe saw in the banner's region.
        static float sinceLine = 0.0f;
        sinceLine += dt;
        if (sinceLine >= 30.0f && !g_notice.off && g_settings.noticeMax > 0.0f) {
            sinceLine = 0.0f;
            Log("hud: the banner's region: cover %.1f of %d points (under %.0f: nothing), "
                "signature %.3f, the same picture for %.1f s (was %.1f)",
                cover, hud::kNoticeGrid * hud::kNoticeGrid, hud::kNoticeLeast,
                cover > 0.0f ? weighted / cover : 0.0f, g_notice.age, ageBefore);
        }
        if (wasOff != g_notice.off) {
            if (g_notice.off) {
                Log("hud: a notice in the banner's region stayed the same for %.1f s: taken out of "
                    "the quads and the eyes until it goes or changes (%s; cover %.1f, signature "
                    "%.3f, %d so far; notice_max = 0 in hud.txt keeps it)",
                    g_notice.age,
                    g_notice.card ? "the stuck card's size and place: its rows only"
                                  : "an unknown picture: the whole region",
                    cover, g_notice.signature, g_notice.taken);
            } else {
                Log("hud: the notice taken out of the banner's region %s (cover %.1f, signature "
                    "%.3f)",
                    g_notice.there ? "changed for 0.5 s" : "went", cover,
                    cover > 0.0f ? weighted / cover : 0.0f);
            }
        }
    }
    ++g_probeFrames;
    float probe[kConstants];
    std::memcpy(probe, constants, sizeof(probe));
    FullSource(probe);
    probe[7] = 3.0f;   // mask.w: the probe
    probe[11] = 0.0f;  // extra.w: nothing held
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = g_probeRtvHeap->GetCPUDescriptorHandleForHeapStart();
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    D3D12_VIEWPORT viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f};
    D3D12_RECT scissor{0, 0, 1, 1};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    list->SetGraphicsRoot32BitConstants(1, kConstants, probe, 0);
    list->SetPipelineState(g_probePso);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->DrawInstanced(3, 1, 0, 0);
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = g_probeTarget;
    barrier.Transition.Subresource = 0;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    list->ResourceBarrier(1, &barrier);
    D3D12_TEXTURE_COPY_LOCATION dst{};
    dst.pResource = g_probeReadback;
    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint.Offset = static_cast<UINT64>(slot) * kProbeStride;
    dst.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    dst.PlacedFootprint.Footprint.Width = 1;
    dst.PlacedFootprint.Footprint.Height = 1;
    dst.PlacedFootprint.Footprint.Depth = 1;
    dst.PlacedFootprint.Footprint.RowPitch = D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;
    D3D12_TEXTURE_COPY_LOCATION src{};
    src.pResource = g_probeTarget;
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    src.SubresourceIndex = 0;
    list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    list->ResourceBarrier(1, &barrier);
    int bits = g_hold.held;
    if (g_settings.cardScale > 0.0f) bits |= 8;  // the card on its own quad
    if (g_notice.off) bits |= 16;                // a notice that never goes, taken out
    if (g_notice.off && g_notice.card) bits |= 32;  // the stuck card: only its rows
    return bits;
}

// vr_ui.txt, read again when it changes (the caller looks once a second). True when it did.
bool ReadVrUi() {
    static FILETIME lastWrite{};
    static bool lastThere = false;
    static bool read = false;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const bool there = !g_dir.empty() &&
                       GetFileAttributesExW((g_dir + vrui::kSwitchFile).c_str(), GetFileExInfoStandard, &data) != 0;
    const FILETIME stamp = there ? data.ftLastWriteTime : FILETIME{};
    if (read && there == lastThere && CompareFileTime(&stamp, &lastWrite) == 0) return false;
    read = true;
    lastThere = there;
    lastWrite = stamp;
    bool on = false;
    const std::string text = switches::SwitchText(g_dir, vrui::kSwitchFile, &on);
    g_vrUi = vrui::Parse(on, text);
    const hud::Settings base = vrui::HudBase(g_vrUi);
    if (vrui::Active(g_vrUi)) {
        Log("hud: vr_ui.txt ON: the HUD follows the %s (turn %.0f deg, settle %.1f s, in a fight only "
            "past %.0f deg), the game's image %.0f deg wide, no quad over %.0f deg above the horizon%s",
            g_vrUi.body ? "body (yaw only, a dashboard under the horizon)" : "head (as before)",
            base.threshold, base.reanchor, base.fightTurn, base.size, base.upMax,
            g_vrUi.understood ? "" : "; some words not understood (see docs/MOD-SETTINGS.md)");
        Log("hud: vr_ui.txt the single quad: %s; leans %.2f of the head's turn (%.2f in a fight), at most %.0f deg, "
            "eased %.1f s, yaw only; linger %.1f s; the game's prompt line %s",
            g_vrUi.hudSingle ? "on" : "off (hud_layout parts)", g_vrUi.hudHeadFollow, g_vrUi.hudHeadFollowFight,
            g_vrUi.hudHeadMax, hudsingle::kLeadSmoothS, g_vrUi.hudLinger,
            g_vrUi.vrPrompts ? "in the mod's VR words on the strip (prompts vr)" : "on the HUD as the game draws it");
    } else {
        Log("hud: vr_ui.txt %s: the HUD as before (hud.txt and its defaults)", there ? "says off" : "not there");
    }
    return true;
}

void ReadSettings() {
    switches::Stream file(g_dir, L"hud.txt", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    g_settings = hud::Parse(text, vrui::HudBase(g_vrUi));
    Log("hud: settings distance=%.2f m size=%.0f deg band=%.2f opacity=%.2f key=%.2f "
        "reanchor=%.1f s threshold=%.0f deg smooth=%.2f s tilt=%.0f deg follow_pitch=%d "
        "layout=%s spread=%.2f bottom=%.0f deg top=%.0f deg mask=%.3f full_layer=%d "
        "prompts=%d fight_clean=%d fight_radius=%.0f m prompts_ease=%.2f s card_scale=%.2f "
        "card_hold=%.2f s card_frames=%d stall_guard=%d notice_max=%.0f s fight_turn=%.0f deg "
        "up_max=%.0f deg ui_map=%d",
        g_settings.distance, g_settings.size, g_settings.band, g_settings.opacity,
        g_settings.key, g_settings.reanchor, g_settings.threshold, g_settings.smooth,
        g_settings.tilt, g_settings.followPitch ? 1 : 0,
        g_settings.layout == hud::kLayoutSingle ? "single" : (g_settings.layout ? "parts" : "band"), g_settings.spread, g_settings.bottom,
        g_settings.top, g_settings.mask, g_settings.fullLayer ? 1 : 0,
        g_settings.prompts ? 1 : 0, g_settings.fightClean ? 1 : 0, g_settings.fightRadius,
        g_settings.promptsEase, g_settings.cardScale, g_settings.cardHold,
        g_settings.cardFrames, g_settings.stallGuard ? 1 : 0, g_settings.noticeMax,
        g_settings.fightTurn, g_settings.upMax, g_settings.uiMap ? 1 : 0);
}

}  // namespace

bool Create(ID3D12Device* device, XrSession session, DXGI_FORMAT format, uint32_t eyeWidth,
            uint32_t eyeHeight, const std::wstring& dir) {
    if (g_root || !device || session == XR_NULL_HANDLE || !eyeWidth || !eyeHeight) {
        return g_root != nullptr;  // made once (the sharp image's swapchain may come later)
    }
    g_dir = dir;
    g_device = device;
    g_session = session;
    g_eyeWidth = eyeWidth;
    g_eyeHeight = eyeHeight;
    g_format = format;
    if (!CreatePipeline(format)) {
        return false;
    }
    // The swapchain: as before (the eye's shape, at most 1600 wide: the edges are what is read, at
    // about the eye image's own sharpness), or with vr_ui.txt's `hud_texture sharp` the game's own
    // size with a mip chain once its first image is known (KeepChain, from Wanted).
    ReadVrUi();
    g_settings = hud::Parse("", vrui::HudBase(g_vrUi));  // the layout, before hud.txt is read (Wanted)
    if (Single()) {
        Log("hud: vr_ui.txt hud_layout single: the HUD's image is made once the headset's view and the game's "
            "first image are known");
        return true;
    }
    if (!vrui::SharpHud(g_vrUi)) {
        KeepChain();
        return g_ready;
    }
    Log("hud: vr_ui.txt hud_texture sharp: the HUD's image is made at the game's own size once its first "
        "image is known");
    return true;
}

void SetFloating(bool on) {
    if (on != g_floating) {
        g_floating = on;
        Log("hud: the floating UI is %s", on ? "on: the HUD is shown in play" : "off");
        g_anchor = hud::Anchor{};
    }
}

// vr_ui.txt and hud.txt, looked at once a second, read again and logged when they change. From
// Wanted, and from Poll every frame, so a change applies (and its settings line is logged) while
// the HUD is not drawn too (2026-12-16 08:32: the owner's change waited 67 s for the HUD).
static void PollSettings() {
    static uint64_t lastCheck = 0;
    static FILETIME lastWrite{};
    static bool read = false;
    const uint64_t now = GetTickCount64();
    if (now - lastCheck >= 1000) {
        lastCheck = now;
        const bool vrUiChanged = ReadVrUi();
        if (vrUiChanged) g_anchor = hud::Anchor{};
        WIN32_FILE_ATTRIBUTE_DATA data{};
        const bool there = GetFileAttributesExW((g_dir + L"hud.txt").c_str(),
                                                GetFileExInfoStandard, &data) != 0;
        if (there != g_fileThere) {
            g_fileThere = there;
            Log("hud: hud.txt %s", there ? "there" : "gone (the defaults)");
            g_anchor = hud::Anchor{};
            if (!there) {
                // Without the file, the defaults: as an empty hud.txt.
                g_settings = hud::Parse("", vrui::HudBase(g_vrUi));
                lastWrite = {};
            }
        }
        if (there && CompareFileTime(&data.ftLastWriteTime, &lastWrite) != 0) {
            lastWrite = data.ftLastWriteTime;
            ReadSettings();
        } else if (!read || vrUiChanged) {
            ReadSettings();  // logs the defaults once, and again when vr_ui.txt changes
        }
        read = true;
    }
}

void Poll() {
    if (!g_root) return;
    PollGameHud();
    PollSettings();
}

bool Wanted() {
    PollGameHud();
    PollSettings();
    KeepChain();  // R6: the image vr_ui.txt asks for (nothing to do when it is there)
    return (g_floating || g_fileThere) && g_ready;
}

bool Record(ID3D12GraphicsCommandList* list, ID3D12DescriptorHeap* heap,
            D3D12_GPU_DESCRIPTOR_HANDLE source, D3D12_GPU_DESCRIPTOR_HANDLE beforeUi,
            bool haveBeforeUi, float promptShare, const float* tint, bool neutralUi) {
    g_drawn = false;
    g_promptShare = 0.0f;
    g_bannerOn = false;
    g_popupOn = false;
    g_cardOn = false;
    if (!g_ready || !list || !heap || g_acquired) {
        return false;
    }
    uint32_t index = 0;
    XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    XrResult result = xrAcquireSwapchainImage(g_swapchain, &acquire, &index);
    if (XR_FAILED(result)) {
        static uint32_t failures = 0;
        if (++failures <= 3) Log("hud: acquire failed (%d)", static_cast<int>(result));
        return false;
    }
    XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wait.timeout = XR_INFINITE_DURATION;
    result = xrWaitSwapchainImage(g_swapchain, &wait);
    if (XR_FAILED(result)) {
        // An image whose wait failed is not released (as for the eyes).
        static uint32_t failures = 0;
        if (++failures <= 3) Log("hud: wait failed (%d)", static_cast<int>(result));
        return false;
    }
    g_acquired = true;
    g_index = index;
    layerstall::Chains().Acquire(layerstall::Chain::Hud);
    // Acquired in RENDER_TARGET (XR_KHR_D3D12_enable), released in it: no transition.
    D3D12_CPU_DESCRIPTOR_HANDLE swapRtv = g_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    swapRtv.ptr += static_cast<SIZE_T>(index) * g_rtvSize;
    // R6: the sharp HUD is drawn into the mod's own texture (its level 0), the rest straight
    // into the runtime's image.
    const bool inner = g_inner && g_innerRtvHeap && g_mipSrvHeap && g_mipPso;
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv =
        inner ? g_innerRtvHeap->GetCPUDescriptorHandleForHeapStart() : swapRtv;
    const uint32_t drawWidth = inner ? g_innerWidth : g_width;
    const uint32_t drawHeight = inner ? g_innerHeight : g_height;
    list->SetGraphicsRootSignature(g_root);
    ID3D12DescriptorHeap* heaps[] = {heap};
    list->SetDescriptorHeaps(1, heaps);
    list->SetGraphicsRootDescriptorTable(0, source);
    list->SetGraphicsRootDescriptorTable(2, beforeUi);
    // shaders/hud.hlsl: info (band, opacity, key, layout), mask (on, threshold, full layer, -),
    // extra (the prompt line's share: only with the parts and the split's pair), tint (the hit
    // tint guard's colour and level: render/HudTint.h, only with the pair), fit (a see-through
    // grey UI's world kept off the quads: HudLayout.h NeutralUi, with the pair and the guard on).
    const float prompt = g_settings.layout == 1 && haveBeforeUi && promptShare > 0.0f
                             ? (promptShare < 1.0f ? promptShare : 1.0f)
                             : 0.0f;
    const bool guard = haveBeforeUi && tint && tint[3] > 0.0f;
    const bool banner = BannerWanted(haveBeforeUi);
    const bool popup = PopupWanted(haveBeforeUi);
    float constants[kConstants] = {g_settings.band,   g_settings.opacity,
                                 g_settings.key,    static_cast<float>(g_settings.layout),
                                 haveBeforeUi ? 1.0f : 0.0f, g_settings.mask,
                                 g_settings.fullLayer ? 1.0f : 0.0f, 0.0f,
                                 prompt, banner ? 1.0f : 0.0f, popup ? 1.0f : 0.0f, 0.0f,
                                 guard ? tint[0] : 0.0f, guard ? tint[1] : 0.0f,
                                 guard ? tint[2] : 0.0f, guard ? (tint[3] < 1.0f ? tint[3] : 1.0f) : 0.0f,
                                 haveBeforeUi && neutralUi ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f,
                                 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f};
    // The single quad: its source rectangle over the whole target (the probe and the map put
    // 0 0 1 1 back for theirs).
    if (Single()) SetSource(constants, &g_plan);
    SetHealth(constants);  // game_hud.txt health (xr/HudHealth.h)
    LeaveRegion(constants, RegionNow());
    // The single quad's linger clock (HudSingle.h Presence): a gap in the drawing (a menu, a
    // cutscene) ends any linger and counts as the quad empty.
    {
        LARGE_INTEGER frequency{}, now{};
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&now);
        float dt = g_lastRecord.QuadPart
                       ? static_cast<float>(static_cast<double>(now.QuadPart - g_lastRecord.QuadPart) /
                                            static_cast<double>(frequency.QuadPart))
                       : 0.0f;
        g_lastRecord = now;
        if (dt > 0.5f) {
            if (g_presence.lingering) Log("hud: the linger ends: the HUD was not drawn for %.1f s", dt);
            g_presence.Away(dt);
            g_heldSlot = g_pendingSlot = -1;
        } else if (g_presence.Advance(dt, g_vrUi.hudLinger)) {
            Log("hud: the linger ran out (%.1f s): the quad as the game draws it", g_vrUi.hudLinger);
        }
    }
    // The regions held (hud::CrossHold): only with the parts and the split's pair.
    g_heldBits = g_settings.layout == 1 && haveBeforeUi ? Probe(list, constants) : 0;
    if (haveBeforeUi) MapUi(list, constants);  // the UI's map, once a second (hud.txt ui_map)
    constants[11] = static_cast<float>(g_heldBits);
    const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    list->ClearRenderTargetView(rtv, clear, 0, nullptr);
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    D3D12_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(drawWidth),
                            static_cast<float>(drawHeight), 0.0f, 1.0f};
    D3D12_RECT scissor{0, 0, static_cast<LONG>(drawWidth), static_cast<LONG>(drawHeight)};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    list->SetGraphicsRoot32BitConstants(1, kConstants, constants, 0);
    // Which way the HUD is cut, for the log when it changes.
    static int lastWay = -1;
    if (lastWay != (haveBeforeUi ? 1 : 0)) {
        lastWay = haveBeforeUi ? 1 : 0;
        Log("hud: %s", haveBeforeUi ? "only what the game's UI pass drew (the HUD split)"
                                    : "the key (no copy from before the UI pass)");
    }
    list->SetPipelineState(g_pso);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->DrawInstanced(3, 1, 0, 0);
    if (inner) {
        // R6: the levels, each from the one above; then the runtime's one-level image from the
        // whole chain at g_lod (the same 0..1 across both: no flip, no half); the texture goes
        // back to RENDER_TARGET whole.
        list->SetGraphicsRootSignature(g_mipRoot);
        ID3D12DescriptorHeap* mipHeaps[] = {g_mipSrvHeap};
        list->SetDescriptorHeaps(1, mipHeaps);
        list->SetPipelineState(g_mipPso);
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = g_inner;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        D3D12_GPU_DESCRIPTOR_HANDLE srv = g_mipSrvHeap->GetGPUDescriptorHandleForHeapStart();
        const float levelZero[2] = {0.0f, 1.0f};  // lod 0, all of it
        list->SetGraphicsRoot32BitConstants(1, 2, levelZero, 0);
        for (uint32_t m = 1; m < g_mips; ++m) {
            barrier.Transition.Subresource = m - 1;
            list->ResourceBarrier(1, &barrier);
            D3D12_CPU_DESCRIPTOR_HANDLE level = g_innerRtvHeap->GetCPUDescriptorHandleForHeapStart();
            level.ptr += static_cast<SIZE_T>(m) * g_rtvSize;
            list->OMSetRenderTargets(1, &level, FALSE, nullptr);
            const uint32_t w = (g_innerWidth >> m) ? (g_innerWidth >> m) : 1;
            const uint32_t h = (g_innerHeight >> m) ? (g_innerHeight >> m) : 1;
            const D3D12_VIEWPORT vp{0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h), 0.0f, 1.0f};
            const D3D12_RECT rect{0, 0, static_cast<LONG>(w), static_cast<LONG>(h)};
            list->RSSetViewports(1, &vp);
            list->RSSetScissorRects(1, &rect);
            list->SetGraphicsRootDescriptorTable(0, srv);
            list->DrawInstanced(3, 1, 0, 0);
            srv.ptr += g_srvSize;
        }
        barrier.Transition.Subresource = g_mips - 1;  // the last level, drawn above (or level 0)
        list->ResourceBarrier(1, &barrier);
        D3D12_GPU_DESCRIPTOR_HANDLE whole = g_mipSrvHeap->GetGPUDescriptorHandleForHeapStart();
        whole.ptr += static_cast<UINT64>(g_mips) * g_srvSize;
        list->OMSetRenderTargets(1, &swapRtv, FALSE, nullptr);
        const D3D12_VIEWPORT vp{0.0f, 0.0f, static_cast<float>(g_width), static_cast<float>(g_height), 0.0f, 1.0f};
        const D3D12_RECT rect{0, 0, static_cast<LONG>(g_width), static_cast<LONG>(g_height)};
        list->RSSetViewports(1, &vp);
        list->RSSetScissorRects(1, &rect);
        list->SetGraphicsRootDescriptorTable(0, whole);
        const float last[2] = {g_lod, 1.0f};
        list->SetGraphicsRoot32BitConstants(1, 2, last, 0);
        list->DrawInstanced(3, 1, 0, 0);
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        list->ResourceBarrier(1, &barrier);
        list->SetDescriptorHeaps(1, heaps);  // the caller's heap again
    }
    // The single quad's linger: this frame's runtime image copied for the map's reading drawn now
    // (MapUi), and while the game fades its HUD the held copy drawn under the live image.
    if (Single() && g_heldSrvHeap && g_lingerPso && index < g_images.size()) {
        ID3D12Resource* image = g_images[index].texture;
        if (g_copySlot >= 0 && g_held[g_copySlot]) {
            D3D12_RESOURCE_BARRIER b[2]{};
            b[0].Type = b[1].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b[0].Transition.pResource = image;
            b[0].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            b[0].Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
            b[0].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
            b[1].Transition.pResource = g_held[g_copySlot];
            b[1].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            b[1].Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            b[1].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
            list->ResourceBarrier(2, b);
            list->CopyResource(g_held[g_copySlot], image);
            for (D3D12_RESOURCE_BARRIER& x : b) std::swap(x.Transition.StateBefore, x.Transition.StateAfter);
            list->ResourceBarrier(2, b);
            g_copySlot = -1;
        }
        const float fade = g_presence.Fade(g_vrUi.hudLinger);
        if (fade > 0.0f && g_heldSlot >= 0 && g_held[g_heldSlot]) {
            list->SetGraphicsRootSignature(g_mipRoot);
            ID3D12DescriptorHeap* lingerHeaps[] = {g_heldSrvHeap};
            list->SetDescriptorHeaps(1, lingerHeaps);
            list->SetPipelineState(g_lingerPso);
            list->OMSetRenderTargets(1, &swapRtv, FALSE, nullptr);
            const D3D12_VIEWPORT vp{0.0f, 0.0f, static_cast<float>(g_width), static_cast<float>(g_height), 0.0f, 1.0f};
            const D3D12_RECT rect{0, 0, static_cast<LONG>(g_width), static_cast<LONG>(g_height)};
            list->RSSetViewports(1, &vp);
            list->RSSetScissorRects(1, &rect);
            D3D12_GPU_DESCRIPTOR_HANDLE srv = g_heldSrvHeap->GetGPUDescriptorHandleForHeapStart();
            srv.ptr += static_cast<UINT64>(g_heldSlot) * g_srvSize;
            list->SetGraphicsRootDescriptorTable(0, srv);
            const float held[2] = {0.0f, fade};
            list->SetGraphicsRoot32BitConstants(1, 2, held, 0);
            list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            list->DrawInstanced(3, 1, 0, 0);
            list->SetDescriptorHeaps(1, heaps);  // the caller's heap again
        }
    }
    g_drawn = true;
    g_kept = true;
    g_promptShare = prompt;
    // A notice taken out: no banner quad, unless only the card's rows are out (hud.hlsl bit 32).
    g_bannerOn = banner && (!(g_heldBits & 16) || (g_heldBits & 32));
    g_popupOn = popup;
    g_cardOn = (g_heldBits & 8) && (g_heldBits & hud::kCrossCard);
    // The prompt line's quad comes and goes (worldui::PromptLine), for the log.
    static bool promptShown = false;
    if (promptShown != (prompt > 0.0f)) {
        promptShown = prompt > 0.0f;
        Log("hud: the prompt line %s", promptShown
                                           ? "on its quad (a fight, and Jin low on health or downed)"
                                           : "off its quad");
    }
    return true;
}

const hud::Settings& CurrentSettings() { return g_settings; }

ID3D12Resource* DrawnImage(XrSwapchain* chain) {
    if (chain) *chain = g_swapchain;
    if (!g_acquired || !g_drawn || g_index >= g_images.size()) return nullptr;
    return g_images[g_index].texture;
}

XrSwapchain Chain() { return g_swapchain; }

void SetGameSize(uint32_t width, uint32_t height) {
    g_gameWidth.store(width, std::memory_order_relaxed);
    g_gameHeight.store(height, std::memory_order_relaxed);
}

void SetFight(bool fight) { g_fight.store(fight, std::memory_order_relaxed); }

void SetHeadset(uint32_t recommendedWidth, uint32_t recommendedHeight, uint32_t eyeWidth, uint32_t eyeHeight,
                const float fov0[4], const float fov1[4]) {
    if (g_headsetKnown) return;  // once a session: the views' fov does not change
    const hudsingle::Headset h = hudsingle::FromViews(eyeWidth, eyeHeight, fov0, fov1);
    if (!hudsingle::Known(h)) {
        static int told = 0;
        if (++told <= 3) {
            Log("hud: the headset's view not usable (eye %ux%u, fov %.3f %.3f %.3f %.3f): the single quad waits",
                eyeWidth, eyeHeight, fov0[0], fov0[1], fov0[2], fov0[3]);
        }
        return;
    }
    g_headset = h;
    g_headsetKnown = true;
    Log("hud: the headset: recommended eye %ux%u, the eye image %ux%u; fov tangents both eyes see left %.3f right "
        "%.3f up %.3f down %.3f (eye 0 spans %.3f x %.3f); %.1f px/deg at the middle; the single quad's edges and "
        "corners within %.1f deg",
        recommendedWidth, recommendedHeight, eyeWidth, eyeHeight, h.tanLeft, h.tanRight, h.tanUp, h.tanDown, h.spanX,
        h.spanY, hudsingle::PxPerRad(h) * hudsingle::kDeg, hudsingle::EdgeLimitDeg(h));
}

gamehud::Mode GameHudMode() {
    PollGameHud();
    return g_gameHud;
}

bool CardHeld() { return (g_heldBits & hud::kCrossCard) != 0; }

bool RecordEyes(ID3D12GraphicsCommandList* list, ID3D12DescriptorHeap* heap,
                D3D12_GPU_DESCRIPTOR_HANDLE after, D3D12_GPU_DESCRIPTOR_HANDLE before,
                float weight, float mode, const D3D12_VIEWPORT& viewport) {
    if (!g_ready || !list || !heap || !(weight > 0.0f)) {
        return false;
    }
    if (!g_eyeTried) {
        g_eyeTried = true;
        CreateEyePipeline();
    }
    if (!g_eyePso) {
        return false;
    }
    list->SetGraphicsRootSignature(g_root);
    ID3D12DescriptorHeap* heaps[] = {heap};
    list->SetDescriptorHeaps(1, heaps);
    list->SetGraphicsRootDescriptorTable(0, after);
    list->SetGraphicsRootDescriptorTable(2, before);
    // shaders/hud.hlsl: info (band, the UI's share, no key, layout), mask (the split's pair,
    // threshold, full layer, where: xr/WorldUi.h EyesMode), extra (no prompt line: the eyes
    // never leave it out; the banner and the pop-ups, which are on their own quads, are left
    // out), tint (no guard: the eyes keep what the game shows), fit (none: the eyes show the
    // world under the UI anyway).
    const float share = weight > 1.0f ? 1.0f : weight;
    float constants[kConstants] = {g_settings.band, share, 0.0f, static_cast<float>(g_settings.layout),
                                 1.0f, g_settings.mask, g_settings.fullLayer ? 1.0f : 0.0f, mode,
                                 0.0f, BannerWanted(true) ? 1.0f : 0.0f,
                                 PopupWanted(true) ? 1.0f : 0.0f,
                                 static_cast<float>(g_heldBits),
                                 0.0f, 0.0f, 0.0f, 0.0f,
                                 0.0f, 0.0f, 0.0f, 0.0f,
                                 0.0f, 0.0f, 1.0f, 1.0f,
                                 1.0f, 1.0f, 1.0f, 0.0f};
    SetHealth(constants);  // the dropped rectangles stay out of the eyes too (xr/HudHealth.h)
    // The view's middle row for top_right_in: the eye line, from the headset once its views are known.
    if (g_headsetKnown) {
        const float eyeLine = hudmoves::EyeLineV(g_headset.tanUp, g_headset.tanDown);
        if (std::fabs(eyeLine - g_moveSettings.eyeLineV) > 1e-4f) {
            g_moveSettings.eyeLineV = eyeLine;
            g_moves = hudmoves::Make(g_moveSettings);
            char moves[400];
            hudmoves::Describe(g_moves, g_moveSettings, moves, sizeof(moves));
            Log("game hud: the headset's eye line at v %.3f of the image (tan up %.3f, down %.3f): %s", eyeLine,
                g_headset.tanUp, g_headset.tanDown, moves);
        }
    }
    // game_hud.txt top_band_down, top_right_in (xr/HudMoves.h): the area's name and the pick-ups
    // drawn lower and further in. Only where the eyes show them: the single quad with the health
    // rectangles (the rest is the eyes'), or the eyes with the whole image (no quad); with the whole
    // image on the quad the eyes show none of it, so nothing is moved.
    const bool movesHere = g_moves.Any() && ((Single() && HealthOnly()) || mode > 1.5f);
    if (movesHere) {
        constants[kMoveOut] = 1.0f;
        const hudmoves::Rect* rects[hudmoves::kMoves] = {&g_moves.m[0].src, &g_moves.m[1].src};
        const int at[hudmoves::kMoves] = {kMoveA, kMoveB};
        for (int i = 0; i < hudmoves::kMoves; ++i) {
            const bool on = g_moves.m[i].on;
            constants[at[i] + 0] = on ? rects[i]->u0 : 0.0f;
            constants[at[i] + 1] = on ? rects[i]->v0 : 0.0f;
            constants[at[i] + 2] = on ? rects[i]->u1 : 0.0f;
            constants[at[i] + 3] = on ? rects[i]->v1 : 0.0f;
        }
    }
    const hudmoves::Move region = RegionNow();
    LeaveRegion(constants, region);
    list->SetGraphicsRoot32BitConstants(1, kConstants, constants, 0);
    list->SetPipelineState(g_eyePso);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->DrawInstanced(3, 1, 0, 0);
    ++g_eyeDraws;
    if (movesHere) {
        // Each moved rectangle again: the viewport its new place (whole pixels), `src` the rectangle,
        // nothing left out. The same pixels and mask as the eyes' own draw would have drawn there.
        constants[kMoveOut] = 0.0f;
        const hudmoves::Viewport eye{viewport.TopLeftX, viewport.TopLeftY, viewport.Width, viewport.Height};
        for (int i = 0; i < hudmoves::kMoves; ++i) {
            const hudmoves::Move& m = g_moves.m[i];
            if (!m.on) continue;
            constants[kSrc + 0] = m.src.u0;
            constants[kSrc + 1] = m.src.v0;
            constants[kSrc + 2] = m.src.u1;
            constants[kSrc + 3] = m.src.v1;
            const hudmoves::Viewport place = hudmoves::Place(m, eye);
            D3D12_VIEWPORT moved = viewport;
            moved.TopLeftX = place.x;
            moved.TopLeftY = place.y;
            moved.Width = place.w;
            moved.Height = place.h;
            list->RSSetViewports(1, &moved);
            list->SetGraphicsRoot32BitConstants(1, kConstants, constants, 0);
            list->DrawInstanced(3, 1, 0, 0);
            ++g_moveDraws[i];
        }
        list->RSSetViewports(1, &viewport);
    } else {
        ++g_eyeDrawsUnmoved;
    }
    if (region.on) {  // the place's name, whole, at its new place
        constants[kMoveOut + 0] = constants[kMoveOut + 1] = 0.0f;
        constants[kMoveOut + 2] = 1.0f;
        constants[kSrc + 0] = region.src.u0;
        constants[kSrc + 1] = region.src.v0;
        constants[kSrc + 2] = region.src.u1;
        constants[kSrc + 3] = region.src.v1;
        const hudmoves::Viewport place =
            hudmoves::Place(region, {viewport.TopLeftX, viewport.TopLeftY, viewport.Width, viewport.Height});
        D3D12_VIEWPORT moved = viewport;
        moved.TopLeftX = place.x;
        moved.TopLeftY = place.y;
        moved.Width = place.w;
        moved.Height = place.h;
        list->RSSetViewports(1, &moved);
        list->SetGraphicsRoot32BitConstants(1, kConstants, constants, 0);
        list->DrawInstanced(3, 1, 0, 0);
        list->RSSetViewports(1, &viewport);
        static uint64_t regionLogged = 0;
        const uint64_t t = GetTickCount64();
        if (t - regionLogged > 10000) {
            Log("hud: a place's name is up: drawn at u %.2f-%.2f v %.2f-%.2f in the eyes (game_hud.txt region_to)",
                region.dst.u0, region.dst.u1, region.dst.v0, region.dst.v1);
        }
        regionLogged = t;
    }
    // Every 10 s while the eyes draw the game's UI: how often each moved rectangle was drawn.
    const uint64_t now = GetTickCount64();
    if (g_moveLogAt == 0) g_moveLogAt = now;
    if (now - g_moveLogAt >= 10000) {
        Log("hud: the eyes' game UI in the last %.0f s: %llu draws, %llu with the top band moved, %llu with the "
            "pick-ups moved, %llu not moved (%s)",
            static_cast<double>(now - g_moveLogAt) / 1000.0, static_cast<unsigned long long>(g_eyeDraws),
            static_cast<unsigned long long>(g_moveDraws[0]), static_cast<unsigned long long>(g_moveDraws[1]),
            static_cast<unsigned long long>(g_eyeDrawsUnmoved),
            !g_moves.Any()      ? "game_hud.txt moves nothing"
            : g_eyeDrawsUnmoved ? "not moved: the eyes did not show them, the quads held them"
                                : "every draw moved");
        g_moveLogAt = now;
        g_eyeDraws = g_eyeDrawsUnmoved = 0;
        g_moveDraws[0] = g_moveDraws[1] = 0;
    }
    return true;
}

void NewDrawing() { g_kept = false; }

void Keep() { g_drawn = g_kept && g_swapchain != XR_NULL_HANDLE; }

bool Lingering() { return g_presence.lingering; }

void Release() {
    if (!g_acquired) {
        return;
    }
    XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    xrReleaseSwapchainImage(g_swapchain, &release);
    layerstall::Chains().Release(layerstall::Chain::Hud);
    g_acquired = false;
}

int Layers(XrSpace space, const float head[3], const float headOrientation[4],
           float imageTanH, float imageTanV, XrCompositionLayerQuad* quads, int maxQuads) {
    if (!g_drawn || !quads || maxQuads < 1) {
        return 0;
    }
    g_drawn = false;  // one frame's drawing, one set of quads
    LARGE_INTEGER frequency{};
    LARGE_INTEGER now{};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    float dt = 0.0f;
    if (g_lastLayer.QuadPart != 0) {
        dt = static_cast<float>(static_cast<double>(now.QuadPart - g_lastLayer.QuadPart) /
                                static_cast<double>(frequency.QuadPart));
    }
    g_lastLayer = now;
    // The single quad comes round in front of the head when it shows again: after a gap in the
    // quads (a menu, a cutscene: 0.5 s or more), or when the game's HUD comes back after the quad
    // showed nothing (HudSingle.h Presence). The owner, 2026-12-16: "Put the HUD in front of me."
    if (Single() && (dt > 0.5f || g_comeRound) && g_anchor.placed) {
        Log("hud: the single quad comes round in front of the head (%s)",
            g_comeRound ? "the game's HUD is back" : "the quads were away");
        g_anchor = hud::Anchor{};
        g_lead = hudsingle::HeadLead{};
        g_presence.emptyT = 0.0f;  // placed now: the HUD's return does not move it again
    }
    g_comeRound = false;
    float yaw = 0.0f;
    float pitch = 0.0f;
    hud::YawPitch(headOrientation, &yaw, &pitch);
    const bool firstPlace = !g_anchor.placed;
    const bool fight = g_fight.load(std::memory_order_relaxed);
    if (g_anchor.Update(g_settings, yaw, pitch, dt, fight) || firstPlace) {
        Log("hud: anchor %s (%d) head yaw=%.0f pitch=%.0f deg%s", firstPlace ? "placed" : "gliding",
            g_anchor.glides, yaw / hud::kDeg, pitch / hud::kDeg,
            fight && g_settings.fightTurn > 0.0f ? " (in a fight: past the fight turn)" : "");
    }
    const auto fill = [&](XrCompositionLayerQuad* quad, const hud::Quad& placed, float u0,
                          float v0, float u1, float v1) {
        *quad = {XR_TYPE_COMPOSITION_LAYER_QUAD};
        quad->layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        quad->space = space;
        quad->eyeVisibility = XR_EYE_VISIBILITY_BOTH;
        quad->subImage.swapchain = g_swapchain;
        // The same fraction of the image at any size (HudLayout.h SourceRect: 2688 x 2880 or
        // 1600 x 1714), row 0 at the top as the shader draws it.
        const hud::PixelRect r = hud::SourceRect(u0, v0, u1, v1, g_width, g_height);
        quad->subImage.imageRect.offset = {r.x, r.y};
        quad->subImage.imageRect.extent = {r.w, r.h};
        quad->subImage.imageArrayIndex = 0;
        quad->pose.position = {placed.position[0], placed.position[1], placed.position[2]};
        quad->pose.orientation = {placed.orientation[0], placed.orientation[1],
                                  placed.orientation[2], placed.orientation[3]};
        quad->size = {placed.width, placed.height};
    };
    // The single flat quad (HudSingle.h): the whole runtime image (its source rectangle was drawn
    // over all of it), at the anchor's yaw, `tilt` under its pitch (never over up_max), facing the
    // eyes, the plan's size.
    if (Single() && g_plan.ok) {
        if (!gamehud::PieceShown(g_gameHud, gamehud::Piece::Band)) return 0;
        // The plan's tilt: hud.txt's, or with game_hud.txt health the one that keeps its bottom edge.
        float pitch = g_anchor.pitch + g_plan.tiltDeg * hud::kDeg;
        if (pitch > g_settings.upMax * hud::kDeg) pitch = g_settings.upMax * hud::kDeg;
        // The head lead (HudSingle.h HeadLead): with the body follow, a share of the head's yaw off
        // the anchor, steadier in a fight.
        float lead = 0.0f;
        if (vrui::Active(g_vrUi) && g_vrUi.body) {
            const float share = fight ? g_vrUi.hudHeadFollowFight : g_vrUi.hudHeadFollow;
            lead = g_lead.Update(g_anchor.yaw, yaw, dt, share, g_vrUi.hudHeadMax);
            g_leadSinceLog += dt;
            if (g_leadSinceLog >= 10.0f) {
                g_leadSinceLog = 0.0f;
                Log("hud: the single quad at yaw %.0f deg: the anchor %.0f, the head %.0f, the lead %.1f deg (share "
                    "%.2f%s, at most %.0f)",
                    (g_anchor.yaw + lead) / hud::kDeg, g_anchor.yaw / hud::kDeg, yaw / hud::kDeg, lead / hud::kDeg,
                    share, fight ? " in a fight" : "", g_vrUi.hudHeadMax);
            }
        } else {
            g_lead = hudsingle::HeadLead{};
        }
        hud::Quad placed = hud::PlaceAt(g_settings.distance, g_anchor.yaw + lead, pitch, head);
        placed.width = 2.0f * g_settings.distance * std::tan(0.5f * g_plan.widthDeg * hud::kDeg);
        placed.height = placed.width * g_plan.aspect;
        fill(&quads[0], placed, 0.0f, 0.0f, 1.0f, 1.0f);
        return 1;
    }
    // The parts need a quad each; a runtime that takes fewer layers gets the band. The prompt
    // line, the banner and the pop-ups are one more each, while drawn and there is room.
    if (g_settings.layout == 1 && maxQuads >= hud::kParts) {
        // A card held on its own quad (hud::CardBox): the quads whose rectangles meet it are
        // left out (they are empty then: the shader keeps their regions in the eyes).
        const bool card = g_cardOn;
        // A new item's card (item_banner.txt, game/ItemBanner.h): kept off the headset, a banner
        // says what came. The quads that meet it stay left out (empty), and the eyes leave the
        // card's region out while it is held, so nothing of it shows.
        const bool cardOff = itembanner::KeepCardOff(card);
        const hud::Part* parts = hud::Parts();
        // game_hud.txt (xr/GameHud.h): what is drawn but not submitted. Everything above still
        // runs (the card's tracking, the item banner's pairing), only the quads are left out.
        const gamehud::Mode mode = g_gameHud;
        const auto shown = [mode](gamehud::Piece p) { return gamehud::PieceShown(mode, p); };
        int count = 0;
        // R10 (subtitles own): the subtitles on a quad of their own, centred under the horizon,
        // following gently.
        const bool ownSubtitles = vrui::SubtitlesOwn(g_vrUi);
        if (ownSubtitles) {
            const bool firstSub = !g_subtitles.placed;
            if (g_subtitles.Update(yaw, g_vrUi.subtitleTurn * hud::kDeg, vrui::kSubtitleSettleS,
                                   vrui::kSubtitleSmoothS, dt) ||
                firstSub) {
                Log("hud: subtitles %s (%d) at yaw %.0f deg, %.0f deg under the horizon (vr_ui.txt subtitles own)",
                    firstSub ? "placed" : "gliding", g_subtitles.glides, yaw / hud::kDeg, -g_vrUi.subtitlePitch);
            }
        } else {
            g_subtitles = bodyfollow::Follower{};
        }
        for (int i = 0; i < hud::kParts; ++i) {
            if (card && hud::Overlap(parts[i], hud::CardBox())) continue;
            if (!shown(gamehud::PartPiece(i))) continue;
            const hud::Part& part = parts[i];
            const hud::Quad placed =
                i == 4 && ownSubtitles
                    ? vrui::PlaceSubtitles(g_settings, g_subtitles.yaw, g_anchor.pitch, g_vrUi.subtitlePitch, head,
                                           imageTanH, imageTanV, part)
                    : hud::PlacePart(g_settings, g_anchor, head, imageTanH, imageTanV, part);
            fill(&quads[count++], placed, part.u0, part.v0, part.u1, part.v1);
        }
        if (card && !cardOff && shown(gamehud::Piece::Card) && count < maxQuads) {
            const hud::Part& c = hud::CardBox();
            fill(&quads[count++],
                 hud::PlacePopup(g_settings, g_anchor, head, imageTanH, imageTanV, c,
                                 hud::PopupDegrees(g_settings.cardScale, imageTanH,
                                                   g_settings.popupMin),
                                 -1.0f),
                 c.u0, c.v0, c.u1, c.v1);
        }
        if (g_promptShare > 0.0f && !card && shown(gamehud::Piece::PromptLine) &&
            count < maxQuads) {
            const hud::Part& line = hud::PromptPart();
            fill(&quads[count++],
                 hud::PlacePart(g_settings, g_anchor, head, imageTanH, imageTanV, line), line.u0,
                 line.v0, line.u1, line.v1);
        }
        const float aspect = hud::ImageAspect(imageTanH, imageTanV);
        const float bannerDeg =
            hud::PopupDegrees(g_settings.bannerScale, imageTanH, g_settings.popupMin);
        const float popupDeg =
            hud::PopupDegrees(g_settings.popupScale, imageTanH, g_settings.popupMin);
        // Where they are, once (and again when hud.txt changes them).
        static float loggedBanner = -1.0f, loggedPopup = -1.0f, loggedYaw = -1.0f;
        if ((g_bannerOn || g_popupOn) && (loggedBanner != bannerDeg || loggedPopup != popupDeg ||
                                          loggedYaw != g_settings.bannerYaw)) {
            loggedBanner = bannerDeg;
            loggedPopup = popupDeg;
            loggedYaw = g_settings.bannerYaw;
            const hud::Part& b = hud::BannerPart();
            const hud::Part& p = hud::PopupPart();
            float by = 0, bp = 0, py = 0, pp = 0;
            hud::PopupAngles(b, bannerDeg, aspect, g_settings.bannerYaw, &by, &bp);
            hud::PopupAngles(p, popupDeg, aspect, -1.0f, &py, &pp);
            const float image = hud::ImageDegrees(imageTanH);
            Log("hud: banner u %.2f-%.2f v %.2f-%.2f -> %.1f deg wide (%.0f%% of the eyes' %.0f), "
                "%.1f deg right of the anchor, pitch %.1f; pop-ups u %.2f-%.2f v %.2f-%.2f -> "
                "%.1f deg wide (%.0f%%), yaw %.1f pitch %.1f (regions the UI crosses stay in the eyes)",
                b.u0, b.u1, b.v0, b.v1, (b.u1 - b.u0) * bannerDeg, 100.0f * bannerDeg / image,
                image, -by, bp, p.u0, p.u1, p.v0, p.v1, (p.u1 - p.u0) * popupDeg,
                100.0f * popupDeg / image, py, pp);
        }
        if (g_bannerOn && !card && shown(gamehud::Piece::Banner) && count < maxQuads) {
            const hud::Part& b = hud::BannerPart();
            fill(&quads[count++],
                 hud::PlacePopup(g_settings, g_anchor, head, imageTanH, imageTanV, b, bannerDeg,
                                 g_settings.bannerYaw),
                 b.u0, b.v0, b.u1, b.v1);
        }
        if (g_popupOn && !card && shown(gamehud::Piece::Popups) && count < maxQuads) {
            const hud::Part& p = hud::PopupPart();
            fill(&quads[count++],
                 hud::PlacePopup(g_settings, g_anchor, head, imageTanH, imageTanV, p, popupDeg,
                                 -1.0f),
                 p.u0, p.v0, p.u1, p.v1);
        }
        return count;
    }
    if (!gamehud::PieceShown(g_gameHud, gamehud::Piece::Band)) return 0;
    fill(&quads[0], hud::Place(g_settings, g_anchor, head, imageTanH, imageTanV), 0.0f, 0.0f,
         1.0f, 1.0f);
    return 1;
}

void Destroy() {
    g_drawn = false;
    g_kept = false;
    g_acquired = false;
    DestroyChain();
    g_chainWanted = vrui::HudImage{};
    g_chainFailed = false;
    g_plan = hudsingle::Plan{};
    g_planLogged = hudsingle::Plan{};
    g_headsetKnown = false;
    g_rows = hudsingle::RowsSeen{};
    g_runCount = 0;
    g_presence = hudsingle::Presence{};
    if (g_lingerPso) g_lingerPso->Release();
    g_lingerPso = nullptr;
    g_lingerTried = false;
    if (g_pso) {
        g_pso->Release();
        g_pso = nullptr;
    }
    if (g_eyePso) {
        g_eyePso->Release();
        g_eyePso = nullptr;
    }
    g_eyeTried = false;
    if (g_mipPso) {
        g_mipPso->Release();
        g_mipPso = nullptr;
    }
    if (g_mipRoot) {
        g_mipRoot->Release();
        g_mipRoot = nullptr;
    }
    g_mipTried = false;
    DestroyProbe();
    g_probeTried = false;
    DestroyMap();
    g_mapTried = false;
    if (g_root) {
        g_root->Release();
        g_root = nullptr;
    }
}

}  // namespace tsv::xr::hudlayer
