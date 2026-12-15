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
//   hud_texture sharp | old      R6: the HUD's image 16:9 at the game's own size (up to 3840 wide)
//                                with a mip chain (sharp), or the eye's shape, 1600 wide, one mip
//   wrist yes | no               R7: health and Resolve on the back of the left wrist, read with a
//                                glance (turn the wrist toward the eyes, as to read a watch)
//   wrist_hud hide | keep        R7: while the wrist shows them, the HUD's own health and Resolve
//                                rows (the bottom left's lowest rows) are cut out of its quad
//   wrist_glance <deg>           10..80, how squarely the wrist must face the eyes (45)
//   wrist_cut <v>                0.66..1, where the bottom left's quad ends in the image (0.92;
//                                the Resolve pips are at 0.95, the health bar at 0.97)
//   guide_distance <m>           R8: 0.5..2, the controls guide's distance (1.1; it was 0.8), its
//                                size grown to keep the same angle
//   menu_glide <s>               R9: 0..2, the in-game menu's glide round (0.25; 0: the old jump)
//   subtitles own | row          R10: the subtitles on a quad of their own, centred under the
//                                horizon and following gently (own), or in the HUD's bottom row
//   subtitle_pitch <deg>         -40..0, how far under the horizon (-15)
//   subtitle_turn <deg>          5..90, the subtitles' dead zone (20)
//   prompts vr | game            R11: where the mod shows the game's prompt line in a fight (low
//                                health, downed), its own words for VR instead of pad glyphs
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
    float hudTurn = 45.0f;       // degrees
    float hudSettle = 6.0f;      // s
    float hudFightTurn = 70.0f;  // degrees (0: hudTurn)
    float hudSize = 52.0f;       // degrees for the game's whole image
    float hudUp = 6.0f;          // degrees above the horizon, at most
    float bannerDistance = 1.1f; // m
    float bannerScale = 1.0f;
    float bannerTurn = 25.0f;    // degrees
    bool sharedStyle = true;
    bool sharpHud = true;          // R6
    bool wrist = true;             // R7
    bool wristHidesHud = true;     // R7
    float wristGlance = 45.0f;     // degrees
    float wristCut = 0.92f;        // v
    float guideDistance = 1.1f;    // R8, m
    float menuGlide = 0.25f;       // R9, s
    bool subtitlesOwn = true;      // R10
    float subtitlePitch = -15.0f;  // degrees
    float subtitleTurn = 20.0f;    // degrees
    bool vrPrompts = true;         // R11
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
            s.understood &= choice("shared", "old", &s.sharedStyle);
        } else if (word == "hud_texture") {
            s.understood &= choice("sharp", "old", &s.sharpHud);
        } else if (word == "wrist") {
            s.understood &= choice("yes", "no", &s.wrist);
        } else if (word == "wrist_hud") {
            s.understood &= choice("hide", "keep", &s.wristHidesHud);
        } else if (word == "subtitles") {
            s.understood &= choice("own", "row", &s.subtitlesOwn);
        } else if (word == "prompts") {
            s.understood &= choice("vr", "game", &s.vrPrompts);
        }
        else if (word == "hud_turn") s.understood &= number(5.0f, 120.0f, &s.hudTurn);
        else if (word == "hud_settle") s.understood &= number(0.0f, 60.0f, &s.hudSettle);
        else if (word == "hud_fight_turn") s.understood &= number(0.0f, 180.0f, &s.hudFightTurn);
        else if (word == "hud_size") s.understood &= number(30.0f, 80.0f, &s.hudSize);
        else if (word == "hud_up") s.understood &= number(-10.0f, 30.0f, &s.hudUp);
        else if (word == "banner_distance") s.understood &= number(0.5f, 3.0f, &s.bannerDistance);
        else if (word == "banner_scale") s.understood &= number(0.5f, 2.0f, &s.bannerScale);
        else if (word == "banner_turn") s.understood &= number(2.0f, 90.0f, &s.bannerTurn);
        else if (word == "wrist_glance") s.understood &= number(10.0f, 80.0f, &s.wristGlance);
        else if (word == "wrist_cut") s.understood &= number(0.66f, 1.0f, &s.wristCut);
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
    return hud::Valid(h);
}

// --- R6: the HUD's image ------------------------------------------------------------------------

inline bool SharpHud(const Settings& v) { return Active(v) && v.sharpHud; }

// The HUD swapchain's size and mip levels.
struct HudImage {
    uint32_t width = 0, height = 0, mips = 1;
};

// As before the rework: the eye's shape, at most 1600 wide (a quad of 46 degrees shows a whole
// image of ~100 at about half its size), one mip.
inline HudImage OldHudImage(uint32_t eyeWidth, uint32_t eyeHeight) {
    HudImage i;
    if (!eyeWidth || !eyeHeight) return i;
    i.width = eyeWidth > 1600 ? 1600 : eyeWidth;
    i.height = static_cast<uint32_t>(static_cast<double>(i.width) * eyeHeight / eyeWidth);
    return i;
}

inline constexpr uint32_t kSharpMostWidth = 3840;
inline constexpr uint32_t kSharpMostMips = 6;
inline constexpr uint32_t kSharpLeastMip = 16;  // no mip under 16 pixels on its short side

// R6: the game's own shape and size (one HUD pixel for one of the game's), at most
// kSharpMostWidth wide, with a mip chain down to kSharpLeastMip (at most kSharpMostMips levels):
// the compositor then shrinks a quad from a level near its size, without the shimmer of one
// level resampled twice (docs/UI-AUDIT.md I-8: 1600 x 1714 for a 16:9 image).
inline HudImage SharpHudImage(uint32_t gameWidth, uint32_t gameHeight) {
    HudImage i;
    if (gameWidth < 64 || gameHeight < 64) return i;
    i.width = gameWidth > kSharpMostWidth ? kSharpMostWidth : gameWidth;
    i.height = static_cast<uint32_t>(static_cast<double>(i.width) * gameHeight / gameWidth + 0.5);
    const uint32_t shortSide = i.width < i.height ? i.width : i.height;
    i.mips = 1;
    while (i.mips < kSharpMostMips && (shortSide >> i.mips) >= kSharpLeastMip) ++i.mips;
    return i;
}

// --- Small vector and turn helpers (x, y, z, w) -------------------------------------------------

inline void Rotate(const float q[4], const float v[3], float out[3]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    const float tx = 2.0f * (y * v[2] - z * v[1]);
    const float ty = 2.0f * (z * v[0] - x * v[2]);
    const float tz = 2.0f * (x * v[1] - y * v[0]);
    out[0] = v[0] + w * tx + (y * tz - z * ty);
    out[1] = v[1] + w * ty + (z * tx - x * tz);
    out[2] = v[2] + w * tz + (x * ty - y * tx);
}

inline void Multiply(const float a[4], const float b[4], float out[4]) {
    const float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    const float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    const float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    const float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    out[0] = x, out[1] = y, out[2] = z, out[3] = w;
}

inline float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

inline bool Normalize(float v[3]) {
    const float n = std::sqrt(Dot(v, v));
    if (!(n > 1.0e-6f) || !std::isfinite(n)) return false;
    v[0] /= n, v[1] /= n, v[2] /= n;
    return true;
}

// --- R7: health and Resolve on the left wrist ------------------------------------------------
//
// A small panel on the back of the left wrist (Half-Life: Alyx's health on the back of the glove,
// docs/UI-AUDIT.md), read with a glance: the wrist turned toward the eyes, as to read a watch, and
// the eyes on it. OpenXR's grip pose: -Z out of the fist (where the controller points), +X out of
// the left palm, +Y up the thumb's side. Held as to read a watch (the left forearm across, the
// back of the hand up), the panel's right is the way the fingers point (-Z), its up the far side
// of the wrist (-Y), its face the back of the hand (-X): the turn (0.7071, 0, -0.7071, 0), 180
// degrees about (1, 0, -1).

inline bool Wrist(const Settings& v) { return Active(v) && v.wrist; }
inline bool WristHidesHud(const Settings& v) { return Wrist(v) && v.wristHidesHud; }

inline constexpr float kWristWidthM = 0.10f;     // the panel's size on the wrist
inline constexpr float kWristHeightM = 0.04f;
inline constexpr float kWristBackM = 0.075f;     // from the grip toward the elbow (+Z)
inline constexpr float kWristOutM = 0.035f;      // out of the back of the hand (-X)
inline constexpr float kWristLookDeg = 40.0f;    // the eyes within this of it
inline constexpr float kWristHysteresisDeg = 8.0f;
inline constexpr float kWristTurn[4] = {0.70710678f, 0.0f, -0.70710678f, 0.0f};

struct WristPose {
    float position[3];
    float orientation[4];  // x, y, z, w: the quad's +Z (its face) out of the back of the hand
    float normal[3];       // its face's way
};

inline WristPose PlaceWrist(const float grip[3], const float gripQ[4]) {
    WristPose p{};
    const float local[3] = {-kWristOutM, 0.0f, kWristBackM};
    float off[3];
    Rotate(gripQ, local, off);
    for (int i = 0; i < 3; ++i) p.position[i] = grip[i] + off[i];
    Multiply(gripQ, kWristTurn, p.orientation);
    const float face[3] = {0.0f, 0.0f, 1.0f};
    Rotate(p.orientation, face, p.normal);
    return p;
}

// Whether the wrist is read: its face turned to the eyes within `glanceDeg`, and the eyes on it
// within kWristLookDeg; a few degrees more to stay shown (`shown`: it is shown now), so it does
// not flicker at the edge. headForward: the head's -Z in the same space.
inline bool Glanced(const WristPose& p, const float head[3], const float headForward[3], float glanceDeg,
                    bool shown) {
    float toEyes[3] = {head[0] - p.position[0], head[1] - p.position[1], head[2] - p.position[2]};
    if (!Normalize(toEyes)) return false;
    float forward[3] = {headForward[0], headForward[1], headForward[2]};
    if (!Normalize(forward)) return false;
    const float more = shown ? kWristHysteresisDeg : 0.0f;
    const float facing = std::acos(Clamp(Dot(p.normal, toEyes), -1.0f, 1.0f)) / kDeg;
    const float toWrist[3] = {-toEyes[0], -toEyes[1], -toEyes[2]};
    const float looking = std::acos(Clamp(Dot(forward, toWrist), -1.0f, 1.0f)) / kDeg;
    return facing <= glanceDeg + more && looking <= kWristLookDeg + more;
}

// The values the wrist shows. Health has no known top: its share is of the most seen this run.
struct Vitals {
    bool healthRead = false;
    float health = 0.0f;
    float most = 0.0f;       // the most health seen
    bool downed = false;
    bool resolveRead = false;
    float resolve = 0.0f;
    float resolveMost = 0.0f;  // the most Resolve seen (pips: at least 3, at most 10)
};

inline float HealthShare(const Vitals& v) {
    return v.healthRead && v.most > 0.0f ? Clamp(v.health / v.most, 0.0f, 1.0f) : 0.0f;
}

inline int ResolvePips(const Vitals& v) {
    const float most = v.resolveMost > v.resolve ? v.resolveMost : v.resolve;
    int n = static_cast<int>(std::ceil(most - 0.001f));
    return n < 3 ? 3 : (n > 10 ? 10 : n);
}

// The same picture (redraw only when this changes): health in 2 % steps, Resolve in tenths.
inline int VitalsKey(const Vitals& v) {
    const int h = v.healthRead ? static_cast<int>(HealthShare(v) * 50.0f + 0.5f) : 99;
    const int r = v.resolveRead ? static_cast<int>(v.resolve * 10.0f + 0.5f) : 999;
    return ((h * 1000 + r) * 16 + ResolvePips(v)) * 2 + (v.downed ? 1 : 0);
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

// The bottom left's part with its lowest rows (health, Resolve) cut off at `cut` (v).
inline hud::Part CutVitals(const hud::Part& p, float cut) {
    hud::Part c = p;
    if (cut > c.v0 + 0.02f && cut < c.v1) c.v1 = cut;
    return c;
}

// --- R11: the prompt line in the mod's own words --------------------------------------------

inline bool VrPrompts(const Settings& v) { return Active(v) && v.vrPrompts; }

// The game's "LOW HEALTH! PRESS (+) TO HEAL." and "PRESS (+) TO SPEND 3 RESOLVE TO REVIVE."
// with the VR way to do it (docs/CONTROLS.md: Heal, the gourd at the mouth and the trigger), two
// rows of at most 48 letters (debug/DebugPanel.h kTwoRowBanner). Gender-neutral.
inline const char* PromptText(bool downed) {
    return downed ? "DOWNED\nGourd to your mouth, trigger: get up (Resolve)"
                  : "LOW HEALTH\nGourd to your mouth, trigger: heal";
}

}  // namespace tsv::vrui
