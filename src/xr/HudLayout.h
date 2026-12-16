#pragma once

// The game's HUD in VR (hud.txt). No game, D3D12 or OpenXR code here, so the logic can be
// tested on its own (tests/hud_layout_selftest.cpp).
//
// The game draws its HUD (health, resolve, the tools and their counts, prompts, the
// objective) at the edges of the flat image, and the headset shows that image as wide as
// its own view: the edges are at the rim of the lenses, where they cannot be read. The PC
// game has no safe-area setting (its HUDScaling only narrows the HUD on ultrawide
// screens), and it draws the HUD straight into its last image, so there is no HUD-only
// target to take.
//
// So the mod cuts the edges of the image (a band along each side, where the HUD is) and
// shows them, smaller, on a quad in front of the player: the middle of the quad is clear,
// so the world is seen through it. The quad follows the head's position at once, and its
// direction lazily, like the Cyberpunk 2077 VR mods: it stays put while the head looks
// around a little, and glides back in front when the head has turned far, or after a few
// seconds looking elsewhere.
//
// With the floating UI (FloatingUi.h, on unless no_floating_ui.txt) the HUD is shown in play
// whether or not hud.txt is there, and by default as parts (layout = 1): each corner of the
// image, and the subtitles' strip at the bottom, on a small quad of its own, spread around
// the place the player looks: the health and resolve below on the left, the tools and
// prompts below on the right, the objective above. Each part faces the eyes, so its text is
// square to them, and the middle of the view has nothing in it. layout = 0 is the band above.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace tsv::hud {

// Settings::layout 2: the whole UI image (or vr_ui.txt's hud_src) on one flat quad (xr/HudSingle.h).
inline constexpr int kLayoutSingle = 2;

struct Settings {
    float distance = 1.4f;    // m from the eyes
    float size = 46.0f;       // degrees: the quad's width, as seen from the eyes
    float band = 0.24f;       // the part of each side kept (0.05 to 0.5 of the image)
    float opacity = 0.95f;    // 0.1 to 1
    // 0 (off) to 0.9: drop darker pixels, keep the bright HUD. Only for an image with no
    // copy from before the game's UI pass (render/HudSplit.h): with one, the HUD is taken
    // from the difference, and the key is not needed.
    float key = 0.6f;
    float reanchor = 3.0f;    // s looking elsewhere before it comes back (0: only by angle)
    float threshold = 30.0f;  // degrees the head turns before it comes back at once
    float smooth = 0.35f;     // s: how slowly it glides back
    float tilt = -6.0f;       // degrees below the head's pitch
    bool followPitch = true;  // also follow the head up and down
    int layout = 1;           // 1: the parts (kParts quads); 0: the band, one quad; 2: the single
                              // flat quad (kLayoutSingle, xr/HudSingle.h; vr_ui.txt hud_layout)
    float spread = 1.0f;      // 0.5 to 2: how far the parts are from the middle
    // Degrees from the head's pitch to the middle of the parts below and above. The owner
    // (bout 126, 2026-12-03): "UI layout needs to be lower"; they were -21 and +5 with the
    // tilt, and are now well below the line of sight, where the eyes glance down as to a
    // car's dashboard, and the top ones just above it.
    float bottom = -27.0f;
    float top = 2.0f;
    // The mask from the copy before the UI pass: a pixel the UI changed by more than `mask`
    // (0 to 1, in the channel that changed most) is HUD.
    float mask = 0.03f;
    // A wash over the image in the UI pass (FitWash: the area banner, the red of a hit): 1 takes
    // it out of the quads, 0 leaves the mask as it was (full_layer = 0 in hud.txt).
    bool fullLayer = true;
    // The game's UI in the eyes out of a fight (xr/WorldUi.h, the owner, bout 174): the interact
    // prompts, the objective's marker, the wind's prompts where the game puts them in the
    // world. `prompts = 0` keeps the eyes clean always (as before); `fight_clean = 0` keeps
    // the UI in the eyes in fights too (the glints with it). `fight_radius`: m to a census
    // enemy that makes it a fight; `prompts_ease`: s to fade between the two.
    bool prompts = true;
    bool fightClean = true;
    float fightRadius = 15.0f;
    float promptsEase = 0.3f;
    // The game's pop-ups and the banner at the right (the owner, bout 257, 2026-12-09: "The pop-up
    // UI elements need to be shrunken by like 75%. And the horizontal banner that pops up on the
    // right side needs to be brought in and shrunk down"). Each on a quad of its own
    // (PopupPart, BannerPart): `popup_scale` and `banner_scale` are their size as a share of how
    // big they were in the eyes (0 leaves them in the eyes, as before), never under `popup_min`
    // degrees for the whole image (so their text stays readable); `banner_yaw` is degrees right
    // of the anchor to the banner's middle (it was at the very edge of the view).
    float popupScale = 0.25f;
    float bannerScale = 0.25f;
    float bannerYaw = 18.0f;
    float popupMin = 40.0f;
    // A card (a level-up, a new technique, a new item; the owner, bout 266, 2026-12-09: "it
    // flickers back and forth really fast ... it's too big and needs to be shrunk down"): on a
    // quad of its own (CardPart) at `card_scale`, like the pop-ups (0 leaves it in the eyes, as
    // before). `card_hold`: s a card, or UI across the banner's or the pop-ups' edge, keeps its
    // region where it went after it was last seen (CrossHold); `card_frames`: frames in a row
    // it must be seen before it moves.
    float cardScale = 0.55f;
    float cardHold = 1.0f;
    int cardFrames = 2;
    // The stall guard (xr/LayerStall.h, docs/XR-ENDFRAME-STALL.md): when the runtime's
    // xrEndFrame stalls for seconds in play with many layers, the parts go on one band quad for a
    // while (fewer layers), then come back; it stops for the session if the stalls go on without
    // them. `stall_guard = 0` keeps the parts always.
    bool stallGuard = false;  // off for the release (2026-12-10): it changes the HUD; `stall_guard = 1` tries it
    // A notice that never goes (the UI audit, 2026-12-10, docs/UI-AUDIT.md: "NEW GHOST WEAPON
    // AVAILABLE / Open the menu to unlock / Press (>) to view" sat in the banner's region for
    // every second of bouts 270 to 281): the same still picture in the banner's region for
    // `notice_max` s is taken out of the quads and the eyes until it goes or changes
    // (NoticeHold). 0 keeps it, as before.
    float noticeMax = 8.0f;
    // The VR UI rework (xr/VrUi.h, vr_ui.txt; docs/VR-UI-REWORK.md): in a fight the anchor only
    // comes round past `fight_turn` degrees, never by time (0: as out of a fight, as before); a
    // quad's middle never higher than `up_max` degrees above the anchor's pitch (90: no cap; the
    // pop-ups sat 12 degrees up).
    float fightTurn = 0.0f;
    float upMax = 90.0f;
    // The UI's map (UiMap below, the VR UI swarm, 2026-12-15): once a second the probe measures
    // where in the image the game's UI drew, and every kMapLogS s the log has the map and the
    // parts whose edges cut UI in two. `ui_map = 0` leaves it out.
    bool uiMap = true;
    // The single flat quad's research (docs/VR-UI-SINGLE-QUAD.md): `ui_map_full = 1` also logs the
    // map one character a cell (32 x 36) with the UI's box and its hollow middle.
    bool uiMapFull = false;
};

inline float Clamp(float v, float lo, float hi) {
    // NAN (from a bad number) ends as lo.
    return v >= lo ? (v <= hi ? v : hi) : lo;
}

inline Settings Valid(Settings s) {
    const Settings d;
    if (!(s.distance == s.distance)) s.distance = d.distance;
    if (!(s.size == s.size)) s.size = d.size;
    s.distance = Clamp(s.distance, 0.5f, 5.0f);
    s.size = Clamp(s.size, 15.0f, 90.0f);
    s.band = Clamp(s.band, 0.05f, 0.5f);
    s.opacity = Clamp(s.opacity, 0.1f, 1.0f);
    s.key = Clamp(s.key, 0.0f, 0.9f);
    s.reanchor = Clamp(s.reanchor, 0.0f, 60.0f);
    s.threshold = Clamp(s.threshold, 5.0f, 120.0f);
    s.smooth = Clamp(s.smooth, 0.02f, 3.0f);
    s.tilt = Clamp(s.tilt, -45.0f, 45.0f);
    s.layout = s.layout == 0 ? 0 : (s.layout >= kLayoutSingle ? kLayoutSingle : 1);
    s.spread = Clamp(s.spread, 0.5f, 2.0f);
    s.bottom = Clamp(s.bottom, -60.0f, 0.0f);
    s.top = Clamp(s.top, -30.0f, 30.0f);
    s.mask = Clamp(s.mask, 0.005f, 0.5f);
    s.fightRadius = Clamp(s.fightRadius, 0.0f, 100.0f);
    s.promptsEase = Clamp(s.promptsEase, 0.0f, 3.0f);
    s.popupScale = Clamp(s.popupScale, 0.0f, 1.0f);
    s.bannerScale = Clamp(s.bannerScale, 0.0f, 1.0f);
    s.bannerYaw = Clamp(s.bannerYaw, 0.0f, 60.0f);
    s.popupMin = Clamp(s.popupMin, 0.0f, 90.0f);
    s.cardScale = Clamp(s.cardScale, 0.0f, 1.0f);
    s.cardHold = Clamp(s.cardHold, 0.0f, 10.0f);
    s.cardFrames = s.cardFrames < 1 ? 1 : (s.cardFrames > 30 ? 30 : s.cardFrames);
    s.noticeMax = Clamp(s.noticeMax, 0.0f, 600.0f);
    s.fightTurn = Clamp(s.fightTurn, 0.0f, 180.0f);
    s.upMax = Clamp(s.upMax, -30.0f, 90.0f);
    return s;
}

// hud.txt: "name = number" lines, in any order; '#' or ';' starts a comment. An empty
// file gives `base` (the defaults, or vr_ui.txt's: xr/VrUi.h HudBase). Unknown names are left out.
inline Settings Parse(const std::string& text, const Settings& base = Settings{}) {
    Settings s = base;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        const size_t comment = line.find_first_of("#;");
        if (comment != std::string::npos) line.resize(comment);
        for (char& c : line) {
            if (c == '=' || c == ':' || c == '\t' || c == '\r') c = ' ';
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        char name[32] = {};
        float value = 0.0f;
        if (std::sscanf(line.c_str(), "%31s %f", name, &value) != 2) continue;
        if (!std::strcmp(name, "distance")) s.distance = value;
        else if (!std::strcmp(name, "size")) s.size = value;
        else if (!std::strcmp(name, "scale")) s.size = Settings{}.size * value;
        else if (!std::strcmp(name, "band")) s.band = value;
        else if (!std::strcmp(name, "opacity")) s.opacity = value;
        else if (!std::strcmp(name, "key")) s.key = value;
        else if (!std::strcmp(name, "reanchor")) s.reanchor = value;
        else if (!std::strcmp(name, "threshold")) s.threshold = value;
        else if (!std::strcmp(name, "smooth")) s.smooth = value;
        else if (!std::strcmp(name, "tilt")) s.tilt = value;
        else if (!std::strcmp(name, "follow_pitch")) s.followPitch = value != 0.0f;
        else if (!std::strcmp(name, "layout"))
            s.layout = value >= 1.5f ? kLayoutSingle : (value != 0.0f ? 1 : 0);
        else if (!std::strcmp(name, "spread")) s.spread = value;
        else if (!std::strcmp(name, "bottom")) s.bottom = value;
        else if (!std::strcmp(name, "top")) s.top = value;
        else if (!std::strcmp(name, "mask")) s.mask = value;
        else if (!std::strcmp(name, "full_layer")) s.fullLayer = value != 0.0f;
        else if (!std::strcmp(name, "prompts")) s.prompts = value != 0.0f;
        else if (!std::strcmp(name, "fight_clean")) s.fightClean = value != 0.0f;
        else if (!std::strcmp(name, "fight_radius")) s.fightRadius = value;
        else if (!std::strcmp(name, "prompts_ease")) s.promptsEase = value;
        else if (!std::strcmp(name, "popup_scale")) s.popupScale = value;
        else if (!std::strcmp(name, "banner_scale")) s.bannerScale = value;
        else if (!std::strcmp(name, "banner_yaw")) s.bannerYaw = value;
        else if (!std::strcmp(name, "popup_min")) s.popupMin = value;
        else if (!std::strcmp(name, "card_scale")) s.cardScale = value;
        else if (!std::strcmp(name, "card_hold")) s.cardHold = value;
        else if (!std::strcmp(name, "stall_guard")) s.stallGuard = value != 0.0f;
        else if (!std::strcmp(name, "card_frames"))
            s.cardFrames = value == value ? static_cast<int>(Clamp(value, 1.0f, 30.0f) + 0.5f) : 1;
        else if (!std::strcmp(name, "notice_max")) s.noticeMax = value;
        else if (!std::strcmp(name, "fight_turn")) s.fightTurn = value;
        else if (!std::strcmp(name, "up_max")) s.upMax = value;
        else if (!std::strcmp(name, "ui_map")) s.uiMap = value != 0.0f;
        else if (!std::strcmp(name, "ui_map_full")) s.uiMapFull = value != 0.0f;
    }
    return Valid(s);
}

inline constexpr float kPi = 3.14159265f;
inline constexpr float kDeg = kPi / 180.0f;

// -pi to pi.
inline float WrapAngle(float a) {
    if (!(a == a)) return 0.0f;
    a = std::fmod(a + kPi, 2.0f * kPi);
    if (a < 0.0f) a += 2.0f * kPi;
    return a - kPi;
}

// The head's yaw and pitch (radians) from its orientation (x, y, z, w), OpenXR axes: -Z is
// ahead, +Y up. Yaw 0 looks along -Z, positive turns left (towards -X).
inline void YawPitch(const float q[4], float* yaw, float* pitch) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    // forward = q * (0, 0, -1)
    const float fx = -(2.0f * (x * z + w * y));
    const float fy = -(2.0f * (y * z - w * x));
    const float fz = -(1.0f - 2.0f * (x * x + y * y));
    *yaw = std::atan2(-fx, -fz);
    *pitch = std::asin(Clamp(fy, -1.0f, 1.0f));
}

// Where the quad looks from: lazily follows the head.
struct Anchor {
    bool placed = false;
    bool gliding = false;
    float yaw = 0.0f;    // radians
    float pitch = 0.0f;  // radians, the head's (tilt is added when placed)
    float away = 0.0f;   // s the head has looked elsewhere
    int glides = 0;      // times it has come back, for the log

    // dt in s. Returns true when a glide back has just started. `fight`: the player is in a
    // fight (worldui::FightHold); with `fight_turn` set, only a turn past it brings the anchor
    // round then, never the time looked away.
    bool Update(const Settings& s, float headYaw, float headPitch, float dt, bool fight = false) {
        if (!(dt == dt) || dt < 0.0f) dt = 0.0f;
        if (dt > 0.5f) dt = 0.5f;
        if (!placed) {
            placed = true;
            yaw = headYaw;
            pitch = s.followPitch ? headPitch : 0.0f;
            return false;
        }
        const float targetPitch = s.followPitch ? headPitch : 0.0f;
        const float dYaw = WrapAngle(headYaw - yaw);
        const float dPitch = targetPitch - pitch;
        const float off = std::sqrt(dYaw * dYaw + dPitch * dPitch);
        bool started = false;
        if (!gliding) {
            // A small look around does not count as looking elsewhere.
            away = off > 8.0f * kDeg ? away + dt : 0.0f;
            const bool hold = fight && s.fightTurn > 0.0f;
            const float threshold = hold && s.fightTurn > s.threshold ? s.fightTurn : s.threshold;
            if (off > threshold * kDeg || (!hold && s.reanchor > 0.0f && away >= s.reanchor)) {
                gliding = true;
                started = true;
                ++glides;
            }
        }
        if (gliding) {
            const float k = 1.0f - std::exp(-dt / s.smooth);
            yaw = WrapAngle(yaw + dYaw * k);
            pitch += dPitch * k;
            if (off < 1.0f * kDeg) {
                gliding = false;
                away = 0.0f;
            }
        }
        return started;
    }
};

struct Quad {
    float position[3];
    float orientation[4];  // x, y, z, w
    float width;
    float height;
};

// A quad `distance` ahead of the eyes (head = the point between them) at that yaw and pitch
// (radians), facing them.
inline Quad PlaceAt(float distance, float yaw, float pitch, const float head[3]) {
    Quad quad{};
    pitch = Clamp(pitch, -80.0f * kDeg, 80.0f * kDeg);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    // Ahead at that yaw and pitch: yaw turns -Z towards -X.
    const float ahead[3] = {-sy * cp, sp, -cy * cp};
    for (int i = 0; i < 3; ++i) quad.position[i] = head[i] + ahead[i] * distance;
    // Yaw about +Y, then pitch about the turned +X: q = qYaw * qPitch.
    const float hy = 0.5f * yaw, hp = 0.5f * pitch;
    const float yw = std::cos(hy), yy = std::sin(hy);
    const float pw = std::cos(hp), px = std::sin(hp);
    quad.orientation[0] = yw * px;
    quad.orientation[1] = yy * pw;
    quad.orientation[2] = -yy * px;
    quad.orientation[3] = yw * pw;
    return quad;
}

// The game image's height over its width as the eyes see it.
inline float ImageAspect(float imageTanH, float imageTanV) {
    const float aspect = imageTanH > 0.0f && imageTanV > 0.0f ? imageTanV / imageTanH : 0.9f;
    return Clamp(aspect, 0.3f, 3.0f);
}

// The quad in front of the eyes (head = the point between them), facing them. imageTanH
// and imageTanV are the half-width and half-height tangents of the game's image, which
// sets the quad's shape.
inline Quad Place(const Settings& s, const Anchor& a, const float head[3], float imageTanH,
                  float imageTanV) {
    Quad quad = PlaceAt(s.distance, a.yaw, a.pitch + s.tilt * kDeg, head);
    quad.width = 2.0f * s.distance * std::tan(0.5f * s.size * kDeg);
    quad.height = quad.width * ImageAspect(imageTanH, imageTanV);
    return quad;
}

// --- The parts (layout = 1) ------------------------------------------------------------------

// A part of the image (u0, v0 to u1, v1, from 0 to 1, v down), in the row below
// (Settings::bottom) or above (Settings::top). Where its middle is shown follows from where it
// is in the image (PartYaw, PartPitch), so that the parts of a row line up as in the image.
struct Part {
    const char* name;
    float u0, v0, u1, v1;
    bool below;
};

inline constexpr int kParts = 5;

// Ghost of Tsushima's HUD: health, resolve and the tools at the bottom left; the prompts,
// arrows and the selected tool's count at the bottom right; the objective and the notices
// at the top left; the pick-ups and the wind's prompts at the top right; the subtitles at
// the bottom in the middle. The parts below are lower than the ones above, where the eyes
// glance down without the head (a dashboard's place); none is in the middle of the view.
// The shader (shaders/hud.hlsl) has the same rectangles: change both together.
// Their order is also gamehud::Piece's first five (xr/GameHud.h, game_hud.txt picks which are
// shown; game_hud_selftest checks the names): change those together too.
//
// The bottom corners start at 0.66 of the image's height (they started at 0.70 until bout 202):
// the bow's and the arrow's names ("HALF BOW", "ARROW") are drawn on banners from 0.672 to
// 0.715 (bout 202, 2560 x 1440, 22 to 60 s), so the quads cut them at their top edge and half
// of each banner was in the eyes, half on the quad. What was already in the corners stays where
// it was: a part is placed by where it is in the image (PartPitch), not by its own middle.
// Since bout 257 the bottom right starts at 0.72: above it is the banner at the right
// (BannerPart, which now holds the bow's and the arrow's names too).
inline const Part* Parts() {
    static const Part parts[kParts] = {
        {"bottom left", 0.00f, 0.66f, 0.32f, 1.00f, true},
        {"bottom right", 0.68f, 0.72f, 1.00f, 1.00f, true},
        {"top left", 0.00f, 0.00f, 0.32f, 0.25f, false},
        {"top right", 0.68f, 0.00f, 1.00f, 0.25f, false},
        {"subtitles", 0.32f, 0.80f, 0.68f, 1.00f, true},
    };
    return parts;
}

// The game's prompt line under the middle of the image: "LOW HEALTH! PRESS (+) TO HEAL." and
// "PRESS (+) TO SPEND 3 RESOLVE TO REVIVE." (bout 202, 75 to 90 s: v 0.59 to 0.63, u 0.37 to
// 0.63). Out of a fight the eyes show it where the game draws it (xr/WorldUi.h); in a fight the
// eyes are clean (no glints), so it was nowhere, and Jin lay downed for 10 s with the way to
// get up shown only in the window. It is a quad of its own, in the row below (PartPitch puts
// it where it is in the image: about 21 degrees below the anchor, above the subtitles), shown
// only in a fight while Jin is low on health or downed (worldui::PromptLine), so the glints
// that cross the middle of the view in a fight stay out of it otherwise. Not one of Parts():
// the eyes never leave it out, and it is not a quad when it is not wanted.
inline const Part& PromptPart() {
    static const Part part = {"prompt line", 0.35f, 0.55f, 0.65f, 0.66f, true};
    return part;
}

// The banner at the right (bout 257, 2560 x 1440 at 290 s: "EXPLORING TSUSHIMA / MAP AND
// JOURNAL NOW AVAILABLE / PRESS (>) TO VIEW" from u 0.664 to 1.00, v 0.52 to 0.70): the game's
// notices and new-item cards slide in there, and the bow's names (v 0.672 to 0.715). It was half
// in the eyes, at the rim of the lens, and half on the bottom right's quad. Not one of Parts():
// it is placed by PlacePopup, at `banner_yaw` right of the anchor.
inline const Part& BannerPart() {
    static const Part part = {"banner", 0.65f, 0.36f, 1.00f, 0.72f, true};
    return part;
}

// The pop-ups at the top in the middle (bout 257 at 290 s: the area's name "KOMODA PREFECTURE",
// u 0.39 to 0.61, v 0.22 to 0.27, and its rule): drawn in the eyes as big as the game's image,
// across a third of the view. Between the top corners, above the wash's probes. Placed by
// PlacePopup, where it is in the image, shrunk towards the anchor.
inline const Part& PopupPart() {
    static const Part part = {"popups", 0.32f, 0.14f, 0.68f, 0.32f, false};
    return part;
}

// A card (bout 266): the level-up's figure and "YOUR LEGEND GROWS", the new-item card's diamond,
// arrows, rules and "Press (>) to view" (bout 258). Two rectangles, so the bottom corners keep
// their own pixels: the middle (CardPart) and, below it, the subtitles' column (CardFoot). The
// card's quad shows CardPart's bounding box (CardBox) while a card is held; every other quad
// whose rectangle meets it (the banner, the pop-ups, the prompt line, the bottom row) is left
// out then, so nothing of the card is shown twice. Placed by PlacePopup at `card_scale`.
inline const Part& CardPart() {
    static const Part part = {"card", 0.14f, 0.25f, 0.86f, 0.68f, false};
    return part;
}
inline const Part& CardFoot() {
    static const Part part = {"card foot", 0.32f, 0.64f, 0.68f, 0.97f, true};
    return part;
}
inline const Part& CardBox() {
    static const Part part = {"card box", 0.14f, 0.25f, 0.86f, 0.97f, false};
    return part;
}

// Whether two parts' rectangles share any area (touching edges do not).
inline bool Overlap(const Part& a, const Part& b) {
    return a.u0 < b.u1 && b.u0 < a.u1 && a.v0 < b.v1 && b.v0 < a.v1;
}

// The most quads the HUD gives: the parts, the prompt line, the banner, the pop-ups and a card.
inline constexpr int kMostQuads = kParts + 4;

// The owner, 2026-12-04 (bout 153): "The HUD looks like three quads wrapped into each other.
// That's fine, but ... cross a zone and the area name isn't aligned perfectly, so it looks
// wrong." The area's name is drawn across the bottom row (the bottom left, the subtitles and
// the bottom right), and the parts were placed by hand (17 degrees out, the subtitles 2 below
// the row), not as they are in the image (15.6 degrees and 1.3 below at the default size): the
// name broke at the parts' seams. Now each part's middle is where it is in the image, seen
// `size` degrees wide: the parts of the bottom row meet edge to edge (at spread 1), and
// anything drawn across them lines up.
//
// Degrees from the anchor's yaw to a part's middle (left positive), before the spread.
inline float PartYaw(const Settings& s, const Part& p) {
    return (0.5f - 0.5f * (p.u0 + p.u1)) * s.size;
}

// The row's middle in the image (v), where `bottom` and `top` put it: the bottom corners' as
// they were until bout 202 (0.70 to 1.00), the top corners'.
inline constexpr float kBottomRowV = 0.85f;
inline constexpr float kTopRowV = 0.125f;

// Degrees from the anchor's pitch to a part's middle: its row, and as far under the row's
// middle as it is in the image (the image `size` degrees wide, `aspect` its height over width).
inline float PartPitch(const Settings& s, const Part& p, float aspect = 0.5625f) {
    const float row = p.below ? s.bottom : s.top;
    const float middle = 0.5f * (p.v0 + p.v1) - (p.below ? kBottomRowV : kTopRowV);
    return row - middle * s.size * aspect;
}

// One part's quad: as big as it is in the band's quad (`size` degrees for the whole image),
// moved to its own place around the anchor, and facing the eyes. The band's tilt is not
// added: the rows say where the parts are.
inline Quad PlacePart(const Settings& s, const Anchor& a, const float head[3], float imageTanH,
                      float imageTanV, const Part& p) {
    const float yaw = a.yaw + PartYaw(s, p) * s.spread * kDeg;
    const float up = PartPitch(s, p, ImageAspect(imageTanH, imageTanV));
    const float pitch = a.pitch + (up < s.upMax ? up : s.upMax) * kDeg;
    Quad quad = PlaceAt(s.distance, yaw, pitch, head);
    const float du = p.u1 - p.u0, dv = p.v1 - p.v0;
    quad.width = 2.0f * s.distance * std::tan(0.5f * du * s.size * kDeg);
    quad.height = du > 0.0f ? quad.width * dv / du * ImageAspect(imageTanH, imageTanV) : 0.0f;
    return quad;
}

// How much of a pixel (u, v) a part keeps: 1 inside it, fading over `feather` (in u and v) at
// its rim, so that each part reads as a card with soft edges and not a cut-out of the world.
// The shader (shaders/hud.hlsl) does the same.
inline float PartAlpha(float u, float v, const Part& p, float feather) {
    const float inside = std::fmin(std::fmin(u - p.u0, p.u1 - u), std::fmin(v - p.v0, p.v1 - v));
    const float t = Clamp(inside / (feather > 1.0e-6f ? feather : 1.0e-6f), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline constexpr float kPartFeather = 0.012f;

// --- The pop-ups and the banner (bout 257) ---------------------------------------------------
//
// The game's image in the eyes is as wide as the eye's view (ImageDegrees). A pop-up at `scale`
// is shown as if the whole image were scale times that wide (PopupDegrees), never under `least`
// degrees (the text stays readable) nor over the image itself.
inline float ImageDegrees(float imageTanH) {
    return imageTanH > 0.0f ? 2.0f * std::atan(imageTanH) / kDeg : 100.0f;
}

inline float PopupDegrees(float scale, float imageTanH, float least) {
    const float image = ImageDegrees(imageTanH);
    const float shown = std::fmax(scale * image, least);
    return shown < image ? shown : image;
}

// Where a pop-up's middle is, in degrees from the anchor (yaw left positive, pitch up): where it
// is in the image, the image `degrees` wide, so it is nearer the middle as it shrinks; the yaw
// is `yawRight` degrees to the right instead when that is 0 or more.
inline void PopupAngles(const Part& p, float degrees, float aspect, float yawRight, float* yaw,
                        float* pitch) {
    *yaw = yawRight >= 0.0f ? -yawRight : (0.5f - 0.5f * (p.u0 + p.u1)) * degrees;
    *pitch = (0.5f - 0.5f * (p.v0 + p.v1)) * degrees * aspect;
}

// A pop-up's quad: at the HUD's distance, facing the eyes, the image `degrees` wide.
inline Quad PlacePopup(const Settings& s, const Anchor& a, const float head[3], float imageTanH,
                       float imageTanV, const Part& p, float degrees, float yawRight) {
    const float aspect = ImageAspect(imageTanH, imageTanV);
    float yaw = 0.0f, pitch = 0.0f;
    PopupAngles(p, degrees, aspect, yawRight, &yaw, &pitch);
    if (pitch > s.upMax) pitch = s.upMax;
    Quad quad = PlaceAt(s.distance, a.yaw + yaw * kDeg, a.pitch + pitch * kDeg, head);
    const float du = p.u1 - p.u0, dv = p.v1 - p.v0;
    quad.width = 2.0f * s.distance * std::tan(0.5f * du * degrees * kDeg);
    quad.height = du > 0.0f ? quad.width * dv / du * aspect : 0.0f;
    return quad;
}

// --- A part's rectangle in the HUD's image (the quads' subImage.imageRect) -------------------
//
// The VR UI swarm (the owner, 2026-12-15: "shows up split in half and flipped" with `hud_texture
// sharp`): the HUD's image is drawn with the game's image mapped onto it whole (shaders/hud.hlsl:
// one full-screen triangle, u to x and v to y, row 0 at the top in both, no flip), so a part's
// rectangle is the same fraction of either image: 2688 x 2880 (native stereo's eye-size UI
// target, sharp) or 1600 x 1714 (old). Both are the eye's shape, so a part's pixel rectangle keeps
// its shape too. A rectangle is never empty and never past the image's edge.
struct PixelRect {
    int32_t x = 0, y = 0, w = 1, h = 1;
};

inline PixelRect SourceRect(float u0, float v0, float u1, float v1, uint32_t width, uint32_t height) {
    PixelRect r;
    const auto px = [](float f, uint32_t size) {
        const float c = Clamp(f, 0.0f, 1.0f);
        return static_cast<int32_t>(c * static_cast<float>(size) + 0.5f);
    };
    const int32_t x0 = px(u0, width), y0 = px(v0, height);
    const int32_t x1 = px(u1, width), y1 = px(v1, height);
    r.x = x0;
    r.y = y0;
    r.w = x1 > x0 ? x1 - x0 : 1;
    r.h = y1 > y0 ? y1 - y0 : 1;
    if (width && r.x + r.w > static_cast<int32_t>(width)) r.x = static_cast<int32_t>(width) - r.w;
    if (height && r.y + r.h > static_cast<int32_t>(height)) r.y = static_cast<int32_t>(height) - r.h;
    if (r.x < 0) r.x = 0;
    if (r.y < 0) r.y = 0;
    return r;
}
inline PixelRect SourceRect(const Part& p, uint32_t width, uint32_t height) {
    return SourceRect(p.u0, p.v0, p.u1, p.v1, width, height);
}

// --- The UI's map: where the game's UI is in its image (the VR UI swarm, 2026-12-15) ---------
//
// The parts' rectangles were measured on 16:9 images (bouts 202 and 257, 2560 x 1440). Native
// stereo's UI target is the eye's shape (2688 x 2880, 0.93:1: docs/VR-UI-WINDOW.md 1.2), and how
// the game lays its HUD out on it (corners kept at the edges, or a 16:9 box in the middle) was
// never measured. A rectangle that cuts an element shows half of it on a quad and half in the eyes
// (or nowhere): "split in half". So once a second the probe (xr/HudLayer.cpp, shaders/hud.hlsl
// mask.w 4) draws a kMapCols x kMapRows map, each cell the mean UI change at kMapSub x kMapSub
// points in it (the shader's ChangedAny, the wash taken out), and UiMap counts how often each cell
// had UI. Every kMapLogS s the log has the map as text (MapText) and each part whose edge has UI
// on both sides (MapCut): the evidence to set the rectangles for the eye's shape.
inline constexpr int kMapCols = 32;
inline constexpr int kMapRows = 36;
inline constexpr int kMapSub = 4;          // points a side in a cell (the shader's 16 samples)
inline constexpr float kMapLit = 0.05f;    // a cell's mean change past this: UI in it
inline constexpr float kMapLogS = 30.0f;   // s between the map's log lines
inline constexpr float kMapEverS = 1.0f;   // s between readings
inline constexpr float kMapCutLeast = 0.2f;  // share of readings both sides lit: a cut

struct UiMap {
    float lit[kMapRows][kMapCols] = {};  // readings each cell had UI
    int readings = 0;

    // One reading: rows of kMapCols floats, `stride` floats from one row to the next.
    void Add(const float* cells, int stride) {
        if (!cells || stride < kMapCols) return;
        for (int r = 0; r < kMapRows; ++r) {
            for (int c = 0; c < kMapCols; ++c) {
                const float v = cells[r * stride + c];
                if (v == v && v > kMapLit) lit[r][c] += 1.0f;
            }
        }
        ++readings;
    }
    float Share(int r, int c) const {
        if (readings <= 0 || r < 0 || c < 0 || r >= kMapRows || c >= kMapCols) return 0.0f;
        return lit[r][c] / static_cast<float>(readings);
    }
    void Reset() { *this = UiMap{}; }
};

// The cell (column, row) that holds (u, v).
inline int MapCol(float u) {
    const int c = static_cast<int>(std::floor(Clamp(u, 0.0f, 0.99999f) * kMapCols));
    return c < 0 ? 0 : (c >= kMapCols ? kMapCols - 1 : c);
}
inline int MapRow(float v) {
    const int r = static_cast<int>(std::floor(Clamp(v, 0.0f, 0.99999f) * kMapRows));
    return r < 0 ? 0 : (r >= kMapRows ? kMapRows - 1 : r);
}

// The map as text, two cells a character each way (16 x 18), rows split by '|': ' ' no UI,
// '.' under a quarter of the time, ':' under 0.6, '#' more. `out` needs 16 * 18 + 18 bytes.
inline void MapText(const UiMap& m, char* out, size_t size) {
    if (!out || size == 0) return;
    size_t n = 0;
    for (int r = 0; r < kMapRows; r += 2) {
        for (int c = 0; c < kMapCols; c += 2) {
            float s = std::fmax(std::fmax(m.Share(r, c), m.Share(r, c + 1)),
                                std::fmax(m.Share(r + 1, c), m.Share(r + 1, c + 1)));
            const char ch = s <= 0.0f ? ' ' : (s < 0.25f ? '.' : (s < 0.6f ? ':' : '#'));
            if (n + 1 < size) out[n++] = ch;
        }
        if (r + 2 < kMapRows && n + 1 < size) out[n++] = '|';
    }
    out[n] = '\0';
}

// A part's edges with UI on both sides: for each edge inside the image, the share of the edge's
// cells where the cell just inside and the one just outside both had UI at least `least` of the
// time. The worst edge: its name ("top", "bottom", "left", "right"; "" for none) and share.
struct Cut {
    const char* edge = "";
    float share = 0.0f;
};
inline Cut MapCut(const UiMap& m, const Part& p, float least = kMapCutLeast) {
    Cut worst;
    const float du = 1.0f / kMapCols, dv = 1.0f / kMapRows;
    const auto edge = [&](const char* name, bool vertical, float at, float from, float to, float inward) {
        if (at <= 0.001f || at >= 0.999f) return;  // the image's own edge cuts nothing
        int count = 0, both = 0;
        const float step = vertical ? dv : du;
        for (float x = from + 0.5f * step; x < to; x += step) {
            float ui = 0.0f, uo = 0.0f, vi = 0.0f, vo = 0.0f;
            if (vertical) {
                ui = at + inward * 0.5f * du; uo = at - inward * 0.5f * du; vi = vo = x;
            } else {
                vi = at + inward * 0.5f * dv; vo = at - inward * 0.5f * dv; ui = uo = x;
            }
            const bool in = m.Share(MapRow(vi), MapCol(ui)) >= least;
            const bool out = m.Share(MapRow(vo), MapCol(uo)) >= least;
            ++count;
            if (in && out) ++both;
        }
        const float share = count ? static_cast<float>(both) / static_cast<float>(count) : 0.0f;
        if (share > worst.share) {
            worst.edge = name;
            worst.share = share;
        }
    };
    edge("top", false, p.v0, p.u0, p.u1, 1.0f);
    edge("bottom", false, p.v1, p.u0, p.u1, -1.0f);
    edge("left", true, p.u0, p.v0, p.v1, 1.0f);
    edge("right", true, p.u1, p.v0, p.v1, -1.0f);
    return worst;
}

// The rows (v) with UI in a column band u0..u1 at least `least` of the time: the first and the
// last (both -1 with none), for the log ("the left band's UI from v 0.82 to 0.98").
inline void MapRowsWithUi(const UiMap& m, float u0, float u1, float least, float* v0, float* v1) {
    *v0 = -1.0f;
    *v1 = -1.0f;
    for (int r = 0; r < kMapRows; ++r) {
        bool any = false;
        for (int c = MapCol(u0); c <= MapCol(u1 - 0.0001f); ++c) any = any || m.Share(r, c) >= least;
        if (!any) continue;
        if (*v0 < 0.0f) *v0 = static_cast<float>(r) / kMapRows;
        *v1 = static_cast<float>(r + 1) / kMapRows;
    }
}

// --- The single flat quad's research (docs/VR-UI-SINGLE-QUAD.md, 2026-12-16) ------------------
//
// The UI's extent: the box around every cell with UI at least `least` of the time, and the
// tallest run of rows with no UI inside it (the hollow middle a cropped source can leave out).
// All -1 with no UI; the gap's both -1 with none.
struct MapExtent {
    float u0 = -1.0f, u1 = -1.0f, v0 = -1.0f, v1 = -1.0f;
    float gap0 = -1.0f, gap1 = -1.0f;
};
inline MapExtent MapBox(const UiMap& m, float least) {
    MapExtent e;
    int r0 = -1, r1 = -1, c0 = kMapCols, c1 = -1;
    bool rowLit[kMapRows] = {};
    for (int r = 0; r < kMapRows; ++r) {
        for (int c = 0; c < kMapCols; ++c) {
            if (m.Share(r, c) < least || m.Share(r, c) <= 0.0f) continue;
            rowLit[r] = true;
            if (r0 < 0) r0 = r;
            r1 = r;
            if (c < c0) c0 = c;
            if (c > c1) c1 = c;
        }
    }
    if (r0 < 0) return e;
    e.u0 = static_cast<float>(c0) / kMapCols;
    e.u1 = static_cast<float>(c1 + 1) / kMapCols;
    e.v0 = static_cast<float>(r0) / kMapRows;
    e.v1 = static_cast<float>(r1 + 1) / kMapRows;
    int best = 0, bestStart = -1, run = 0;
    for (int r = r0; r <= r1; ++r) {
        run = rowLit[r] ? 0 : run + 1;
        if (run > best) {
            best = run;
            bestStart = r - run + 1;
        }
    }
    if (best > 0) {
        e.gap0 = static_cast<float>(bestStart) / kMapRows;
        e.gap1 = static_cast<float>(bestStart + best) / kMapRows;
    }
    return e;
}

// The map at full resolution, one character a cell (kMapCols x kMapRows), rows split by '|', the
// same characters as MapText. `out` needs kMapCols * kMapRows + kMapRows bytes.
inline void MapTextFull(const UiMap& m, char* out, size_t size) {
    if (!out || size == 0) return;
    size_t n = 0;
    for (int r = 0; r < kMapRows; ++r) {
        for (int c = 0; c < kMapCols; ++c) {
            const float s = m.Share(r, c);
            const char ch = s <= 0.0f ? ' ' : (s < 0.25f ? '.' : (s < 0.6f ? ':' : '#'));
            if (n + 1 < size) out[n++] = ch;
        }
        if (r + 1 < kMapRows && n + 1 < size) out[n++] = '|';
    }
    out[n] = '\0';
}

// A flat quad centred on the gaze, `widthDeg` wide as seen from the eyes, `aspect` its height
// over its width: degrees from the middle of the view to its corner.
inline float FlatCornerDeg(float widthDeg, float aspect) {
    const float t = std::tan(0.5f * Clamp(widthDeg, 0.0f, 179.0f) * kDeg);
    return std::atan(t * std::sqrt(1.0f + aspect * aspect)) / kDeg;
}

// The widest such quad (degrees) whose corners stay within `cornerDeg` of the middle.
inline float FlatWidthForCorner(float cornerDeg, float aspect) {
    const float t = std::tan(Clamp(cornerDeg, 0.0f, 89.0f) * kDeg) / std::sqrt(1.0f + aspect * aspect);
    return 2.0f * std::atan(t) / kDeg;
}

// Degrees a feature `share` of the image's width spans at the quad's middle (a flat quad
// `widthDeg` wide): the largest it looks anywhere on the quad; at its edge it looks smaller.
inline float FlatFeatureDeg(float share, float widthDeg) {
    const float t = std::tan(0.5f * Clamp(widthDeg, 0.0f, 179.0f) * kDeg);
    return std::atan(share * 2.0f * t) / kDeg;
}

// The width (degrees) at which a feature `share` of the image's width spans `deg` at the middle.
inline float FlatWidthForFeature(float share, float deg) {
    if (!(share > 0.0f)) return 0.0f;
    return 2.0f * std::atan(std::tan(deg * kDeg) / (2.0f * share)) / kDeg;
}

// --- Whole or not at all (bout 258) ----------------------------------------------------------
//
// The owner (bout 258, 2026-12-09): "If you look at the UI through the XR view, the glitch is
// still there. A little better, but now it's cut two ways." The new-item card ("ARCHERY MASTER'S
// ATTIRE", 2560 x 1440 at 17:47:47: its diamond u 0.42-0.58 v 0.24-0.53, the arrows' lines
// u 0.16-0.84 at v 0.385, its rules u 0.295-0.705 at v 0.62 and 0.81, "Press (>) to view" at
// v 0.91) fills the middle of the image. The pop-ups' region took the diamond's top (cut along
// v 0.32, shrunk), the banner's the right-hand arrow (cut along u 0.65, 18 degrees to the right),
// the subtitles' and the bottom corners' its lower rule and "Press (>) to view"; the rest stayed
// in the eyes. No rectangle holds both the card and the banner or the area's name, so the
// regions now look at their edges each frame (the shader's vertex shader, shaders/hud.hlsl):
// where the UI crosses an edge (brighter just inside and just outside it, at the same place),
// that region is not a quad this frame: its quad shows nothing and the eyes keep it, so each
// element is whole, in one place. A card (kCardCrossings or more of the pop-ups' edge samples
// crossed: the diamond is a tenth of the image wide where it crosses, 13 samples; a prompt in
// the world a few; or both the pop-ups' and the banner's edges crossed, as the card's diamond
// and arrow do) keeps the banner, the subtitles and the bottom corners in the eyes too, so the
// card's arrows, rules and "Press (>) to view" stay with it.
enum WholeBit { kWholeBanner = 1, kWholePopup = 2, kWholeLower = 4 };
inline constexpr int kWholeAll = 7;

struct Seam {
    const char* name;
    bool vertical;  // an edge at u = at (v from..to), or at v = at (u from..to)
    float at, from, to;
    int samples;    // 16, 32 or 48 (the shader's Edge16 calls)
    bool banner;    // the banner's (shader seam.x), else the pop-ups' (seam.y)
};

inline constexpr int kSeams = 4;
inline constexpr float kSeamGap = 0.004f;  // just inside and just outside the edge
inline constexpr float kCardCrossings = 8.0f;

inline const Seam* Seams() {
    static const Seam seams[kSeams] = {
        {"BANNER_L", true, 0.65f, 0.36f, 0.72f, 32, true},
        {"POPUP_B", false, 0.32f, 0.32f, 0.68f, 48, false},
        {"POPUP_L", true, 0.32f, 0.14f, 0.32f, 16, false},
        {"POPUP_R", true, 0.68f, 0.14f, 0.32f, 16, false},
    };
    return seams;
}

// A seam's crossings: the sum over its samples of min(inside, outside), for an image whose UI
// brightened it by changed(u, v) (0 to 1, the shader's Changed); the banner's and the pop-ups'.
template <class Changed>
inline void SeamSums(const Changed& changed, float* bannerSum, float* popupSum) {
    float banner = 0.0f, popup = 0.0f;
    const Seam* seams = Seams();
    for (int s = 0; s < kSeams; ++s) {
        const Seam& seam = seams[s];
        const float step = (seam.to - seam.from) / static_cast<float>(seam.samples);
        for (int i = 0; i < seam.samples; ++i) {
            const float along = seam.from + (static_cast<float>(i) + 0.5f) * step;
            const float in = seam.vertical ? changed(seam.at - kSeamGap, along)
                                           : changed(along, seam.at - kSeamGap);
            const float out = seam.vertical ? changed(seam.at + kSeamGap, along)
                                            : changed(along, seam.at + kSeamGap);
            (seam.banner ? banner : popup) += std::fmin(in, out);
        }
    }
    *bannerSum = banner;
    *popupSum = popup;
}

// What the sums say for one frame (CrossBit): the banner's edge crossed, the pop-ups', a card
// (kCardCrossings or more of the pop-ups' samples, or both regions crossed).
enum CrossBit { kCrossBanner = 1, kCrossPopup = 2, kCrossCard = 4 };
inline int Crossings(float banner, float popup) {
    int bits = 0;
    if (banner >= 0.5f) bits |= kCrossBanner;
    if (popup >= 0.5f) bits |= kCrossPopup;
    if (popup >= kCardCrossings || (popup >= 0.5f && banner >= 0.5f)) bits |= kCrossCard;
    return bits;
}

// The regions for crossings (WholeBit): a crossed region stays in the eyes; a card keeps the
// banner, the subtitles and the bottom corners in the eyes too.
inline int WholeOf(int crossings) {
    const bool card = (crossings & kCrossCard) != 0;
    int whole = 0;
    if (!(crossings & kCrossBanner) && !card) whole |= kWholeBanner;
    if (!(crossings & kCrossPopup)) whole |= kWholePopup;
    if (!card) whole |= kWholeLower;
    return whole;
}

// Which regions stay on their quads (WholeBit) for an image whose UI brightened it by
// changed(u, v), this frame alone.
template <class Changed>
inline int Whole(const Changed& changed) {
    float banner = 0.0f, popup = 0.0f;
    SeamSums(changed, &banner, &popup);
    return WholeOf(Crossings(banner, popup));
}

// --- Held, not frame by frame (bout 266) -----------------------------------------------------
//
// The owner (bout 266, 2026-12-09): "When the UI levels up, it flickers back and forth really
// fast and looks bad." A card fades and scales in and out: its edges cross a seam one frame and
// not the next, so Whole() moved it between the eyes (full size) and the small quads every
// frame. The shader cannot keep anything from one frame to the next, so the sums are read back
// (xr/HudLayer.cpp: a 1 x 1 pass, a few frames late) and held here: a crossing moves its region
// after `frames` frames in a row, and it stays moved until `hold` s after it was last seen. The
// shader takes the held bits (extra.w) together with its own of the frame, so a region still
// leaves at once; it only comes back late.
struct CrossHold {
    int held = 0;          // CrossBit
    int run[3] = {0, 0, 0};
    float since[3] = {0.0f, 0.0f, 0.0f};

    int Update(int crossings, float dt, float hold, int frames) {
        if (!(dt >= 0.0f) || dt > 1.0f) dt = 0.0f;  // a stall or a bad clock: no time passed
        for (int i = 0; i < 3; ++i) {
            const int bit = 1 << i;
            if (crossings & bit) {
                ++run[i];
                since[i] = 0.0f;
                if (run[i] >= frames) held |= bit;
            } else {
                run[i] = 0;
                since[i] += dt;
                if (since[i] >= hold) held &= ~bit;
            }
        }
        return held;
    }
};

// How much of a pixel of the image (u, v from 0 to 1) the quad keeps, before the key: 1 in
// the band along each side, fading to 0 towards the middle. The shader does the same.
inline float BandAlpha(float u, float v, float band) {
    const float edge = std::fmin(std::fmin(u, 1.0f - u), std::fmin(v, 1.0f - v));
    const float feather = band * 0.25f;
    const float t = Clamp((edge - (band - feather)) / feather, 0.0f, 1.0f);
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

// --- A notice that never goes (the UI audit, 2026-12-10) -------------------------------------
//
// bouts 270 to 281 (2026-12-10): the game's "NEW GHOST WEAPON AVAILABLE / OPEN THE MENU TO UNLOCK
// / PRESS (>) TO VIEW" card sat at u 0.665 to 1.00, v 0.52 to 0.70 (in the banner's region,
// BannerPart) for whole sessions: the game keeps it up until its own menu is opened, and the
// menu button opens the mod's VR menu instead (docs/UI-AUDIT.md, hypothesis). The item banner
// (game/ItemBanner.h) only hides a card that comes with a time stop or a reward screen.
//
// So the probe (xr/HudLayer.cpp, mask.w 3) also measures the banner's region: kNoticeGrid x
// kNoticeGrid points of the UI's own change (the shader's Changed), their sum (`cover`) and a
// signature (the sum of each point's change times a fixed weight of its place, NoticeWeight,
// over the sum). A notice that stays is the same picture: the same cover and signature, frame
// after frame. A prompt in the world (an objective's marker, the interact prompt) moves with
// the head, so its signature moves; a sliding or fading card changes its cover. The same
// picture for `notice_max` s is taken out (the quads' and the eyes' banner region) until it
// goes for kNoticeGoneS or changes; a new picture starts its time again.
inline constexpr int kNoticeGrid = 8;              // points a side over BannerPart
inline constexpr float kNoticeLeast = 3.0f;        // cover under this: nothing there
inline constexpr float kNoticeCoverShare = 0.25f;  // cover this far off the reference: changed
inline constexpr float kNoticeSignature = 0.03f;   // signature this far off: changed (moved)
inline constexpr float kNoticeGoneS = 0.5f;        // s with nothing there: gone
// s a reading must differ from the reference before it is a new picture. 2026-12-10 20:39:46
// (tsushimavr.log): the card was taken out after 8 s and came back 0.25 s later ("went or
// changed", cover 29.8 then 28.0) and never went out again in the 80 s left: one odd frame (a
// red hit flash was on the screen) started its time again. The 30 s lines showed the same:
// "the same picture for 2.7 s", "3.2 s", while the card sat there the whole time.
inline constexpr float kNoticeChangeS = 0.5f;
// s to follow a slow drift of the same picture (the reference eases towards each reading).
inline constexpr float kNoticeFollowS = 1.0f;
// The stuck "NEW GHOST WEAPON AVAILABLE" card as the GPU probe measures it (tsushimavr.log
// 2026-12-10 20:39: cover 28.5, 31.3, 29.8 of 64; signature 0.403, 0.411, 0.417). The probe's
// weights are the GPU's sin, so the numbers come from the log, not from NoticeWeight on the CPU.
// A picture like it is taken out after kNoticeCardS, not notice_max, so the card leaves the
// headset within about 3 s of play. A notice of the same size and place (the game's other
// cards in the banner, e.g. "MAP AND JOURNAL NOW AVAILABLE") looks the same to the probe and
// is cut after kNoticeCardS too; unknown pictures keep notice_max.
inline constexpr float kNoticeCardCover0 = 24.0f;
inline constexpr float kNoticeCardCover1 = 36.0f;
inline constexpr float kNoticeCardSignature = 0.41f;
inline constexpr float kNoticeCardSignatureOff = 0.025f;
inline constexpr float kNoticeCardS = 2.0f;
// What is taken out of the quads and the eyes for such a card: only the card's rows (the game's
// banner cards sit at v 0.52 to 0.70, bouts 257 and 275), so the rest of the region (a prompt or
// a marker in the world, in the eyes) stays; an unknown picture takes out all of BannerPart.
// The shader (shaders/hud.hlsl, bit 32) has the same rectangle.
inline const Part& NoticeCardPart() {
    static const Part part = {"notice card", 0.65f, 0.50f, 1.00f, 0.72f, true};
    return part;
}

// Whether a reading (cover, signature) is the stuck card's.
inline bool NoticeIsCard(float cover, float signature) {
    return cover >= kNoticeCardCover0 && cover <= kNoticeCardCover1 &&
           std::fabs(signature - kNoticeCardSignature) <= kNoticeCardSignatureOff;
}

// A point's weight in the signature, from its place (u, v): a fixed pseudo-random number in
// [0, 1), the shader's NoticeWeight (the same expression).
inline float NoticeWeight(float u, float v) {
    const float x = std::sin(u * 12.9898f + v * 78.233f) * 43758.5453f;
    return x - std::floor(x);
}

// The grid's point (i, j) in the banner's region (0 to kNoticeGrid - 1 each).
inline void NoticePoint(int i, int j, float* u, float* v) {
    const Part& b = BannerPart();
    *u = b.u0 + (b.u1 - b.u0) * (static_cast<float>(i) + 0.5f) / static_cast<float>(kNoticeGrid);
    *v = b.v0 + (b.v1 - b.v0) * (static_cast<float>(j) + 0.5f) / static_cast<float>(kNoticeGrid);
}

// The probe's two numbers for an image whose UI brightened it by changed(u, v) (0 to 1): the
// cover and the weighted sum (the signature is weighted / cover).
template <class Changed>
inline void NoticeSums(const Changed& changed, float* cover, float* weighted) {
    float c = 0.0f, w = 0.0f;
    for (int j = 0; j < kNoticeGrid; ++j) {
        for (int i = 0; i < kNoticeGrid; ++i) {
            float u = 0.0f, v = 0.0f;
            NoticePoint(i, j, &u, &v);
            const float a = changed(u, v);
            c += a;
            w += a * NoticeWeight(u, v);
        }
    }
    *cover = c;
    *weighted = w;
}

struct NoticeHold {
    bool there = false;      // a picture in the region now (gaps under kNoticeGoneS included)
    bool off = false;        // taken out
    bool card = false;       // the reference is the stuck card's (NoticeIsCard): its rows only
    float cover = 0.0f;      // the reference picture's (easing towards the readings)
    float signature = 0.0f;
    float age = 0.0f;        // s the same picture has stayed
    float gone = 0.0f;       // s with nothing there
    float differ = 0.0f;     // s the readings have differed from the reference
    int taken = 0;           // times a notice was taken out, for the log

    // One probe reading (cover and weighted sum, NoticeSums), dt s after the last; `most` is
    // notice_max (0: never take one out). Returns whether the region is taken out now.
    bool Update(float sumCover, float sumWeighted, float dt, float most) {
        if (!(dt >= 0.0f) || dt > 1.0f) dt = 0.0f;  // a stall or a bad clock: no time passed
        if (!(sumCover == sumCover)) sumCover = 0.0f;
        if (!(sumWeighted == sumWeighted)) sumWeighted = 0.0f;
        if (!(most > 0.0f)) {
            Reset();
            return false;
        }
        if (sumCover < kNoticeLeast) {
            gone += dt;
            if (gone >= kNoticeGoneS) Reset();
            return off;
        }
        gone = 0.0f;
        const float signatureNow = sumWeighted / sumCover;
        if (!there) {
            Start(sumCover, signatureNow);
            return false;
        }
        const bool same = std::fabs(sumCover - cover) <= kNoticeCoverShare * cover &&
                          std::fabs(signatureNow - signature) <= kNoticeSignature;
        if (!same) {
            // An odd frame (a hit's flash, a prompt passing) keeps the picture and its time;
            // only a difference that lasts kNoticeChangeS is a new picture.
            differ += dt;
            if (differ >= kNoticeChangeS) Start(sumCover, signatureNow);
            return off;
        }
        differ = 0.0f;
        const float k = Clamp(dt / kNoticeFollowS, 0.0f, 1.0f);
        cover += (sumCover - cover) * k;
        signature += (signatureNow - signature) * k;
        card = NoticeIsCard(cover, signature);
        age += dt;
        const float hold = card && kNoticeCardS < most ? kNoticeCardS : most;
        if (!off && age >= hold) {
            off = true;
            ++taken;
        }
        return off;
    }

    // A new picture (or the first): its own time, and back on the headset.
    void Start(float sumCover, float signatureNow) {
        there = true;
        off = false;
        cover = sumCover;
        signature = signatureNow;
        card = NoticeIsCard(cover, signature);
        age = 0.0f;
        differ = 0.0f;
    }

    // Nothing there (the count of notices taken out is kept).
    void Reset() {
        there = false;
        off = false;
        card = false;
        cover = 0.0f;
        signature = 0.0f;
        age = 0.0f;
        gone = 0.0f;
        differ = 0.0f;
    }
};

// --- Only the HUD's own pixels (render/HudSplit.h) -------------------------------------------
//
// The owner (bout 126): the HUD's quads showed the scene behind the HUD. With a copy of the
// game's image from just before its UI pass (`pre`) and the image after it (`post`, what it
// presents), the UI is what changed. The game blends its UI over the scene:
//     post = a * ui + (1 - a) * pre
// a is taken from how much the pixel changed (smoothly from `mask` to 4 times it, so the
// antialiased rims of text stay soft), and the colour given to the runtime, premultiplied, is
//     post - (1 - a) * pre  (= a * ui when a is right)
// so a pixel the UI did not touch is 0 (clear), and an opaque HUD pixel is its own colour. The
// shader (shaders/hud.hlsl) does the same.
//
// What the UI only darkens is dropped (bout 131, subtitles on): the cinematic letterbox bars
// and the subtitles' dark boxes are drawn in the UI pass, and through the mask they came out
// as opaque black rectangles around the text. Whether a change is such a darkening is told by
// the least alpha that explains it (DarkOwn): a black veil at 60 % needs alpha 0.6 and its own
// colour is black, while white text needs alpha 1 and is white. A UI whose own colour is that
// dark is dropped smoothly from kDarkUi to kDarkUiFull (in the brightest channel), so the text
// and the light HUD stay and only black or near-black shapes go.
inline constexpr float kDarkUi = 0.05f;
inline constexpr float kDarkUiFull = 0.15f;

inline float Smooth(float edge0, float edge1, float x) {
    const float t = Clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Writes the premultiplied colour and returns the alpha.
// The UI's own colour (its brightest channel) under the least alpha that explains post from
// pre: each channel that darkened needs at least (pre - post) / pre (blended towards black),
// each that brightened (post - pre) / (1 - pre) (towards white).
inline float DarkOwn(const float post[3], const float pre[3]) {
    float a = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float up = (post[i] - pre[i]) / std::fmax(1.0f - pre[i], 0.0001f);
        const float down = (pre[i] - post[i]) / std::fmax(pre[i], 0.0001f);
        a = std::fmax(a, std::fmax(up, down));
    }
    a = Clamp(a, 0.0f, 1.0f);
    float own = 0.0f;
    for (int i = 0; i < 3; ++i) {
        own = std::fmax(own, (post[i] - (1.0f - a) * pre[i]) / std::fmax(a, 0.0001f));
    }
    return own;
}

inline float MaskPixel(const float post[3], const float pre[3], float mask, float out[3]) {
    float changed = 0.0f;
    for (int i = 0; i < 3; ++i) changed = std::fmax(changed, std::fabs(post[i] - pre[i]));
    const float a = Smooth(mask, 4.0f * mask, changed);
    // At most a: a premultiplied colour brighter than its alpha would add light to the world.
    for (int i = 0; i < 3; ++i) out[i] = Clamp(post[i] - (1.0f - a) * pre[i], 0.0f, a);
    // Black UI (letterbox bars, subtitle boxes) is not HUD: dropped.
    const float keep = Smooth(kDarkUi, kDarkUiFull, DarkOwn(post, pre));
    for (int i = 0; i < 3; ++i) out[i] *= keep;
    return a * keep;
}

// --- A wash over the image in the UI pass (the area banner, 2026-12-04; Jin hit, bout 202) ---
//
// The owner, 2026-12-04: "When we cross areas, there's a HUD layer that makes this opaque." And
// the README's jank since: "The HUD can glitch when Jin is hit." Bout 202 (2026-12-06) shows the
// hit: each time Jin is hurt the game washes the whole image red for about half a second
// (video 71.98, 73.70, 75.23 and 79.12 s, each the moment the log has his health drop: 200 to
// 120, 40, 1 and 0), strongest at the top and the sides, fading from the middle first, with
// dark blood drops at the edges. A layer like that, drawn in the UI pass, changes the pixels
// of the pair under the HUD's quads, and the mask took it for HUD: red cards.
//
// The first model (2026-12-04) took a layer for one gain and offset per channel over the whole
// image, told by 16 points around the middle. It failed the hit two ways: the red is stronger
// at the edges than in the middle, so the fit left red on the quads (or emptied them: "not a
// line"), and in the last part of the fade the middle is clear while the edges are still red,
// so no layer was seen at all and the quads showed red.
//
// The model now is what the UI pass can draw. It blends with SRC_ALPHA / INV_SRC_ALPHA (the
// trace of 2026-12-04: `blend 1 5 6 1`), so a layer of one colour c drawn over the scene at a
// strength a that changes over the image (a vignette, a flash, a fade, a veil) is
//     post = pre + a(u, v) * (c - pre)
// The probes (WashProbes) are where the HUD is not: 16 around the middle (none at its very
// middle, where the bow's reticle is), and rows along the top, the bottom and the sides, at
// the image's very edge (the HUD keeps a margin there). In any group where most changed
// (kLayerCover to kLayerCoverFull of them), a wash is up. Each changed probe's change points
// from its pre towards c, so c is where those lines meet (least squares, FitWash); each
// probe's strength is how far along its line it went; the strength between the probes is
// theirs, weighted by nearness (WashStrength), and each pixel's own within kWashTolerance of
// that (PixelStrength). The mask then compares each pixel with the scene
// under that wash (WashPre), so the wash itself is clear while the HUD drawn over it (white
// text, the health bar) stays. A layer that is no wash (a blur, a picture: the probes' distance
// from their lines over 3 times the mask) leaves the quads empty while it is up (WashKeep):
// nothing, never an opaque sheet. The shader (shaders/hud.hlsl) does the same, the probes in
// its vertex shader (they are the same for every pixel).
inline constexpr int kLayerSide = 4;
inline constexpr float kLayerU[kLayerSide] = {0.38f, 0.46f, 0.54f, 0.62f};
inline constexpr float kLayerV[kLayerSide] = {0.36f, 0.45f, 0.55f, 0.64f};
inline constexpr float kLayerCover = 0.5f;
inline constexpr float kLayerCoverFull = 0.75f;
// The rows along the edges: 7 at the top and the bottom, 3 on each side, at the image's edge.
inline constexpr int kEdgeRow = 7;
inline constexpr float kEdgeRowU[kEdgeRow] = {0.05f, 0.20f, 0.35f, 0.50f, 0.65f, 0.80f, 0.95f};
inline constexpr int kEdgeSide = 3;
inline constexpr float kEdgeSideV[kEdgeSide] = {0.30f, 0.45f, 0.60f};
inline constexpr float kEdgeNear = 0.015f;  // the edge probes' distance from the image's edge
inline constexpr int kWashGroups = 5;       // the middle, the top, the bottom, left, right
inline constexpr int kWashProbes = kLayerSide * kLayerSide + 2 * kEdgeRow + 2 * kEdgeSide;
// The probes' strengths are blended by 1 / (d^2 + kWashNear)^2, d in the image's width (v times
// kWashAspect, a 16:9 image), so the nearest ones count most and nothing divides by zero.
inline constexpr float kWashAspect = 0.5625f;
inline constexpr float kWashNear = 0.0025f;
// Where the lines barely meet (an even scene: all of them one line), c leans this much on the
// mean colour the probes went to.
inline constexpr float kWashRidge = 0.01f;

struct WashProbe {
    float u, v;
    int group;  // 0 the middle, 1 the top, 2 the bottom, 3 left, 4 right
};

// The middle's kLayerU x kLayerV row by row, then the top, the bottom, left and right.
inline const WashProbe* WashProbes() {
    static const WashProbe* const probes = [] {
        static WashProbe p[kWashProbes];
        int n = 0;
        for (int j = 0; j < kLayerSide; ++j)
            for (int i = 0; i < kLayerSide; ++i) p[n++] = {kLayerU[i], kLayerV[j], 0};
        for (int i = 0; i < kEdgeRow; ++i) p[n++] = {kEdgeRowU[i], kEdgeNear, 1};
        for (int i = 0; i < kEdgeRow; ++i) p[n++] = {kEdgeRowU[i], 1.0f - kEdgeNear, 2};
        for (int i = 0; i < kEdgeSide; ++i) p[n++] = {kEdgeNear, kEdgeSideV[i], 3};
        for (int i = 0; i < kEdgeSide; ++i) p[n++] = {1.0f - kEdgeNear, kEdgeSideV[i], 4};
        return p;
    }();
    return probes;
}

struct Wash {
    float cover[kWashGroups] = {};  // each group's share of probes that changed (as the mask)
    float full = 0.0f;              // 0: no wash; 1: a wash (the most of the groups')
    float colour[3] = {};           // c
    float strength[kWashProbes] = {};
    float error = 0.0f;  // the changed probes' root mean square distance from their lines
    float fit = 1.0f;    // 1: a wash; 0: no wash explains the change
    // The hit tint guard (render/HudTint.h): 1 while the present thread holds a tint up. full is
    // then at least the guard, c is the guard's colour, and WashKeep never empties the quads
    // (TintKeep drops the tint's pixels instead). probesFull is the probes' own full.
    float guard = 0.0f;
    float probesFull = 0.0f;
};

// Solves m x = r for a 3 x 3 m (row by row) by its adjugate; false when m is singular.
inline bool Solve3(const float m[9], const float r[3], float x[3]) {
    const float c0 = m[4] * m[8] - m[5] * m[7];
    const float c1 = m[5] * m[6] - m[3] * m[8];
    const float c2 = m[3] * m[7] - m[4] * m[6];
    const float det = m[0] * c0 + m[1] * c1 + m[2] * c2;
    if (!(std::fabs(det) > 1.0e-18f)) return false;
    const float inv = 1.0f / det;
    const float a[9] = {c0, m[2] * m[7] - m[1] * m[8], m[1] * m[5] - m[2] * m[4],
                        c1, m[0] * m[8] - m[2] * m[6], m[2] * m[3] - m[0] * m[5],
                        c2, m[1] * m[6] - m[0] * m[7], m[0] * m[4] - m[1] * m[3]};
    for (int i = 0; i < 3; ++i) {
        x[i] = (a[3 * i] * r[0] + a[3 * i + 1] * r[1] + a[3 * i + 2] * r[2]) * inv;
    }
    return true;
}

// post and pre at WashProbes(), in its order. guardColour and guard: the hit tint guard's colour
// and level (render/HudTint.h Guard; the shader's `tint`), none by default.
inline Wash FitWash(const float (*post)[3], const float (*pre)[3], float mask,
                    const float* guardColour = nullptr, float guard = 0.0f) {
    Wash wash;
    guard = guardColour ? Clamp(guard, 0.0f, 1.0f) : 0.0f;
    const WashProbe* probes = WashProbes();
    float counted[kWashGroups] = {};
    float cover[kWashProbes] = {};
    // Where the lines from each pre along its change meet: the sum of |d|^2 (I - u u^T) over
    // the directions u, which weighs each line by how far it went (an unchanged probe is none).
    float m[9] = {}, r[3] = {}, prior[3] = {}, weights = 0.0f;
    for (int p = 0; p < kWashProbes; ++p) {
        float d[3], changed = 0.0f, dd = 0.0f, dp = 0.0f;
        for (int c = 0; c < 3; ++c) {
            d[c] = post[p][c] - pre[p][c];
            changed = std::fmax(changed, std::fabs(d[c]));
            dd += d[c] * d[c];
            dp += d[c] * pre[p][c];
        }
        cover[p] = Smooth(mask, 4.0f * mask, changed);
        wash.cover[probes[p].group] += cover[p];
        counted[probes[p].group] += 1.0f;
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) m[3 * i + j] += (i == j ? dd : 0.0f) - d[i] * d[j];
            r[i] += dd * pre[p][i] - d[i] * dp;
            prior[i] += dd * post[p][i];
        }
        weights += dd;
    }
    for (int g = 0; g < kWashGroups; ++g) {
        wash.cover[g] = counted[g] > 0.0f ? wash.cover[g] / counted[g] : 0.0f;
        wash.full = std::fmax(wash.full, Smooth(kLayerCover, kLayerCoverFull, wash.cover[g]));
    }
    // A little towards the mean colour they went to, where the lines are one (an even scene).
    const float ridge = kWashRidge * weights + 1.0e-6f;
    for (int i = 0; i < 3; ++i) {
        prior[i] = weights > 1.0e-9f ? prior[i] / weights : 0.0f;
        m[4 * i] += ridge;
        r[i] += ridge * prior[i];
    }
    float colour[3] = {prior[0], prior[1], prior[2]};
    Solve3(m, r, colour);
    for (int i = 0; i < 3; ++i) wash.colour[i] = Clamp(colour[i], 0.0f, 1.0f);
    // The guard's colour, measured over the whole image (and the probes' strengths along it).
    for (int i = 0; i < 3; ++i) {
        if (guard > 0.0f) wash.colour[i] += guard * (Clamp(guardColour[i], 0.0f, 1.0f) - wash.colour[i]);
    }
    float squares = 0.0f, covered = 0.0f;
    for (int p = 0; p < kWashProbes; ++p) {
        float toward = 0.0f, length = 0.0f;
        for (int c = 0; c < 3; ++c) {
            const float to = wash.colour[c] - pre[p][c];
            toward += (post[p][c] - pre[p][c]) * to;
            length += to * to;
        }
        const float a = Clamp(toward / std::fmax(length, 1.0e-4f), 0.0f, 1.0f);
        wash.strength[p] = a;
        float off = 0.0f;
        for (int c = 0; c < 3; ++c) {
            const float e = post[p][c] - pre[p][c] - a * (wash.colour[c] - pre[p][c]);
            off = std::fmax(off, e * e);
        }
        squares += cover[p] * off;
        covered += cover[p];
    }
    wash.error = covered > 1.0e-6f ? std::sqrt(squares / covered) : 0.0f;
    wash.fit = 1.0f - Smooth(mask, 3.0f * mask, wash.error);
    wash.probesFull = wash.full;
    wash.guard = guard;
    wash.full = std::fmax(wash.full, guard);
    return wash;
}

// The wash's strength at (u, v) of the image: the probes', the nearest counting most.
inline float WashStrength(const Wash& wash, float u, float v) {
    const WashProbe* probes = WashProbes();
    float sum = 0.0f, weights = 0.0f;
    for (int p = 0; p < kWashProbes; ++p) {
        const float du = u - probes[p].u, dv = (v - probes[p].v) * kWashAspect;
        const float close = 1.0f / (du * du + dv * dv + kWashNear);
        sum += close * close * wash.strength[p];
        weights += close * close;
    }
    return sum / weights;
}

// The strength at a pixel itself: how far its own change went towards c, kept within
// kWashTolerance of the probes' there (WashStrength). The probes are far from the parts'
// insides, and a vignette climbs fast towards the edges, so theirs alone left red on the
// quads; a pixel's own alone would take any HUD of c's colour for the wash. Within the
// tolerance a vignette is followed exactly, and HUD of other colours (white text: its change
// points away from c) keeps the probes' strength less the tolerance at most.
inline constexpr float kWashTolerance = 0.25f;
inline float PixelStrength(const Wash& wash, float probes, const float post[3],
                           const float pre[3]) {
    float toward = 0.0f, length = 0.0f;
    for (int c = 0; c < 3; ++c) {
        const float to = wash.colour[c] - pre[c];
        toward += (post[c] - pre[c]) * to;
        length += to * to;
    }
    const float own = toward / std::fmax(length, 1.0e-4f);
    return Clamp(Clamp(own, probes - kWashTolerance, probes + kWashTolerance), 0.0f, 1.0f);
}

// The scene under the wash at a pixel of that strength, for MaskPixel's pre.
inline void WashPre(const Wash& wash, float strength, const float pre[3], float out[3]) {
    for (int c = 0; c < 3; ++c) {
        out[c] = Clamp(pre[c] + wash.full * strength * (wash.colour[c] - pre[c]), 0.0f, 1.0f);
    }
}

// How much of the quads is kept: all without a wash or under one, nothing under a layer that
// is no wash. Never nothing while the tint guard is on: the low-health vignette is no clean wash
// (its blood is textured), and the HUD must stay while Jin is hurt.
inline float WashKeep(const Wash& wash) {
    return 1.0f - wash.probesFull * (1.0f - wash.fit) * (1.0f - wash.guard);
}

// --- The hit tint guard (render/HudTint.h, 2026-12-07) ---------------------------------------
//
// While the present thread holds a coloured tint up (the low-health vignette), what each pixel of
// the quads keeps: nothing where its change from pre is a move towards the tint's colour c, with
// or without a move towards black (the vignette, and its darker blood): post - pre =
// a (c - pre) + b (0 - pre) with a, b >= 0, what is left over under kTintOff0 to kTintOff1 of the
// change, and a at least kTintToward. a is not held to 1, so a c measured short of the tint (its
// lines are nearly parallel over a scene of like colours) still takes the pixels the vignette took
// past it. White text, the resolve's dots and gold icons over it need a move towards white, which
// no a and b give: they stay. A bright red HUD element mostly stays too; a dark red one is dropped
// while a red tint is up. The shader (shaders/hud.hlsl) does the same.
inline constexpr float kTintOff0 = 0.25f;
inline constexpr float kTintOff1 = 0.50f;
inline constexpr float kTintToward = 0.05f;

// 1 keeps the pixel, 0 drops it. pre is the image from before the UI pass; colour and guard as
// FitWash's.
inline float TintKeep(const float post[3], const float pre[3], const float colour[3], float guard) {
    guard = Clamp(guard, 0.0f, 1.0f);
    float aa = 0.0f, bb = 0.0f, ab = 0.0f, da = 0.0f, db = 0.0f, dd = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float a = colour[i] - pre[i];
        const float b = -pre[i];
        const float d = post[i] - pre[i];
        aa += a * a;
        bb += b * b;
        ab += a * b;
        da += d * a;
        db += d * b;
        dd += d * d;
    }
    // Towards c alone, and towards c and black together where both are 0 or more.
    const float one = std::fmax(da / std::fmax(aa, 0.0001f), 0.0f);
    const float det = aa * bb - ab * ab;
    const float two = (da * bb - db * ab) / std::fmax(det, 1.0e-6f);
    const float black = (db * aa - da * ab) / std::fmax(det, 1.0e-6f);
    const bool both = two >= 0.0f && black >= 0.0f && det > 1.0e-6f;
    const float a = both ? two : one;
    const float b = both ? black : 0.0f;
    float off = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float e = post[i] - pre[i] - a * (colour[i] - pre[i]) + b * pre[i];
        off += e * e;
    }
    const float offShare = std::sqrt(off) / std::fmax(std::sqrt(dd), 0.001f);
    const float tinted = (1.0f - Smooth(kTintOff0, kTintOff1, offShare)) * Smooth(0.0f, kTintToward, a);
    return 1.0f - tinted * guard;
}

// --- See-through grey UI over a coloured world: the world kept off the quads (2026-12-10) ---
//
// README "HUD stays clean when Jin is hit": the red flash of a hit still showed on the HUD's
// panels. The flash is drawn before the UI pass (it is in the eyes, which show the image from
// before it; the tint guard above found no tint in the UI pass in any log since 2026-12-07:
// "0 had a tint kept out of the UI" in every line, hits included). The red reached the quads
// through MaskPixel's own formula: its alpha comes from how much a pixel changed, not from how
// opaque the UI is, and its colour is post - (1 - a) pre. A see-through grey UI element (the dark
// panel behind the health and resolve, the bars' tracks) drawn at alpha k over the world gives
// post = pre + k (g - pre): over a dark scene it changes little (a near 0, invisible), but over a
// bright red flash it changes a lot (a = 1), and the quad shows post itself: (1 - k) of the red
// world, opaque. The quads float elsewhere, so that red is the flash's, on the HUD.
//
// The game's HUD is mostly grey (white text, dark panels, grey icons): such a change fits
//     post - pre = s - alpha pre   (s = alpha g, the same in each channel)
// which is solvable when pre is coloured (its channels spread). Where it fits (what is left under
// kNeutralOff0 to kNeutralOff1 of the change, alpha in (0, kNeutralMost], g in [0, 1]), the pixel
// is that grey at that alpha (never above MaskPixel's): the world under it is not baked into the
// quad. Coloured UI (the red health bar, gold icons) does not fit and keeps MaskPixel's; over a
// grey world (no spread) nothing changes. Only on the quads (the eyes show the world under the UI
// anyway). On with the hit tint guard (no_hud_tint_guard.txt turns both off). The shader
// (shaders/hud.hlsl) does the same.
inline constexpr float kNeutralSpread0 = 0.01f;  // pre's spread: sum of (channel - mean)^2
inline constexpr float kNeutralSpread1 = 0.04f;
inline constexpr float kNeutralOff0 = 0.15f;
inline constexpr float kNeutralOff1 = 0.30f;
inline constexpr float kNeutralLeast = 0.02f;  // alpha under this: no fit
inline constexpr float kNeutralMost = 1.1f;    // alpha over this: no fit
inline constexpr float kNeutralSlack = 0.02f;  // g's room outside 0 to 1 (8-bit copies)

struct Neutral {
    float alpha = 0.0f;   // the UI's alpha, 0 to 1
    float grey = 0.0f;    // its grey g, 0 to 1
    float weight = 0.0f;  // 0: no fit (MaskPixel's stays), 1: the fit
    float off = 1.0f;     // what is left off the fit, as a part of the change
};

inline Neutral FitNeutral(const float post[3], const float pre[3]) {
    Neutral n;
    float sumP = 0.0f, sumPP = 0.0f, sumD = 0.0f, sumPD = 0.0f, dd = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float d = post[i] - pre[i];
        sumP += pre[i];
        sumPP += pre[i] * pre[i];
        sumD += d;
        sumPD += pre[i] * d;
        dd += d * d;
    }
    const float spread = sumPP - sumP * sumP / 3.0f;
    if (!(spread >= kNeutralSpread0) || !(dd > 1.0e-6f)) return n;
    // Least squares over (s, alpha): 3 s - alpha P = D and s P - alpha Q = PD.
    const float alpha = (sumD * sumP / 3.0f - sumPD) / spread;
    const float s = (alpha * sumP + sumD) / 3.0f;
    float off = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float e = s - alpha * pre[i] - (post[i] - pre[i]);
        off += e * e;
    }
    n.off = std::sqrt(off) / std::sqrt(dd);
    const bool valid = alpha >= kNeutralLeast && alpha <= kNeutralMost && s >= -kNeutralSlack &&
                       s <= alpha + kNeutralSlack;
    if (!valid) return n;
    n.alpha = Clamp(alpha, 0.0f, 1.0f);
    n.grey = Clamp(s / alpha, 0.0f, 1.0f);
    n.weight = Smooth(kNeutralSpread0, kNeutralSpread1, spread) *
               (1.0f - Smooth(kNeutralOff0, kNeutralOff1, n.off));
    return n;
}

// MaskPixel's colour (premultiplied) and alpha a, with a fit grey UI's in their place.
inline float NeutralUi(const float post[3], const float pre[3], float a, float out[3]) {
    const Neutral n = FitNeutral(post, pre);
    if (!(n.weight > 0.0f)) return a;
    const float least = std::fmin(a, n.alpha);
    for (int i = 0; i < 3; ++i) out[i] += (n.grey * least - out[i]) * n.weight;
    return a + (least - a) * n.weight;
}

// MaskPixel under the wash at (u, v): what the shader gives each pixel of the quads. neutral:
// NeutralUi on (the quads, with the hit tint guard).
inline float MaskPixelWash(const float post[3], const float pre[3], float mask, const Wash& wash,
                           float u, float v, float out[3], bool neutral = false) {
    float under[3];
    WashPre(wash, PixelStrength(wash, WashStrength(wash, u, v), post, pre), pre, under);
    float a = MaskPixel(post, under, mask, out);
    if (neutral) a = NeutralUi(post, under, a, out);
    const float keep = WashKeep(wash) * TintKeep(post, pre, wash.colour, wash.guard);
    for (int i = 0; i < 3; ++i) out[i] *= keep;
    return a * keep;
}

}  // namespace tsv::hud
