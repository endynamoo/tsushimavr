#include "render/HeadsetResolutionGame.h"
#include "core/SwitchFiles.h"

#include <windows.h>

#include <fstream>
#include <mutex>
#include <sstream>

#include "common/Log.h"
#include "render/HeadsetResolution.h"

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

}  // namespace

void Init(const std::wstring& dir, bool safeMode) {
    std::lock_guard lock(g_lock);
    g_dir = dir;
    g_known = ParseKnown(ReadFile(dir + kKnownFile));
    const bool there = switches::SwitchOn(dir, kFile);
    g_settings = there ? Parse(switches::SwitchText(dir, kFile)) : Settings{};
    if (there && safeMode) {
        g_settings = Settings{};
        Log("resolution: safe mode: resolution.txt is left out, the game's own size");
        return;
    }
    if (!g_settings.understood) {
        Log("resolution: resolution.txt was not understood (off | match | eye | scale <pct> | size <w> <h>): "
            "the game's own size");
    } else if (g_settings.mode != Mode::Off) {
        Log("resolution: %s%s (EXPERIMENTAL, docs/HEADSET-RESOLUTION.md); the headset at the last "
            "start: %s",
            ModeName(g_settings.mode),
            g_settings.mode == Mode::Scale ? (" " + std::to_string(static_cast<int>(g_settings.percent)) + "%").c_str()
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
    if (g_given.Valid() && g_givenFrom == Source::EyeSize) {
        Log("resolution: the game's size was made from the runtime's eye size only; with the "
            "fields known now, the next start is exact");
    }
}

void GameResolution(uint32_t width, uint32_t height) {
    Size given;
    {
        std::lock_guard lock(g_lock);
        if (g_gameResolution.width == width && g_gameResolution.height == height) return;
        g_gameResolution = {width, height};
        given = g_given;
    }
    Log("resolution: the game's own resolution is now %ux%u%s", width, height,
        given.Valid() && (width != given.width || height != given.height)
            ? " (NOT the size the mod gave its swapchain: the game may draw a part of it)"
            : "");
}

}  // namespace tsv::headsetres
