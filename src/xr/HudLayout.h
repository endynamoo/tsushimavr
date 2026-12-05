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
#include <cstdio>
#include <cstring>
#include <string>

namespace tsv::hud {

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
    int layout = 1;           // 1: the parts (kParts quads); 0: the band, one quad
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
    // A layer over the whole image in the UI pass (FitFullLayer, the area banner): 1 takes it
    // out of the quads, 0 leaves the mask as it was (full_layer = 0 in hud.txt).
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
    s.layout = s.layout == 0 ? 0 : 1;
    s.spread = Clamp(s.spread, 0.5f, 2.0f);
    s.bottom = Clamp(s.bottom, -60.0f, 0.0f);
    s.top = Clamp(s.top, -30.0f, 30.0f);
    s.mask = Clamp(s.mask, 0.005f, 0.5f);
    s.fightRadius = Clamp(s.fightRadius, 0.0f, 100.0f);
    s.promptsEase = Clamp(s.promptsEase, 0.0f, 3.0f);
    return s;
}

// hud.txt: "name = number" lines, in any order; '#' or ';' starts a comment. An empty
// file gives the defaults. Unknown names are left out.
inline Settings Parse(const std::string& text) {
    Settings s;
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
        else if (!std::strcmp(name, "layout")) s.layout = value != 0.0f ? 1 : 0;
        else if (!std::strcmp(name, "spread")) s.spread = value;
        else if (!std::strcmp(name, "bottom")) s.bottom = value;
        else if (!std::strcmp(name, "top")) s.top = value;
        else if (!std::strcmp(name, "mask")) s.mask = value;
        else if (!std::strcmp(name, "full_layer")) s.fullLayer = value != 0.0f;
        else if (!std::strcmp(name, "prompts")) s.prompts = value != 0.0f;
        else if (!std::strcmp(name, "fight_clean")) s.fightClean = value != 0.0f;
        else if (!std::strcmp(name, "fight_radius")) s.fightRadius = value;
        else if (!std::strcmp(name, "prompts_ease")) s.promptsEase = value;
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

    // dt in s. Returns true when a glide back has just started.
    bool Update(const Settings& s, float headYaw, float headPitch, float dt) {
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
            if (off > s.threshold * kDeg || (s.reanchor > 0.0f && away >= s.reanchor)) {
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
inline const Part* Parts() {
    static const Part parts[kParts] = {
        {"bottom left", 0.00f, 0.70f, 0.32f, 1.00f, true},
        {"bottom right", 0.68f, 0.70f, 1.00f, 1.00f, true},
        {"top left", 0.00f, 0.00f, 0.32f, 0.25f, false},
        {"top right", 0.68f, 0.00f, 1.00f, 0.25f, false},
        {"subtitles", 0.32f, 0.80f, 0.68f, 1.00f, true},
    };
    return parts;
}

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

// The row's middle in the image (v): the bottom corners' (0.70 to 1.00), the top corners'.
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
    const float pitch = a.pitch + PartPitch(s, p, ImageAspect(imageTanH, imageTanV)) * kDeg;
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

// How much of a pixel of the image (u, v from 0 to 1) the quad keeps, before the key: 1 in
// the band along each side, fading to 0 towards the middle. The shader does the same.
inline float BandAlpha(float u, float v, float band) {
    const float edge = std::fmin(std::fmin(u, 1.0f - u), std::fmin(v, 1.0f - v));
    const float feather = band * 0.25f;
    const float t = Clamp((edge - (band - feather)) / feather, 0.0f, 1.0f);
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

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

// --- A layer over the whole image in the UI pass (the owner, 2026-12-04) ---------------------
//
// "When we cross areas, there's a HUD layer that makes this opaque." The likeliest cause (the
// logs of bouts 140 to 151 cannot pin it; hud_trace.txt can, docs/FLOATING-UI.md): the game's
// area banner (the region's name, a big title fading in and out) comes with a layer over the
// whole image; drawn in the UI pass, it changes every pixel of the pair, so the mask above
// takes every pixel of the five quads for HUD, and they go opaque. In play the UI pass leaves the middle of the image
// alone (the HUD is at the edges; a marker or the bow's reticle is small), so a layer over the
// whole image is told by the middle: kLayerProbes points around it (none at the very middle,
// where the reticle is). Where most of them changed (kLayerCover to kLayerCoverFull of them) a
// layer is up. A veil, a fade or a tint is a straight line in each channel,
//     post = gain * pre + offset   (a veil of colour c at alpha a: gain 1 - a, offset a * c)
// which the probes fit (least squares). The mask then compares each pixel with the scene under
// that layer (LayerPre) instead of the scene, so the layer itself is clear and the HUD and the
// banner's text over it stay. A layer that is no such line (a blur, a gradient, a picture: the
// fit's error over 3 times the mask) leaves the quads empty while it is up (LayerKeep): nothing,
// never an opaque sheet. The shader (shaders/hud.hlsl) does the same with the same points.
inline constexpr int kLayerSide = 4;
inline constexpr int kLayerProbes = kLayerSide * kLayerSide;
inline constexpr float kLayerU[kLayerSide] = {0.38f, 0.46f, 0.54f, 0.62f};
inline constexpr float kLayerV[kLayerSide] = {0.36f, 0.45f, 0.55f, 0.64f};
inline constexpr float kLayerCover = 0.5f;
inline constexpr float kLayerCoverFull = 0.75f;
// The probes' spread in pre (its variance) under which gain is not told from offset: an even
// scene (a dark night, fog) takes the change as an offset alone.
inline constexpr float kLayerSpread = 0.0004f;
inline constexpr float kLayerSpreadFull = 0.004f;

struct FullLayer {
    float cover = 0.0f;  // the share of probes that changed (smoothly, as the mask)
    float full = 0.0f;   // 0: no layer; 1: a layer over the whole image
    float gain[3] = {1.0f, 1.0f, 1.0f};
    float offset[3] = {0.0f, 0.0f, 0.0f};
    float error = 0.0f;  // the fit's root mean square error, in the worst channel
    float fit = 1.0f;    // 1: the layer is a veil, fade or tint; 0: it is not
};

// post and pre at the probes (kLayerU x kLayerV, row by row, or any n points).
inline FullLayer FitFullLayer(const float (*post)[3], const float (*pre)[3], int n, float mask) {
    FullLayer layer;
    if (n <= 0) return layer;
    const float inv = 1.0f / static_cast<float>(n);
    float cover = 0.0f;
    float sx[3] = {}, sy[3] = {}, sxx[3] = {}, sxy[3] = {}, syy[3] = {};
    for (int p = 0; p < n; ++p) {
        float changed = 0.0f;
        for (int c = 0; c < 3; ++c) {
            const float x = pre[p][c], y = post[p][c];
            changed = std::fmax(changed, std::fabs(y - x));
            sx[c] += x;
            sy[c] += y;
            sxx[c] += x * x;
            sxy[c] += x * y;
            syy[c] += y * y;
        }
        cover += Smooth(mask, 4.0f * mask, changed);
    }
    layer.cover = cover * inv;
    layer.full = Smooth(kLayerCover, kLayerCoverFull, layer.cover);
    float worst = 0.0f;
    for (int c = 0; c < 3; ++c) {
        const float mx = sx[c] * inv, my = sy[c] * inv;
        const float vxx = std::fmax(sxx[c] * inv - mx * mx, 0.0f);
        const float vxy = sxy[c] * inv - mx * my;
        const float vyy = std::fmax(syy[c] * inv - my * my, 0.0f);
        const float told = Smooth(kLayerSpread, kLayerSpreadFull, vxx);
        const float slope = vxy / std::fmax(vxx, 1.0e-6f);
        const float k = Clamp(1.0f + told * (slope - 1.0f), 0.0f, 1.5f);
        layer.gain[c] = k;
        layer.offset[c] = my - k * mx;
        // The mean of (post - gain * pre - offset)^2 over the probes.
        worst = std::fmax(worst, vyy - 2.0f * k * vxy + k * k * vxx);
    }
    layer.error = std::sqrt(std::fmax(worst, 0.0f));
    layer.fit = 1.0f - Smooth(mask, 3.0f * mask, layer.error);
    return layer;
}

// The scene under the layer, for MaskPixel's pre: pre itself without a layer.
inline void LayerPre(const FullLayer& layer, const float pre[3], float out[3]) {
    for (int c = 0; c < 3; ++c) {
        const float under = Clamp(layer.gain[c] * pre[c] + layer.offset[c], 0.0f, 1.0f);
        out[c] = pre[c] + layer.full * (under - pre[c]);
    }
}

// How much of the quads is kept: all without a layer or under a veil, nothing under a layer
// that is not one.
inline float LayerKeep(const FullLayer& layer) { return 1.0f - layer.full * (1.0f - layer.fit); }

// MaskPixel under a layer: what the shader gives each pixel of the quads.
inline float MaskPixelLayer(const float post[3], const float pre[3], float mask,
                            const FullLayer& layer, float out[3]) {
    float under[3];
    LayerPre(layer, pre, under);
    const float a = MaskPixel(post, under, mask, out);
    const float keep = LayerKeep(layer);
    for (int i = 0; i < 3; ++i) out[i] *= keep;
    return a * keep;
}

}  // namespace tsv::hud
