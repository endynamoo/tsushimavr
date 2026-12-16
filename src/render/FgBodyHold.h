#pragma once

// game-fg's body hold (game_fg.txt `body_hold=`, on by default; docs/UPSCALE.md "Riding: the bottom
// of the view warped"). The owner, 2026-12-16 10:35 and 10:55 (FG per eye, headset): "Bottom of
// screen warping a lot while riding the horse", "the new looks we added through Samurai need the FG
// doubling fix, and that was the warping I was seeing on the horse."
//
// What a made frame cannot get right near the eyes: his own body, the horse under him, what his
// hands hold, the creator's look on him (cloth, sleeves, hanging gear that the game simulates on the
// GPU: docs/DECAPITATION.md "Masked heads"). They move WITH the camera, so AMD's made frame needs
// their own motion vectors to keep them in place; where those are missing or wrong (simulated rows,
// groups the creator put on, the second render's previous palette), the made frame moves them with
// the world under them: doubled or smeared, and back on the next real image, at the headset's rate.
//
// The fix, without the game's help: in each made frame, every pixel that is NEAR in either of the
// eye's two real images (the game's depth of each, copied at their presents) and is not the ground
// plane under him (the shadow hold's plane: his feet, or the horse's in the saddle) comes from the
// newer real image, turned to the made frame's camera by the turn only. Things that move with the
// camera move with its place, so the turn alone puts them where the made frame's pose wants them;
// far things move little under a turn. Where the earlier image had him and the newer does not (the
// old place of an arm), the newer image's background is taken: no ghost. The ground near his feet is
// left to AMD (it has its motion vectors; the plane test keeps it out).
//
// fix/fg-distant-shadows (2026-12-16 11:45, the owner, FG on: "Turning my head is warping soft
// shadows that are DISTANT"): what is FAR in both real images (kFarCm on) comes from the newer real
// image turned to the made frame's camera too (`far_hold=`). Far off, the turn alone is the whole of
// the camera's motion (a gallop's half step is 0.2 degrees at 50 m), so the newer image turned is what
// the made frame should show there, with nothing of AMD's interpolation left to warp a soft shadow,
// a distant ridge or the sky. Both images must say far, so a nearer thing's edge in front of it (a
// tree, a roof) stays AMD's in either of its places.
//
// No Windows or D3D12 code here: tests/game_fg_selftest.cpp checks it.

#include <cmath>

#include "render/FgShadowHold.h"

namespace tsv::fgbody {

// fix/fg-holds-cuts (the owner, 12:20: "road textures break"): near enough for his arms, sleeves and
// what he holds, short of the road under him (his eyes 160-170 cm over it): the road is not his body
// and the turn alone is not its motion; the plane test alone missed it on slopes and kerbs.
inline constexpr float kNearCm = 120.0f;      // on foot: his hands out, his sleeves, a held blade
inline constexpr float kRideNearCm = 220.0f;  // in the saddle: the horse's head and neck (the road 240+ cm down)
inline constexpr float kFadeShare = 0.25f;    // the edge: from near to near * (1 + this)
inline constexpr float kPlaneSlackCm = 25.0f; // the ground plane's slack (and FgShadowHold.h kDepthShare)
inline constexpr float kFarCm = 5000.0f;      // far_hold=: this far in both images is the newer one's, turned
inline constexpr float kNoNearCm = 0.01f;     // body_hold=0 with far_hold=1: nothing is near

inline constexpr unsigned kConstants = 52;  // thirteen float4

// c0: tanH, tanV, strength, near (cm)
// c1: the made camera's forward (world), the ground's height from it (cm)
// c2: its right, 1 at a cut (FgShadowHold.h IsCut: the whole made frame is the newer image, turned)
// c3: its up, 1 when the ground plane is known
// c4-c6: the newer image's forward, right, up on the made camera's (forward, right, up)
// c7: the newer camera from the made one on the newer's own axes (cm), the plane's slack (cm)
// c8-c10: the earlier image's axes on the made camera's
// c11: the earlier camera from the made one on its own axes (cm), 1 when the earlier depth is there
// c12: the depth to cm (render/GameDepth.h Params x, y, z), far (cm; 0: no far hold)
struct Constants {
    float v[kConstants] = {};
};

// The rows of `real`'s (forward, right, up) on `made`'s, into c[at..at+11], and `real`'s place from
// `made`'s on `real`'s own axes into c[move..move+2].
inline void Axes(const fgshadow::Camera& made, const fgshadow::Camera& real, float* c, int at, int move) {
    const float* f = made.m;
    const float* l = made.m + 4;
    const float* u = made.m + 8;
    const float madeAxes[3][3] = {{f[0], f[1], f[2]}, {-l[0], -l[1], -l[2]}, {u[0], u[1], u[2]}};
    const float* nf = real.m;
    const float* nl = real.m + 4;
    const float* nu = real.m + 8;
    const float realAxes[3][3] = {{nf[0], nf[1], nf[2]}, {-nl[0], -nl[1], -nl[2]}, {nu[0], nu[1], nu[2]}};
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            c[at + row * 4 + col] = realAxes[row][0] * madeAxes[col][0] + realAxes[row][1] * madeAxes[col][1] +
                                    realAxes[row][2] * madeAxes[col][2];
        }
        c[at + row * 4 + 3] = 0.0f;
    }
    const float m[3] = {real.m[12] - made.m[12], real.m[13] - made.m[13], real.m[14] - made.m[14]};
    for (int row = 0; row < 3; ++row) {
        c[move + row] = realAxes[row][0] * m[0] + realAxes[row][1] * m[1] + realAxes[row][2] * m[2];
    }
}

// The made frame between `before` (the earlier real image's camera) and `now` (the newer's). `ground`:
// the plane's height (game world z, cm) when known. `earlierDepth`: the earlier image's depth is there.
// `body`: the near hold (body_hold=); `distant`: the far hold (far_hold=). At least one.
inline bool Build(const fgshadow::Camera& before, const fgshadow::Camera& now, float tanH, float tanV, float strength,
                  bool riding, bool groundKnown, float groundZ, bool earlierDepth, const fgshadow::DepthGate& depth,
                  Constants* out, bool body = true, bool distant = false, bool cut = false) {
    *out = Constants();
    if (!(tanH > 0.01f) || !(tanV > 0.01f) || !(strength > 0.0f)) return false;
    if (!cut && (!depth.on || !(body || distant))) return false;
    const fgshadow::Camera made = fgshadow::Halfway(before, now);
    float* c = out->v;
    c[0] = tanH, c[1] = tanV, c[2] = strength > 1.0f ? 1.0f : strength;
    c[3] = !body ? kNoNearCm : riding ? kRideNearCm : kNearCm;
    const float* f = made.m;
    const float* l = made.m + 4;
    const float* u = made.m + 8;
    c[4] = f[0], c[5] = f[1], c[6] = f[2], c[7] = groundKnown ? groundZ - made.m[14] : 0.0f;
    c[8] = -l[0], c[9] = -l[1], c[10] = -l[2], c[11] = cut ? 1.0f : 0.0f;
    c[12] = u[0], c[13] = u[1], c[14] = u[2], c[15] = groundKnown ? 1.0f : 0.0f;
    Axes(made, now, c, 16, 28);
    c[31] = kPlaneSlackCm;
    Axes(made, before, c, 32, 44);
    c[47] = earlierDepth ? 1.0f : 0.0f;
    c[48] = depth.x, c[49] = depth.y, c[50] = depth.z, c[51] = distant && depth.on ? kFarCm : 0.0f;
    if (!depth.on) c[3] = kNoNearCm;  // a cut without the depth: the whole frame only
    for (float v : out->v) {
        if (!std::isfinite(v)) {
            *out = Constants();
            return false;
        }
    }
    return true;
}

// Where a made frame's pixel (u, v in 0..1, v down) is in a real image by the turn only (rows at
// c[at..]): *su, *sv; false behind it.
inline bool Turned(const Constants& k, int at, float u, float v, float* su, float* sv) {
    const float* c = k.v;
    const float tx = (u * 2.0f - 1.0f) * c[0];
    const float ty = (1.0f - v * 2.0f) * c[1];
    const float ra = c[at] + tx * c[at + 1] + ty * c[at + 2];
    const float rb = c[at + 4] + tx * c[at + 5] + ty * c[at + 6];
    const float rc = c[at + 8] + tx * c[at + 9] + ty * c[at + 10];
    const float ia = ra > 1.0e-4f ? 1.0f / ra : 1.0e4f;
    *su = 0.5f + 0.5f * rb * ia / c[0];
    *sv = 0.5f - 0.5f * rc * ia / c[1];
    return ra > 1.0e-4f;
}

// How much of a real image's pixel is him (near and not the plane): `cm` its depth along that
// image's forward, `aheadCm` the plane's point along it (below 0: no plane there).
inline float Body(const Constants& k, float cm, float aheadCm, bool plane) {
    const float* c = k.v;
    const float nearCm = c[3];
    const float close = 1.0f - fgshadow::Smooth(nearCm, nearCm * (1.0f + kFadeShare), cm);
    float ground = 0.0f;
    if (plane) {
        const float slack = c[31] > fgshadow::kDepthShare * aheadCm ? c[31] : fgshadow::kDepthShare * aheadCm;
        ground = 1.0f - fgshadow::Smooth(slack, 2.0f * slack, std::fabs(cm - aheadCm));
    }
    return close * (1.0f - ground);
}

// The plane's point for the pixel along a real image's forward (rows at c[at..], its move at
// c[move..]): false when the pixel's ray does not meet the plane.
inline bool PlaneAhead(const Constants& k, int at, int move, float u, float v, float* aheadCm) {
    const float* c = k.v;
    const float tx = (u * 2.0f - 1.0f) * c[0];
    const float ty = (1.0f - v * 2.0f) * c[1];
    const float dz = c[6] + tx * c[10] + ty * c[14];
    if (!(c[15] > 0.5f) || !(dz < -1.0e-4f)) return false;
    const float t = c[7] / dz;
    if (!(t > 0.0f)) return false;
    *aheadCm = t * (c[at] + tx * c[at + 1] + ty * c[at + 2]) - c[move];
    return true;
}

// How much of a pixel is far in both images (`cmNow`, `cmBefore` along each one's forward; without
// the earlier depth, the newer's alone): 0 with no far hold.
inline float Far(const Constants& k, float cmNow, float cmBefore, bool haveBefore) {
    const float edge = k.v[51];
    if (!(edge > 0.0f)) return 0.0f;
    const float now = fgshadow::Smooth(edge, edge * (1.0f + kFadeShare), cmNow);
    const float before = haveBefore ? fgshadow::Smooth(edge, edge * (1.0f + kFadeShare), cmBefore) : 1.0f;
    return now * before;
}

// The depth to cm (render/GameDepth.h).
inline float DepthCm(const Constants& k, float depth) { return k.v[48] / (depth * k.v[49] + k.v[50]); }

}  // namespace tsv::fgbody
