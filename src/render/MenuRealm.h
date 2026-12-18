#pragma once

// The realm behind the VR main menu (docs/VR-MAIN-MENU.md 3.2): the mod's own space in the
// style of Legends' spirit realm, drawn by shaders/menu_realm.hlsl into each eye with that eye's
// rays, where the seamless boot showed black. No game files: a sky from black to a deep red
// with a faint haze, a dark red ground at the player's real floor fading toward a horizon, a
// pillar of red light ahead, and three rings of paper and ink flakes drifting up around the
// player (parallax: each ring is a cylinder round the spot the menu opened at).
//
// The pure part: the root constants for one eye, and a CPU copy of the shader's colour for
// vr_main_menu_selftest (the TitleGrade pattern). xr/MenuRealmLayer.cpp draws it.

#include <cmath>
#include <cstdint>

namespace tsv::menurealm {

inline constexpr unsigned kConstants = 24;  // the shader's 6 float4s
inline constexpr float kPillarAhead = 25.0f;  // m ahead of the menu's spot
inline constexpr float kHorizon = 40.0f;      // m: the ground has faded into the haze by here
// With the 3D lobby (render/MenuLobby.h; `lobby` 1): the ground this far under the real floor
// (the dais' top), the shader's flat flake rings left out (3D scraps instead), and the beam's
// core at kLobbyCore of its strength (3D cylinders of light add theirs; the halo stays).
inline constexpr float kLobbyDrop = 0.18f;
inline constexpr float kLobbyCore = 0.35f;

// The root constants, as the shader's cbuffer (6 float4).
struct Constants {
    float eye[3];
    float floorY;
    float right[3];
    float tanLeft;
    float up[3];
    float tanRight;
    float back[3];  // the eye's +Z (it looks along -back)
    float tanDown;
    float tanUp;
    float time;     // s, drives the flakes (faster after a pick)
    float pillarX, pillarZ;
    float anchorX, anchorZ;  // the menu's spot on the floor (the flakes' rings round it)
    float glow;              // the pillar's strength (1; up to 2 while a load runs)
    float lobby;             // 1: the 3D lobby is drawn over it (kLobbyDrop, kLobbyCore); 0 flat
};
static_assert(sizeof(Constants) == kConstants * sizeof(float));

// Rotates v by the unit quaternion q (x, y, z, w).
inline void Rotate(const float q[4], const float v[3], float out[3]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    const float tx = 2.0f * (y * v[2] - z * v[1]);
    const float ty = 2.0f * (z * v[0] - x * v[2]);
    const float tz = 2.0f * (x * v[1] - y * v[0]);
    out[0] = v[0] + w * tx + (y * tz - z * ty);
    out[1] = v[1] + w * ty + (z * tx - x * tz);
    out[2] = v[2] + w * tz + (x * ty - y * tx);
}

// The menu's spot and heading: where the realm's pillar stands.
struct Anchor {
    float x = 0.0f, z = 0.0f;           // the head's spot on the floor
    float forwardX = 0.0f, forwardZ = -1.0f;  // level, unit
};

// One eye: its position and orientation (x, y, z, w) and its fov's tangents (tan(angleLeft)
// and tan(angleDown) below 0), as XrView gives them.
inline Constants Pack(const float position[3], const float orientation[4], float tanLeft, float tanRight,
                      float tanUp, float tanDown, float floorY, const Anchor& anchor, float time, float glow) {
    Constants c{};
    static constexpr float kX[3] = {1.0f, 0.0f, 0.0f};
    static constexpr float kY[3] = {0.0f, 1.0f, 0.0f};
    static constexpr float kZ[3] = {0.0f, 0.0f, 1.0f};
    float q[4] = {orientation[0], orientation[1], orientation[2], orientation[3]};
    const float n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (n > 1.0e-6f) {
        for (float& v : q) v /= n;
    } else {
        q[0] = q[1] = q[2] = 0.0f;
        q[3] = 1.0f;
    }
    for (int i = 0; i < 3; ++i) c.eye[i] = position[i];
    Rotate(q, kX, c.right);
    Rotate(q, kY, c.up);
    Rotate(q, kZ, c.back);
    c.floorY = floorY;
    c.tanLeft = tanLeft;
    c.tanRight = tanRight;
    c.tanUp = tanUp;
    c.tanDown = tanDown;
    c.time = time;
    c.pillarX = anchor.x + anchor.forwardX * kPillarAhead;
    c.pillarZ = anchor.z + anchor.forwardZ * kPillarAhead;
    c.anchorX = anchor.x;
    c.anchorZ = anchor.z;
    c.glow = glow;
    return c;
}

// --- The CPU copy of shaders/menu_realm.hlsl (kept in step with it by hand) -----------------

namespace cpu {

inline float Saturate(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float Smooth(float e0, float e1, float x) {
    const float t = Saturate((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}
inline float Fract(float v) { return v - std::floor(v); }
inline float Hash(float x, float y) {
    return Fract(std::sin(x * 127.1f + y * 311.7f) * 43758.5453f);
}

struct Rgb {
    float r = 0, g = 0, b = 0;
};

// The world direction of the pixel at (u, v) (0..1 across and down the image).
inline void Direction(const Constants& c, float u, float v, float d[3]) {
    const float tx = Lerp(c.tanLeft, c.tanRight, u);
    const float ty = Lerp(c.tanUp, c.tanDown, v);
    float n = 0.0f;
    for (int i = 0; i < 3; ++i) {
        d[i] = c.right[i] * tx + c.up[i] * ty - c.back[i];
        n += d[i] * d[i];
    }
    n = std::sqrt(n);
    for (int i = 0; i < 3; ++i) d[i] /= n;
}

// One ring of flakes: radius R (m), cell g (m), rising at `rise` m/s; how much flake (0..1)
// and whether it is ink (1) or paper (0).
inline void Flakes(const Constants& c, const float d[3], float R, float g, float rise, float seed, float* amount,
                   float* ink) {
    const float ox = c.eye[0] - c.anchorX, oz = c.eye[2] - c.anchorZ;
    const float a = std::fmax(d[0] * d[0] + d[2] * d[2], 1.0e-5f);
    const float b = 2.0f * (ox * d[0] + oz * d[2]);
    const float cc = ox * ox + oz * oz - R * R;
    const float t = (-b + std::sqrt(std::fmax(b * b - 4.0f * a * cc, 0.0f))) / (2.0f * a);
    const float px = c.eye[0] + d[0] * t - c.anchorX;
    const float py = c.eye[1] + d[1] * t - c.floorY;
    const float pz = c.eye[2] + d[2] * t - c.anchorZ;
    const float s = std::atan2(pz, px) * R;
    const float y = py - c.time * rise;
    const float cx = std::floor(s / g), cy = std::floor(y / g);
    const float fx = Fract(s / g), fy = Fract(y / g);
    const float h = Hash(cx + seed, cy);
    const float h2 = Hash(cy + seed * 1.7f, cx + 3.1f);
    const float mx = 0.2f + 0.6f * h, my = 0.2f + 0.6f * h2;
    const float dx = fx - mx, dy = (fy - my) * 1.8f;
    const float size = 0.10f + 0.12f * Hash(cx, cy + seed);
    const float spot = Smooth(size, size * 0.4f, std::sqrt(dx * dx + dy * dy));
    const float present = h > 0.55f ? 1.0f : 0.0f;
    const float away = Saturate(1.0f - t / kHorizon);
    *amount = spot * present * away;
    *ink = h2 > 0.65f ? 1.0f : 0.0f;
}

inline Rgb Shade(const Constants& c, float u, float v) {
    float d[3];
    Direction(c, u, v, d);
    // The sky: a red haze at the horizon to black overhead.
    const Rgb horizon{0.16f, 0.012f, 0.008f};
    const float lift = Saturate(d[1] * 2.5f);
    Rgb col{Lerp(horizon.r, 0.0f, lift), Lerp(horizon.g, 0.0f, lift), Lerp(horizon.b, 0.0f, lift)};
    // The ground: below the horizon, at the real floor (with the 3D lobby, under the dais).
    const float down = std::fmin(d[1], -1.0e-4f);
    const float t = (c.floorY - c.lobby * kLobbyDrop - c.eye[1]) / down;
    const float gx = c.eye[0] + d[0] * t, gz = c.eye[2] + d[2] * t;
    const float cell = Hash(std::floor(gx * 1.5f), std::floor(gz * 1.5f));
    const float paper = Smooth(0.35f, 0.15f,
                               std::hypot(Fract(gx * 1.5f) - 0.5f, Fract(gz * 1.5f) - 0.5f)) *
                        (cell > 0.6f ? 1.0f : 0.0f);
    const float dist = std::hypot(gx - c.eye[0], gz - c.eye[2]);
    const float fog = Saturate(dist / kHorizon);
    Rgb ground{0.09f + 0.10f * paper, 0.006f + 0.01f * paper, 0.004f + 0.006f * paper};
    ground.r = Lerp(ground.r, horizon.r, fog);
    ground.g = Lerp(ground.g, horizon.g, fog);
    ground.b = Lerp(ground.b, horizon.b, fog);
    const float onGround = Smooth(0.0f, -0.02f, d[1]) * (c.eye[1] > c.floorY ? 1.0f : 0.0f);
    col.r = Lerp(col.r, ground.r, onGround);
    col.g = Lerp(col.g, ground.g, onGround);
    col.b = Lerp(col.b, ground.b, onGround);
    // The pillar: the ray's nearest approach to its vertical line.
    const float ox = c.eye[0] - c.pillarX, oz = c.eye[2] - c.pillarZ;
    const float dd = std::fmax(d[0] * d[0] + d[2] * d[2], 1.0e-6f);
    const float tc = std::fmax(-(ox * d[0] + oz * d[2]) / dd, 0.0f);
    const float nx = ox + d[0] * tc, nz = oz + d[2] * tc;
    const float r = std::sqrt(nx * nx + nz * nz);
    const float yAt = c.eye[1] + d[1] * tc - c.floorY;
    const float tall = Saturate(1.0f - yAt / 60.0f) * (yAt > -0.5f ? 1.0f : 0.0f);
    const float core = Lerp(1.0f, kLobbyCore, c.lobby);
    const float beam = (std::exp(-r * r / 0.6f) * 0.9f * core + std::exp(-r / 4.0f) * 0.12f) * tall * c.glow;
    col.r += 1.0f * beam;
    col.g += 0.16f * beam;
    col.b += 0.06f * beam;
    // The flakes, near to far.
    const float rings[3][4] = {{2.5f, 0.35f, 0.25f, 1.0f}, {6.0f, 0.7f, 0.4f, 7.0f}, {14.0f, 1.5f, 0.6f, 13.0f}};
    for (const auto& ring : rings) {
        float amount = 0.0f, ink = 0.0f;
        Flakes(c, d, ring[0], ring[1], ring[2], ring[3], &amount, &ink);
        amount *= 1.0f - c.lobby;
        const Rgb flake = ink > 0.5f ? Rgb{0.015f, 0.0f, 0.0f} : Rgb{0.85f, 0.22f, 0.12f};
        col.r = Lerp(col.r, flake.r, amount);
        col.g = Lerp(col.g, flake.g, amount);
        col.b = Lerp(col.b, flake.b, amount);
    }
    return col;
}

}  // namespace cpu

}  // namespace tsv::menurealm
