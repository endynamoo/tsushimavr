#pragma once

// The debug panel in the headset (debug_panel.txt; the owner, bout 245: "a debug panel that
// floats off-centre so I can still see, and make it transparent"): a small see-through quad,
// lower left of the view by default, that lazily follows the head. It shows which stereo runs
// (native pairs, alternating eyes, mono), the game's frame generation and upscaling, the frame
// rates, and a graph of the last 3 s of frame times. The drawing is done here, into a pixel
// buffer that xr/DebugPanelLayer.cpp copies into the layer's swapchain.
//
// No Windows, D3D or game code: tested on its own (debug_panel_selftest).
//
// The font is the mod's own (drawn here by hand, 5 x 7 with descenders, ASCII 32 to 126).

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "xr/BodyFollow.h"

namespace tsv::debugpanel {

// --- debug_panel.txt ------------------------------------------------------------------------
//
// Words, in any order: `on` (an empty file is on) or `off`; where: `left` or `right`, `low` or
// `high` (`centre` for either axis's middle); `alpha <0..1>` the background's opacity, `scale
// <0.5..3>` its size, `distance <0.3..3>` metres, `yaw <deg>` and `pitch <deg>` for exact angles,
// `follow <s>` how slowly it follows the head (0: locked to it). `hidden`: on, but not shown
// (both stick clicks together write and take it away: ToggledText).

inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kDeg = kPi / 180.0f;

struct Settings {
    bool there = false;   // the file is there
    bool on = false;      // there and not `off`
    bool hidden = false;  // `hidden`: L3 + R3 put it away
    float yawDeg = 35.0f;     // left of the view's centre (positive: left)
    float pitchDeg = -20.0f;  // below it (negative: down)
    float alpha = 0.55f;      // the background's opacity (text stays solid)
    float scale = 1.0f;
    float distance = 0.8f;    // metres
    float follow = 0.35f;     // seconds to close ~63% of a turn (0: locked)
    bool understood = true;
    // Body-locked (vr_ui.txt, xr/VrUi.h; the banners only): yaw only with a dead zone of
    // `turnDeg`, `pitchDeg` from the horizon, not from the head's pitch.
    bool body = false;
    float turnDeg = 25.0f;
};

inline constexpr float kWidthM = 0.25f;   // at scale 1
inline constexpr float kHeightM = 0.18f;

inline Settings Parse(bool there, const std::string& text) {
    Settings s;
    s.there = there;
    s.on = there;
    if (!there) return s;
    size_t at = 0;
    const auto next = [&](std::string* word) {
        while (at < text.size() && (text[at] == ' ' || text[at] == '\t' || text[at] == '\r' ||
                                    text[at] == '\n' || text[at] == ',')) {
            ++at;
        }
        const size_t start = at;
        while (at < text.size() && !(text[at] == ' ' || text[at] == '\t' || text[at] == '\r' ||
                                     text[at] == '\n' || text[at] == ',')) {
            ++at;
        }
        *word = text.substr(start, at - start);
        for (char& c : *word) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        return !word->empty();
    };
    const auto number = [&](float lo, float hi, float* out) {
        std::string word;
        const size_t back = at;
        if (!next(&word)) return false;
        char* end = nullptr;
        const float v = std::strtof(word.c_str(), &end);
        if (!end || *end != '\0' || !std::isfinite(v)) {
            at = back;
            return false;
        }
        *out = std::clamp(v, lo, hi);
        return true;
    };
    std::string word;
    while (next(&word)) {
        if (word == "on") s.on = true;
        else if (word == "off") s.on = false;
        else if (word == "hidden") s.hidden = true;
        else if (word == "left") s.yawDeg = 35.0f;
        else if (word == "right") s.yawDeg = -35.0f;
        else if (word == "low") s.pitchDeg = -20.0f;
        else if (word == "high") s.pitchDeg = 20.0f;
        else if (word == "centre" || word == "center") s.yawDeg = 0.0f;
        else if (word == "alpha") s.understood &= number(0.0f, 1.0f, &s.alpha);
        else if (word == "scale") s.understood &= number(0.5f, 3.0f, &s.scale);
        else if (word == "distance") s.understood &= number(0.3f, 3.0f, &s.distance);
        else if (word == "yaw") s.understood &= number(-80.0f, 80.0f, &s.yawDeg);
        else if (word == "pitch") s.understood &= number(-70.0f, 70.0f, &s.pitchDeg);
        else if (word == "follow") s.understood &= number(0.0f, 5.0f, &s.follow);
        else s.understood = false;
    }
    return s;
}

// Whether the panel is in the headset.
inline bool Shown(const Settings& s) { return s.on && !s.hidden; }

// debug_panel.txt's text after L3 + R3: the same words without `off` and `hidden`, and
// `hidden` at the end when it is put away. Shown again, the file is there and not off: on.
inline std::string ToggledText(const std::string& text, bool hide) {
    std::string out, word;
    const auto flush = [&]() {
        std::string lower = word;
        for (char& c : lower) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        if (!word.empty() && lower != "off" && lower != "hidden") {
            if (!out.empty()) out += ' ';
            out += word;
        }
        word.clear();
    };
    for (char c : text) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ',') flush();
        else word += c;
    }
    flush();
    if (out.empty()) out = "on";
    if (hide) out += " hidden";
    return out + "\n";
}

// --- What it shows ----------------------------------------------------------------------------

enum class Stereo : int {
    Mono,          // one image for both eyes
    Alternating,   // matched pairs from alternating eyes (stereo_on.txt, AER)
    Native,        // native stereo: both eyes rendered each tick (native_stereo.txt `on`)
    NativePaused,  // native stereo paused for a while: the eyes alternate meanwhile
    NativeOff,     // native stereo off for this run (a fault, or its calls not found)
    Reprojected,   // both eyes made from one image and its depth
};

struct Status {
    Stereo stereo = Stereo::Mono;
    float pairsPerSecond = 0.0f;   // native stereo's second renders a second
    uint32_t pauseLeftS = 0;
    std::string why;               // why native stereo paused or stopped
    // The game's graphics (registry at start): AA, UpscaleMethod, UpscaleQuality, FrameGen, DLSSG.
    bool gameRead = false;
    uint32_t aa = 0, method = 0, quality = 0;
    bool frameGen = false, dlssg = false;
    // Live, from the game's FSR frame-generation calls (render/FrameGenPolicy.h): it asked for
    // it ON and the mod kept it in passthrough; or a call was left alone (not AMD's layout).
    bool frameGenHeld = false, frameGenLeftAlone = false;
    bool frameGenPerEye = false;  // game-fg: the game's frame generation runs per eye (GameFrameGenGame.h)
    bool dlssgHeld = false;       // the game asked for DLSS frame generation; the mod sent it off (PerEyeUpscaleGame.h)
    std::string provider;          // the FidelityFX watch's name of the upscaler ("" unknown)
    uint32_t gameWidth = 0, gameHeight = 0;      // the game's image (backbuffer)
    uint32_t renderWidth = 0, renderHeight = 0;  // the upscaler's input, when watched
    uint32_t eyeWidth = 0, eyeHeight = 0;        // the headset's eye
    float gameFps = 0.0f;          // the game's presents a second
    float headsetFps = 0.0f;       // frames given to the headset a second
    float refreshHz = 0.0f;        // the headset's refresh rate
    float newPerSecond = 0.0f;     // headset frames with a new game image
    float repeatedPerSecond = 0.0f;  // headset frames with the held one again (reprojected)
    float panelUs = 0.0f;          // the panel's own cost a frame (CPU, microseconds)
};

// Colours, straight (not premultiplied) RGBA.
struct Rgba {
    uint8_t r = 0, g = 0, b = 0, a = 255;
};
inline constexpr Rgba kWhite{235, 235, 235, 255};
inline constexpr Rgba kGrey{160, 160, 170, 255};
inline constexpr Rgba kGreen{110, 230, 120, 255};
inline constexpr Rgba kYellow{240, 210, 90, 255};
inline constexpr Rgba kRed{250, 110, 100, 255};
inline constexpr Rgba kCyan{90, 210, 250, 255};
inline constexpr Rgba kOrange{250, 160, 70, 255};

// --- The shared panel look (the VR UI rework, docs/VR-UI-REWORK.md) ---------------------------
//
// One palette and one size scale for the mod's own panels: the VR main menu, the in-game VR menu
// and its pages (game/VrMainMenuPanel.h takes these), and the banners with vr_ui.txt's `style
// shared` (DrawBanner). A dark lacquer back, an ember edge, paper text, a warm note colour.
// Text sizes are font scales (a letter is kGlyphH times the scale in pixels): titles 5, rows 3 to
// 4, notes 2 (never under 2 on a panel the player reads: vr_ui_selftest checks the angles).
namespace style {
inline constexpr Rgba kBack{18, 6, 6, 225};
inline constexpr Rgba kRow{70, 18, 14, 235};
inline constexpr Rgba kRowLit{190, 42, 30, 250};
inline constexpr Rgba kRowGrey{38, 26, 26, 200};
inline constexpr Rgba kEdge{150, 60, 45, 255};
inline constexpr Rgba kPaper{240, 226, 210, 255};
inline constexpr Rgba kDim{130, 110, 105, 255};
inline constexpr Rgba kNote{240, 200, 120, 255};
inline constexpr Rgba kDot{255, 245, 235, 255};
inline constexpr int kEdgePx = 3;      // a panel's frame
inline constexpr int kBannerEdgePx = 2;
inline constexpr int kTitleScale = 5;
inline constexpr int kRowScale = 3;
inline constexpr int kNoteScale = 2;
}  // namespace style

struct Line {
    std::string text;
    Rgba colour = kWhite;
};

inline const char* AaName(uint32_t aa) {
    static const char* const names[] = {"AA off", "SMAA", "SMAA T2x", "TAA", "DLAA", "FSR native AA", "XeAA"};
    return aa < 7 ? names[aa] : "AA ?";
}
inline const char* UpscalerName(uint32_t method) {
    static const char* const names[] = {"off", "DLSS", "FSR", "XeSS"};
    return method < 4 ? names[method] : "?";
}
inline const char* QualityName(uint32_t quality) {
    static const char* const names[] = {"Ultra Performance", "Performance", "Balanced", "Quality",
                                        "Ultra Quality", "Ultra Quality Plus"};
    return quality < 6 ? names[quality] : "?";
}

template <typename... A>
std::string Printf(const char* format, A... args) {
    char text[256];
    std::snprintf(text, sizeof(text), format, args...);
    return text;
}

inline Line StereoLine(const Status& s) {
    switch (s.stereo) {
        case Stereo::Native:
            return {Printf("Stereo: native, %.0f pairs/s", s.pairsPerSecond), kGreen};
        case Stereo::NativePaused:
            return {Printf("Stereo: AER (native paused %us)", s.pauseLeftS), kYellow};
        case Stereo::NativeOff:
            return {"Stereo: AER (native off)", kRed};
        case Stereo::Alternating:
            return {"Stereo: alternating eyes (AER)", kYellow};
        case Stereo::Reprojected:
            return {"Stereo: reprojected from depth", kYellow};
        case Stereo::Mono:
        default:
            return {"Stereo: mono", kGrey};
    }
}

// The second line under the stereo's: why native stereo paused or stopped (empty otherwise).
inline Line WhyLine(const Status& s) {
    if ((s.stereo == Stereo::NativePaused || s.stereo == Stereo::NativeOff) && !s.why.empty()) {
        return {"  " + s.why, kGrey};
    }
    return {"", kGrey};
}

inline Line FrameGenLine(const Status& s) {
    if (!s.gameRead) return {"Frame gen: ? (settings not read)", kGrey};
    // The mod's own: headset frames that showed the held image again, reprojected by the runtime.
    const std::string repeated = Printf(", reproj %.0f/s", s.repeatedPerSecond);
    // FSR's: kept in passthrough by the mod in VR, so it makes no frames (yellow: the game's
    // menu still has it on). DLSS-G likewise (yellow) once its options came through the mod; a
    // call the mod left alone is red.
    // game-fg: the game's own frame generation, per eye in the headset (green).
    if (s.frameGenPerEye && !s.frameGenLeftAlone) return {"Frame gen: game ON, per eye" + repeated, kGreen};
    if (s.frameGenHeld && !s.frameGenLeftAlone) {
        return {"Frame gen: game ON, held off in VR" + repeated, kYellow};
    }
    if (s.dlssgHeld && !s.frameGenLeftAlone) return {"Frame gen: DLSS FG ON, held off in VR" + repeated, kYellow};
    if (s.frameGen || s.frameGenLeftAlone) {
        return {std::string("Frame gen: ON (") + (s.dlssg ? "DLSS FG" : "FSR FG") + ")" +
                    (s.frameGenLeftAlone ? ", a call not read (dropped)" : "") + repeated,
                kRed};
    }
    return {"Frame gen: off" + repeated, kWhite};
}

inline Line UpscaleLine(const Status& s) {
    if (!s.gameRead) return {"Upscale: ? (settings not read)", kGrey};
    std::string text;
    if (s.method == 0) {
        text = std::string("Upscale: ") + AaName(s.aa) + ", upscaler off";
    } else {
        text = std::string("Upscale: ") + UpscalerName(s.method) + " " + QualityName(s.quality);
    }
    // The driver's FSR 4 (the FidelityFX watch, upscale.txt `fsr`): its version starts with 4.
    const bool fsr = s.method == 2 || (s.method == 0 && s.aa == 5);
    if (fsr && !s.provider.empty()) {
        text += s.provider[0] == '4' ? " (FSR 4)" : " (FSR " + s.provider.substr(0, 3) + ")";
    }
    const bool temporal = s.method != 0 || s.aa >= 2;
    const bool stereo = s.stereo != Stereo::Mono && s.stereo != Stereo::Reprojected;
    return {text, temporal && stereo ? kYellow : kWhite};
}

inline Line SizeLine(const Status& s) {
    // The upscaler's input first when it is watched: "Game 1376x1472>2064x2208 eye 2064x2208".
    if (s.renderWidth && s.renderHeight) {
        return {Printf("Game %ux%u>%ux%u eye %ux%u", s.renderWidth, s.renderHeight, s.gameWidth,
                       s.gameHeight, s.eyeWidth, s.eyeHeight),
                kWhite};
    }
    return {Printf("Game %ux%u  eye %ux%u", s.gameWidth, s.gameHeight, s.eyeWidth, s.eyeHeight), kWhite};
}

inline Line FpsLine(const Status& s) {
    const bool full = s.refreshHz > 0.0f && s.headsetFps >= s.refreshHz * 0.95f;
    return {Printf("FPS game %.0f  headset %.0f/%.0f", s.gameFps, s.headsetFps, s.refreshHz),
            full ? kGreen : kYellow};
}

inline Line NewLine(const Status& s) {
    return {Printf("New %.0f/s  repeated %.0f/s", s.newPerSecond, s.repeatedPerSecond), kWhite};
}

inline constexpr int kLines = 7;

inline void Lines(const Status& s, Line out[kLines]) {
    out[0] = StereoLine(s);
    out[1] = WhyLine(s);
    out[2] = FrameGenLine(s);
    out[3] = UpscaleLine(s);
    out[4] = SizeLine(s);
    out[5] = FpsLine(s);
    out[6] = NewLine(s);
}

// --- The font -------------------------------------------------------------------------------
//
// 5 columns by 8 rows (7 above the line, 1 for descenders), rows separated by '|', '#' a dot.

inline constexpr int kGlyphW = 5;
inline constexpr int kGlyphH = 8;
inline constexpr int kCellW = 6;   // one column between letters
inline constexpr int kCellH = 10;  // two rows between lines

inline const char* const* GlyphArt() {
    static const char* const art[95] = {
        ".....|.....|.....|.....|.....|.....|.....|.....",  // ' '
        "..#..|..#..|..#..|..#..|..#..|.....|..#..|.....",  // !
        ".#.#.|.#.#.|.....|.....|.....|.....|.....|.....",  // "
        ".#.#.|.#.#.|#####|.#.#.|#####|.#.#.|.#.#.|.....",  // #
        "..#..|.####|#.#..|.###.|..#.#|####.|..#..|.....",  // $
        "##...|##..#|...#.|..#..|.#...|#..##|...##|.....",  // %
        ".##..|#..#.|#.#..|.#...|#.#.#|#..#.|.##.#|.....",  // &
        "..#..|..#..|.....|.....|.....|.....|.....|.....",  // '
        "...#.|..#..|.#...|.#...|.#...|..#..|...#.|.....",  // (
        ".#...|..#..|...#.|...#.|...#.|..#..|.#...|.....",  // )
        ".....|..#..|#.#.#|.###.|#.#.#|..#..|.....|.....",  // *
        ".....|..#..|..#..|#####|..#..|..#..|.....|.....",  // +
        ".....|.....|.....|.....|.....|..#..|..#..|.#...",  // ,
        ".....|.....|.....|#####|.....|.....|.....|.....",  // -
        ".....|.....|.....|.....|.....|.##..|.##..|.....",  // .
        "....#|...#.|...#.|..#..|.#...|.#...|#....|.....",  // /
        ".###.|#...#|#..##|#.#.#|##..#|#...#|.###.|.....",  // 0
        "..#..|.##..|..#..|..#..|..#..|..#..|.###.|.....",  // 1
        ".###.|#...#|....#|...#.|..#..|.#...|#####|.....",  // 2
        "#####|...#.|..#..|...#.|....#|#...#|.###.|.....",  // 3
        "...#.|..##.|.#.#.|#..#.|#####|...#.|...#.|.....",  // 4
        "#####|#....|####.|....#|....#|#...#|.###.|.....",  // 5
        "..##.|.#...|#....|####.|#...#|#...#|.###.|.....",  // 6
        "#####|....#|...#.|..#..|.#...|.#...|.#...|.....",  // 7
        ".###.|#...#|#...#|.###.|#...#|#...#|.###.|.....",  // 8
        ".###.|#...#|#...#|.####|....#|...#.|.##..|.....",  // 9
        ".....|.##..|.##..|.....|.##..|.##..|.....|.....",  // :
        ".....|.##..|.##..|.....|.##..|..#..|.#...|.....",  // ;
        "...#.|..#..|.#...|#....|.#...|..#..|...#.|.....",  // <
        ".....|.....|#####|.....|#####|.....|.....|.....",  // =
        ".#...|..#..|...#.|....#|...#.|..#..|.#...|.....",  // >
        ".###.|#...#|....#|...#.|..#..|.....|..#..|.....",  // ?
        ".###.|#...#|....#|.##.#|#.#.#|#.#.#|.###.|.....",  // @
        ".###.|#...#|#...#|#####|#...#|#...#|#...#|.....",  // A
        "####.|#...#|#...#|####.|#...#|#...#|####.|.....",  // B
        ".###.|#...#|#....|#....|#....|#...#|.###.|.....",  // C
        "###..|#..#.|#...#|#...#|#...#|#..#.|###..|.....",  // D
        "#####|#....|#....|####.|#....|#....|#####|.....",  // E
        "#####|#....|#....|####.|#....|#....|#....|.....",  // F
        ".###.|#...#|#....|#.###|#...#|#...#|.####|.....",  // G
        "#...#|#...#|#...#|#####|#...#|#...#|#...#|.....",  // H
        ".###.|..#..|..#..|..#..|..#..|..#..|.###.|.....",  // I
        "..###|...#.|...#.|...#.|...#.|#..#.|.##..|.....",  // J
        "#...#|#..#.|#.#..|##...|#.#..|#..#.|#...#|.....",  // K
        "#....|#....|#....|#....|#....|#....|#####|.....",  // L
        "#...#|##.##|#.#.#|#.#.#|#...#|#...#|#...#|.....",  // M
        "#...#|#...#|##..#|#.#.#|#..##|#...#|#...#|.....",  // N
        ".###.|#...#|#...#|#...#|#...#|#...#|.###.|.....",  // O
        "####.|#...#|#...#|####.|#....|#....|#....|.....",  // P
        ".###.|#...#|#...#|#...#|#.#.#|#..#.|.##.#|.....",  // Q
        "####.|#...#|#...#|####.|#.#..|#..#.|#...#|.....",  // R
        ".####|#....|#....|.###.|....#|....#|####.|.....",  // S
        "#####|..#..|..#..|..#..|..#..|..#..|..#..|.....",  // T
        "#...#|#...#|#...#|#...#|#...#|#...#|.###.|.....",  // U
        "#...#|#...#|#...#|#...#|#...#|.#.#.|..#..|.....",  // V
        "#...#|#...#|#...#|#.#.#|#.#.#|#.#.#|.#.#.|.....",  // W
        "#...#|#...#|.#.#.|..#..|.#.#.|#...#|#...#|.....",  // X
        "#...#|#...#|.#.#.|..#..|..#..|..#..|..#..|.....",  // Y
        "#####|....#|...#.|..#..|.#...|#....|#####|.....",  // Z
        ".###.|.#...|.#...|.#...|.#...|.#...|.###.|.....",  // [
        "#....|.#...|.#...|..#..|...#.|...#.|....#|.....",  // backslash
        ".###.|...#.|...#.|...#.|...#.|...#.|.###.|.....",  // ]
        "..#..|.#.#.|#...#|.....|.....|.....|.....|.....",  // ^
        ".....|.....|.....|.....|.....|.....|#####|.....",  // _
        ".#...|..#..|.....|.....|.....|.....|.....|.....",  // `
        ".....|.....|.###.|....#|.####|#...#|.####|.....",  // a
        "#....|#....|####.|#...#|#...#|#...#|####.|.....",  // b
        ".....|.....|.###.|#....|#....|#...#|.###.|.....",  // c
        "....#|....#|.####|#...#|#...#|#...#|.####|.....",  // d
        ".....|.....|.###.|#...#|#####|#....|.###.|.....",  // e
        "..##.|.#..#|.#...|###..|.#...|.#...|.#...|.....",  // f
        ".....|.....|.####|#...#|#...#|.####|....#|.###.",  // g
        "#....|#....|#.##.|##..#|#...#|#...#|#...#|.....",  // h
        "..#..|.....|.##..|..#..|..#..|..#..|.###.|.....",  // i
        "...#.|.....|..##.|...#.|...#.|...#.|#..#.|.##..",  // j
        "#....|#....|#..#.|#.#..|##...|#.#..|#..#.|.....",  // k
        ".##..|..#..|..#..|..#..|..#..|..#..|.###.|.....",  // l
        ".....|.....|##.#.|#.#.#|#.#.#|#...#|#...#|.....",  // m
        ".....|.....|#.##.|##..#|#...#|#...#|#...#|.....",  // n
        ".....|.....|.###.|#...#|#...#|#...#|.###.|.....",  // o
        ".....|.....|####.|#...#|#...#|####.|#....|#....",  // p
        ".....|.....|.####|#...#|#...#|.####|....#|....#",  // q
        ".....|.....|#.##.|##..#|#....|#....|#....|.....",  // r
        ".....|.....|.####|#....|.###.|....#|####.|.....",  // s
        ".#...|.#...|###..|.#...|.#...|.#..#|..##.|.....",  // t
        ".....|.....|#...#|#...#|#...#|#..##|.##.#|.....",  // u
        ".....|.....|#...#|#...#|#...#|.#.#.|..#..|.....",  // v
        ".....|.....|#...#|#...#|#.#.#|#.#.#|.#.#.|.....",  // w
        ".....|.....|#...#|.#.#.|..#..|.#.#.|#...#|.....",  // x
        ".....|.....|#...#|#...#|#...#|.####|....#|.###.",  // y
        ".....|.....|#####|...#.|..#..|.#...|#####|.....",  // z
        "...#.|..#..|..#..|.#...|..#..|..#..|...#.|.....",  // {
        "..#..|..#..|..#..|..#..|..#..|..#..|..#..|.....",  // |
        ".#...|..#..|..#..|...#.|..#..|..#..|.#...|.....",  // }
        ".....|.....|.#...|#.#.#|...#.|.....|.....|.....",  // ~
    };
    return art;
}

// One glyph's rows, bit 4 the leftmost column. Characters outside 32..126 draw as '?'.
struct Font {
    uint8_t rows[95][kGlyphH] = {};
    bool valid = true;  // every glyph's art was 8 rows of 5
    Font() {
        const char* const* art = GlyphArt();
        for (int g = 0; g < 95; ++g) {
            const char* a = art[g];
            int row = 0, col = 0;
            for (; *a; ++a) {
                if (*a == '|') {
                    if (col != kGlyphW) valid = false;
                    ++row;
                    col = 0;
                    if (row >= kGlyphH) valid = false;
                    continue;
                }
                if (row < kGlyphH && col < kGlyphW && *a == '#') {
                    rows[g][row] |= static_cast<uint8_t>(1u << (kGlyphW - 1 - col));
                } else if (*a != '.' && *a != '#') {
                    valid = false;
                }
                ++col;
            }
            if (row != kGlyphH - 1 || col != kGlyphW) valid = false;
        }
    }
    const uint8_t* Glyph(char c) const {
        const int i = static_cast<unsigned char>(c) - 32;
        return rows[(i >= 0 && i < 95) ? i : ('?' - 32)];
    }
};

inline const Font& TheFont() {
    static const Font font;
    return font;
}

// --- Letters past ASCII ------------------------------------------------------------------------
//
// The font has ASCII only. Text is UTF-8: a letter past ASCII (the jutsu's kanji, the torii, the
// o of onryo with its line) is asked from the wide glyph source when one is set (the game's:
// debug/WideGlyphs.cpp, drawn from the system's Japanese fonts), else drawn as one '?' (before
// 2026-12-14 each of its bytes was a '?'). A wide glyph is a coverage mask (0..255), `w` x `h`,
// drawn `left`, `top` from the letter's place (the line's top left; it may stick out above and
// below the line), then `advance` on. `w` 0 is a blank (a space): only the advance.
struct WideGlyph {
    int w = 0, h = 0, left = 0, top = 0, advance = 0;
    std::vector<uint8_t> alpha;
};
// The glyph of `codepoint` for a line `lineH` pixels tall, or nullptr (none: '?'). The source
// keeps what it returns for the process's life.
using WideGlyphFn = const WideGlyph* (*)(uint32_t codepoint, int lineH);
inline std::atomic<WideGlyphFn>& WideGlyphSource() {
    static std::atomic<WideGlyphFn> fn{nullptr};
    return fn;
}

// The next UTF-8 letter of `s` at `*i` (moved past it); a broken sequence is one byte, U+FFFD.
inline uint32_t NextLetter(const std::string& s, size_t* i) {
    const auto b = [&](size_t k) { return static_cast<unsigned char>(s[k]); };
    const unsigned char c = b(*i);
    if (c < 0x80) {
        ++*i;
        return c;
    }
    const int more = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
    if (more < 0 || *i + static_cast<size_t>(more) >= s.size()) {
        ++*i;
        return 0xFFFD;
    }
    uint32_t cp = c & (more == 1 ? 0x1F : more == 2 ? 0x0F : 0x07);
    for (int k = 1; k <= more; ++k) {
        const unsigned char t = b(*i + k);
        if ((t & 0xC0) != 0x80) {
            ++*i;
            return 0xFFFD;
        }
        cp = (cp << 6) | (t & 0x3F);
    }
    *i += static_cast<size_t>(more) + 1;
    return cp;
}

// --- The pixels -----------------------------------------------------------------------------
//
// Premultiplied alpha, as the layer's blend takes it (XR_COMPOSITION_LAYER_BLEND_TEXTURE_
// SOURCE_ALPHA_BIT without the unpremultiplied bit). Bytes in the swapchain's order: R, G, B, A
// or B, G, R, A.

struct Canvas {
    int width = 0, height = 0;
    bool bgra = false;
    std::vector<uint32_t> pixels;

    Canvas() = default;
    Canvas(int w, int h, bool swapRb) : width(w), height(h), bgra(swapRb), pixels(size_t(w) * h, 0u) {}

    uint32_t Pack(Rgba c, float alpha = 1.0f) const {
        const float a = std::clamp(alpha * c.a / 255.0f, 0.0f, 1.0f);
        const auto m = [a](uint8_t v) { return static_cast<uint32_t>(v * a + 0.5f); };
        const uint32_t r = m(c.r), g = m(c.g), b = m(c.b);
        const uint32_t aa = static_cast<uint32_t>(a * 255.0f + 0.5f);
        return bgra ? (b | (g << 8) | (r << 16) | (aa << 24)) : (r | (g << 8) | (b << 16) | (aa << 24));
    }
    void Set(int x, int y, uint32_t v) {
        if (x >= 0 && y >= 0 && x < width && y < height) pixels[size_t(y) * width + x] = v;
    }
    uint32_t At(int x, int y) const {
        return (x >= 0 && y >= 0 && x < width && y < height) ? pixels[size_t(y) * width + x] : 0u;
    }
    void Fill(int x0, int y0, int x1, int y1, uint32_t v) {
        x0 = std::max(x0, 0), y0 = std::max(y0, 0), x1 = std::min(x1, width), y1 = std::min(y1, height);
        for (int y = y0; y < y1; ++y) {
            std::fill(pixels.begin() + size_t(y) * width + x0, pixels.begin() + size_t(y) * width + x1, v);
        }
    }
    // Text from (x, y) the top left, each dot `scale` pixels; stops at maxX. Returns the end x.
    int Text(int x, int y, const std::string& text, uint32_t v, int scale, int maxX) {
        const Font& font = TheFont();
        const WideGlyphFn wide = WideGlyphSource().load(std::memory_order_acquire);
        for (size_t i = 0; i < text.size();) {
            char c = text[i];
            if (static_cast<unsigned char>(c) >= 0x80) {
                const uint32_t cp = NextLetter(text, &i);
                const WideGlyph* g = wide ? wide(cp, kGlyphH * scale) : nullptr;
                if (g && g->advance > 0 && g->w >= 0 && g->h >= 0 &&
                    g->alpha.size() >= static_cast<size_t>(g->w) * static_cast<size_t>(g->h)) {
                    if (x + (g->left + g->w > g->advance ? g->left + g->w : g->advance) > maxX) break;
                    if (g->w > 0) Blend(x + g->left, y + g->top, *g, v);
                    x += g->advance;
                    continue;
                }
                c = '?';
            } else {
                ++i;
            }
            if (x + kGlyphW * scale > maxX) break;
            const uint8_t* rows = font.Glyph(c);
            for (int r = 0; r < kGlyphH; ++r) {
                for (int col = 0; col < kGlyphW; ++col) {
                    if (!(rows[r] & (1u << (kGlyphW - 1 - col)))) continue;
                    Fill(x + col * scale, y + r * scale, x + (col + 1) * scale, y + (r + 1) * scale, v);
                }
            }
            x += kCellW * scale;
        }
        return x;
    }
    // A wide glyph's mask over the pixels in `v` (premultiplied: each byte mixed by the coverage).
    void Blend(int x0, int y0, const WideGlyph& g, uint32_t v) {
        for (int gy = 0; gy < g.h; ++gy) {
            const int y = y0 + gy;
            if (y < 0 || y >= height) continue;
            for (int gx = 0; gx < g.w; ++gx) {
                const int x = x0 + gx;
                const uint32_t a = g.alpha[size_t(gy) * g.w + gx];
                if (x < 0 || x >= width || a == 0) continue;
                uint32_t& d = pixels[size_t(y) * width + x];
                uint32_t out = 0;
                for (int k = 0; k < 32; k += 8) {
                    const uint32_t sc = (v >> k) & 0xFF, dc = (d >> k) & 0xFF;
                    out |= ((sc * a + dc * (255 - a) + 127) / 255) << k;
                }
                d = out;
            }
        }
    }
    // A line `thick` pixels high (graph lines go mostly sideways).
    void LineTo(int x0, int y0, int x1, int y1, uint32_t v, int thick) {
        const int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0);
        const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        for (int guard = 0; guard < 4096; ++guard) {
            for (int t = 0; t < thick; ++t) Set(x0, y0 + t, v);
            if (x0 == x1 && y0 == y1) break;
            const int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }
};

// --- Frame times ------------------------------------------------------------------------------
//
// One writer (the game's present thread, or the XR thread), one reader (the XR thread): each
// entry one 64-bit word, so a read never sees half of one: the time in 0.1 ms (wraps after ~5
// days, compared as differences) and the frame's time in 0.01 ms.

class TimeRing {
public:
    static constexpr int kSize = 1024;
    void Push(uint64_t nowUs, uint64_t frameUs) {
        const uint32_t t = static_cast<uint32_t>(nowUs / 100);
        const uint32_t ms = static_cast<uint32_t>(std::min<uint64_t>(frameUs / 10, 0xFFFFFFFFull));
        const uint32_t i = next_.load(std::memory_order_relaxed);
        entries_[i % kSize].store((uint64_t(t) << 32) | ms, std::memory_order_relaxed);
        next_.store(i + 1, std::memory_order_release);
    }
    struct Sample {
        float ageS;  // how long ago
        float ms;    // the frame's time
    };
    // The samples of the last windowS seconds, oldest first.
    void Recent(uint64_t nowUs, float windowS, std::vector<Sample>* out) const {
        out->clear();
        const uint32_t end = next_.load(std::memory_order_acquire);
        const uint32_t now = static_cast<uint32_t>(nowUs / 100);
        const uint32_t count = std::min<uint32_t>(end, kSize - 1);
        for (uint32_t k = count; k > 0; --k) {
            const uint64_t e = entries_[(end - k) % kSize].load(std::memory_order_relaxed);
            const uint32_t t = static_cast<uint32_t>(e >> 32);
            const float age = static_cast<float>(static_cast<uint32_t>(now - t)) * 1.0e-4f;
            if (age > windowS) continue;
            out->push_back({age, static_cast<float>(static_cast<uint32_t>(e)) * 0.01f});
        }
    }

private:
    std::atomic<uint64_t> entries_[kSize] = {};
    std::atomic<uint32_t> next_{0};
};

// --- The graph ------------------------------------------------------------------------------

inline constexpr float kGraphSeconds = 3.0f;

// The graph's top in ms: the smallest step that holds the slowest frame and leaves room above
// the refresh line (twice the refresh period at least), at most 200 (higher is cut off).
inline float GraphTopMs(float slowestMs, float refreshMs) {
    static const float steps[] = {20.0f, 25.0f, 33.3f, 50.0f, 66.7f, 100.0f, 200.0f};
    const float need = std::max(slowestMs, refreshMs > 0.0f ? refreshMs * 2.0f : 0.0f);
    for (float s : steps) {
        if (need <= s) return s;
    }
    return 200.0f;
}

// A frame time's row: top at topMs, bottom (0 ms) at y0 + h - 1; clamped to the box.
inline int GraphY(float ms, float topMs, int y0, int h) {
    const float f = std::clamp(topMs > 0.0f ? ms / topMs : 0.0f, 0.0f, 1.0f);
    return y0 + (h - 1) - static_cast<int>(f * (h - 1) + 0.5f);
}

// A sample's column: the newest at the right, windowS ago at the left.
inline int GraphX(float ageS, float windowS, int x0, int w) {
    const float f = std::clamp(windowS > 0.0f ? 1.0f - ageS / windowS : 1.0f, 0.0f, 1.0f);
    return x0 + static_cast<int>(f * (w - 1) + 0.5f);
}

// --- Where it floats ------------------------------------------------------------------------
//
// OpenXR's axes: -Z ahead, +Y up, +X right. Yaw is positive to the left (about +Y), pitch
// positive up.

inline void HeadYawPitch(const float q[4], float* yaw, float* pitch) {
    // The head's forward: q applied to (0, 0, -1).
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    const float fx = -(2.0f * (x * z + w * y));
    const float fy = -(2.0f * (y * z - w * x));
    const float fz = -(1.0f - 2.0f * (x * x + y * y));
    *yaw = std::atan2(-fx, -fz);
    *pitch = std::asin(std::clamp(fy, -1.0f, 1.0f));
}

inline float WrapAngle(float a) {
    while (a > kPi) a -= 2.0f * kPi;
    while (a < -kPi) a += 2.0f * kPi;
    return a;
}

// The panel's direction, eased toward the head's plus the offsets (lazy follow).
struct Follow {
    bool placed = false;
    float yaw = 0.0f, pitch = 0.0f;
    bodyfollow::Follower body;  // s.body: the yaw's dead zone
    void Update(float headYaw, float headPitch, const Settings& s, float dt) {
        const float wantYaw = WrapAngle(headYaw + s.yawDeg * kDeg);
        if (s.body) {
            // Body-locked: still in the world until the head turns past turnDeg; at a fixed
            // height under the horizon, so a glance down reads it (no chase of the head's pitch).
            pitch = std::clamp(s.pitchDeg * kDeg, -1.45f, 1.45f);
            if (!placed) body = bodyfollow::Follower{};
            placed = true;
            body.Update(wantYaw, s.turnDeg * kDeg, 0.0f, s.follow, dt > 0.5f ? 0.0f : dt);
            yaw = body.yaw;
            return;
        }
        const float wantPitch = std::clamp(headPitch + s.pitchDeg * kDeg, -1.45f, 1.45f);
        if (!placed || s.follow <= 0.0f || dt <= 0.0f || dt > 0.5f) {
            placed = true;
            yaw = wantYaw;
            pitch = wantPitch;
            return;
        }
        const float k = 1.0f - std::exp(-dt / s.follow);
        yaw = WrapAngle(yaw + WrapAngle(wantYaw - yaw) * k);
        pitch += (wantPitch - pitch) * k;
    }
};

struct Pose {
    float position[3];
    float orientation[4];  // x, y, z, w: the quad's +Z (its face) toward the head
    float width, height;
};

inline Pose Place(const float head[3], float yaw, float pitch, const Settings& s) {
    Pose p{};
    const float d = s.distance;
    p.position[0] = head[0] - std::sin(yaw) * std::cos(pitch) * d;
    p.position[1] = head[1] + std::sin(pitch) * d;
    p.position[2] = head[2] - std::cos(yaw) * std::cos(pitch) * d;
    // Yaw about Y, then pitch about X: q = qY * qX.
    const float cy = std::cos(yaw * 0.5f), sy = std::sin(yaw * 0.5f);
    const float cp = std::cos(pitch * 0.5f), sp = std::sin(pitch * 0.5f);
    p.orientation[0] = cy * sp;
    p.orientation[1] = sy * cp;
    p.orientation[2] = -sy * sp;
    p.orientation[3] = cy * cp;
    p.width = kWidthM * s.scale;
    p.height = kHeightM * s.scale;
    return p;
}

// --- The panel's layout ------------------------------------------------------------------------

inline constexpr int kWidth = 512;   // pixels (25 x 18 cm: about 20 pixels a degree at 0.8 m)
inline constexpr int kHeight = 368;
inline constexpr int kTextScale = 2;
inline constexpr int kMargin = 8;
inline constexpr int kLineH = kCellH * kTextScale;          // 20
inline constexpr int kTextBottom = kMargin + kLines * kLineH;  // the text's rows end here
inline constexpr int kGraphX = kMargin;
inline constexpr int kGraphY = kTextBottom + 6;
inline constexpr int kGraphW = kWidth - 2 * kMargin;
inline constexpr int kGraphH = kHeight - kGraphY - kMargin;

// The text's part (rows 0 .. kTextBottom): drawn a few times a second.
inline void DrawText(Canvas* c, const Status& s, float alpha) {
    const uint32_t bg = c->Pack({12, 14, 20, 255}, alpha);
    c->Fill(0, 0, c->width, kGraphY, bg);
    Line lines[kLines];
    Lines(s, lines);
    for (int i = 0; i < kLines; ++i) {
        c->Text(kMargin, kMargin + i * kLineH, lines[i].text, c->Pack(lines[i].colour), kTextScale,
                c->width - kMargin);
    }
}

// The graph's part (rows kGraphY .. the bottom): every frame. `game` and `xr` the last
// kGraphSeconds of frame times; refreshMs the headset's period (its guide line).
inline void DrawGraph(Canvas* c, const std::vector<TimeRing::Sample>& game,
                      const std::vector<TimeRing::Sample>& xr, float refreshMs, float panelUs,
                      float alpha) {
    const uint32_t bg = c->Pack({12, 14, 20, 255}, alpha);
    const uint32_t box = c->Pack({30, 34, 44, 255}, std::min(1.0f, alpha + 0.2f));
    c->Fill(0, kGraphY, c->width, c->height, bg);
    c->Fill(kGraphX, kGraphY, kGraphX + kGraphW, kGraphY + kGraphH, box);
    float slowest = 0.0f;
    for (const auto& s : game) slowest = std::max(slowest, s.ms);
    for (const auto& s : xr) slowest = std::max(slowest, s.ms);
    const float top = GraphTopMs(slowest, refreshMs);
    // The refresh line, dashed.
    if (refreshMs > 0.0f) {
        const int y = GraphY(refreshMs, top, kGraphY, kGraphH);
        const uint32_t guide = c->Pack(kGrey, 0.8f);
        for (int x = kGraphX; x < kGraphX + kGraphW; x += 8) c->Fill(x, y, std::min(x + 4, kGraphX + kGraphW), y + 1, guide);
    }
    const auto plot = [&](const std::vector<TimeRing::Sample>& samples, Rgba colour) {
        const uint32_t v = c->Pack(colour);
        int px = -1, py = 0;
        for (const auto& s : samples) {
            const int x = GraphX(s.ageS, kGraphSeconds, kGraphX, kGraphW);
            const int y = GraphY(s.ms, top, kGraphY, kGraphH) - 1;
            if (px >= 0) c->LineTo(px, py, x, y, v, 2);
            px = x;
            py = y;
        }
    };
    plot(xr, kCyan);
    plot(game, kOrange);
    const uint32_t label = c->Pack(kWhite);
    if (refreshMs > 0.0f) {  // the refresh line's label, over the lines, at the oldest end
        const int y = GraphY(refreshMs, top, kGraphY, kGraphH) - kCellH - 4;
        c->Text(kGraphX + 4, y, Printf("%.1f ms", refreshMs), c->Pack(kGrey), 1, kGraphX + kGraphW);
    }
    c->Text(kGraphX + 4, kGraphY + 3, Printf("%.0f ms", top), label, 1, kGraphX + kGraphW);
    int x = c->Text(kGraphX + 4, kGraphY + kGraphH - 12, "game", c->Pack(kOrange), 1, kGraphX + kGraphW);
    x = c->Text(x + 6, kGraphY + kGraphH - 12, "headset", c->Pack(kCyan), 1, kGraphX + kGraphW);
    c->Text(x + 6, kGraphY + kGraphH - 12, Printf("last 3 s   panel %.0f us", panelUs), c->Pack(kGrey), 1,
            kGraphX + kGraphW);
}


// --- An alert ---------------------------------------------------------------------------------
//
// A message the player must read (native stereo failed, game/SyncStereo.h): the same layer,
// straight ahead and larger, solid, a red title and the text wrapped under it. Shown whether
// debug_panel.txt is on or not (xr/DebugPanelLayer.h ShowAlert).

inline Settings AlertSettings() {
    Settings s;
    s.there = s.on = true;
    s.yawDeg = 0.0f;
    s.pitchDeg = -5.0f;
    s.alpha = 0.92f;
    s.scale = 2.0f;      // 50 x 36 cm
    s.distance = 1.1f;
    s.follow = 0.5f;
    return s;
}

// `text` in lines of at most `columns` characters, broken at spaces (a longer word is cut).
inline std::vector<std::string> Wrap(const std::string& text, int columns) {
    std::vector<std::string> lines;
    if (columns < 1) return lines;
    const size_t most = static_cast<size_t>(columns);
    std::string line;
    size_t at = 0;
    while (at < text.size()) {
        const size_t end = text.find(' ', at);
        std::string word = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
        at = end == std::string::npos ? text.size() : end + 1;
        if (word.empty()) continue;
        while (word.size() > most) {  // a word longer than a line
            if (!line.empty()) lines.push_back(line), line.clear();
            lines.push_back(word.substr(0, most));
            word.erase(0, most);
        }
        if (line.empty()) {
            line = word;
        } else if (line.size() + 1 + word.size() <= most) {
            line += ' ' + word;
        } else {
            lines.push_back(line);
            line = word;
        }
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

inline constexpr int kAlertColumns = (kWidth - 2 * kMargin) / (kCellW * kTextScale);  // 41
inline constexpr int kAlertLines = (kHeight - 2 * kMargin) / kLineH - 2;              // under the title

inline void DrawAlert(Canvas* c, const std::string& title, const std::string& body) {
    const uint32_t bg = c->Pack({30, 8, 8, 255}, AlertSettings().alpha);
    c->Fill(0, 0, c->width, c->height, bg);
    const uint32_t edge = c->Pack(kRed);
    c->Fill(0, 0, c->width, 3, edge);
    c->Fill(0, c->height - 3, c->width, c->height, edge);
    c->Fill(0, 0, 3, c->height, edge);
    c->Fill(c->width - 3, 0, c->width, c->height, edge);
    c->Text(kMargin + 4, kMargin + 4, title, c->Pack(kRed), kTextScale, c->width - kMargin);
    const std::vector<std::string> lines = Wrap(body, kAlertColumns - 1);
    const int count = std::min(static_cast<int>(lines.size()), kAlertLines);
    for (int i = 0; i < count; ++i) {
        c->Text(kMargin + 4, kMargin + 4 + (i + 2) * kLineH, lines[static_cast<size_t>(i)], c->Pack(kWhite),
                kTextScale, c->width - kMargin);
    }
}

// --- A banner ----------------------------------------------------------------------------------
//
// A short line at the lower left (a new item, game/ItemBanner.h: "Got: new item"), on a strip of
// its own under the panel's rows in the same swapchain image (xr/DebugPanelLayer.h ShowBanner),
// so the panel stays as it is. Shown whether debug_panel.txt is on or not.

inline constexpr int kBannerH = 40;                 // pixels, under the panel's kHeight rows
inline constexpr int kBannerTextScale = 3;          // 24-pixel letters
inline constexpr float kBannerWidthM = 0.26f;       // the strip's width in the headset
inline constexpr float kBannerHeightM = kBannerWidthM * kBannerH / kWidth;
inline constexpr int kBannerColumns = (kWidth - 2 * kMargin - 8) / (kCellW * kBannerTextScale);  // 27

// The banners' distance before the VR UI rework; their sizes below are for it.
inline constexpr float kBannerBaseDistance = 0.9f;

// Where the banners go (vr_ui.txt, xr/VrUi.h): the old way (head-followed at 0.9 m), or
// body-locked, `distance` m away at the same angle times `scale`, a dead zone of `turnDeg`.
struct BannerPlace {
    bool body = false;
    float distance = kBannerBaseDistance;
    float scale = 1.0f;
    float turnDeg = 25.0f;
    bool sharedStyle = false;  // the menus' panel look (debug/DebugPanel.h style)
    bool ink = false;          // the ink-wash look (xr/BannerArt.h; vr_ui.txt `style ink`)
};

// Its place: `yawDeg` left of the view's centre, `pitchDeg` up (negative: down), lazily followed
// (or body-locked, `pitchDeg` from the horizon, with `place.body`).
inline Settings BannerSettings(float yawDeg, float pitchDeg, const BannerPlace& place = BannerPlace{}) {
    Settings s;
    s.there = s.on = true;
    s.yawDeg = yawDeg;
    s.pitchDeg = pitchDeg;
    s.alpha = 0.78f;
    s.scale = place.scale;
    s.distance = place.distance;
    s.follow = 0.35f;
    s.body = place.body;
    s.turnDeg = place.turnDeg;
    return s;
}

// A banner's size: the item's one line (above), or the training yard coach's two rows (the
// owner, 2026-12-14: "the UI at the bottom needs to be longer and two rows tall to see the
// text"). The two rows' letters are drawn at scale 2 (12 pixels a column) on a strip 600 pixels
// wide (48 columns; the swapchain is that wide, the panel keeps its kWidth), 0.44 m in the
// headset: a column is 8.8 mm, about the item's 9.1 mm, so the text reads as well.
struct BannerStyle {
    int rows;        // lines of text, one under the other ('\n' between them)
    int textScale;   // pixels a font pixel
    float widthM;    // the strip's width in the headset
    int widthPx;     // the strip's width in the image (at most kBannerMaxW)
    int heightPx;    // and its height (at most kBannerMaxH)
};
inline constexpr int kBannerRowGap = 6;  // pixels between two rows
inline constexpr BannerStyle kItemBanner{1, kBannerTextScale, kBannerWidthM, kWidth, kBannerH};
inline constexpr BannerStyle kTwoRowBanner{2, 2, 0.44f, 600, 2 * kGlyphH * 2 + kBannerRowGap + 2 * 7};  // 52 pixels
// The wrapped banner (the VR UI swarm, 2026-12-15: "Town: stronghold (level 3): +6 Mongols, 2 Oni,
// a counter wave, the fallen around it" was cut at the item strip's 27 letters): up to three rows
// of 36 letters at the two rows' letter size (the same millimetres a column), its height by the
// rows it holds (xr/BannerLayout.h Fit: a short title, then the detail). One width for every
// banner of the left band, so a Ki line that grows by "+1 Ki" does not jump.
inline constexpr int kWrapRows = 3;
inline constexpr int kWrapWidthPx = 456;
inline constexpr float kWrapWidthM = kTwoRowBanner.widthM * kWrapWidthPx / kTwoRowBanner.widthPx;  // 0.3344
inline constexpr int WrapHeightPx(int rows) {
    return rows * kGlyphH * 2 + (rows > 1 ? (rows - 1) * kBannerRowGap : 0) + 2 * 7;
}
inline constexpr BannerStyle WrapStyle(int rows) {
    return BannerStyle{rows < 1 ? 1 : (rows > kWrapRows ? kWrapRows : rows), 2, kWrapWidthM, kWrapWidthPx,
                       WrapHeightPx(rows < 1 ? 1 : (rows > kWrapRows ? kWrapRows : rows))};
}
inline constexpr BannerStyle kWrapBanner = WrapStyle(kWrapRows);  // 74 pixels tall
// The ink-wash strip (xr/BannerArt.h, vr_ui.txt `style ink`; the owner, 2026-12-16: "We need
// prettier banners"): 23 degrees at 32 pixels a degree, up to a title and three rows tall.
inline constexpr int kInkWidthPx = 736;
inline constexpr int kInkMaxHeightPx = 216;
inline constexpr int kMaxOf(int a, int b) { return a > b ? a : b; }
inline constexpr int kBannerMaxW =
    kMaxOf(kMaxOf(kMaxOf(kTwoRowBanner.widthPx, kWidth), kWrapBanner.widthPx), kInkWidthPx);
inline constexpr int kBannerMaxH =
    kMaxOf(kMaxOf(kMaxOf(kTwoRowBanner.heightPx, kBannerH), kWrapBanner.heightPx), kInkMaxHeightPx);
inline constexpr int BannerColumns(const BannerStyle& style) {
    return (style.widthPx - 2 * kMargin - 8) / (kCellW * style.textScale);  // the item's 27, two rows' 48
}
inline constexpr float BannerHeightM(const BannerStyle& style) {
    return style.widthM * static_cast<float>(style.heightPx) / static_cast<float>(style.widthPx);
}

// The banner's pose: Place's, at the strip's size.
inline Pose PlaceBanner(const float head[3], float yaw, float pitch, const Settings& s,
                        const BannerStyle& style = kItemBanner) {
    Pose p = Place(head, yaw, pitch, s);
    // The same angle at any distance (the sizes are for kBannerBaseDistance), times the scale.
    const float k = s.scale * s.distance / kBannerBaseDistance;
    p.width = style.widthM * k;
    p.height = BannerHeightM(style) * k;
    return p;
}

// Into a kWidth x kBannerH canvas: a dark see-through strip, a gold bar at its left, the text
// (one line, cut to fit).
inline void DrawBanner(Canvas* c, const std::string& text) {
    const uint32_t bg = c->Pack({14, 12, 10, 255}, 0.78f);
    c->Fill(0, 0, c->width, c->height, bg);
    c->Fill(0, 0, 6, c->height, c->Pack({235, 190, 90, 255}));
    const int y = (c->height - kGlyphH * kBannerTextScale) / 2;
    c->Text(kMargin + 8, y, text.substr(0, static_cast<size_t>(kBannerColumns)), c->Pack(kWhite),
            kBannerTextScale, c->width - kMargin);
}

// The same in `style`'s size, into the top left `style.widthPx` x `style.heightPx` of a canvas
// (the rest cleared): up to `style.rows` lines, split at '\n', each cut to BannerColumns(style).
// `shared`: the shared panel look (style::, vr_ui.txt `style shared`): the menus' back and edge,
// the note colour's bar, paper text; otherwise the old dark strip with a gold bar.
inline void DrawBanner(Canvas* c, const std::string& text, const BannerStyle& style, bool shared = false) {
    const int h = style.heightPx < c->height ? style.heightPx : c->height;
    const int w = style.widthPx < c->width ? style.widthPx : c->width;
    c->Fill(0, 0, c->width, c->height, 0);
    if (shared) {
        c->Fill(0, 0, w, h, c->Pack(style::kBack));
        const uint32_t edge = c->Pack(style::kEdge);
        const int e = style::kBannerEdgePx;
        c->Fill(0, 0, w, e, edge);
        c->Fill(0, h - e, w, h, edge);
        c->Fill(w - e, 0, w, h, edge);
        c->Fill(0, 0, 6, h, c->Pack(style::kNote));
    } else {
        c->Fill(0, 0, w, h, c->Pack({14, 12, 10, 255}, 0.78f));
        c->Fill(0, 0, 6, h, c->Pack({235, 190, 90, 255}));
    }
    const Rgba ink = shared ? style::kPaper : kWhite;
    std::vector<std::string> lines;
    size_t at = 0;
    while (static_cast<int>(lines.size()) < style.rows && at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        lines.push_back(text.substr(at, end - at).substr(0, static_cast<size_t>(BannerColumns(style))));
        at = end + 1;
    }
    const int glyph = kGlyphH * style.textScale;
    const int n = static_cast<int>(lines.size());
    const int total = n * glyph + (n > 1 ? (n - 1) * kBannerRowGap : 0);
    int y = (h - total) / 2;
    for (const std::string& line : lines) {
        c->Text(kMargin + 8, y, line, c->Pack(ink), style.textScale, w - kMargin);
        y += glyph + kBannerRowGap;
    }
}

}  // namespace tsv::debugpanel
