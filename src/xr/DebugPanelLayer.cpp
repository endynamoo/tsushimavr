#include "xr/DebugPanelLayer.h"

#include <atomic>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "debug/DebugPanel.h"
#include "debug/WideGlyphs.h"
#include "feature/Feature.h"
#include "game/InGameMenuGame.h"
#include "game/SyncStereoGame.h"
#include "render/FrameCapture.h"
#include "render/UpscaleGame.h"
#include "xr/BannerLayout.h"
#include "xr/HudLayer.h"
#include "xr/LayerStall.h"
#include "xr/VrUi.h"
#include "xr/XrCapture.h"

namespace tsv::xr::debugpanellayer {
namespace dp = tsv::debugpanel;
namespace bl = tsv::bannerlayout;
namespace ba = tsv::bannerart;
namespace {

uint64_t NowUs() {
    static LARGE_INTEGER frequency{};
    if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<uint64_t>(static_cast<double>(now.QuadPart) * 1.0e6 /
                                 static_cast<double>(frequency.QuadPart));
}

// Set by Init (XR thread), read on the XR thread.
ID3D12Device* g_device = nullptr;
ID3D12CommandQueue* g_queue = nullptr;
XrSession g_session = XR_NULL_HANDLE;
DXGI_FORMAT g_format = DXGI_FORMAT_UNKNOWN;
std::wstring g_dir;

// The game's presents (its own thread).
dp::TimeRing g_gameTimes;
std::atomic<uint64_t> g_presents{0};
std::atomic<uint64_t> g_lastPresentUs{0};
std::atomic<uint32_t> g_gameWidth{0}, g_gameHeight{0};

// The XR thread's.
dp::TimeRing g_xrTimes;
dp::Settings g_settings;
bool g_failed = false;  // making it failed: not tried again this run
bool g_made = false;
XrSwapchain g_swapchain = XR_NULL_HANDLE;
std::vector<XrSwapchainImageD3D12KHR> g_images;
ID3D12Resource* g_upload = nullptr;
uint8_t* g_mapped = nullptr;
D3D12_PLACED_SUBRESOURCE_FOOTPRINT g_footprint{};
ID3D12CommandAllocator* g_allocator = nullptr;
ID3D12GraphicsCommandList* g_list = nullptr;
ID3D12Fence* g_fence = nullptr;
uint64_t g_fenceValue = 0;
bool g_hasImage = false;  // an image was released: the quad may be shown
bool g_firstImageLogged = false;
dp::Canvas g_canvas;
dp::Follow g_follow;
uint64_t g_lastLayerUs = 0;

// The rates, over a second.
struct Rates {
    uint64_t since = 0;
    uint64_t presents0 = 0;
    uint32_t headsetFrames = 0;
    capture::Stats stats0{};
    uint64_t secondRenders0 = 0;
    float gameFps = 0, headsetFps = 0, newPerSecond = 0, repeatedPerSecond = 0, pairsPerSecond = 0;
};
Rates g_rates;
uint64_t g_lastTextUs = 0;
uint64_t g_lastXrUs = 0;
float g_panelUs = 0.0f;  // smoothed
std::vector<dp::TimeRing::Sample> g_gameSamples, g_xrSamples;

// The alert (ShowAlert): asked on any thread, drawn and shown on the XR thread.
std::mutex g_alertLock;
struct Alert {
    std::string title, body;
    uint64_t ms = 0;    // in the headset this long (0: until the game closes)
    uint32_t seq = 0;   // 0: none asked
};
Alert g_alert;                          // under g_alertLock
std::atomic<uint32_t> g_alertSeq{0};    // g_alert.seq, read without the lock
std::atomic<uint64_t> g_alertShownMs{0};
std::atomic<uint32_t> g_alertDrawnSeen{0};  // g_alertDrawn, for AlertShownMs on any thread
// The last alert whose time is over (or ClearAlert'ed): never shown again. Without it, the panel
// going back to its own text (or the layer hidden) set g_alertDrawn to 0, AlertWanted saw the
// same alert as new, and it came back every few seconds (2026-12-14, "NATIVE STEREO: TRYING
// AGAIN" after the crash guard had passed).
std::atomic<uint32_t> g_alertDone{0};
uint32_t g_alertDrawn = 0;    // XR thread: the alert the swapchain's image holds (0: the panel)
uint64_t g_alertFirstUs = 0;  // XR thread: when it was first in the headset
uint64_t g_alertMs = 0;       // XR thread: its time (g_alert.ms when drawn)
dp::Follow g_alertFollow;

// The banner (ShowBanner): asked on any thread, drawn into its strip under the panel's rows and
// shown on the XR thread, on a quad of its own (BannerLayer).
std::mutex g_bannerLock;
struct Banner {
    std::string text;  // fitted (xr/BannerLayout.h FitText): rows split at '\n'
    uint64_t ms = 0;
    float yawDeg = 20.0f, pitchDeg = -30.0f;
    uint32_t seq = 0;  // 0: none asked
    bool keep = false; // UpdateBanner: the same banner's new text (its place and time kept)
    bool coach = false;  // the training yard coach's two-row strip, at its own place
    int rows = 1;
    uint8_t art = 0;     // its kind in the ink look (xr/BannerArt.h Kind; 0 Auto)
};
Banner g_banner;                         // under g_bannerLock
// Who has the strip (xr/BannerLayout.h): one-shots wait their turn, a prompt holds it, readouts
// take it only when it is free. Under g_bannerLock.
bl::Queue g_bannerQueue;
uint32_t g_bannerDroppedLogged = 0;       // under g_bannerLock
constexpr int kCoachTag = 1;             // bl::Item::tag: the coach's strip; 0 the left band
std::atomic<uint32_t> g_bannerSeq{0};
std::atomic<bool> g_bannerPendingKeep{false};  // the asked one is UpdateBanner's
dp::Canvas g_bannerCanvas;
uint32_t g_bannerDrawn = 0;    // XR thread: the banner the strip holds
uint64_t g_bannerFirstUs = 0;  // XR thread: when it was first in the headset
uint64_t g_bannerShownMs = 0;  // XR thread
uint64_t g_bannerMs = 0;       // XR thread: its time
dp::Settings g_bannerSettings;
dp::Follow g_bannerFollow;
dp::BannerStyle g_bannerStyle = dp::kItemBanner;  // XR thread: the drawn banner's size
bool g_bannerCoach = false;     // XR thread: the drawn banner is the coach's (its own place)
dp::BannerPlace g_bannerPlace;  // XR thread: vr_ui.txt's (xr/VrUi.h), read with debug_panel.txt
vrui::Settings g_vrui;          // XR thread: the same file, whole (the bands need the subtitles')
// The ink look (xr/BannerArt.h, vr_ui.txt `style ink`): the asked texts kept whole for it (any
// thread reads it; ReadVrUi sets it).
std::atomic<bool> g_inkLook{false};
// XR thread: the ink strip at full strength (g_bannerArt), what it says, and the fade's step sent
// (g_bannerCanvas is g_bannerArt at that step; -1: send it again).
ba::Painter g_painter;
dp::Canvas g_bannerArt;
std::string g_bannerArtText;
uint8_t g_bannerArtKind = 0;
bool g_bannerInk = false;        // the drawn banner is the ink look's (it fades and slides)
int g_bannerAlphaStep = -1;

// The coach's strip as before; every other banner the wrapped strip, as tall as its rows.
dp::BannerStyle StyleOf(bool coach, int rows) { return coach ? dp::kTwoRowBanner : dp::WrapStyle(rows); }

// A banner's text on one log line.
std::string OneLine(const std::string& text) {
    std::string s;
    for (char ch : text) {
        if (ch == '\n') s += " / ";
        else s += ch;
    }
    return s;
}

// A banner asked: its text fitted to its strip's rows (logged when something had to be cut).
// The ink look (not the coach's strip) keeps the text whole: it is laid out when it is drawn
// (xr/BannerArt.h Lay: a title, a meter, the detail wrapped by the letters' own widths).
bl::Item MakeItem(const std::string& text, uint64_t ms, float yawDeg, float pitchDeg, bool coach, bl::Kind kind,
                  ba::Kind art = ba::Kind::Auto) {
    bl::Item i;
    i.art = static_cast<uint8_t>(art);
    if (!coach && g_inkLook.load(std::memory_order_acquire)) {
        i.text = text;
        i.rows = 1;
        i.ms = ms;
        i.kind = kind;
        i.tag = 0;
        i.yawDeg = yawDeg;
        i.pitchDeg = pitchDeg;
        return i;
    }
    const bl::Fit fit = coach ? bl::FitText(text, dp::BannerColumns(dp::kTwoRowBanner), dp::kTwoRowBanner.rows)
                              : bl::FitText(text);
    i.text = fit.Joined();
    i.rows = fit.rows.empty() ? 1 : static_cast<int>(fit.rows.size());
    i.ms = ms;
    i.kind = kind;
    i.tag = coach ? kCoachTag : 0;
    i.yawDeg = yawDeg;
    i.pitchDeg = pitchDeg;
    if (fit.cut) {
        static std::string lastCut;  // under g_bannerLock (the callers hold it)
        if (lastCut != text) {
            lastCut = text;
            Log("debug panel: a banner's text did not fit %d rows of %d letters: \"%s\" shown as \"%s\"",
                coach ? dp::kTwoRowBanner.rows : bl::kRows,
                coach ? dp::BannerColumns(dp::kTwoRowBanner) : bl::kCols, OneLine(text).c_str(),
                OneLine(i.text).c_str());
        }
    }
    return i;
}

// Under g_bannerLock: the queue's current banner into g_banner (a new seq; `keep`: the same
// banner's new text).
void PublishLocked(bool keep) {
    const bl::Item& i = g_bannerQueue.Current();
    g_banner.text = i.text;
    g_banner.ms = i.ms;
    g_banner.yawDeg = i.yawDeg;
    g_banner.pitchDeg = i.pitchDeg;
    g_banner.coach = i.tag == kCoachTag;
    g_banner.rows = i.rows;
    g_banner.art = i.art;
    g_banner.keep = keep;
    g_banner.seq = g_banner.seq + 1 == 0 ? 1 : g_banner.seq + 1;
    g_bannerPendingKeep.store(keep, std::memory_order_release);
    g_bannerSeq.store(g_banner.seq, std::memory_order_release);
}

// Under g_bannerLock: waiting one-shots dropped (too many, or too old) since the last line.
void LogDroppedLocked() {
    if (g_bannerQueue.Dropped() == g_bannerDroppedLogged) return;
    Log("debug panel: %u waiting banner(s) dropped (more than %zu waiting, or waiting over %llu s); %u so far",
        g_bannerQueue.Dropped() - g_bannerDroppedLogged, bl::kMostWaiting,
        static_cast<unsigned long long>(bl::kMostWaitMs / 1000), g_bannerQueue.Dropped());
    g_bannerDroppedLogged = g_bannerQueue.Dropped();
}

// XR thread, each frame: the next waiting banner when the strip frees.
void PumpQueue() {
    std::lock_guard lock(g_bannerLock);
    if (!g_bannerQueue.Waiting()) return;
    const uint64_t now = GetTickCount64();
    if (g_bannerQueue.Pump(now)) {
        PublishLocked(false);
        Log("debug panel: the next waiting banner is up (%zu more waiting): %s", g_bannerQueue.Waiting(),
            OneLine(g_bannerQueue.Current().text).c_str());
    }
    LogDroppedLocked();
}

// XR thread: a banner to show now (asked, and not yet shown for its time).
bool BannerWanted() {
    const uint32_t seq = g_bannerSeq.load(std::memory_order_acquire);
    if (seq == 0) return false;
    if (seq != g_bannerDrawn) return true;
    return g_bannerShownMs < g_bannerMs;
}

// XR thread: an alert to show now (asked, and not yet shown for its time).
bool AlertWanted() {
    const uint32_t seq = g_alertSeq.load(std::memory_order_acquire);
    if (seq == 0 || seq == g_alertDone.load(std::memory_order_acquire)) return false;
    if (seq != g_alertDrawn) return true;
    if (g_alertMs == 0 || g_alertShownMs.load(std::memory_order_relaxed) < g_alertMs) return true;
    g_alertDone.store(seq, std::memory_order_release);  // its time is over: once per ShowAlert
    return false;
}

bool FourBytes(DXGI_FORMAT f) {
    return f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || f == DXGI_FORMAT_R8G8B8A8_UNORM ||
           f == DXGI_FORMAT_B8G8R8A8_UNORM || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
}

// vr_ui.txt (xr/VrUi.h): where the banners go and how they look. Looked at with debug_panel.txt.
void ReadVrUi() {
    static FILETIME lastWrite{};
    static bool lastThere = false;
    static bool read = false;
    const std::wstring path = g_dir + vrui::kSwitchFile;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const bool there = GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) != 0;
    const FILETIME stamp = there ? data.ftLastWriteTime : FILETIME{};
    if (read && there == lastThere && CompareFileTime(&stamp, &lastWrite) == 0) return;
    read = true;
    lastThere = there;
    lastWrite = stamp;
    bool on = false;
    const std::string text = switches::SwitchText(g_dir, vrui::kSwitchFile, &on);
    const vrui::Settings v = vrui::Parse(on, text);
    dp::BannerPlace place;
    if (vrui::Active(v)) {
        place.body = v.body;
        place.distance = v.bannerDistance;
        place.scale = v.bannerScale;
        place.turnDeg = v.bannerTurn;
        place.sharedStyle = v.sharedStyle;
        place.ink = v.inkStyle;
    }
    g_bannerPlace = place;
    g_vrui = v;
    g_inkLook.store(place.ink, std::memory_order_release);
    if (vrui::Active(v)) {
        Log("debug panel: vr_ui.txt ON: the banners %s, %.2f m away, scale %.2f (the same angle as at "
            "%.1f m), %s look",
            place.body ? "body-locked (yaw only, still until the head turns past the dead zone)"
                       : "follow the head (as before)",
            place.distance, place.scale, dp::kBannerBaseDistance,
            place.ink ? "the ink-wash (a seal, a title over a brush rule, the detail; sliding and fading in and out "
                        "over 0.25 s; xr/BannerArt.h)"
                      : place.sharedStyle ? "the menus'" : "the old");
    } else {
        Log("debug panel: vr_ui.txt %s: the banners as before (0.9 m, following the head)",
            there ? "says off" : "not there");
    }
}

void ReadSettings() {
    static uint64_t lastCheck = 0;
    static FILETIME lastWrite{};
    static bool lastThere = false;
    static bool read = false;
    const uint64_t now = GetTickCount64();
    if (read && now - lastCheck < 1000) return;
    lastCheck = now;
    ReadVrUi();
    const std::wstring path = g_dir + L"debug_panel.txt";
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const bool there = GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) != 0;
    const FILETIME stamp = there ? data.ftLastWriteTime : FILETIME{};
    if (read && there == lastThere && CompareFileTime(&stamp, &lastWrite) == 0) return;
    read = true;
    lastThere = there;
    lastWrite = stamp;
    std::string text;
    if (there) {
        std::ifstream file(path, std::ios::binary);
        text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }
    g_settings = dp::Parse(there, text);
    g_follow = dp::Follow{};
    g_lastTextUs = 0;  // redraw the text at once (the alpha may have changed)
    Log("debug panel: %s%s (yaw %.0f deg, pitch %.0f deg, %.2f m, alpha %.2f, scale %.2f, follow "
        "%.2f s)%s",
        g_settings.on ? "ON" : (there ? "off (debug_panel.txt says off)" : "off (no debug_panel.txt)"),
        g_settings.on && g_settings.hidden ? ", hidden (L3+R3 shows it)" : "",
        g_settings.yawDeg, g_settings.pitchDeg, g_settings.distance, g_settings.alpha,
        g_settings.scale, g_settings.follow,
        g_settings.understood ? ""
                              : "; some of debug_panel.txt was not understood (on|off left|right "
                                "low|high centre alpha <0..1> scale <x> distance <m> yaw <deg> "
                                "pitch <deg> follow <s>)");
}

void Release() {
    if (g_fence && g_fenceValue && g_fence->GetCompletedValue() < g_fenceValue) {
        HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (event && SUCCEEDED(g_fence->SetEventOnCompletion(g_fenceValue, event))) {
            WaitForSingleObject(event, 1000);
        }
        if (event) CloseHandle(event);
    }
    if (g_swapchain != XR_NULL_HANDLE) {
        xrDestroySwapchain(g_swapchain);
        layerstall::Chains().Destroy(layerstall::Chain::Panel);
        g_swapchain = XR_NULL_HANDLE;
    }
    g_images.clear();
    if (g_upload) {
        g_upload->Unmap(0, nullptr);
        g_upload->Release();
        g_upload = nullptr;
        g_mapped = nullptr;
    }
    if (g_list) g_list->Release(), g_list = nullptr;
    if (g_allocator) g_allocator->Release(), g_allocator = nullptr;
    if (g_fence) g_fence->Release(), g_fence = nullptr;
    g_fenceValue = 0;
    g_hasImage = false;
    g_made = false;
}

bool Make() {
    if (g_made) return true;
    if (g_failed) return false;
    // Init comes with the HUD's layer, after the headset's first frames (not in safe mode).
    if (!g_device || !g_queue || g_session == XR_NULL_HANDLE) return false;
    g_failed = true;  // until it is all made
    if (!FourBytes(g_format)) {
        Log("debug panel: not made (the eyes' format %d is not 4 bytes a pixel)", static_cast<int>(g_format));
        return false;
    }
    XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
    info.format = static_cast<int64_t>(g_format);
    info.sampleCount = 1;
    info.width = dp::kBannerMaxW;  // the panel's kWidth, or the two-row banner's wider strip
    info.height = dp::kHeight + dp::kBannerMaxH;  // the panel's rows, then the banner's strip
    info.faceCount = 1;
    info.arraySize = 1;
    info.mipCount = 1;
    XrResult result = xrCreateSwapchain(g_session, &info, &g_swapchain);
    if (XR_FAILED(result)) {
        Log("debug panel: swapchain failed (%d)", static_cast<int>(result));
        g_swapchain = XR_NULL_HANDLE;
        return false;
    }
    layerstall::Chains().Create(layerstall::Chain::Panel);
    uint32_t count = 0;
    result = xrEnumerateSwapchainImages(g_swapchain, 0, &count, nullptr);
    if (XR_SUCCEEDED(result) && count) {
        g_images.assign(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
        result = xrEnumerateSwapchainImages(
            g_swapchain, count, &count, reinterpret_cast<XrSwapchainImageBaseHeader*>(g_images.data()));
    }
    if (XR_FAILED(result) || !count) {
        Log("debug panel: swapchain images failed (%d)", static_cast<int>(result));
        Release();
        return false;
    }
    D3D12_RESOURCE_DESC texture = g_images[0].texture->GetDesc();
    UINT64 total = 0;
    g_device->GetCopyableFootprints(&texture, 0, 1, 0, &g_footprint, nullptr, nullptr, &total);
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = total;
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    HRESULT hr = g_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer,
                                                   D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                   IID_PPV_ARGS(&g_upload));
    if (SUCCEEDED(hr)) hr = g_upload->Map(0, nullptr, reinterpret_cast<void**>(&g_mapped));
    if (SUCCEEDED(hr)) {
        hr = g_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g_allocator));
    }
    if (SUCCEEDED(hr)) {
        hr = g_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_allocator, nullptr,
                                         IID_PPV_ARGS(&g_list));
    }
    if (SUCCEEDED(hr)) hr = g_list->Close();
    if (SUCCEEDED(hr)) hr = g_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fence));
    if (FAILED(hr)) {
        Log("debug panel: resources failed (0x%08X)", static_cast<unsigned>(hr));
        Release();
        return false;
    }
    const bool bgra = g_format == DXGI_FORMAT_B8G8R8A8_UNORM || g_format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    g_canvas = dp::Canvas(dp::kWidth, dp::kHeight, bgra);
    g_bannerCanvas = dp::Canvas(dp::kBannerMaxW, dp::kBannerMaxH, bgra);
    g_bannerDrawn = 0;  // the strip is drawn again into the new buffer
    g_made = true;
    g_failed = false;
    g_lastTextUs = 0;  // the text at the first update
    Log("debug panel: layer ready %dx%d format=%d images=%u (debug_panel.txt)", dp::kWidth,
        dp::kHeight, static_cast<int>(g_format), count);
    return true;
}

// The rows [y0, y1) of the canvas into the upload buffer.
void Upload(int y0, int y1) {
    const size_t rowBytes = static_cast<size_t>(dp::kWidth) * 4;
    for (int y = y0; y < y1; ++y) {
        std::memcpy(g_mapped + g_footprint.Offset + static_cast<size_t>(y) * g_footprint.Footprint.RowPitch,
                    &g_canvas.pixels[static_cast<size_t>(y) * dp::kWidth], rowBytes);
    }
}

// The banner's strip into the upload buffer, under the panel's rows.
void UploadBanner() {
    const size_t rowBytes = static_cast<size_t>(dp::kBannerMaxW) * 4;
    for (int y = 0; y < dp::kBannerMaxH; ++y) {
        std::memcpy(g_mapped + g_footprint.Offset +
                        static_cast<size_t>(dp::kHeight + y) * g_footprint.Footprint.RowPitch,
                    &g_bannerCanvas.pixels[static_cast<size_t>(y) * dp::kBannerMaxW], rowBytes);
    }
}

// The rates over the last second, every frame.
void TickRates(uint64_t nowUs) {
    Rates& r = g_rates;
    if (r.since != 0 && nowUs - r.since < 1000000) return;
    const capture::Stats stats = capture::GetStats();
    const uint64_t secondRenders = syncstereo::CurrentStatus().secondRenders;
    const uint64_t presents = g_presents.load(std::memory_order_relaxed);
    if (r.since == 0) {
        r.since = nowUs;
        r.presents0 = presents;
        r.stats0 = stats;
        r.secondRenders0 = secondRenders;
        r.headsetFrames = 0;
    } else if (nowUs - r.since >= 1000000) {
        const float s = static_cast<float>(nowUs - r.since) * 1.0e-6f;
        r.gameFps = static_cast<float>(presents - r.presents0) / s;
        r.headsetFps = static_cast<float>(r.headsetFrames) / s;
        r.newPerSecond = static_cast<float>(stats.shown - r.stats0.shown) / s;
        r.repeatedPerSecond = static_cast<float>(stats.repeated - r.stats0.repeated) / s;
        r.pairsPerSecond = static_cast<float>(secondRenders - r.secondRenders0) / s;
        r.since = nowUs;
        r.presents0 = presents;
        r.stats0 = stats;
        r.secondRenders0 = secondRenders;
        r.headsetFrames = 0;
    }
}

// What the text shows, a few times a second.
dp::Status Gather(const Frame& frame, uint64_t nowUs) {
    Rates& r = g_rates;
    const syncstereo::Status native = syncstereo::CurrentStatus();
    // No present for a second: the game is not drawing (a loading screen that stalls).
    if (nowUs - g_lastPresentUs.load(std::memory_order_relaxed) > 1000000) r.gameFps = 0.0f;

    dp::Status s;
    const bool nativeWanted = native.mode == syncstereo::Mode::On && native.eyes;
    if (nativeWanted && native.broken) {
        s.stereo = dp::Stereo::NativeOff;
        s.why = native.why;
    } else if (nativeWanted && native.paused) {
        s.stereo = dp::Stereo::NativePaused;
        s.pauseLeftS = native.pauseLeftS;
        s.why = native.why;
    } else if (nativeWanted && !native.planOk) {
        s.stereo = dp::Stereo::NativeOff;
        s.why = "its calls were not all found";
    } else if (frame.pair) {
        s.stereo = nativeWanted ? dp::Stereo::Native : dp::Stereo::Alternating;
    } else if (frame.reprojected) {
        s.stereo = dp::Stereo::Reprojected;
    } else {
        s.stereo = dp::Stereo::Mono;
    }
    s.pairsPerSecond = r.pairsPerSecond;
    const upscale::GameView game = upscale::Game();
    s.gameRead = game.read;
    s.aa = game.aa;
    s.method = game.method;
    s.quality = game.quality;
    s.frameGen = game.frameGen;
    s.dlssg = game.dlssg;
    s.frameGenHeld = game.frameGenHeld;
    s.frameGenLeftAlone = game.frameGenLeftAlone;
    s.frameGenPerEye = game.frameGenPerEye;  // game-fg
    s.dlssgHeld = game.dlssgHeld;
    s.provider = game.provider;
    s.renderWidth = game.renderWidth;
    s.renderHeight = game.renderHeight;
    s.gameWidth = g_gameWidth.load(std::memory_order_relaxed);
    s.gameHeight = g_gameHeight.load(std::memory_order_relaxed);
    s.eyeWidth = frame.eyeWidth;
    s.eyeHeight = frame.eyeHeight;
    s.gameFps = r.gameFps;
    s.headsetFps = r.headsetFps;
    s.refreshHz = frame.displayPeriodNs ? 1.0e9f / static_cast<float>(frame.displayPeriodNs) : 0.0f;
    s.newPerSecond = r.newPerSecond;
    s.repeatedPerSecond = r.repeatedPerSecond;
    s.panelUs = g_panelUs;
    return s;
}

// The upload buffer into the swapchain's next image, on the session's queue.
bool Send(uint64_t start) {
    uint32_t index = 0;
    XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    XrResult result = xrAcquireSwapchainImage(g_swapchain, &acquire, &index);
    if (XR_FAILED(result)) {
        static uint32_t failures = 0;
        if (++failures <= 3) Log("debug panel: acquire failed (%d)", static_cast<int>(result));
        return false;
    }
    XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wait.timeout = XR_INFINITE_DURATION;
    result = xrWaitSwapchainImage(g_swapchain, &wait);
    if (XR_FAILED(result)) {
        static uint32_t failures = 0;
        if (++failures <= 3) Log("debug panel: wait failed (%d)", static_cast<int>(result));
        return false;
    }
    layerstall::Chains().Acquire(layerstall::Chain::Panel);
    ID3D12Resource* image = g_images[index].texture;
    g_allocator->Reset();
    g_list->Reset(g_allocator, nullptr);
    // Acquired in RENDER_TARGET (XR_KHR_D3D12_enable, colour attachment), released in it.
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = image;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
    g_list->ResourceBarrier(1, &barrier);
    D3D12_TEXTURE_COPY_LOCATION dst{};
    dst.pResource = image;
    dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dst.SubresourceIndex = 0;
    D3D12_TEXTURE_COPY_LOCATION src{};
    src.pResource = g_upload;
    src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    src.PlacedFootprint = g_footprint;
    g_list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
    g_list->ResourceBarrier(1, &barrier);
    xrcapture::Tap(g_list, g_swapchain, image, g_format);  // xr_capture.txt: the panel in the recording
    g_list->Close();
    ID3D12CommandList* lists[] = {g_list};
    g_queue->ExecuteCommandLists(1, lists);
    g_queue->Signal(g_fence, ++g_fenceValue);
    XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    xrReleaseSwapchainImage(g_swapchain, &release);
    layerstall::Chains().Release(layerstall::Chain::Panel);
    g_hasImage = true;
    if (!g_firstImageLogged) {
        g_firstImageLogged = true;
        Log("debug panel: first image (%.0f us)", static_cast<double>(NowUs() - start));
    }
    return true;
}

}  // namespace

void Init(ID3D12Device* device, ID3D12CommandQueue* queue, XrSession session, DXGI_FORMAT format,
          const std::wstring& dir) {
    g_device = device;
    g_queue = queue;
    g_session = session;
    g_format = format;
    g_dir = dir;
    // The banners' letters (xr/BannerArt.h FaceSource: the title's serif, the detail's Segoe UI,
    // the seal's kanji) and the panels' letters past ASCII; the common ones drawn ahead.
    debugpanel::wideglyphs::Install();
    debugpanel::wideglyphs::WarmBannerLetters();
}

void NoteGamePresent(uint32_t width, uint32_t height) {
    const uint64_t now = NowUs();
    const uint64_t last = g_lastPresentUs.exchange(now, std::memory_order_relaxed);
    if (last && now > last) g_gameTimes.Push(now, now - last);
    g_presents.fetch_add(1, std::memory_order_relaxed);
    g_gameWidth.store(width, std::memory_order_relaxed);
    g_gameHeight.store(height, std::memory_order_relaxed);
}

void Update(const Frame& frame) {
    const uint64_t start = NowUs();
    if (g_lastXrUs && start > g_lastXrUs) g_xrTimes.Push(start, start - g_lastXrUs);
    g_lastXrUs = start;
    if (frame.rendered) ++g_rates.headsetFrames;
    TickRates(start);
    ReadSettings();
    PumpQueue();
    const bool alert = AlertWanted();
    const bool banner = BannerWanted();
    if (!dp::Shown(g_settings) && !alert && !banner) {
        // Nothing to show: the layer is not submitted, but its swapchain is kept (made here
        // once, before anything asks for it). Making and destroying it for every banner or
        // Resolve pips cost a 5 ms stall each time on the XR thread, and a swapchain made or
        // destroyed in play is what a runtime handles worst (docs/XR-ENDFRAME-STALL.md).
        if (g_hasImage) {
            g_hasImage = false;  // its image is stale: shown again only after the next Send
            g_alertDrawn = 0;
            Log("debug panel: nothing to show: its layer hidden (the swapchain kept)");
        }
        Make();
        return;
    }
    if (!Make()) return;
    // The last copy has to be done before the upload buffer is written again (it was given to
    // the GPU a frame ago: done long since; if not, this frame's update is skipped).
    if (g_fence->GetCompletedValue() < g_fenceValue) return;
    // A new banner: its strip, sent with whatever else is sent this frame.
    bool bannerNew = false;
    bool stripDirty = false;  // the ink strip at a new step of its fade
    std::string bannerText;
    const uint32_t bannerSeq = g_bannerSeq.load(std::memory_order_acquire);
    if (banner && bannerSeq != g_bannerDrawn) {
        Banner b;
        {
            std::lock_guard lock(g_bannerLock);
            b = g_banner;
        }
        // UpdateBanner while the strip is up: the same banner, new text; its place stays and its
        // time runs on from now (no jump, no log line per update).
        const bool keep = b.keep && g_bannerDrawn != 0 && g_bannerShownMs < g_bannerMs;
        g_bannerCoach = b.coach;
        bannerText = OneLine(b.text);
        if (g_bannerPlace.ink && !b.coach) {
            // The ink look (xr/BannerArt.h): laid out and drawn at full strength into g_bannerArt;
            // the fade below sends it at its step. A readout's refresh with the same words keeps it.
            const bool same = keep && g_bannerInk && b.text == g_bannerArtText && b.art == g_bannerArtKind;
            if (!same) {
                const ba::Laid laid = ba::Lay(b.text, static_cast<ba::Kind>(b.art), ba::StripMetrics());
                g_bannerStyle = ba::StripStyle(static_cast<int>(laid.rows.size()));
                g_bannerArt = dp::Canvas(dp::kBannerMaxW, dp::kBannerMaxH, g_bannerCanvas.bgra);
                g_painter.Draw(&g_bannerArt, laid, ba::StripMetrics());
                g_bannerArtText = b.text;
                g_bannerArtKind = b.art;
                g_bannerAlphaStep = -1;
                bannerNew = true;
                if (laid.cut) {
                    static std::string lastCut;
                    if (lastCut != b.text) {
                        lastCut = b.text;
                        Log("debug panel: a banner did not fit the ink strip (%d rows of detail at most): \"%s\" "
                            "shown as \"%s\" / %s",
                            ba::kMostRows, bannerText.c_str(), laid.title.c_str(),
                            laid.rows.empty() ? laid.inlineDetail.c_str() : laid.rows.back().c_str());
                    }
                }
                if (!keep) {
                    bannerText = std::string("(") + ba::KindName(laid.kind) + ", " +
                                 std::to_string(laid.rows.size()) + " row(s), title " + std::to_string(laid.titleCap) +
                                 " px) " + bannerText;
                }
            }
            g_bannerInk = true;
        } else {
            g_bannerStyle = StyleOf(b.coach, b.rows);
            dp::DrawBanner(&g_bannerCanvas, b.text, g_bannerStyle, g_bannerPlace.sharedStyle);
            UploadBanner();
            bannerNew = true;
            g_bannerInk = false;
        }
        g_bannerDrawn = b.seq;
        if (keep) {
            g_bannerMs = g_bannerShownMs + b.ms;
            bannerText.clear();
        } else {
            g_bannerMs = b.ms;
            g_bannerFirstUs = 0;
            g_bannerShownMs = 0;
            g_bannerSettings = dp::BannerSettings(b.yawDeg, b.pitchDeg, g_bannerPlace);
            g_bannerFollow = dp::Follow{};
        }
    }
    // The ink strip's fade (xr/BannerArt.h MotionAt): sent again at each of its steps, in and out.
    if (g_bannerInk && g_bannerDrawn != 0 && !g_bannerArt.pixels.empty()) {
        int step = ba::AlphaStep(ba::MotionAt(g_bannerShownMs, g_bannerMs).alpha);
        if (step < 1 && g_bannerShownMs == 0) step = 1;  // before its first frame in the headset
        if (step != g_bannerAlphaStep) {
            ba::Faded(g_bannerArt, &g_bannerCanvas, step);
            UploadBanner();
            g_bannerAlphaStep = step;
            stripDirty = true;
        }
    }
    if (bannerNew && !bannerText.empty()) {
        Log("debug panel: the banner is in the layer: %s", bannerText.c_str());
    }
    // A send that failed: a new banner is drawn again next frame, a fade's step sent again.
    const auto sendFailed = [&] {
        if (bannerNew) g_bannerDrawn = 0;
        if (stripDirty) g_bannerAlphaStep = -1;
    };
    if (!dp::Shown(g_settings) && !alert) {  // the banner alone
        if ((bannerNew || stripDirty) && !Send(start)) sendFailed();
        return;
    }
    if (alert) {
        const uint32_t seq = g_alertSeq.load(std::memory_order_acquire);
        if (seq == g_alertDrawn) {  // drawn: the image stays (a new banner's strip goes with it)
            if ((bannerNew || stripDirty) && !Send(start)) sendFailed();
            return;
        }
        Alert a;
        {
            std::lock_guard lock(g_alertLock);
            a = g_alert;
        }
        dp::DrawAlert(&g_canvas, a.title, a.body);
        Upload(0, dp::kHeight);
        if (!Send(start)) {
            if (stripDirty) g_bannerAlphaStep = -1;
            return;
        }
        g_alertDrawn = a.seq;
        g_alertDrawnSeen.store(a.seq, std::memory_order_release);
        g_alertMs = a.ms;
        g_alertFirstUs = 0;
        g_alertShownMs.store(0, std::memory_order_relaxed);
        g_alertFollow = dp::Follow{};
        Log("debug panel: the alert is in the layer: %s", a.title.c_str());
        return;
    }
    if (g_alertDrawn != 0) {  // the alert's time is over: the panel's own text again
        g_alertDrawn = 0;
        g_lastTextUs = 0;
    }

    const float alpha = g_settings.alpha;
    bool textChanged = false;
    if (start - g_lastTextUs >= 200000) {  // 5 times a second
        g_lastTextUs = start;
        dp::DrawText(&g_canvas, Gather(frame, start), alpha);
        textChanged = true;
    }
    g_gameTimes.Recent(start, dp::kGraphSeconds, &g_gameSamples);
    g_xrTimes.Recent(start, dp::kGraphSeconds, &g_xrSamples);
    const float refreshMs = frame.displayPeriodNs ? static_cast<float>(frame.displayPeriodNs) * 1.0e-6f : 0.0f;
    dp::DrawGraph(&g_canvas, g_gameSamples, g_xrSamples, refreshMs, g_panelUs, alpha);
    Upload(textChanged ? 0 : dp::kGraphY, dp::kHeight);

    if (!Send(start)) {
        if (stripDirty) g_bannerAlphaStep = -1;
        return;
    }
    const float us = static_cast<float>(NowUs() - start);
    g_panelUs = g_panelUs > 0.0f ? g_panelUs + (us - g_panelUs) * 0.05f : us;
}

bool Layer(XrSpace space, const float head[3], const float headOrientation[4],
           XrCompositionLayerQuad* quad) {
    // The image holds the alert (g_alertDrawn) or the panel: each shown only as itself.
    const bool alert = g_alertDrawn != 0;
    if (alert ? !AlertWanted() : !dp::Shown(g_settings)) return false;
    if (!g_made || !g_hasImage || !quad) return false;
    const uint64_t now = NowUs();
    const float dt = g_lastLayerUs ? static_cast<float>(now - g_lastLayerUs) * 1.0e-6f : 0.0f;
    g_lastLayerUs = now;
    float yaw = 0.0f, pitch = 0.0f;
    dp::HeadYawPitch(headOrientation, &yaw, &pitch);
    dp::Settings settings = alert ? dp::AlertSettings() : g_settings;
    if (!alert && vrui::Active(g_vrui) && g_bannerPlace.body && bl::PanelAtDefault(settings)) {
        // At its default place the panel covered the left band's outer end: raised clear of it.
        settings.pitchDeg = bl::PanelPitch(
            settings, bl::LeftBandBox(hudlayer::CurrentSettings(), g_vrui, bl::kAssumedAspect,
                                      g_bannerPlace.ink ? ba::kTallestStrip : dp::kWrapBanner));
        static float logged = 1.0e9f;
        if (std::fabs(logged - settings.pitchDeg) > 0.5f) {
            logged = settings.pitchDeg;
            Log("debug panel: at %.0f deg left, %.1f deg %s (debug_panel.txt's default place, kept clear of "
                "the banners' left band)",
                settings.yawDeg, std::fabs(settings.pitchDeg), settings.pitchDeg < 0.0f ? "down" : "up");
        }
    }
    dp::Follow& follow = alert ? g_alertFollow : g_follow;
    follow.Update(yaw, pitch, settings, dt);
    const dp::Pose pose = dp::Place(head, follow.yaw, follow.pitch, settings);
    if (alert) {
        if (g_alertFirstUs == 0) g_alertFirstUs = now;
        g_alertShownMs.store((now - g_alertFirstUs) / 1000, std::memory_order_relaxed);
    }
    *quad = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    quad->layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    quad->space = space;
    quad->eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    quad->subImage.swapchain = g_swapchain;
    quad->subImage.imageRect.offset = {0, 0};
    quad->subImage.imageRect.extent = {dp::kWidth, dp::kHeight};
    quad->subImage.imageArrayIndex = 0;
    quad->pose.position = {pose.position[0], pose.position[1], pose.position[2]};
    quad->pose.orientation = {pose.orientation[0], pose.orientation[1], pose.orientation[2],
                              pose.orientation[3]};
    quad->size = {pose.width, pose.height};
    return true;
}

bool BannerLayer(XrSpace space, const float head[3], const float headOrientation[4],
                 XrCompositionLayerQuad* quad) {
    if (!quad || !g_made || !g_hasImage || g_bannerDrawn == 0) return false;
    // Not sent yet: hidden, unless it is UpdateBanner's new text (the old strip stays till then).
    if (g_bannerDrawn != g_bannerSeq.load(std::memory_order_acquire) &&
        !g_bannerPendingKeep.load(std::memory_order_acquire)) {
        return false;
    }
    if (g_bannerShownMs >= g_bannerMs) return false;
    // Not under the in-game VR menu (it covers the left band): a banner asked from it (the war
    // table's "Tracking: <tale>") starts its time when the menu closes.
    if (ingamemenu::Shown()) return false;
    const uint64_t now = NowUs();
    static uint64_t lastUs = 0;
    const float dt = lastUs ? static_cast<float>(now - lastUs) * 1.0e-6f : 0.0f;
    lastUs = now;
    float yaw = 0.0f, pitch = 0.0f;
    dp::HeadYawPitch(headOrientation, &yaw, &pitch);
    if (!g_bannerCoach && vrui::Active(g_vrui) && g_bannerPlace.body) {
        // The left band (xr/BannerLayout.h): above the HUD's bottom-left content, left of the
        // subtitles, under the top-left corner; its bottom edge fixed, it grows up with its rows.
        const bl::Placed band = bl::PlaceLeft(hudlayer::CurrentSettings(), g_vrui, g_bannerStyle, bl::kAssumedAspect,
                                              g_bannerInk ? ba::kTallestStrip : dp::kWrapBanner);
        g_bannerSettings.yawDeg = band.yaw;
        g_bannerSettings.pitchDeg = band.pitch;
        static float loggedYaw = 1.0e9f, loggedBottom = 1.0e9f;
        if (std::fabs(loggedYaw - band.yaw) > 0.5f || std::fabs(loggedBottom - band.box.bottom) > 0.5f) {
            loggedYaw = band.yaw;
            loggedBottom = band.box.bottom;
            Log("debug panel: the banners' left band: %.1f deg left, from %.1f to %.1f deg down (%d row(s)); %s",
                band.yaw, -band.box.bottom, -band.box.top, g_bannerStyle.rows,
                band.clear ? "clear of the HUD's bottom left, the subtitles and the top left"
                           : "NOT clear of the HUD or the subtitles (hud.txt or vr_ui.txt numbers)");
        }
    }
    g_bannerFollow.Update(yaw, pitch, g_bannerSettings, dt);
    // The ink look slides in from the side as it fades in, and a little out as it goes
    // (xr/BannerArt.h MotionAt): away from the view's middle (left for the left band).
    float slide = 0.0f;
    if (g_bannerInk) {
        const float side = g_bannerSettings.yawDeg >= 0.0f ? 1.0f : -1.0f;
        slide = side * ba::MotionAt(g_bannerShownMs, g_bannerMs).slideDeg * 0.0174532925f;
    }
    const dp::Pose pose =
        dp::PlaceBanner(head, g_bannerFollow.yaw + slide, g_bannerFollow.pitch, g_bannerSettings, g_bannerStyle);
    if (g_bannerFirstUs == 0) g_bannerFirstUs = now;
    g_bannerShownMs = (now - g_bannerFirstUs) / 1000;
    *quad = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    quad->layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    quad->space = space;
    quad->eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    quad->subImage.swapchain = g_swapchain;
    quad->subImage.imageRect.offset = {0, dp::kHeight};
    quad->subImage.imageRect.extent = {g_bannerStyle.widthPx, g_bannerStyle.heightPx};
    quad->subImage.imageArrayIndex = 0;
    quad->pose.position = {pose.position[0], pose.position[1], pose.position[2]};
    quad->pose.orientation = {pose.orientation[0], pose.orientation[1], pose.orientation[2],
                              pose.orientation[3]};
    quad->size = {pose.width, pose.height};
    return true;
}

void ToggleShown() {
    if (g_dir.empty()) {
        Log("debug panel: L3+R3 before the headset's first frames: nothing to show yet");
        return;
    }
    ReadSettings();
    const bool hide = dp::Shown(g_settings);
    const std::wstring path = g_dir + L"debug_panel.txt";
    std::string text;
    {
        std::ifstream file(path, std::ios::binary);
        if (file) text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }
    const std::string next = dp::ToggledText(text, hide);
    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file << next;
    }
    g_settings = dp::Parse(true, next);
    g_follow = dp::Follow{};
    g_lastTextUs = 0;
    Log("debug panel: %s (L3+R3)", hide ? "hidden" : "shown");
}

void ShowAlert(const std::string& title, const std::string& body, uint64_t ms) {
    std::lock_guard lock(g_alertLock);
    g_alert.title = title;
    g_alert.body = body;
    g_alert.ms = ms;
    g_alert.seq = g_alert.seq + 1 == 0 ? 1 : g_alert.seq + 1;
    g_alertSeq.store(g_alert.seq, std::memory_order_release);
}

void ShowBanner(const std::string& text, uint64_t ms, float yawDeg, float pitchDeg, ba::Kind kind) {
    std::lock_guard lock(g_bannerLock);
    const bool upBefore = g_bannerQueue.Up(GetTickCount64());
    const std::string what = upBefore ? OneLine(g_bannerQueue.Current().text) : std::string();
    const bl::Verdict v =
        g_bannerQueue.Ask(MakeItem(text, ms, yawDeg, pitchDeg, false, bl::Kind::Once, kind), GetTickCount64());
    if (v == bl::Verdict::Show || v == bl::Verdict::Same) {
        PublishLocked(v == bl::Verdict::Same);
    } else {
        Log("debug panel: a banner %s (%zu waiting; up now: %s %s): %s", bl::VerdictName(v), g_bannerQueue.Waiting(),
            bl::KindName(g_bannerQueue.Current().kind), what.c_str(), OneLine(text).c_str());
    }
    LogDroppedLocked();
}

bool UpdateBanner(const std::string& text, uint64_t ms, float yawDeg, float pitchDeg, BannerSize size,
                  BannerUse use, ba::Kind kind) {
    std::lock_guard lock(g_bannerLock);
    const uint64_t now = GetTickCount64();
    const bool prompt = use == BannerUse::Prompt;
    const bool coach = size == BannerSize::TwoRows && !prompt;
    const size_t waitingBefore = g_bannerQueue.Waiting();
    const bl::Verdict v = g_bannerQueue.Ask(
        MakeItem(text, ms, yawDeg, pitchDeg, coach, prompt ? bl::Kind::Prompt : bl::Kind::Live, kind), now);
    if (v != bl::Verdict::Show && v != bl::Verdict::Same) return false;
    PublishLocked(v == bl::Verdict::Same);
    if (prompt && g_bannerQueue.Waiting() > waitingBefore) {
        Log("debug panel: a prompt took the strip: the one-shot banner up comes back after it (%zu waiting)",
            g_bannerQueue.Waiting());
    }
    LogDroppedLocked();
    return true;
}

void ClearAlert(const std::string& title) {
    std::lock_guard lock(g_alertLock);
    if (g_alert.seq == 0 || g_alert.title != title) return;
    if (g_alertDone.exchange(g_alert.seq, std::memory_order_acq_rel) != g_alert.seq) {
        Log("debug panel: the alert cleared: %s", title.c_str());
    }
}

uint64_t AlertShownMs() {
    const uint32_t seq = g_alertSeq.load(std::memory_order_acquire);
    return seq != 0 && seq == g_alertDrawnSeen.load(std::memory_order_acquire)
               ? g_alertShownMs.load(std::memory_order_relaxed)
               : 0;
}

void Destroy() {
    Release();
    g_alertDrawn = 0;
    g_bannerDrawn = 0;
    g_bannerInk = false;
    g_bannerAlphaStep = -1;
    {
        std::lock_guard lock(g_bannerLock);
        g_bannerQueue.Clear();
    }
    g_failed = false;
    g_firstImageLogged = false;
    g_session = XR_NULL_HANDLE;  // Init again with the next session
}

// The feature table's row (docs/FEATURE-BASE.md P6): the panel's drawing and copy after
// xrEndFrame, with the frame the hub gave it before.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "debugpanel"; }
    void OnXr(const feature::XrCtx& c) override {
        debugpanellayer::Frame panelFrame;
        panelFrame.rendered = c.rendered;
        panelFrame.pair = c.pair;
        panelFrame.reprojected = c.reprojected;
        panelFrame.displayPeriodNs = c.displayPeriodNs;
        panelFrame.eyeWidth = c.eyeWidth;
        panelFrame.eyeHeight = c.eyeHeight;
        debugpanellayer::Update(panelFrame);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::xr::debugpanellayer
