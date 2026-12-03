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
    float key = 0.0f;         // 0 (off) to 0.9: drop darker pixels, keep the bright HUD
    float reanchor = 3.0f;    // s looking elsewhere before it comes back (0: only by angle)
    float threshold = 30.0f;  // degrees the head turns before it comes back at once
    float smooth = 0.35f;     // s: how slowly it glides back
    float tilt = -6.0f;       // degrees below the head's pitch
    bool followPitch = true;  // also follow the head up and down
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

// The quad in front of the eyes (head = the point between them), facing them. imageTanH
// and imageTanV are the half-width and half-height tangents of the game's image, which
// sets the quad's shape.
inline Quad Place(const Settings& s, const Anchor& a, const float head[3], float imageTanH,
                  float imageTanV) {
    Quad quad{};
    const float pitch = Clamp(a.pitch + s.tilt * kDeg, -80.0f * kDeg, 80.0f * kDeg);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float cy = std::cos(a.yaw), sy = std::sin(a.yaw);
    // Ahead at that yaw and pitch: yaw turns -Z towards -X.
    const float ahead[3] = {-sy * cp, sp, -cy * cp};
    for (int i = 0; i < 3; ++i) quad.position[i] = head[i] + ahead[i] * s.distance;
    // Yaw about +Y, then pitch about the turned +X: q = qYaw * qPitch.
    const float hy = 0.5f * a.yaw, hp = 0.5f * pitch;
    const float yw = std::cos(hy), yy = std::sin(hy);
    const float pw = std::cos(hp), px = std::sin(hp);
    quad.orientation[0] = yw * px;
    quad.orientation[1] = yy * pw;
    quad.orientation[2] = -yy * px;
    quad.orientation[3] = yw * pw;
    quad.width = 2.0f * s.distance * std::tan(0.5f * s.size * kDeg);
    const float aspect = imageTanH > 0.0f && imageTanV > 0.0f ? imageTanV / imageTanH : 0.9f;
    quad.height = quad.width * Clamp(aspect, 0.3f, 3.0f);
    return quad;
}

// How much of a pixel of the image (u, v from 0 to 1) the quad keeps, before the key: 1 in
// the band along each side, fading to 0 towards the middle. The shader does the same.
inline float BandAlpha(float u, float v, float band) {
    const float edge = std::fmin(std::fmin(u, 1.0f - u), std::fmin(v, 1.0f - v));
    const float feather = band * 0.25f;
    const float t = Clamp((edge - (band - feather)) / feather, 0.0f, 1.0f);
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

}  // namespace tsv::hud
