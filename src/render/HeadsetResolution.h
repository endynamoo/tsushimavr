#pragma once

// resolution.txt (docs/HEADSET-RESOLUTION.md): the game drawn at a size shaped like the
// headset's eye, not like the desktop. EXPERIMENTAL. No game or Windows code here, so it can be
// tested on its own (tests/headset_resolution_selftest.cpp).
//
//   off               nothing (the same as no file): the game's own size (the launcher's
//                     Resolution, 2560 x 1440 by default)
//   match             the eye's shape at the same number of pixels as the game's own size:
//                     the same cost, but none of them drawn outside what the eye sees
//   eye [<pct>]       the runtime's own eye size (the owner's Quest: 2688 x 2880, "2880p"):
//                     about 2.1x the pixels of 2560 x 1440; with a percent (20..200), that
//                     share of it per side (the launcher's Auto and its Scale write this)
//   scale <pct>       the eye's shape at <pct> percent of the headset's own pixel density
//                     (20..150; 100 is one game pixel for each of the runtime's recommended
//                     eye pixels in the middle of the view)
//   size <w> <h>      exactly this size (each side 360..8192)
//
// Why it matters. The mod gives the game a symmetric frustum that covers both eyes
// (cameramath::CoverFov): at 16:9 the game must widen it far beyond the eye to keep its own
// shape, so most of its columns are drawn where no eye looks. With a Quest 3 (OpenXR on the
// 2026-12-09 log: eye 2688 x 2880, tangents left 1.375, right 0.840, up 0.966, down 1.428),
// 2560 x 1440 puts about 1110 x 1210 of the game's pixels into each eye (41% and 42% of the
// eye's pixels per side). `match` (1880 x 1960 at the same cost) puts about 1515 x 1635 there
// (56% and 57%), and the runtime still gets the image with its true frustum, so nothing is
// stretched (tests/headset_resolution_selftest.cpp has these numbers).
//
// How the size is applied (render/HeadsetResolutionGame.cpp): the game's DXGI swapchain is
// made (and resized) at this size, whatever its window is. The headset's frustum is the one
// the mod already gives the game (the view's own aspect, view+0x67C), so the eye sees the
// same field; only the shape of the pixels changes. The desktop window shows the same image
// stretched to the window (no letterbox: the window is a mirror; the headset is what counts).

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>

namespace tsv::headsetres {

enum class Mode { Off, Match, Eye, Scale, Size };

inline const char* ModeName(Mode mode) {
    switch (mode) {
        case Mode::Match: return "match";
        case Mode::Eye: return "eye";
        case Mode::Scale: return "scale";
        case Mode::Size: return "size";
        default: return "off";
    }
}

inline constexpr float kMinPercent = 20.0f;
inline constexpr float kMaxPercent = 150.0f;
inline constexpr float kMaxEyePercent = 200.0f;  // `eye <pct>`: the launcher's Scale goes to 200%
inline constexpr uint32_t kMinSide = 360;
inline constexpr uint32_t kMaxSide = 8192;
inline constexpr uint32_t kAlign = 8;  // both sides a multiple of 8, as GPUs and upscalers like

struct Settings {
    Mode mode = Mode::Off;
    float percent = 0.0f;           // Scale, and Eye's share per side (100 for plain `eye`)
    uint32_t width = 0, height = 0;  // Size
    bool understood = true;  // false: the text was not understood, so it is off
};

// The file's text. Words in any case; `#` starts a comment (the launcher keeps a note there).
inline Settings Parse(const std::string& text) {
    std::string clean;
    bool comment = false;
    for (const char c : text) {
        if (c == '#') comment = true;
        if (c == '\n' || c == '\r') comment = false;
        if (!comment) clean += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    std::istringstream in(clean);
    std::string word;
    Settings s;
    if (!(in >> word) || word == "off") return s;
    const Settings bad{Mode::Off, 0.0f, 0, 0, false};
    const auto number = [&](double* out) {
        std::string next;
        if (!(in >> next)) return false;
        char* end = nullptr;
        const double value = std::strtod(next.c_str(), &end);
        if (end == next.c_str() || *end != 0 || !std::isfinite(value)) return false;
        *out = value;
        return true;
    };
    const auto nothingMore = [&] {
        std::string extra;
        return !(in >> extra);
    };
    if (word == "match") {
        s.mode = Mode::Match;
        return nothingMore() ? s : bad;
    }
    if (word == "eye") {
        s.mode = Mode::Eye;
        s.percent = 100.0f;
        std::string next;
        if (!(in >> next)) return s;
        char* end = nullptr;
        const double pct = std::strtod(next.c_str(), &end);
        if (end == next.c_str() || *end != 0 || !std::isfinite(pct) || !nothingMore()) return bad;
        s.percent = static_cast<float>(std::clamp(pct, static_cast<double>(kMinPercent),
                                                  static_cast<double>(kMaxEyePercent)));
        return s;
    }
    if (word == "scale") {
        double pct = 0.0;
        if (!number(&pct) || !nothingMore()) return bad;
        s.mode = Mode::Scale;
        s.percent = static_cast<float>(std::clamp(pct, static_cast<double>(kMinPercent),
                                                  static_cast<double>(kMaxPercent)));
        return s;
    }
    if (word == "size") {
        double w = 0.0, h = 0.0;
        if (!number(&w) || !number(&h) || !nothingMore()) return bad;
        if (w < kMinSide || h < kMinSide || w > kMaxSide || h > kMaxSide) return bad;
        s.mode = Mode::Size;
        s.width = static_cast<uint32_t>(w);
        s.height = static_cast<uint32_t>(h);
        return s;
    }
    return bad;
}

// --- The headset's eyes ---------------------------------------------------------------------

// One eye as OpenXR gives it: the runtime's recommended image size, and the tangents of its
// field (tan of the XrFovf angles: left and down are negative), when they are known.
struct Eye {
    uint32_t width = 0, height = 0;
    float tanLeft = 0.0f, tanRight = 0.0f, tanUp = 0.0f, tanDown = 0.0f;

    bool HasSize() const { return width > 0 && height > 0; }
    bool HasFov() const {
        return std::isfinite(tanLeft) && std::isfinite(tanRight) && std::isfinite(tanUp) &&
               std::isfinite(tanDown) && tanRight - tanLeft > 0.1f && tanUp - tanDown > 0.1f;
    }
    // Pixels per unit of tangent in the eye's own image.
    float DensityX() const { return HasFov() ? width / (tanRight - tanLeft) : 0.0f; }
    float DensityY() const { return HasFov() ? height / (tanUp - tanDown) : 0.0f; }
};

// The symmetric frustum that covers both eyes (as HeadTracking's needTanH / needTanV).
struct Cover {
    float tanH = 0.0f, tanV = 0.0f;
    bool Valid() const { return tanH > 0.05f && tanV > 0.05f; }
};

inline Cover CoverOf(const Eye& a, const Eye& b) {
    Cover c;
    for (const Eye* e : {&a, &b}) {
        if (!e->HasFov()) continue;
        c.tanH = std::max({c.tanH, std::fabs(e->tanLeft), std::fabs(e->tanRight)});
        c.tanV = std::max({c.tanV, std::fabs(e->tanUp), std::fabs(e->tanDown)});
    }
    return c;
}

// The frustum the game draws at this image aspect (cameramath::CoverFov, then the width from
// the aspect): it covers `need` and keeps the image's shape.
inline Cover DrawnFrustum(const Cover& need, float aspect) {
    Cover c;
    if (!need.Valid() || !(aspect > 0.0f)) return c;
    c.tanV = std::max(need.tanV, need.tanH / aspect);
    c.tanH = c.tanV * aspect;
    return c;
}

// How much of the eye's pixel density an image of w x h brings, per side (1 = one image pixel
// per eye pixel in the middle of the view). 0 when the eye's field is not known.
struct Coverage {
    float x = 0.0f, y = 0.0f;
};

inline Coverage CoverageOf(uint32_t w, uint32_t h, const Eye& eye, const Cover& need) {
    Coverage out;
    if (!w || !h || !eye.HasFov() || !need.Valid()) return out;
    const Cover drawn = DrawnFrustum(need, static_cast<float>(w) / static_cast<float>(h));
    out.x = (w / (2.0f * drawn.tanH)) / eye.DensityX();
    out.y = (h / (2.0f * drawn.tanV)) / eye.DensityY();
    return out;
}

// --- The size to draw at ------------------------------------------------------------------------

struct Size {
    uint32_t width = 0, height = 0;
    bool Valid() const { return width > 0 && height > 0; }
};

inline uint32_t Align(double side) {
    const double r = std::round(side / kAlign) * kAlign;
    return static_cast<uint32_t>(std::clamp(r, static_cast<double>(kMinSide), static_cast<double>(kMaxSide)));
}

// w x h (any doubles) into the limits, keeping the shape where it can, then both sides
// rounded to a multiple of 8.
inline Size Fit(double w, double h) {
    if (!(w > 0.0) || !(h > 0.0) || !std::isfinite(w) || !std::isfinite(h)) return {};
    const double big = std::max(w, h);
    if (big > kMaxSide) {
        w *= kMaxSide / big;
        h *= kMaxSide / big;
    }
    const double least = std::min(w, h);
    if (least < kMinSide) {
        w *= kMinSide / least;
        h *= kMinSide / least;
    }
    return {Align(w), Align(h)};
}

// The shape (width / height) to draw: the frustum that covers both eyes, else the runtime's
// recommended eye image (a first start, before the eyes' fields are known: close, not exact).
inline float EyeAspect(const Eye& eye, const Cover& need) {
    if (need.Valid()) return need.tanH / need.tanV;
    if (eye.HasSize()) return static_cast<float>(eye.width) / static_cast<float>(eye.height);
    return 0.0f;
}

// Where the size came from, for the log.
enum class Source { None, Fov, EyeSize, Given };

inline const char* SourceName(Source s) {
    switch (s) {
        case Source::Fov: return "the eyes' fields";
        case Source::EyeSize: return "the runtime's eye size only (fields not known yet: one start "
                                     "with the headset writes them)";
        case Source::Given: return "resolution.txt";
        default: return "nothing";
    }
}

struct Target {
    Size size;
    Source source = Source::None;
};

// The size for these settings. `eye`: either eye (both have the same image size); `need`:
// CoverOf both; `gameW` x `gameH`: what the game asked for. Nothing (Valid() false) leaves
// the game's own size.
inline Target TargetSize(const Settings& s, const Eye& eye, const Cover& need, uint32_t gameW,
                         uint32_t gameH) {
    Target t;
    switch (s.mode) {
        case Mode::Size:
            t.size = Fit(s.width, s.height);
            t.source = Source::Given;
            return t;
        case Mode::Match: {
            const float aspect = EyeAspect(eye, need);
            if (!(aspect > 0.0f) || !gameW || !gameH) return t;
            const double pixels = static_cast<double>(gameW) * gameH;
            const double h = std::sqrt(pixels / aspect);
            t.size = Fit(h * aspect, h);
            t.source = need.Valid() && eye.HasFov() ? Source::Fov : Source::EyeSize;
            return t;
        }
        case Mode::Eye:
            if (eye.HasSize()) {
                const double k = (s.percent > 0.0f ? s.percent : 100.0f) / 100.0;
                t.size = Fit(eye.width * k, eye.height * k);
                t.source = Source::EyeSize;
            }
            return t;
        case Mode::Scale: {
            const double k = s.percent / 100.0;
            if (need.Valid() && eye.HasFov() && eye.HasSize()) {
                t.size = Fit(2.0 * need.tanH * eye.DensityX() * k, 2.0 * need.tanV * eye.DensityY() * k);
                t.source = Source::Fov;
            } else if (eye.HasSize()) {
                t.size = Fit(eye.width * k, eye.height * k);
                t.source = Source::EyeSize;
            }
            return t;
        }
        default:
            return t;
    }
}

// --- The game's own size made to follow (bout 246, 2026-12-09) ----------------------------------
//
// Giving the swapchain a size is not enough: the game sizes its picture from its display
// settings (its "output": the monitor in Borderless, the window in Window), and with `eye` it
// drew its 2560 x 1440 into the top left of the 2688 x 2880 swapchain ("the game's own
// resolution is now 2560x1440 (NOT the size ...)"); the headset showed the whole swapchain, so
// the picture sat in the top of the eye. So the mod also gives the game's display its size
// (render/HeadsetResolutionGame.cpp, GhostOfTsushima.exe's display update, behind byte checks):
// the output, the picture's shape and the render size all the swapchain's.

// The shape the game keeps for its output after the mod gives it `to` instead of `from`: its
// own value times the change of shape (its own carries the pixels' shape, which stays).
inline float ShapeFor(float gameShape, Size from, Size to) {
    if (!from.Valid() || !to.Valid() || !(gameShape > 0.0f) || !std::isfinite(gameShape)) return gameShape;
    const double before = static_cast<double>(from.width) / from.height;
    const double after = static_cast<double>(to.width) / to.height;
    return static_cast<float>(gameShape * after / before);
}

// The safety net: the part of the swapchain the game really draws, its output from the top
// left. The headset shows only that part (with the image's own frustum), so the picture is
// never off-centre, whatever the game did with its size.
struct Drawn {
    Size size;              // the part to show (the whole swapchain when nothing is cut)
    bool cut = false;       // a part only
    bool mismatch = false;  // the game's output is not the swapchain's size: a WARNING in the log
};

inline Drawn DrawnPart(Size swapchain, Size gameOutput) {
    Drawn d;
    d.size = swapchain;
    if (!swapchain.Valid() || !gameOutput.Valid()) return d;
    if (gameOutput.width == swapchain.width && gameOutput.height == swapchain.height) return d;
    d.mismatch = true;
    // Smaller in either side: that part. Larger: the game's picture runs over the edge, and the
    // swapchain holds only its top left.
    d.size = {std::min(gameOutput.width, swapchain.width), std::min(gameOutput.height, swapchain.height)};
    d.cut = d.size.width < swapchain.width || d.size.height < swapchain.height;
    return d;
}

// --- The one line at start (2026-12-12) ----------------------------------------------------------
//
// The owner: "make sure that the resolution that we're setting in the launcher is coming through
// when it gets to the headset in windowed mode". One line says the game's display mode (the
// launcher always sets Window), the setting, the size each eye's image is drawn at and how much
// of the eye's own pixels that is: "resolution: Window, eye 2688x2880 x 100% -> 2688x2880 per
// eye, each eye 80% x 81% of its pixels".

enum class GameDisplay { Unknown, Window, Borderless, Exclusive };

inline const char* DisplayName(GameDisplay d) {
    switch (d) {
        case GameDisplay::Window: return "Window";
        case GameDisplay::Borderless: return "Borderless";
        case GameDisplay::Exclusive: return "Exclusive fullscreen";
        default: return "display not read";
    }
}

// The game's registry values Fullscreen and ExclusiveFullscreen (-1 when not read).
inline GameDisplay DisplayOf(long fullscreen, long exclusive) {
    if (fullscreen < 0) return GameDisplay::Unknown;
    if (fullscreen == 0) return GameDisplay::Window;
    return exclusive > 0 ? GameDisplay::Exclusive : GameDisplay::Borderless;
}

inline std::string StartLine(GameDisplay display, const Settings& s, const Eye& eye, const Cover& need,
                             uint32_t gameW, uint32_t gameH) {
    char text[400];
    std::string what;
    char words[96];
    switch (s.mode) {
        case Mode::Eye:
            if (eye.HasSize()) {
                std::snprintf(words, sizeof(words), "eye %ux%u x %.0f%%", eye.width, eye.height,
                              static_cast<double>(s.percent > 0.0f ? s.percent : 100.0f));
            } else {
                std::snprintf(words, sizeof(words), "eye (not known yet) x %.0f%%",
                              static_cast<double>(s.percent > 0.0f ? s.percent : 100.0f));
            }
            break;
        case Mode::Scale:
            std::snprintf(words, sizeof(words), "scale %.0f%%", static_cast<double>(s.percent));
            break;
        case Mode::Size: std::snprintf(words, sizeof(words), "size %ux%u", s.width, s.height); break;
        case Mode::Match: std::snprintf(words, sizeof(words), "match"); break;
        default: std::snprintf(words, sizeof(words), "%s", s.understood ? "off" : "not understood"); break;
    }
    what = words;
    Size size;
    if (s.mode != Mode::Off && display != GameDisplay::Exclusive) size = TargetSize(s, eye, need, gameW, gameH).size;
    const bool own = !size.Valid();
    if (own) size = {gameW, gameH};
    const Coverage c = CoverageOf(size.width, size.height, eye, need);
    char share[96] = "";
    if (c.x > 0.0f) {
        std::snprintf(share, sizeof(share), ", each eye %.0f%% x %.0f%% of its pixels", c.x * 100.0f, c.y * 100.0f);
    }
    std::snprintf(text, sizeof(text), "resolution: %s, %s -> %ux%u per eye%s%s%s", DisplayName(display), what.c_str(),
                  size.width, size.height, own ? " (the game's own size)" : "", share,
                  display == GameDisplay::Borderless || display == GameDisplay::Exclusive
                      ? " (WARNING: not Window; start from the launcher, which sets Window)"
                      : "");
    return text;
}

// --- What the mod writes for the launcher (tsushimavr_headset.txt) -------------------------------
//
//   eye <w> <h>
//   fov <tanLeft> <tanRight> <tanUp> <tanDown>     (the left eye, then the right)
//   fov <tanLeft> <tanRight> <tanUp> <tanDown>
//   system <the runtime's system name>
//   runtime <the runtime's name>
//
// Written at every start with the headset; read by the next start (the game's swapchain is
// made before the eyes' fields are known) and by the launcher.

struct Known {
    Eye eyes[2];
    std::string system, runtime;
    bool Valid() const { return eyes[0].HasSize(); }
};

inline std::string KnownText(const Known& k) {
    char line[256];
    std::string text = "# TsushimaVR: the headset at the last start (written by the mod; docs/HEADSET-RESOLUTION.md)\n";
    std::snprintf(line, sizeof(line), "eye %u %u\n", k.eyes[0].width, k.eyes[0].height);
    text += line;
    for (const Eye& e : k.eyes) {
        if (!e.HasFov()) continue;
        std::snprintf(line, sizeof(line), "fov %.4f %.4f %.4f %.4f\n", e.tanLeft, e.tanRight, e.tanUp, e.tanDown);
        text += line;
    }
    if (!k.system.empty()) text += "system " + k.system + "\n";
    if (!k.runtime.empty()) text += "runtime " + k.runtime + "\n";
    return text;
}

inline Known ParseKnown(const std::string& text) {
    Known k;
    std::istringstream in(text);
    std::string line;
    int fovs = 0;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::istringstream words(line);
        std::string key;
        words >> key;
        if (key == "eye") {
            long w = 0, h = 0;
            if (words >> w >> h && w > 0 && h > 0 && w <= 16384 && h <= 16384) {
                k.eyes[0].width = k.eyes[1].width = static_cast<uint32_t>(w);
                k.eyes[0].height = k.eyes[1].height = static_cast<uint32_t>(h);
            }
        } else if (key == "fov" && fovs < 2) {
            Eye& e = k.eyes[fovs];
            float l = 0, r = 0, u = 0, d = 0;
            if (words >> l >> r >> u >> d) {
                e.tanLeft = l;
                e.tanRight = r;
                e.tanUp = u;
                e.tanDown = d;
                ++fovs;
            }
        } else if (key == "system" || key == "runtime") {
            std::string rest;
            std::getline(words, rest);
            const size_t start = rest.find_first_not_of(' ');
            rest = start == std::string::npos ? std::string{} : rest.substr(start);
            (key == "system" ? k.system : k.runtime) = rest;
        }
    }
    if (!k.eyes[0].HasSize()) return Known{};
    return k;
}

// --- Common headsets, for the launcher (experimental: no tester has each) -----------------------
//
// Per-eye panels from the makers' pages or reviews (docs/HEADSET-RESOLUTION.md has the links).
// OpenXR's recommended size is not the panel: runtimes add about 1.2x (Meta) to 1.4x (SteamVR
// at 100%) per side for the lens distortion, and the player's own render scale changes it, so
// the mod always uses the runtime's live numbers; this table is for the launcher's preview
// before the first start, and to name what was found.
//
// `steps`: the launcher's Resolution list for that headset (src/launcher/ResolutionPicker.h):
// each a percent of the eye's pixels per side, in the eye's shape (0 ends the list). Low panels
// (Index) go past 100%, since their runtimes ask for 1.4x the panel; big panels start lower.
inline constexpr int kMaxSteps = 7;

struct Headset {
    const char* name;
    uint32_t panelW, panelH;      // one eye's panel
    uint32_t defaultW, defaultH;  // the runtime's usual eye image, 0 when not published
    const char* source;
    uint8_t steps[kMaxSteps];     // the launcher's Resolution list, percent per side
    // The panel's shape (width / height).
    float Aspect() const { return panelH ? static_cast<float>(panelW) / static_cast<float>(panelH) : 0.0f; }
};

inline constexpr Headset kHeadsets[] = {
    {"Meta Quest 2", 1832, 1920, 1440, 1540, "developers.meta.com/horizon/essentials/render-scale", {50, 67, 75, 85, 100}},
    {"Meta Quest 3", 2064, 2208, 1680, 1760, "developers.meta.com/horizon/essentials/render-scale", {50, 67, 75, 85, 100}},
    {"Meta Quest 3S", 1832, 1920, 1680, 1760, "developers.meta.com/horizon/essentials/render-scale", {50, 67, 75, 85, 100}},
    {"Meta Quest Pro", 1800, 1920, 1440, 1540, "developers.meta.com/horizon/essentials/render-scale", {50, 67, 75, 85, 100}},
    {"Pico 4", 2160, 2160, 0, 0, "picoxr.com/products/pico4/specs", {50, 67, 75, 85, 100}},
    {"Pico 4 Ultra", 2160, 2160, 1920, 1920, "picoxr.com/products/pico4-ultra", {50, 67, 75, 85, 100}},
    {"Valve Index", 1440, 1600, 2016, 2240, "valvesoftware.com/index/headset (SteamVR 100%)", {67, 85, 100, 125, 140}},
    {"HTC Vive Pro 2", 2448, 2448, 0, 0, "roadtovr.com/htc-vive-pro-2-review", {50, 67, 75, 85, 100}},
    {"HP Reverb G2", 2160, 2160, 0, 0, "roadtovr.com/hp-reverb-g2-review", {50, 67, 75, 85, 100}},
    {"Bigscreen Beyond / Beyond 2", 2560, 2560, 0, 0, "uploadvr.com/bigscreen-beyond-2-and-beyond-2e-announced", {50, 60, 67, 75, 85, 100}},
    {"PlayStation VR2 (PC adapter)", 2000, 2040, 3400, 3468, "playstation.com/ps-vr2/ps-vr2-tech-specs", {50, 67, 75, 85, 100}},
    {"Varjo Aero", 2880, 2720, 0, 0, "roadtovr.com/varjo-aero-review", {40, 50, 67, 75, 85, 100}},
    // 2026-12-12 (the launcher's Headset presets, src/launcher/HeadsetPresets.h).
    {"Pimax Crystal Light", 2880, 2880, 0, 0, "pimax.com/pages/crystal-light (2880 x 2880 per eye)", {40, 50, 67, 75, 85, 100}},
};
inline constexpr int kHeadsetCount = static_cast<int>(sizeof(kHeadsets) / sizeof(kHeadsets[0]));

// The eye a table headset most likely asks for: its published default, else the panel times
// 1.2 per side (Meta's rule for one pixel per panel pixel after the lens warp).
inline Eye TableEye(const Headset& h) {
    Eye e;
    if (h.defaultW && h.defaultH) {
        e.width = h.defaultW;
        e.height = h.defaultH;
    } else {
        e.width = Align(h.panelW * 1.2);
        e.height = Align(h.panelH * 1.2);
    }
    return e;
}

// The table's headset named like the runtime's system name ("Meta Quest 3", "Oculus Quest2",
// "Index"), or -1. Runtimes that stream (Virtual Desktop, ALVR) often name themselves instead.
inline int FindHeadset(const std::string& system) {
    std::string s;
    for (const char c : system) {
        if (std::isalnum(static_cast<unsigned char>(c))) s += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    const auto has = [&](const char* word) { return s.find(word) != std::string::npos; };
    if (has("quest3s")) return 2;
    if (has("quest3")) return 1;
    if (has("questpro")) return 3;
    if (has("quest2")) return 0;
    if (has("pico4ultra")) return 5;
    if (has("pico4")) return 4;
    if (has("index")) return 6;
    if (has("vivepro2")) return 7;
    if (has("reverbg2")) return 8;
    if (has("beyond")) return 9;
    if (has("psvr2") || has("playstationvr2")) return 10;
    if (has("aero")) return 11;
    if (has("crystal")) return 12;
    return -1;
}

}  // namespace tsv::headsetres
