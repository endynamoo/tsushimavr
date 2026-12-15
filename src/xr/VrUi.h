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
//   - `style shared` (the default): the banners use the VR menu's panel look (debug/DebugPanel.h style).
// With no file, or `off`: everything as before (hud.txt and the old head-following banners).
// hud.txt, when it is there, still has the last word on the HUD's own numbers.
//
// Words, in any order, '#' starts a comment:
//   on | off                     the rework (an empty file is on)
//   follow body | head           body: yaw only, a dead zone (the default); head: as before
//   hud_turn <deg>               5..120, the turn before the HUD comes round (45)
//   hud_settle <s>               0..60, looked away this long, it comes round (0: by angle only) (6)
//   hud_fight_turn <deg>         in a fight only past this turn (0: the same as hud_turn) (70)
//   hud_size <deg>               30..80, the game's image width as seen (52; hud.txt's was 46)
//   hud_up <deg>                 -10..30, the highest a HUD quad's middle above the horizon (6)
//   banner_distance <m>          0.5..3, the banners' distance (1.1; they were 0.9)
//   banner_scale <x>             0.5..2, their size on top of the distance (1)
//   banner_turn <deg>            2..90, the banners' dead zone (25)
//   style shared | old           the banners in the menus' panel look, or the old gold bar
//
// Pure (no Windows, D3D, OpenXR or game code): vr_ui_selftest.

#include <cmath>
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
    float hudTurn = 45.0f;       // degrees
    float hudSettle = 6.0f;      // s
    float hudFightTurn = 70.0f;  // degrees (0: hudTurn)
    float hudSize = 52.0f;       // degrees for the game's whole image
    float hudUp = 6.0f;          // degrees above the horizon, at most
    float bannerDistance = 1.1f; // m
    float bannerScale = 1.0f;
    float bannerTurn = 25.0f;    // degrees
    bool sharedStyle = true;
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
            std::string how;
            const size_t back = at;
            if (next(&how) && (how == "shared" || how == "old")) {
                s.sharedStyle = how == "shared";
            } else {
                at = back;
                s.understood = false;
            }
        }
        else if (word == "hud_turn") s.understood &= number(5.0f, 120.0f, &s.hudTurn);
        else if (word == "hud_settle") s.understood &= number(0.0f, 60.0f, &s.hudSettle);
        else if (word == "hud_fight_turn") s.understood &= number(0.0f, 180.0f, &s.hudFightTurn);
        else if (word == "hud_size") s.understood &= number(30.0f, 80.0f, &s.hudSize);
        else if (word == "hud_up") s.understood &= number(-10.0f, 30.0f, &s.hudUp);
        else if (word == "banner_distance") s.understood &= number(0.5f, 3.0f, &s.bannerDistance);
        else if (word == "banner_scale") s.understood &= number(0.5f, 2.0f, &s.bannerScale);
        else if (word == "banner_turn") s.understood &= number(2.0f, 90.0f, &s.bannerTurn);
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
    return hud::Valid(h);
}

}  // namespace tsv::vrui
