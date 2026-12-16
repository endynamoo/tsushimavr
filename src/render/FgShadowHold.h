#pragma once

// game-fg's shadow hold (game_fg.txt `shadow_hold=`, on by default; docs/UPSCALE.md "The game's
// frame generation per eye", "His shadow in the made frames"). The owner, 2026-12-15 (FG per eye,
// headset): "FG makes Jin's shadow ping-pong, like it has different shadow maps."
//
// Why: AMD's frame generation makes each eye's in-between frame from the game's motion vectors
// (geometry) and its own optical flow (AMD, FidelityFX frame interpolation, in the doc's Sources).
// A shadow has no motion vectors of its own: its pixels carry the ground's, which moves with the
// camera only. His shadow is the one shadow that moves every frame (his body follows the headset,
// the head's sway moves it centimetres a frame), so the made frame shows it where the ground took
// it, or doubled (the earlier and the newer place blended), while the real images on either side
// show it where it is: real, made, real, made at the headset's rate, back and forth. The logs rule
// out the other readings: both renders give the sun's maps the same casters and matrices
// (`ns-right-radius 10 s: ... 0 with matrices that differ`, casters per cascade equal), and the
// right render keeps the left's shadow frame (`shadow frame left`), so each eye's real images
// draw his shadow alike; only the made frames differ.
//
// The fix: in each made frame, the patch of ground where his shadow is (in the earlier real image
// or the newer one) is taken from the newer real image instead, turned to the made frame's
// camera (the camera halfway, as the headset is shown it: FsrFrameGen.h Midway), with a soft
// edge. The shadow then sits where the real images have it, so it no longer goes back and forth.
// The patch is found without the game's help: his feet (the root), head and hands, and the
// direction toward the sun (render/SceneLight.h), laid on a flat ground at his feet: one capsule
// per image from his feet to his head's shadow, wide enough for his hands' shadows. Anything else
// the patch covers (his own legs, a step) comes from the newer real image too, which is only
// slightly less smooth there.
//
// fix/fg-pingpong-all (2026-12-16; the owner, FG per eye: "Jin's shadow is fixed, but some soft
// shadows ... need the same fix"): riding too (the horse's shadow and the rider's move with the
// camera just as his own does on foot: one wider capsule from the horse's feet, kRideRadius), and
// the patch is read from the newer real image with the camera's MOVE between the two images
// turned out too, not only its turn (the ground point the made frame's pixel sees, seen from the
// newer image's camera): at a gallop the half step is 10-15 cm, which the turn-only read showed as
// ground sliding inside the patch.
//
// fix/fg-riding (2026-12-16 10:35, the owner, FG on: "Bottom of screen warping a lot while riding
// the horse"; the session's `shadow hold 10 s:` lines had 400-500 made frames a 10 s "in the saddle").
// The patch reads every pixel in it as if it were the ground plane under him, the camera's move
// turned out for that plane. In the saddle the bottom of the view inside the capsule is the horse's
// neck and head, the rider's legs and hands, 1-2 m above that plane and moving with the camera: read
// as ground 2.5 m down, each made frame shifted them by the gallop's half step seen from the plane,
// and the next real image put them back: the bottom of the view warped at the headset's rate. On
// foot the same held for his legs and hands, smaller. Now the newer image's own depth (the game's,
// copied at the same present: game_depth.txt / native stereo, render/MainDepth.h) gates it: a pixel
// whose surface in the newer image is not the plane's point (nearer or farther than kDepthSlackCm or
// kDepthShare of its distance) keeps AMD's made frame, which has that surface's motion vectors. In
// the saddle the patch is used only with that depth (DepthGate); without it, on foot only.
//
// No Windows or D3D12 code here: tests/game_fg_selftest.cpp checks it.

#include <cmath>
#include <cstdint>

namespace tsv::fgshadow {

// What one image knows of him: game world, cm, Z up.
struct Caster {
    bool known = false;
    float root[3] = {};      // his feet (the pose's root), on the ground
    float head[3] = {};      // his head
    float hips[3] = {};      // his hips (unused when not known)
    float hand[2][3] = {};   // his hands
    bool handKnown[2] = {false, false};
    float sun[3] = {};       // toward the sun or moon (unit, z >= 0: render/SceneLight.h Toward)
    bool sunKnown = false;
    // In the saddle: `root` is then the horse's feet (on the ground), `head` the rider's head.
    bool riding = false;
};

inline constexpr float kLowestSun = 0.25f;     // z of the sun's direction used at least: a shadow ~4x his height
inline constexpr float kBodyRadius = 40.0f;    // cm around the line from his feet to his head's shadow
inline constexpr float kHandMargin = 25.0f;    // cm past a hand's shadow
inline constexpr float kMostRadius = 160.0f;   // cm: a hand's shadow farther off than that is not his
inline constexpr float kFeather = 25.0f;       // cm of soft edge inside the radius
inline constexpr float kFarthest = 3000.0f;    // cm along the view: ground farther off is left as AMD made it
inline constexpr float kRideRadius = 170.0f;   // cm around the horse's feet to the rider's head's shadow
inline constexpr float kRideMost = 220.0f;     // cm: riding, a hand's shadow farther off than that is not his
inline constexpr float kDepthSlackCm = 25.0f;   // the newer image's surface this near the plane's point is the ground
inline constexpr float kDepthShare = 0.12f;     // ... or this share of its distance, whichever is more

// His shadow on the ground at his feet: a capsule (game world, cm, X and Y).
struct Footprint {
    bool ok = false;
    float a[2] = {};  // his feet
    float b[2] = {};  // his head's shadow
    float radius = 0.0f;
    float groundZ = 0.0f;
};

// Where a point's shadow falls on the ground plane z = groundZ, along the sun's direction.
inline void OnGround(const float p[3], const float sun[3], float groundZ, float out[2]) {
    const float up = sun[2] > kLowestSun ? sun[2] : kLowestSun;
    const float height = p[2] - groundZ > 0.0f ? p[2] - groundZ : 0.0f;
    // The horizontal part kept as the sun's, its length as at least kLowestSun's height.
    float h0 = sun[0], h1 = sun[1];
    const float flat = std::sqrt(h0 * h0 + h1 * h1);
    const float most = std::sqrt(1.0f - up * up);
    if (flat > most && flat > 1.0e-6f) {
        h0 *= most / flat;
        h1 *= most / flat;
    }
    out[0] = p[0] - h0 * height / up;
    out[1] = p[1] - h1 * height / up;
}

inline float SegmentDistance(const float p[2], const float a[2], const float b[2]) {
    const float ab0 = b[0] - a[0], ab1 = b[1] - a[1];
    const float ap0 = p[0] - a[0], ap1 = p[1] - a[1];
    const float len = ab0 * ab0 + ab1 * ab1;
    float t = len > 1.0e-6f ? (ap0 * ab0 + ap1 * ab1) / len : 0.0f;
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    const float d0 = ap0 - ab0 * t, d1 = ap1 - ab1 * t;
    return std::sqrt(d0 * d0 + d1 * d1);
}

inline bool Finite3(const float v[3]) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); }

inline Footprint Make(const Caster& c) {
    Footprint f;
    if (!c.known || !c.sunKnown || !Finite3(c.root) || !Finite3(c.head) || !Finite3(c.sun)) return f;
    const float tall = c.head[2] - c.root[2];
    // Not standing on the ground he is on (a jump; on foot, the saddle), or the horse in the air.
    if (c.riding ? (!(tall > 120.0f) || tall > 420.0f) : (!(tall > 60.0f) || tall > 260.0f)) return f;
    f.groundZ = c.root[2];
    f.a[0] = c.root[0];
    f.a[1] = c.root[1];
    OnGround(c.head, c.sun, f.groundZ, f.b);
    f.radius = c.riding ? kRideRadius : kBodyRadius;
    const float most = c.riding ? kRideMost : kMostRadius;
    for (int i = 0; i < 2; ++i) {
        if (!c.handKnown[i] || !Finite3(c.hand[i])) continue;
        float s[2];
        OnGround(c.hand[i], c.sun, f.groundZ, s);
        const float d = SegmentDistance(s, f.a, f.b) + kHandMargin;
        if (d > f.radius && d <= most) f.radius = d;
    }
    f.ok = true;
    return f;
}

// How far his shadow's far end moved between two images (cm): what the made frame's motion
// vectors do not carry (the 10 s line).
inline float Moved(const Footprint& before, const Footprint& now) {
    if (!before.ok || !now.ok) return 0.0f;
    const float d0 = now.b[0] - before.b[0], d1 = now.b[1] - before.b[1];
    return std::sqrt(d0 * d0 + d1 * d1);
}

// --- The cameras ----------------------------------------------------------------------------

// A game camera: rows forward, left, up, position (cm), as capture::RenderedView::camera.
struct Camera {
    float m[16] = {};
};

inline void Normalize(float v[3]) {
    const float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (n > 1.0e-6f) {
        v[0] /= n;
        v[1] /= n;
        v[2] /= n;
    }
}

// Halfway between two cameras (the made frame's): the rows averaged and made square again.
inline Camera Halfway(const Camera& a, const Camera& b) {
    Camera h;
    float f[3], l[3], u[3];
    for (int i = 0; i < 3; ++i) {
        f[i] = a.m[i] + b.m[i];
        l[i] = a.m[4 + i] + b.m[4 + i];
        h.m[12 + i] = (a.m[12 + i] + b.m[12 + i]) * 0.5f;
    }
    Normalize(f);
    // left = left - (left.f) f; up = f x left (forward, left, up is right-handed as the game's).
    const float lf = l[0] * f[0] + l[1] * f[1] + l[2] * f[2];
    for (int i = 0; i < 3; ++i) l[i] -= lf * f[i];
    Normalize(l);
    u[0] = f[1] * l[2] - f[2] * l[1];
    u[1] = f[2] * l[0] - f[0] * l[2];
    u[2] = f[0] * l[1] - f[1] * l[0];
    // Keep the up the cameras had (the cross product's sign).
    const float same = u[0] * (a.m[8] + b.m[8]) + u[1] * (a.m[9] + b.m[9]) + u[2] * (a.m[10] + b.m[10]);
    if (same < 0.0f) {
        for (float& v : u) v = -v;
    }
    for (int i = 0; i < 3; ++i) {
        h.m[i] = f[i];
        h.m[4 + i] = l[i];
        h.m[8 + i] = u[i];
    }
    h.m[15] = 1.0f;
    return h;
}

// --- A cut between an eye's two real images (fix/fg-holds-cuts) ----------------------------
//
// The owner, 2026-12-16 12:20 (FG on): "now close rendering is broken — Genjutsu changes road and
// sky". Genjutsu's swap (12:11:56: `THE SWAP ... 1.8 m apart`), Kage-Kubi's blink, a teleport or a
// recentre put the eye's two real images in different places: no made frame between them is right,
// and the patches (the turn only, a plane, a capsule) would lay the newer image's pixels where they
// do not belong. A camera that moved farther than kCutCm, or turned more than kCutCos allows,
// between two real images is a cut: the made frame is the newer image itself, turned, and nothing is
// held halfway. A gallop moves about 60 cm between two of an eye's images at 24 a second.
inline constexpr float kCutCm = 120.0f;
inline constexpr float kCutCos = 0.9063078f;  // cos 25 degrees: a turn faster than 600 degrees a second

// `a`, `b`: cameras (rows forward, left, up, position; cm).
inline bool IsCut(const float a[16], const float b[16]) {
    const float d0 = b[12] - a[12], d1 = b[13] - a[13], d2 = b[14] - a[14];
    const float move = std::sqrt(d0 * d0 + d1 * d1 + d2 * d2);
    const float turn = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    return !std::isfinite(move) || move > kCutCm || !(turn >= kCutCos);
}

// --- The shader's constants (shaders/fg_shadow_hold.hlsl) ----------------------------------

inline constexpr unsigned kConstants = 48;  // twelve float4

// c0: tanH, tanV, strength, feather (cm)
// c1: the made camera's forward, the ground's height from it (cm)
// c2: its right (-left), 0
// c3: its up, 0
// c4-c6: from the made camera's (forward, right, up) to the real image's: one row per real axis
// c7: the newer capsule (a.xy, b.xy) from the made camera's position (cm)
// c8: the earlier capsule
// c9: the newer radius, the earlier radius, the farthest (cm), 0
// c10: the newer image's camera from the made one (cm) on the newer image's (forward, right, up);
//      1 (the move turned out for ground pixels)
// c11: the newer image's depth to cm along its forward (render/GameDepth.h Params x, y, z: cm =
//      x / (depth * y + z)), and kDepthSlackCm (0: no depth: no gate)
struct Constants {
    float v[kConstants] = {};
};

// Both footprints and cameras of the made frame: `before` the earlier real image's, `now` the
// newer one's (whose pixels go into the patch). False when there is nothing to hold.
// The newer image's depth for the gate (render/GameDepth.h Params): none when `on` is false.
struct DepthGate {
    bool on = false;
    float x = 10.0f, y = 1.0f, z = 0.0f;
};

inline bool Build(const Footprint& before, const Camera& cameraBefore, const Footprint& now, const Camera& cameraNow,
                  float tanH, float tanV, float strength, Constants* out, const DepthGate& depth = DepthGate()) {
    *out = Constants();
    if (!now.ok || !(tanH > 0.01f) || !(tanV > 0.01f) || !(strength > 0.0f)) return false;
    const Camera made = before.ok ? Halfway(cameraBefore, cameraNow) : cameraNow;
    float* c = out->v;
    c[0] = tanH;
    c[1] = tanV;
    c[2] = strength > 1.0f ? 1.0f : strength;
    c[3] = kFeather;
    const float* f = made.m;
    const float* l = made.m + 4;
    const float* u = made.m + 8;
    const float* pos = made.m + 12;
    c[4] = f[0], c[5] = f[1], c[6] = f[2], c[7] = now.groundZ - pos[2];
    c[8] = -l[0], c[9] = -l[1], c[10] = -l[2], c[11] = 0.0f;
    c[12] = u[0], c[13] = u[1], c[14] = u[2], c[15] = 0.0f;
    // The real image's axes (forward, right, up) on the made camera's (forward, right, up).
    const float* nf = cameraNow.m;
    const float* nl = cameraNow.m + 4;
    const float* nu = cameraNow.m + 8;
    const float madeAxes[3][3] = {{f[0], f[1], f[2]}, {-l[0], -l[1], -l[2]}, {u[0], u[1], u[2]}};
    const float realAxes[3][3] = {{nf[0], nf[1], nf[2]}, {-nl[0], -nl[1], -nl[2]}, {nu[0], nu[1], nu[2]}};
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            c[16 + row * 4 + col] = realAxes[row][0] * madeAxes[col][0] + realAxes[row][1] * madeAxes[col][1] +
                                    realAxes[row][2] * madeAxes[col][2];
        }
        c[16 + row * 4 + 3] = 0.0f;
    }
    const Footprint& was = before.ok ? before : now;
    c[28] = now.a[0] - pos[0], c[29] = now.a[1] - pos[1], c[30] = now.b[0] - pos[0], c[31] = now.b[1] - pos[1];
    c[32] = was.a[0] - pos[0], c[33] = was.a[1] - pos[1], c[34] = was.b[0] - pos[0], c[35] = was.b[1] - pos[1];
    c[36] = now.radius;
    c[37] = was.radius;
    c[38] = kFarthest;
    c[39] = 0.0f;
    // The newer camera's place from the made camera's, on the newer camera's own axes.
    const float* npos = cameraNow.m + 12;
    const float move[3] = {npos[0] - pos[0], npos[1] - pos[1], npos[2] - pos[2]};
    for (int row = 0; row < 3; ++row) {
        c[40 + row] = realAxes[row][0] * move[0] + realAxes[row][1] * move[1] + realAxes[row][2] * move[2];
    }
    c[43] = 1.0f;
    c[44] = depth.x, c[45] = depth.y, c[46] = depth.z;
    c[47] = depth.on ? kDepthSlackCm : 0.0f;
    for (float v : out->v) {
        if (!std::isfinite(v)) {
            *out = Constants();
            return false;
        }
    }
    return true;
}

// --- The shader, on the CPU (the tests; shaders/fg_shadow_hold.hlsl does the same) -----------

inline float Smooth(float e0, float e1, float x) {
    float t = (x - e0) / (e1 - e0);
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return t * t * (3.0f - 2.0f * t);
}

// The patch's weight at the made frame's pixel (u, v in 0..1, v down), and where the real image
// is read (*su, *sv).
// `*aheadCm` (when given): how far along the newer image's forward the plane's point is (cm), what
// its depth there should say for the pixel to be the ground.
inline float Weight(const Constants& k, float u, float v, float* su, float* sv, float* aheadCm = nullptr) {
    const float* c = k.v;
    const float tx = (u * 2.0f - 1.0f) * c[0];
    const float ty = (1.0f - v * 2.0f) * c[1];
    float d[3];
    for (int i = 0; i < 3; ++i) d[i] = c[4 + i] + tx * c[8 + i] + ty * c[12 + i];
    const float down = d[2] < -1.0e-4f ? 1.0f : 0.0f;
    const float t = c[7] / (d[2] < -1.0e-4f ? d[2] : -1.0e-4f);
    const float inReach = t > 0.0f && t < c[38] ? 1.0f : 0.0f;
    const float p[2] = {d[0] * t, d[1] * t};
    const float a0[2] = {c[28], c[29]}, b0[2] = {c[30], c[31]};
    const float a1[2] = {c[32], c[33]}, b1[2] = {c[34], c[35]};
    const float m0 = 1.0f - Smooth(c[36] - c[3], c[36], SegmentDistance(p, a0, b0));
    const float m1 = 1.0f - Smooth(c[37] - c[3], c[37], SegmentDistance(p, a1, b1));
    const float w = (m0 > m1 ? m0 : m1) * down * inReach * c[2];
    // The ground point the pixel sees, from the newer image's camera (its move turned out); off
    // the ground (no patch there) the direction only.
    const float g = down * inReach * c[43];
    const float s = g * t + (1.0f - g);
    const float ra = s * (c[16] + tx * c[17] + ty * c[18]) - g * c[40];
    const float rb = s * (c[20] + tx * c[21] + ty * c[22]) - g * c[41];
    const float rc = s * (c[24] + tx * c[25] + ty * c[26]) - g * c[42];
    const float ia = ra > 1.0e-4f ? 1.0f / ra : 1.0e4f;
    *su = 0.5f + 0.5f * rb * ia / c[0];
    *sv = 0.5f - 0.5f * rc * ia / c[1];
    if (aheadCm) *aheadCm = ra;
    return w;
}

// The depth gate at a pixel: 1 when the newer image's depth where the patch reads (`depth`, the
// game's raw value) is the plane's point `aheadCm` away, falling to 0 past twice the slack; 1 with no
// depth (c11.w 0). The shader does the same.
inline float DepthKeep(const Constants& k, float aheadCm, float depth) {
    const float* c = k.v;
    if (!(c[47] > 1.0e-3f)) return 1.0f;
    const float cm = c[44] / (depth * c[45] + c[46]);
    const float slack = c[47] > kDepthShare * aheadCm ? c[47] : kDepthShare * aheadCm;
    const float off = std::fabs(cm - aheadCm);
    return 1.0f - Smooth(slack, 2.0f * slack, off);
}

}  // namespace tsv::fgshadow
