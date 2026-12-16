#include "core/PerfHook.h"  // perf/game-thread
#include "render/HeadsetResolutionGame.h"
#include "core/SwitchFiles.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/StereoHistory.h"
#include "game/SyncStereo.h"
#include "render/HeadsetResolution.h"
#include "xr/HudLayout.h"

namespace tsv::headsetres {
namespace {

constexpr wchar_t kFile[] = L"resolution.txt";
constexpr wchar_t kKnownFile[] = L"tsushimavr_headset.txt";

std::mutex g_lock;
std::wstring g_dir;
Settings g_settings;
Known g_known;          // from the last start, then this one's
bool g_liveSize = false;  // g_known's eye size is this start's
bool g_liveFov = false;   // and its fields
Size g_given;             // the size the swapchain was last made or resized at by the mod
Size g_asked;             // what the game asked for then
Source g_givenFrom = Source::None;
bool g_gaveUp = false;
uint64_t g_windowStart = 0;
int g_windowCount = 0;
Size g_gameResolution;
Size g_gameOutput;

// The game's display (InstallDisplayHooks): the output it had (`from`) and the one given (`to`).
Size g_displayFrom;
Size g_displayTo;
// For the present thread: the game's output (width << 32 | height), 0 while not known, and
// the last part the safety net logged.
std::atomic<uint64_t> g_outputPacked{0};
std::atomic<uint64_t> g_loggedPart{0};
std::atomic<bool> g_active{false};
std::atomic<uint32_t> g_cameraAspectMilli{0};
GameDisplay g_display = GameDisplay::Unknown;  // the game's display mode, from its registry at start
uint32_t g_windowW = 0, g_windowH = 0;  // and its window's size (WindowWidth x WindowHeight)
bool g_startLogged = false;

// The game's own graphics settings (the key the launcher writes, LauncherCore.h GraphicsValues).
long GraphicsValue(const wchar_t* name) {
    DWORD value = 0, size = sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER,
                        L"Software\\Sucker Punch Productions\\Ghost of Tsushima DIRECTOR'S CUT\\Graphics", name,
                        RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS
               ? static_cast<long>(value)
               : -1;
}

std::string ReadFile(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

void WriteKnown() {
    if (g_dir.empty() || !g_known.Valid()) return;
    std::ofstream file(g_dir + kKnownFile, std::ios::binary | std::ios::trunc);
    file << KnownText(g_known);
}

void LogCoverage(const char* label, uint32_t w, uint32_t h, const Eye& eye, const Cover& need) {
    const Coverage c = CoverageOf(w, h, eye, need);
    if (c.x <= 0.0f) return;
    Log("resolution: %s %ux%u gives each eye %.0f%% x %.0f%% of its pixels (about %.0f x %.0f of "
        "the eye's %u x %u)",
        label, w, h, c.x * 100.0f, c.y * 100.0f, c.x * eye.width, c.y * eye.height, eye.width,
        eye.height);
}

// --- The game's display update (bout 246) -------------------------------------------------------
//
// GhostOfTsushima.exe v1053.9.1110 (read only, 2026-12-09), the display's update at +0x46C640
// (rcx the display, the object behind the vtable at +0x11174B8; rdx the display settings:
// +0 Fullscreen, +1 ExclusiveFullscreen, +0x10/+0x14 the window's size, +0x2C/+0x30
// FullscreenWidth/Height). It works out:
//   the output (display +0x1B8: x, y, w, h, then its shape at +0x1D8): Exclusive the
//     FullscreenWidth x Height, Borderless the monitor's rectangle, Window the window's size;
//     w x h in r14d, ebx and [rbp-0x71], [rbp-0x6D] at +0x46C738 on every path;
//   its shape at +0x46C77D (xmm6): Window w / h times the pixels' shape, else the monitor's;
//   the render size (display +0x158, then +0x188 after the upscaler) in ebx, r14d at
//     +0x46C9C2: Borderless FullscreenWidth x Height scaled by the output, else the mode's;
//   the render size's shape in [rbp-0x59] at +0x46CA05 (the mode's, or w / h when
//     settings +0xBC is 3).
// The renderer copies the output's size at +0x4DB3D6 (renderer +0x2B65AC) and the render
// size at +0x4DB47F (GoTFix's `resolution` place): its picture is the output's size, drawn
// from the swapchain's top left. Each site is checked byte for byte; any other build leaves
// them all out (the safety net, DrawnIn, still keeps the view centred).

struct Site {
    uint32_t check;          // the bytes checked start here
    uint8_t bytes[24];
    size_t count;
    uint32_t hook;           // the hook's place (inside the checked bytes)
    const char* what;
};

constexpr Site kOutputSite{0x46C72A,
                           {0x44, 0x8B, 0x77, 0x10, 0x8B, 0x5F, 0x14, 0x44, 0x89, 0x75, 0x8F, 0x89,
                            0x5D, 0x93, 0x48, 0x8D, 0x4D, 0x67, 0x80, 0x3F, 0x00},
                           21, 0x46C738, "output"};
constexpr Site kShapeSite{0x46C775,
                          {0xF3, 0x0F, 0x5E, 0xC8, 0xF3, 0x0F, 0x59, 0xF1, 0xF3, 0x0F, 0x11, 0x75, 0xA7},
                          13, 0x46C77D, "output's shape"};
constexpr Site kRenderSite{0x46C9BD,
                           {0xF3, 0x4C, 0x0F, 0x2C, 0xF2, 0x33, 0xC9, 0x48, 0x89, 0x4D, 0x87, 0x89,
                            0x5D, 0x8F, 0x44, 0x89, 0x75, 0x93},
                           18, 0x46C9C2, "render size"};
constexpr Site kRenderShapeSite{0x46C9F8,
                                {0xF3, 0x0F, 0x10, 0x86, 0x08, 0x02, 0x00, 0x00, 0xF3, 0x0F, 0x11,
                                 0x45, 0xA7, 0xF3, 0x0F, 0x10, 0x86, 0x64, 0x02, 0x00, 0x00},
                                21, 0x46CA05, "render size's shape"};

SafetyHookMid g_outputHook, g_shapeHook, g_renderHook, g_renderShapeHook;

bool SiteMatches(const uint8_t* base, size_t size, const Site& site) {
    return site.check + site.count <= size && std::memcmp(base + site.check, site.bytes, site.count) == 0;
}

template <typename T>
T ReadAt(uintptr_t address) {
    T value{};
    std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof(T));
    return value;
}

template <typename T>
void WriteAt(uintptr_t address, T value) {
    std::memcpy(reinterpret_cast<void*>(address), &value, sizeof(T));
}

// Settings +0 Fullscreen, +1 Exclusive: the size of the mod's own is refused in Exclusive (as
// for the swapchain).
bool Exclusive(uintptr_t settings) {
    return ReadAt<uint8_t>(settings) != 0 && ReadAt<uint8_t>(settings + 1) != 0;
}

// The size the display is given (from the game's own output `from`), or nothing.
Size DisplaySize(Size from) {
    std::lock_guard lock(g_lock);
    if (g_settings.mode == Mode::Off || g_gaveUp || !from.Valid()) return {};
    const Cover need = CoverOf(g_known.eyes[0], g_known.eyes[1]);
    const Target t = TargetSize(g_settings, g_known.eyes[0], need, from.width, from.height);
    if (!t.size.Valid()) return {};
    if (g_displayFrom.width != from.width || g_displayFrom.height != from.height ||
        g_displayTo.width != t.size.width || g_displayTo.height != t.size.height) {
        Log("resolution: the game's display: its output %ux%u given %ux%u (%s, from %s), and its "
            "render size the same",
            from.width, from.height, t.size.width, t.size.height, ModeName(g_settings.mode),
            SourceName(t.source));
    }
    g_displayFrom = from;
    g_displayTo = t.size;
    return t.size;
}

// The output, before its shape is worked out (every path has its w x h in r14d, ebx and the
// output's record at rbp-0x79).
void OnDisplayOutput(SafetyHookContext& ctx) {
    if (Exclusive(ctx.rdi)) return;
    const Size from{static_cast<uint32_t>(ctx.r14), static_cast<uint32_t>(ctx.rbx)};
    const Size to = DisplaySize(from);
    if (!to.Valid()) return;
    ctx.r14 = to.width;
    ctx.rbx = to.height;
    WriteAt<uint32_t>(ctx.rbp - 0x71, to.width);
    WriteAt<uint32_t>(ctx.rbp - 0x6D, to.height);
}

std::pair<Size, Size> Given() {
    std::lock_guard lock(g_lock);
    return {g_displayFrom, g_displayTo};
}

// The output's shape: in Window it was worked out from the size given; Borderless takes the
// monitor's, so it is turned to the given size's.
void OnDisplayShape(SafetyHookContext& ctx) {
    if (Exclusive(ctx.rdi) || ReadAt<uint8_t>(ctx.rdi) == 0) return;
    const auto [from, to] = Given();
    if (!to.Valid() || static_cast<uint32_t>(ctx.r14) != to.width) return;  // not given this time
    ctx.xmm6.f32[0] = ShapeFor(ctx.xmm6.f32[0], from, to);
}

// The render size: the size given (the upscaler, after this, still takes its share).
void OnDisplayRender(SafetyHookContext& ctx) {
    if (Exclusive(ctx.rdi)) return;
    const auto [from, to] = Given();
    if (!to.Valid() || ReadAt<uint32_t>(ctx.rsi + 0x1C0) != to.width ||
        ReadAt<uint32_t>(ctx.rsi + 0x1C4) != to.height) {
        return;  // the output was not given this time
    }
    ctx.rbx = to.width;
    ctx.r14 = to.height;
}

// The render size's shape: the mode's (the monitor's) unless the game took w / h.
void OnDisplayRenderShape(SafetyHookContext& ctx) {
    if (Exclusive(ctx.rdi) || ReadAt<uint32_t>(ctx.rdi + 0xBC) == 3) return;
    const auto [from, to] = Given();
    if (!to.Valid() || static_cast<uint32_t>(ctx.rbx) != to.width ||
        static_cast<uint32_t>(ctx.r14) != to.height) {
        return;
    }
    WriteAt<float>(ctx.rbp - 0x59, ShapeFor(ReadAt<float>(ctx.rbp - 0x59), from, to));
}

}  // namespace

void InstallDisplayHooks(uint8_t* base, size_t size) {
    if (!base || !g_active.load(std::memory_order_relaxed)) return;
    const Site* sites[] = {&kOutputSite, &kShapeSite, &kRenderSite, &kRenderShapeSite};
    for (const Site* site : sites) {
        if (!SiteMatches(base, size, *site)) {
            Log("resolution: the game's display: the %s place (+0x%X) is not this build's bytes: "
                "the display is left as it is (the headset shows the part the game draws)",
                site->what, site->hook);
            return;
        }
    }
    g_outputHook = safetyhook::create_mid(base + kOutputSite.hook, TSV_PERF_MID(OnDisplayOutput, "HeadsetResolutionGame: OnDisplayOutput"));
    g_shapeHook = safetyhook::create_mid(base + kShapeSite.hook, TSV_PERF_MID(OnDisplayShape, "HeadsetResolutionGame: OnDisplayShape"));
    g_renderHook = safetyhook::create_mid(base + kRenderSite.hook, TSV_PERF_MID(OnDisplayRender, "HeadsetResolutionGame: OnDisplayRender"));
    g_renderShapeHook = safetyhook::create_mid(base + kRenderShapeSite.hook, TSV_PERF_MID(OnDisplayRenderShape, "HeadsetResolutionGame: OnDisplayRenderShape"));
    const bool all = g_outputHook && g_shapeHook && g_renderHook && g_renderShapeHook;
    if (!all) {
        // All or none: a part would give the game an output without its render size.
        g_outputHook = {};
        g_shapeHook = {};
        g_renderHook = {};
        g_renderShapeHook = {};
    }
    Log("resolution: the game's display hooks %s (output +0x%X, shape +0x%X, render +0x%X, render "
        "shape +0x%X)",
        all ? "installed" : "FAILED (none kept)", kOutputSite.hook, kShapeSite.hook, kRenderSite.hook,
        kRenderShapeSite.hook);
}

void Init(const std::wstring& dir, bool safeMode) {
    std::lock_guard lock(g_lock);
    g_dir = dir;
    g_display = DisplayOf(GraphicsValue(L"Fullscreen"), GraphicsValue(L"ExclusiveFullscreen"));
    {
        const long w = GraphicsValue(L"WindowWidth"), h = GraphicsValue(L"WindowHeight");
        g_windowW = w > 0 ? static_cast<uint32_t>(w) : 0;
        g_windowH = h > 0 ? static_cast<uint32_t>(h) : 0;
    }
    if (g_display != GameDisplay::Window && g_display != GameDisplay::Unknown) {
        Log("resolution: the game is set to %s, not Window: start the game from TsushimaVR.exe, which "
            "sets Window (the headset's size comes from resolution.txt, not the monitor)",
            DisplayName(g_display));
    }
    g_known = ParseKnown(ReadFile(dir + kKnownFile));
    const bool fileThere = switches::SwitchOn(dir, kFile);
    // B12-C eye_size=1 (game/StereoHistory.h): with no resolution.txt and native_stereo.txt `on`,
    // the headset's own eye size (resolution.txt `eye`).
    bool nativeThere = false;
    const std::string native = switches::SwitchText(dir, L"native_stereo.txt", &nativeThere);
    const bool nativeOn =
        nativeThere && syncstereo::ParseSwitch(true, native).mode == syncstereo::Mode::On;
    const std::string text = stereohistory::ResolutionText(
        fileThere, fileThere ? switches::SwitchText(dir, kFile) : std::string(), nativeOn,
        stereohistory::ParseWords(nativeThere ? native : std::string()));
    const bool there = fileThere || !text.empty();
    g_settings = there ? Parse(text) : Settings{};
    if (!fileThere && there) {
        Log("resolution: native_stereo.txt `on` with eye_size=1 and no resolution.txt: `eye`, the "
            "headset's own eye size (B12-C)");
    }
    if (there && safeMode) {
        g_settings = Settings{};
        g_active.store(false, std::memory_order_relaxed);
        Log("resolution: safe mode: resolution.txt is left out, the game's own size");
        return;
    }
    g_active.store(g_settings.mode != Mode::Off, std::memory_order_relaxed);
    if (!g_settings.understood) {
        Log("resolution: resolution.txt was not understood (off | match | eye | scale <pct> | size <w> <h>): "
            "the game's own size");
    } else if (g_settings.mode != Mode::Off) {
        Log("resolution: %s%s (EXPERIMENTAL, docs/HEADSET-RESOLUTION.md); the headset at the last "
            "start: %s",
            ModeName(g_settings.mode),
            g_settings.mode == Mode::Scale || g_settings.mode == Mode::Eye
                ? (" " + std::to_string(static_cast<int>(g_settings.percent)) + "%").c_str()
                : "",
            g_known.Valid() ? (std::to_string(g_known.eyes[0].width) + "x" +
                               std::to_string(g_known.eyes[0].height) + " an eye" +
                               (g_known.eyes[0].HasFov() ? ", fields known" : ", fields not known"))
                                  .c_str()
                            : "not known");
    }
}

bool Active() {
    std::lock_guard lock(g_lock);
    return g_settings.mode != Mode::Off;
}

bool Override(uint32_t* width, uint32_t* height, bool windowed, const char* where) {
    if (!width || !height) return false;
    std::lock_guard lock(g_lock);
    if (g_settings.mode == Mode::Off || g_gaveUp) return false;
    if (!windowed) {
        Log("resolution: %s: exclusive fullscreen, so the game's own %ux%u (use Borderless or "
            "Window for resolution.txt)",
            where, *width, *height);
        return false;
    }
    // A loop of resizes (the game asking for its window's size again and again) gives up.
    const uint64_t now = GetTickCount64();
    if (now - g_windowStart > 2000) {
        g_windowStart = now;
        g_windowCount = 0;
    }
    if (++g_windowCount > 6) {
        g_gaveUp = true;
        Log("resolution: %s: the game resized %d times in 2 s: given up, the game's own size from "
            "now on (tell the developer, with this log)",
            where, g_windowCount);
        return false;
    }
    uint32_t gameW = *width, gameH = *height;
    if (!gameW || !gameH) {
        // "The window's size": the size of the monitor the game is on is close enough for
        // `match` (borderless covers it).
        gameW = static_cast<uint32_t>(GetSystemMetrics(SM_CXSCREEN));
        gameH = static_cast<uint32_t>(GetSystemMetrics(SM_CYSCREEN));
    }
    // The game asks at the size the mod gave its display: the size is worked out from the
    // display's own from before (the same answer, for `match` too).
    if (g_displayTo.Valid() && g_displayFrom.Valid() && gameW == g_displayTo.width &&
        gameH == g_displayTo.height) {
        gameW = g_displayFrom.width;
        gameH = g_displayFrom.height;
    }
    const Cover need = CoverOf(g_known.eyes[0], g_known.eyes[1]);
    const Target t = TargetSize(g_settings, g_known.eyes[0], need, gameW, gameH);
    if (!t.size.Valid()) {
        Log("resolution: %s: %s needs the headset's eye size, not known yet (start once with the "
            "headset): the game's own %ux%u",
            where, ModeName(g_settings.mode), gameW, gameH);
        return false;
    }
    g_asked = {gameW, gameH};
    g_given = t.size;
    g_givenFrom = t.source;
    *width = t.size.width;
    *height = t.size.height;
    Log("resolution: %s: the game asked for %ux%u, given %ux%u (%s, from %s%s)", where, gameW,
        gameH, t.size.width, t.size.height, ModeName(g_settings.mode), SourceName(t.source),
        g_liveFov ? "" : (g_known.eyes[0].HasFov() ? ", the last start's" : ""));
    LogCoverage("the game's own", gameW, gameH, g_known.eyes[0], need);
    LogCoverage("given", t.size.width, t.size.height, g_known.eyes[0], need);
    return true;
}

bool GaveUp() {
    std::lock_guard lock(g_lock);
    return g_gaveUp;
}

void SetEyeSize(uint32_t width, uint32_t height, const char* system, const char* runtime) {
    std::lock_guard lock(g_lock);
    const bool changed = g_known.eyes[0].width != width || g_known.eyes[0].height != height;
    for (Eye& e : g_known.eyes) {
        e.width = width;
        e.height = height;
    }
    if (system) g_known.system = system;
    if (runtime) g_known.runtime = runtime;
    g_liveSize = true;
    const int table = FindHeadset(g_known.system);
    Log("resolution: the headset: %s (%s), %ux%u an eye%s%s", g_known.system.c_str(),
        g_known.runtime.c_str(), width, height,
        table >= 0 ? ", like the table's " : "", table >= 0 ? kHeadsets[table].name : "");
    if (changed && g_given.Valid()) {
        Log("resolution: the eye size changed since the last start: the game's size was made "
            "from the old one; it is right from the next start");
    }
    WriteKnown();
}

void SetEyeFov(const float left[4], const float right[4]) {
    std::lock_guard lock(g_lock);
    const float* tans[2] = {left, right};
    for (int i = 0; i < 2; ++i) {
        Eye& e = g_known.eyes[i];
        e.tanLeft = tans[i][0];
        e.tanRight = tans[i][1];
        e.tanUp = tans[i][2];
        e.tanDown = tans[i][3];
    }
    g_liveFov = true;
    WriteKnown();
    const Eye& eye = g_known.eyes[0];
    const Cover need = CoverOf(g_known.eyes[0], g_known.eyes[1]);
    if (!need.Valid() || !eye.HasSize()) return;
    Log("resolution: the eyes cover tan %.3f across and %.3f up and down (shape %.3f); the "
        "eye's own density %.0f x %.0f pixels a tangent",
        need.tanH, need.tanV, need.tanH / need.tanV, eye.DensityX(), eye.DensityY());
    // The single flat HUD quad's research (docs/VR-UI-SINGLE-QUAD.md): the eye's degrees and
    // pixels a degree in its middle, and the widest flat quad that keeps its corners 35 deg in.
    {
        const float d = 180.0f / 3.14159265f;
        const float ppd = eye.DensityX() / d;
        const float w169 = hud::FlatWidthForCorner(35.0f, 9.0f / 16.0f);
        const float eyeAspect = static_cast<float>(eye.height) / static_cast<float>(eye.width);
        const float wEye = hud::FlatWidthForCorner(35.0f, eyeAspect);
        Log("hud fit: the left eye L %.1f R %.1f U %.1f D %.1f deg, %.1f eye pixels a degree in the middle; one flat "
            "quad within 35 deg corners: 16:9 %.1f deg wide (text of 22 px of 1440 at %.2f deg, 18 px at %.2f), "
            "the eye's shape %.1f deg wide; 0.6 deg for 22 px text needs %.1f deg",
            std::atan(eye.tanLeft < 0 ? -eye.tanLeft : eye.tanLeft) * d, std::atan(eye.tanRight) * d,
            std::atan(eye.tanUp) * d, std::atan(eye.tanDown < 0 ? -eye.tanDown : eye.tanDown) * d, ppd, w169,
            hud::FlatFeatureDeg(22.0f / 2560.0f, w169), hud::FlatFeatureDeg(18.0f / 2560.0f, w169), wEye,
            hud::FlatWidthForFeature(22.0f / 2560.0f, 0.6f));
    }
    // What each word would give from the game's present size, for the docs' table.
    const Size game = g_asked.Valid() ? g_asked : (g_gameResolution.Valid() ? g_gameResolution : Size{2560, 1440});
    LogCoverage(g_given.Valid() ? "the game's own size was" : "the game's", game.width, game.height, eye, need);
    if (g_given.Valid()) LogCoverage("now", g_given.width, g_given.height, eye, need);
    const char* words[] = {"match", "eye", "scale 50", "scale 60", "scale 70", "scale 85", "scale 100"};
    for (const char* w : words) {
        const Target t = TargetSize(Parse(w), eye, need, game.width, game.height);
        if (!t.size.Valid()) continue;
        char label[64];
        std::snprintf(label, sizeof(label), "with `%s`,", w);
        LogCoverage(label, t.size.width, t.size.height, eye, need);
    }
    if (!g_startLogged) {
        // The one line (HeadsetResolution.h StartLine): the display mode, the setting, the size
        // each eye's image is drawn at, and its share of the eye's own pixels.
        g_startLogged = true;
        const Size own = g_asked.Valid() ? g_asked
                         : g_windowW && g_windowH ? Size{g_windowW, g_windowH}
                                                  : game;
        Log("%s", StartLine(g_display, g_gaveUp ? Settings{} : g_settings, eye, need, own.width, own.height).c_str());
    }
    if (g_given.Valid() && g_givenFrom == Source::EyeSize) {
        Log("resolution: the game's size was made from the runtime's eye size only; with the "
            "fields known now, the next start is exact");
    }
}

void GameResolution(uint32_t renderW, uint32_t renderH, uint32_t outputW, uint32_t outputH) {
    Size given;
    {
        std::lock_guard lock(g_lock);
        if (g_gameResolution.width == renderW && g_gameResolution.height == renderH &&
            g_gameOutput.width == outputW && g_gameOutput.height == outputH) {
            return;
        }
        g_gameResolution = {renderW, renderH};
        g_gameOutput = {outputW, outputH};
        given = g_given;
    }
    const Size output{outputW, outputH};
    g_outputPacked.store(output.Valid() ? (static_cast<uint64_t>(outputW) << 32 | outputH) : 0,
                         std::memory_order_relaxed);
    const bool same = given.Valid() && output.Valid() && outputW == given.width && outputH == given.height;
    Log("resolution: the game's own resolution is now %ux%u, its output %ux%u%s", renderW, renderH,
        outputW, outputH,
        !given.Valid() || !output.Valid()
            ? ""
            : same ? " (the size the mod gave its swapchain: the whole swapchain is drawn)"
                   : " (NOT the size the mod gave its swapchain: the headset shows only the part the "
                     "game draws, see the WARNING)");
}

Drawn DrawnIn(uint32_t width, uint32_t height) {
    const Size swapchain{width, height};
    if (!g_active.load(std::memory_order_relaxed)) return Drawn{swapchain};
    const uint64_t packed = g_outputPacked.load(std::memory_order_relaxed);
    const Size output{static_cast<uint32_t>(packed >> 32), static_cast<uint32_t>(packed & 0xFFFFFFFFu)};
    const Drawn d = DrawnPart(swapchain, output);
    if (d.mismatch) {
        const uint64_t key = (static_cast<uint64_t>(width) << 48) ^ (static_cast<uint64_t>(height) << 32) ^ packed;
        if (g_loggedPart.exchange(key, std::memory_order_relaxed) != key) {
            Log("resolution: WARNING: the game draws %ux%u into the %ux%u swapchain (its display did "
                "not take the mod's size); the headset shows only the %ux%u from the top left, with "
                "the game's own frustum, so the view stays centred (only less sharp than asked)",
                output.width, output.height, width, height, d.size.width, d.size.height);
        }
    } else if (output.Valid()) {
        g_loggedPart.store(0, std::memory_order_relaxed);
    }
    return d;
}

void NoteCameraAspect(float aspect) {
    if (!g_active.load(std::memory_order_relaxed) || !(aspect > 0.0f) || !std::isfinite(aspect)) return;
    const uint32_t milli = static_cast<uint32_t>(aspect * 1000.0f + 0.5f);
    if (g_cameraAspectMilli.exchange(milli, std::memory_order_relaxed) == milli) return;
    Size given;
    {
        std::lock_guard lock(g_lock);
        given = g_given;
    }
    if (!given.Valid()) {
        Log("resolution: the camera's shape is %.3f (the swapchain's size not given)", aspect);
        return;
    }
    const float want = static_cast<float>(given.width) / given.height;
    Log("resolution: the camera's shape is %.3f, the swapchain's %.3f%s", aspect, want,
        std::fabs(aspect - want) <= 0.02f * want
            ? " (the same: the game's frustum is the swapchain's shape)"
            : " (NOT the same: the frustum is widened to the camera's shape; the picture is right, "
              "only fewer of its pixels are in the eye)");
}

}  // namespace tsv::headsetres
