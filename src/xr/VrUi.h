#pragma once

// The VR UI rework (docs/VR-UI-REWORK.md; the owner, 2026-12-15: "UI rework to make it good in
// VR"): one switch file, vr_ui.txt, for where the UI sits in the headset and how big it is, and
// the shared placement math the surfaces use.
//
// What it changes (with the file there and not `off`):
//   - the game's HUD quads (xr/HudLayout.h, xr/HudLayer.cpp) follow the body, not the head: yaw
//     only, at a fixed height under the horizon (a dashboard), and only after the head has turned
//     past `hud_turn` degrees or looked away for `hud_settle` s. In a fight they hold still until
//     the head turns past `hud_fight_turn` (the UI audit's I-10: 80 glides in one session).
//     `hud_size` sets the game's image width in degrees (its small text grows with it), and
//     `hud_up` the highest a HUD quad's middle may sit above the horizon (the pop-ups were 12).
//   - the mod's banners (the item banner, Resolve, Ki, the fortress line, the coach's strip;
//     debug/DebugPanel.h PlaceBanner) are body-locked the same way, `banner_distance` m away
//     and `banner_scale` times their size (their angle kept when only the distance changes);
//     they no longer chase every small head motion.
//   - `style ink` (the default since the owner, 2026-12-16: "We need prettier banners"): the banners
//     as an ink-wash stroke with a seal, a title and a brush rule (xr/BannerArt.h), sliding and
//     fading in and out; `style shared`: the VR menu's panel look (debug/DebugPanel.h style).
// With no file, or `off`: everything as before (hud.txt and the old head-following banners).
// hud.txt, when it is there, still has the last word on the HUD's own numbers.
//
// Words, in any order, '#' starts a comment:
//   on | off                     the rework (an empty file is on)
//   follow body | head           body: yaw only, a dead zone (the default); head: as before
//   hud_turn <deg>               5..120, the turn before the HUD comes round (20; it was 45 until
//                                the owner, 2026-12-16: "follow a little faster")
//   hud_settle <s>               0..60, looked away this long, it comes round (0: by angle only)
//                                (1.5; it was 6)
//   hud_fight_turn <deg>         in a fight only past this turn (0: the same as hud_turn) (70)
//   hud_size <deg>               30..80, the game's image width as seen (52; hud.txt's was 46)
//   hud_up <deg>                 -10..30, the highest a HUD quad's middle above the horizon (6)
//   banner_distance <m>          0.5..3, the banners' distance (1.6, behind the HUD's 1.4: the owner,
//                                2026-12-18, "all titles should be 'Further' away"; 1.1 before, 0.9 first)
//   banner_scale <x>             0.5..2, their size on top of the distance (1)
//   banner_turn <deg>            2..90, the banners' dead zone (25)
//   style ink | shared | old     the banners as an ink-wash notice (xr/BannerArt.h), in the menus'
//                                panel look, or the old gold bar
//   hud_texture sharp | old      R6: the HUD drawn at the game's own size (up to 3840 wide) with a
//                                mip chain of the mod's own, then filtered down to the runtime's
//                                one-level image in the game's shape (sharp), or drawn straight
//                                into the eye's shape, 1600 wide, one mip (old)
//   wrist ... / wrist_hud ... / wrist_glance <deg> / wrist_cut <v>
//                                R7, dropped (the owner, 2026-12-15): read and ignored, with
//                                one log line; health and Resolve stay on the HUD
//   guide_distance <m>           R8: 0.5..2, the controls guide's distance (1.1; it was 0.8), its
//                                size grown to keep the same angle
//   menu_glide <s>               R9: 0..2, the in-game menu's glide round (0.25; 0: the old jump)
//   subtitles own | row          R10: the subtitles on a quad of their own, centred under the
//                                horizon and following gently (own), or in the HUD's bottom row
//   subtitle_pitch <deg>         -40..0, how far under the horizon (-15)
//   subtitle_turn <deg>          5..90, the subtitles' dead zone (20)
//   prompts game | vr            R11: the game's prompt line in a fight (low health, downed) as the
//                                game draws it, on the HUD (game, the default since the owner,
//                                2026-12-16: "drive everything back through the new VR UI"), or the
//                                mod's own VR words on the banners' strip instead (vr). The strip
//                                stays for the mod's own events.
//   hud_layout single | parts    the game's HUD on ONE flat quad in front of the player, sized
//                                from the headset (single, the default; xr/HudSingle.h; the owner,
//                                2026-12-16), or on the curved parts as before (parts: a fallback
//                                for one release)
//   hud_distance <m>             0.5..5, the HUD's distance (1.4)
//   hud_width_deg <deg>          0 or 20..110, the single quad's width as seen (0: the widest that
//                                keeps every edge within the comfort angle; xr/HudSingle.h)
//   hud_height_deg <deg>         0 or 20..110, its height instead (hud_width_deg wins when both)
//   hud_tilt <deg>               -45..20, the single quad's middle under (-) the horizon (-3;
//                                docs/VR-UI-SINGLE-QUAD.md: on the horizon, at most -5)
//   hud_head_follow <0..1>       the single quad's yaw leans this share of the head's turn away
//                                from its body-follow anchor (0.35; the owner, 2026-12-16: "it can
//                                follow the head a little bit"), smoothed, yaw only, at most
//   hud_head_max <deg>           0..60 degrees off the anchor (25)
//   hud_head_follow_fight <0..1> the share in a fight (0.15: steadier)
//   hud_linger <s>               0..10, the single quad keeps the game's HUD this long after the game
//                                fades it out, the last 0.6 s fading (2.5; 0: as the game does)
//   hud_compose auto | whole     the single quad leaves out the rows where the game never drew UI
//                                this session (auto: the UI's map, after 30 s; rows seen once stay
//                                kept), or shows the whole image undistorted (whole); xr/HudSingle.h
//   hud_gaps <top> <bottom>      0..1, one run of rows left out by hand (instead of the map's)
//   hud_src <u0> <v0> <u1> <v1>  0..1, the part of the game's UI image the single quad shows
//                                (0 0 1 1: all of it; a band, e.g. 0 0.5 1 1, if the HUD only uses
//                                part of a tall image)
//
// Pure (no Windows, D3D, OpenXR or game code): vr_ui_selftest.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "xr/BodyFollow.h"
#include "xr/HudLayout.h"

namespace tsv::vrui {

inline constexpr const wchar_t* kSwitchFile = L"vr_ui.txt";
inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kDeg = kPi / 180.0f;

struct Settings {
    bool there = false;
    bool on = false;
    bool body = true;            // follow body (yaw only, dead zone) or head (as before)
    float hudTurn = 20.0f;       // degrees
    float hudSettle = 1.5f;      // s
    float hudFightTurn = 70.0f;  // degrees (0: hudTurn)
    float hudSize = 52.0f;       // degrees for the game's whole image
    float hudUp = 6.0f;          // degrees above the horizon, at most
    float bannerDistance = 1.6f; // m (the same angle at any distance)
    float bannerScale = 1.0f;
    float bannerTurn = 25.0f;    // degrees
    bool sharedStyle = true;
    bool inkStyle = true;          // style ink (xr/BannerArt.h); the coach's strip keeps the shared look
    bool sharpHud = true;          // R6
    float guideDistance = 1.1f;    // R8, m
    float menuGlide = 0.25f;       // R9, s
    bool subtitlesOwn = true;      // R10
    float subtitlePitch = -15.0f;  // degrees
    float subtitleTurn = 20.0f;    // degrees
    bool vrPrompts = false;        // R11: prompts vr (the default is game)
    // The single quad (xr/HudSingle.h; the owner, 2026-12-16).
    bool hudSingle = true;         // hud_layout single | parts
    float hudDistance = 1.4f;      // m
    float hudWidthDeg = 0.0f;      // 0: auto
    float hudHeightDeg = 0.0f;     // 0: auto (the width wins)
    float hudTilt = -3.0f;         // degrees, the quad's middle from the horizon
    bool hudComposeAuto = true;    // hud_compose auto | whole
    float hudLinger = 2.5f;        // s, hud_linger
    float hudHeadFollow = 0.35f;      // hud_head_follow
    float hudHeadFollowFight = 0.15f; // hud_head_follow_fight
    float hudHeadMax = 25.0f;         // hud_head_max, degrees
    float hudGaps[2] = {0.0f, 0.0f};  // hud_gaps (top < bottom when set)
    float hudSrc[4] = {0.0f, 0.0f, 1.0f, 1.0f};  // u0 v0 u1 v1 of the game's UI image
    bool droppedWrist = false;     // R7's words were there (dropped; ignored)
    bool understood = true;
};

inline float Clamp(float v, float lo, float hi) { return v >= lo ? (v <= hi ? v : hi) : lo; }

// Whether the rework is in use.
inline bool Active(const Settings& s) { return s.there && s.on; }

inline Settings Parse(bool there, const std::string& text) {
    Settings s;
    s.there = there;
    s.on = there;
    if (!there) return s;
    std::string clean = text;
    for (size_t i = 0; i < clean.size(); ++i) {
        if (clean[i] == '#') {
            const size_t end = clean.find('\n', i);
            clean.erase(i, end == std::string::npos ? std::string::npos : end - i);
        }
    }
    size_t at = 0;
    const auto next = [&](std::string* word) {
        const auto space = [](char c) {
            return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ',' || c == '=' || c == ':';
        };
        while (at < clean.size() && space(clean[at])) ++at;
        const size_t start = at;
        while (at < clean.size() && !space(clean[at])) ++at;
        *word = clean.substr(start, at - start);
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
        *out = Clamp(v, lo, hi);
        return true;
    };
    // One of two words: `yes` sets *out true, `no` false; anything else is not understood (and
    // left to be read as the next word).
    const auto choice = [&](const char* yes, const char* no, bool* out) {
        std::string how;
        const size_t back = at;
        if (next(&how) && (how == yes || how == no)) {
            *out = how == yes;
            return true;
        }
        at = back;
        return false;
    };
    std::string word;
    while (next(&word)) {
        if (word == "on") s.on = true;
        else if (word == "off") s.on = false;
        else if (word == "follow") {
            std::string how;
            const size_t back = at;
            if (next(&how) && (how == "body" || how == "head")) {
                s.body = how == "body";
            } else {
                at = back;
                s.understood = false;
            }
        } else if (word == "style") {
            // ink | shared | old: ink keeps the shared look for what it does not draw (the coach).
            std::string how;
            const size_t back = at;
            if (next(&how) && (how == "ink" || how == "shared" || how == "old")) {
                s.inkStyle = how == "ink";
                s.sharedStyle = how != "old";
            } else {
                at = back;
                s.understood = false;
            }
        } else if (word == "hud_texture") {
            s.understood &= choice("sharp", "old", &s.sharpHud);
        } else if (word == "wrist" || word == "wrist_hud") {
            // R7, dropped: its word and its choice are skipped, not counted as not understood.
            bool skip = false;
            s.droppedWrist = true;
            if (!choice("yes", "no", &skip)) choice("hide", "keep", &skip);
        } else if (word == "subtitles") {
            s.understood &= choice("own", "row", &s.subtitlesOwn);
        } else if (word == "prompts") {
            s.understood &= choice("vr", "game", &s.vrPrompts);
        } else if (word == "hud_layout") {
            s.understood &= choice("single", "parts", &s.hudSingle);
        } else if (word == "hud_head_follow") {
            s.understood &= number(0.0f, 1.0f, &s.hudHeadFollow);
        } else if (word == "hud_head_follow_fight") {
            s.understood &= number(0.0f, 1.0f, &s.hudHeadFollowFight);
        } else if (word == "hud_head_max") {
            s.understood &= number(0.0f, 60.0f, &s.hudHeadMax);
        } else if (word == "hud_linger") {
            s.understood &= number(0.0f, 10.0f, &s.hudLinger);
        } else if (word == "hud_compose") {
            s.understood &= choice("auto", "whole", &s.hudComposeAuto);
        } else if (word == "hud_gaps") {
            float g[2] = {0.0f, 0.0f};
            if (number(0.0f, 1.0f, &g[0]) && number(0.0f, 1.0f, &g[1]) && g[1] - g[0] >= 0.05f) {
                s.hudGaps[0] = g[0];
                s.hudGaps[1] = g[1];
            } else {
                s.understood = false;
            }
        } else if (word == "hud_src") {
            float r[4] = {0.0f, 0.0f, 1.0f, 1.0f};
            bool all = true;
            for (float& v : r) all = all && number(0.0f, 1.0f, &v);
            // At least 5 % of the image each way, the right way round; else all of it.
            if (all && r[2] - r[0] >= 0.05f && r[3] - r[1] >= 0.05f) {
                for (int i = 0; i < 4; ++i) s.hudSrc[i] = r[i];
            } else {
                s.understood = false;
            }
        }
        else if (word == "hud_distance") s.understood &= number(0.5f, 5.0f, &s.hudDistance);
        else if (word == "hud_width_deg") s.understood &= number(0.0f, 110.0f, &s.hudWidthDeg);
        else if (word == "hud_height_deg") s.understood &= number(0.0f, 110.0f, &s.hudHeightDeg);
        else if (word == "hud_tilt") s.understood &= number(-45.0f, 20.0f, &s.hudTilt);
        else if (word == "hud_turn") s.understood &= number(5.0f, 120.0f, &s.hudTurn);
        else if (word == "hud_settle") s.understood &= number(0.0f, 60.0f, &s.hudSettle);
        else if (word == "hud_fight_turn") s.understood &= number(0.0f, 180.0f, &s.hudFightTurn);
        else if (word == "hud_size") s.understood &= number(30.0f, 80.0f, &s.hudSize);
        else if (word == "hud_up") s.understood &= number(-10.0f, 30.0f, &s.hudUp);
        else if (word == "banner_distance") s.understood &= number(0.5f, 3.0f, &s.bannerDistance);
        else if (word == "banner_scale") s.understood &= number(0.5f, 2.0f, &s.bannerScale);
        else if (word == "banner_turn") s.understood &= number(2.0f, 90.0f, &s.bannerTurn);
        else if (word == "wrist_glance" || word == "wrist_cut") {
            float skip = 0.0f;
            s.droppedWrist = true;
            number(-1.0e9f, 1.0e9f, &skip);
        }
        else if (word == "guide_distance") s.understood &= number(0.5f, 2.0f, &s.guideDistance);
        else if (word == "menu_glide") s.understood &= number(0.0f, 2.0f, &s.menuGlide);
        else if (word == "subtitle_pitch") s.understood &= number(-40.0f, 0.0f, &s.subtitlePitch);
        else if (word == "subtitle_turn") s.understood &= number(5.0f, 90.0f, &s.subtitleTurn);
        else s.understood = false;
    }
    return s;
}

// The text the mod ships (core/ShippedDefaults.h has the same).
inline constexpr const char* kShippedText = "on\n";

// --- Shared placement math -----------------------------------------------------------------

// -pi to pi.
inline float Wrap(float a) {
    if (!std::isfinite(a)) return 0.0f;
    a = std::fmod(a + kPi, 2.0f * kPi);
    if (a < 0.0f) a += 2.0f * kPi;
    return a - kPi;
}

// The angle (degrees) a thing `heightM` tall subtends `distanceM` away.
inline float AngleDeg(float heightM, float distanceM) {
    if (!(distanceM > 0.0f) || !(heightM > 0.0f)) return 0.0f;
    return 2.0f * std::atan(0.5f * heightM / distanceM) / kDeg;
}

// The size (m) that keeps `sizeM` at `fromM` the same angle at `toM`.
inline float SameAngleSize(float sizeM, float fromM, float toM) {
    if (!(fromM > 0.0f) || !(toM > 0.0f)) return sizeM;
    return sizeM * toM / fromM;
}

// A letter's angle on a panel: `glyphPx` pixels tall on an image `imagePx` wide that is shown
// `widthM` wide at `distanceM`.
inline float LetterDeg(float glyphPx, float imagePx, float widthM, float distanceM) {
    if (!(imagePx > 0.0f)) return 0.0f;
    return AngleDeg(glyphPx * widthM / imagePx, distanceM);
}

// The smallest comfortable letter (Microsoft's mixed-reality typography: 0.6 to 0.75 degrees
// comfortable, 0.35 to 0.4 the least; docs/VR-UI-REWORK.md section 4).
inline constexpr float kComfortLetterDeg = 0.6f;
inline constexpr float kLeastLetterDeg = 0.4f;

// The HUD's numbers before hud.txt (hud::Parse's base): the defaults, and with the rework on,
// the body-locked dashboard: yaw only, the wider turn and settle, the fight hold, the size and
// the cap on height.
inline hud::Settings HudBase(const Settings& v) {
    hud::Settings h;
    if (!Active(v)) return h;
    if (v.body) {
        h.followPitch = false;
        h.threshold = v.hudTurn;
        h.reanchor = v.hudSettle;
        h.fightTurn = v.hudFightTurn;
    }
    h.size = v.hudSize;
    h.upMax = v.hudUp;
    h.distance = v.hudDistance;
    h.tilt = v.hudTilt;
    h.layout = v.hudSingle ? hud::kLayoutSingle : 1;
    return hud::Valid(h);
}

// --- R6: the HUD's image ------------------------------------------------------------------------

inline bool SharpHud(const Settings& v) { return Active(v) && v.sharpHud; }

// The HUD's images. `width` x `height` with `mips` levels is where the HUD pass draws; the runtime
// gets `swapWidth` x `swapHeight` with ONE level. The old image draws straight into the runtime's
// (the two sizes the same, no mips). The sharp one (R6) draws into a texture of the mod's own at
// the game's size, makes its mip chain, and samples it at `lod` into the runtime's image.
// Headset 2026-12-15 (Virtual Desktop, native stereo, 2688 x 2880): a mip chain handed to the
// runtime itself showed the HUD "split in half and flipped", so the runtime never gets one.
struct HudImage {
    uint32_t width = 0, height = 0, mips = 1;
    uint32_t swapWidth = 0, swapHeight = 0;
    float lod = 0.0f;
};

// As before the rework: the eye's shape, at most 1600 wide (a quad of 46 degrees shows a whole
// image of ~100 at about half its size), one mip.
inline HudImage OldHudImage(uint32_t eyeWidth, uint32_t eyeHeight) {
    HudImage i;
    if (!eyeWidth || !eyeHeight) return i;
    i.width = eyeWidth > 1600 ? 1600 : eyeWidth;
    i.height = static_cast<uint32_t>(static_cast<double>(i.width) * eyeHeight / eyeWidth);
    i.swapWidth = i.width;
    i.swapHeight = i.height;
    return i;
}

inline constexpr uint32_t kSharpMostWidth = 3840;
inline constexpr uint32_t kSharpMostMips = 6;
inline constexpr uint32_t kSharpLeastMip = 16;  // no mip under 16 pixels on its short side

// R6: drawn at the game's own shape and size (one HUD pixel for one of the game's), at most
// kSharpMostWidth wide, with a mip chain down to kSharpLeastMip (at most kSharpMostMips levels).
// The runtime's image: the game's shape (whatever it is: 16:9 flat, or the eye's own portrait
// image under native stereo), as wide as the old one (the eye's width, at most 1600: about the
// eyes' own sharpness for a quad of ~50 degrees), filled by a trilinear sample at the level that
// matches (`lod`), so the compositor never shrinks it much and never needs mips of its own
// (docs/UI-AUDIT.md I-8: the old 1600 x 1714 for a 16:9 image was one bilinear resample of 62 %
// across). Without an eye size, the old width 1600.
inline HudImage SharpHudImage(uint32_t gameWidth, uint32_t gameHeight, uint32_t eyeWidth = 0,
                              uint32_t eyeHeight = 0) {
    HudImage i;
    if (gameWidth < 64 || gameHeight < 64) return i;
    i.width = gameWidth > kSharpMostWidth ? kSharpMostWidth : gameWidth;
    i.height = static_cast<uint32_t>(static_cast<double>(i.width) * gameHeight / gameWidth + 0.5);
    const uint32_t shortSide = i.width < i.height ? i.width : i.height;
    i.mips = 1;
    while (i.mips < kSharpMostMips && (shortSide >> i.mips) >= kSharpLeastMip) ++i.mips;
    const uint32_t oldWidth = eyeWidth && eyeHeight ? OldHudImage(eyeWidth, eyeHeight).width : 1600u;
    i.swapWidth = oldWidth < i.width ? oldWidth : i.width;
    i.swapHeight = static_cast<uint32_t>(static_cast<double>(i.swapWidth) * i.height / i.width + 0.5);
    if (!i.swapHeight) i.swapHeight = 1;
    const double ratioX = static_cast<double>(i.width) / i.swapWidth;
    const double ratioY = static_cast<double>(i.height) / i.swapHeight;
    const double ratio = ratioX > ratioY ? ratioX : ratioY;
    double lod = ratio > 1.0 ? std::log2(ratio) : 0.0;
    if (lod > static_cast<double>(i.mips - 1)) lod = static_cast<double>(i.mips - 1);
    i.lod = static_cast<float>(lod);
    return i;
}

// The texture coordinate a runtime-image pixel centre samples in the drawn image: the same
// 0..1 across both (no flip, no half): the final pass is a full-screen triangle at the runtime's
// size over the drawn image (shaders/hud_mip.hlsl), so pixel (x, y) of the runtime's image reads
// ((x + 0.5) / swapWidth, (y + 0.5) / swapHeight). For the self-tests: a quad's rectangle in the
// runtime's image (HudLayer.cpp Layers: u * swapWidth) shows the same part of the game's UI.
inline void SharpSampleUv(const HudImage& i, uint32_t x, uint32_t y, float* u, float* v) {
    *u = i.swapWidth ? (static_cast<float>(x) + 0.5f) / static_cast<float>(i.swapWidth) : 0.0f;
    *v = i.swapHeight ? (static_cast<float>(y) + 0.5f) / static_cast<float>(i.swapHeight) : 0.0f;
}

// --- R8: the controls guide ---------------------------------------------------------------------

inline constexpr float kOldGuideDistance = 0.80f;
inline float GuideDistance(const Settings& v) { return Active(v) ? v.guideDistance : kOldGuideDistance; }

// --- R9: the in-game menu's glide ---------------------------------------------------------------

inline float MenuGlide(const Settings& v) { return Active(v) ? v.menuGlide : 0.0f; }

// --- R10: the subtitles on their own quad -----------------------------------------------------

inline bool SubtitlesOwn(const Settings& v) { return Active(v) && v.subtitlesOwn; }
inline constexpr float kSubtitleSmoothS = 0.6f;  // their glide: gentle
inline constexpr float kSubtitleSettleS = 3.0f;  // looked away this long, they come round

// The subtitles' quad: the part's own size (the HUD's image `size` degrees wide), its middle
// `pitchDeg` under the horizon (from `basePitch`, radians: the anchor's), at `yaw` (radians).
inline hud::Quad PlaceSubtitles(const hud::Settings& s, float yaw, float basePitch, float pitchDeg,
                                const float head[3], float imageTanH, float imageTanV, const hud::Part& p) {
    hud::Quad quad = hud::PlaceAt(s.distance, yaw, basePitch + pitchDeg * kDeg, head);
    const float du = p.u1 - p.u0, dv = p.v1 - p.v0;
    quad.width = 2.0f * s.distance * std::tan(0.5f * du * s.size * kDeg);
    quad.height = du > 0.0f ? quad.width * dv / du * hud::ImageAspect(imageTanH, imageTanV) : 0.0f;
    return quad;
}

// --- R11: the prompt line in the mod's own words --------------------------------------------

inline bool VrPrompts(const Settings& v) { return Active(v) && v.vrPrompts; }

// The game's "LOW HEALTH! PRESS (+) TO HEAL." and "PRESS (+) TO SPEND 3 RESOLVE TO REVIVE."
// with the VR way to do it (docs/CONTROLS.md: Heal, the gourd at the mouth and the trigger), a
// title row and the action, fitted to the wrapped strip's rows (xr/BannerLayout.h FitText: at
// most 3 rows of 36). Gender-neutral.
inline const char* PromptText(bool downed) {
    return downed ? "DOWNED\nGourd to your mouth, trigger: get up (Resolve)"
                  : "LOW HEALTH\nGourd to your mouth, trigger: heal";
}

}  // namespace tsv::vrui
