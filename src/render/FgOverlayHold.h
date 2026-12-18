#pragma once

// The mod's overlays over a made frame (game_fg.txt `overlay_hold=`, on by default; docs/UPSCALE.md
// "The mod's overlays in the made frames"). The owner, 2026-12-16 (FG per eye, headset): "some soft
// shadows and our weapon highlighting UI need the same fix to stop the ping-ponging in FG mode."
//
// What the audit found: nothing the mod draws is in the image AMD interpolates. Each eye's FG input
// is the eye's clean world (the game's target from before its UI pass, render/HudSplit.h), and the
// highlights, markers, gadget meshes, sparks, fire, the game's world prompts (xr/WorldUi.h) and the
// comfort vignette are drawn on the headset's thread (xr/HeadTracking.cpp, the eyes' loop) over
// whichever image the eye shows, real or made. But they were drawn from the NEWER real image's data
// (capture::RenderedView: each projected with that image's camera), while a made frame shows the
// world halfway between the eye's two real images and is posed halfway too (FsrFrameGen.h Midway).
// So on every made frame each overlay was half a step ahead of the world under it (the camera's turn
// and move, and the thing's own move), and back on the next real image: back and forth at the
// headset's rate. The comfort vignette is fixed to the view, not the world, and the made frame's
// pose is as late for its time as the real one's, so it does not move (left as it is).
//
// The fix: over a made frame, each overlay is drawn halfway between where the eye's earlier real
// image had it and where the newer one has it, which is what AMD does with the world's pixels (the
// made frame is a pixel-space interpolation along the motion vectors). A thing the earlier image did
// not have (a new spark, a highlight that just came on), or one that moved too far to be the same,
// is moved by the camera's turn alone (CameraShift: the newer image's middle in the made frame).
// The game's world prompts are pixels of its UI pass, not things: they are moved by that shift too.
// A gadget mesh's light is still read where the newer image has it (it is read from that image).
//
// Pure: no Windows or D3D12 code. tests/game_fg_selftest.cpp checks it.

#include <cmath>
#include <cstdint>

#include "render/BoltMath.h"
#include "render/FgShadowHold.h"
#include "render/FlameMath.h"
#include "render/GadgetMeshData.h"
#include "render/GlowMath.h"
#include "render/PaperMath.h"
#include "render/RealmMath.h"
#include "render/SparkMath.h"

namespace tsv::fgoverlay {

// A thing that moved farther than this between the two images (in the image's Y units: 1 is the
// top edge) is taken for another one: moved by the camera's turn alone. A fast head turn moves a
// thing about 0.1 a real image at 30 a second; a parry's spark about 0.2.
inline constexpr float kMostStep = 0.35f;
// The earlier image this many pairs before the newer one at most (the headset's thread missed one
// now and then); farther apart, nothing is held.
inline constexpr uint64_t kMostGap = 4;

// Where the made frame is between the eye's two real images the headset has (0 the earlier, 1 the
// newer): the made frame is AMD's halfway between the eye's last two real images, so with `gap`
// pairs between the two the headset has, it is 1 - 0.5 / gap. Below 0: nothing to hold.
inline float MadeAt(uint64_t beforePair, uint64_t nowPair) {
    if (beforePair == 0 || nowPair <= beforePair) return -1.0f;
    const uint64_t gap = nowPair - beforePair;
    if (gap > kMostGap) return -1.0f;
    return 1.0f - 0.5f / static_cast<float>(gap);
}

inline float Mix(float a, float b, float t) { return a + (b - a) * t; }

// A camera (rows forward, left, up, position; game world, cm) between two, `t` of the way to `b`:
// the rows mixed and made square again (as FgShadowHold.h Halfway at 0.5).
inline void Between(const float a[16], const float b[16], float t, float out[16]) {
    float f[3], l[3], u[3];
    for (int i = 0; i < 3; ++i) {
        f[i] = Mix(a[i], b[i], t);
        l[i] = Mix(a[4 + i], b[4 + i], t);
        out[12 + i] = Mix(a[12 + i], b[12 + i], t);
    }
    const auto unit = [](float v[3]) {
        const float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (n > 1.0e-6f) {
            for (int i = 0; i < 3; ++i) v[i] /= n;
        }
    };
    unit(f);
    const float lf = l[0] * f[0] + l[1] * f[1] + l[2] * f[2];
    for (int i = 0; i < 3; ++i) l[i] -= lf * f[i];
    unit(l);
    u[0] = f[1] * l[2] - f[2] * l[1];
    u[1] = f[2] * l[0] - f[0] * l[2];
    u[2] = f[0] * l[1] - f[1] * l[0];
    const float same = u[0] * (a[8] + b[8]) + u[1] * (a[9] + b[9]) + u[2] * (a[10] + b[10]);
    if (same < 0.0f) {
        for (float& v : u) v = -v;
    }
    for (int i = 0; i < 3; ++i) {
        out[i] = f[i];
        out[4 + i] = l[i];
        out[8 + i] = u[i];
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}

// The camera's turn between the newer image and the made frame: where the newer image's middle is
// in the made frame, in the image's own units (x over tanH, y over tanV, up +; the whole image is
// -1..1 both ways). Everything far off moves by about this; near things by their own move too.
struct Shift {
    bool ok = false;
    float x = 0.0f;
    float y = 0.0f;
};

inline Shift CameraShift(const float before[16], const float now[16], float t, float tanH, float tanV) {
    Shift s;
    if (!(t >= 0.0f) || t > 1.0f || !(tanH > 0.01f) || !(tanV > 0.01f)) return s;
    float made[16];
    Between(before, now, t, made);
    const float* f = now;  // the newer image's forward
    const float ahead = made[0] * f[0] + made[1] * f[1] + made[2] * f[2];
    if (!(ahead > 0.1f)) return s;
    const float x = -(made[4] * f[0] + made[5] * f[1] + made[6] * f[2]) / (ahead * tanH);
    const float y = (made[8] * f[0] + made[9] * f[1] + made[10] * f[2]) / (ahead * tanV);
    if (!std::isfinite(x) || !std::isfinite(y) || std::fabs(x) > 1.0f || std::fabs(y) > 1.0f) return s;
    s.ok = true;
    s.x = x;
    s.y = y;
    return s;
}

// The shift in pixels of a w x h image (x right, y down), for an image drawn over it whole (the
// game's world prompts: xr/WorldUi.h).
inline void ShiftPixels(const Shift& s, float w, float h, float* dx, float* dy) {
    *dx = s.ok ? s.x * w * 0.5f : 0.0f;
    *dy = s.ok ? -s.y * h * 0.5f : 0.0f;
}

// What one made frame's overlays got (the 10 s line).
struct Counts {
    uint32_t held = 0;     // halfway between the two images
    uint32_t shifted = 0;  // by the camera's turn alone (new, or moved too far)
};

inline bool Near(float ax, float ay, float bx, float by) {
    const float dx = ax - bx, dy = ay - by;
    return dx * dx + dy * dy <= kMostStep * kMostStep;
}

// --- The highlights and markers (GlowMath.h: X in Y's units) -------------------------------------

inline void HoldGlow(const glow::Glow& before, const glow::Glow& now, float t, const Shift& s, float tanH,
                     float tanV, glow::Glow* out, Counts* n) {
    *out = now;
    if (!(now.strength > 0.0f)) return;
    // The same thing: its first point both images have is near.
    bool same = before.strength > 0.0f;
    if (same) {
        same = false;
        for (int i = 0; i < glow::kPoints; ++i) {
            if (before.point[i][3] > 0.0f && now.point[i][3] > 0.0f) {
                same = Near(before.point[i][0], before.point[i][1], now.point[i][0], now.point[i][1]);
                break;
            }
        }
    }
    const float dx = s.ok ? s.x * tanH / tanV : 0.0f;
    const float dy = s.ok ? s.y : 0.0f;
    for (int i = 0; i < glow::kPoints; ++i) {
        float* p = out->point[i];
        if (!(now.point[i][3] > 0.0f)) continue;
        if (same && before.point[i][3] > 0.0f) {
            for (int k = 0; k < 3; ++k) p[k] = Mix(before.point[i][k], now.point[i][k], t);
        } else {
            p[0] += dx;
            p[1] += dy;
        }
    }
    ++(same ? n->held : n->shifted);
}

// --- The sparks (SparkMath.h: X in Y's units) -----------------------------------------------------

inline void HoldSparks(const sparks::Shown& before, const sparks::Shown& now, float t, const Shift& s, float tanH,
                       float tanV, sparks::Shown* out, Counts* n) {
    *out = now;
    if (!(now.strength > 0.0f)) return;
    const bool burst = before.strength > 0.0f;
    const float dx = s.ok ? s.x * tanH / tanV : 0.0f;
    const float dy = s.ok ? s.y : 0.0f;
    if (now.flash[3] > 0.0f) {
        if (burst && before.flash[3] > 0.0f && Near(before.flash[0], before.flash[1], now.flash[0], now.flash[1])) {
            for (int k = 0; k < 3; ++k) out->flash[k] = Mix(before.flash[k], now.flash[k], t);
        } else {
            out->flash[0] += dx;
            out->flash[1] += dy;
        }
    }
    uint32_t held = 0, shifted = 0;
    for (int i = 0; i < sparks::kSparks; ++i) {
        if (!(now.look[i][1] > 0.0f)) continue;
        const float* b = before.streak[i];
        const float* w = now.streak[i];
        float* o = out->streak[i];
        if (burst && before.look[i][1] > 0.0f && Near(b[2], b[3], w[2], w[3])) {
            for (int k = 0; k < 4; ++k) o[k] = Mix(b[k], w[k], t);
            ++held;
        } else {
            o[0] += dx, o[1] += dy, o[2] += dx, o[3] += dy;
            ++shifted;
        }
    }
    ++(held >= shifted ? n->held : n->shifted);
}

// --- Chi-Homura's fire (FlameMath.h: X in Y's units) ---------------------------------------------

inline void HoldFlame(const flame::Shown& before, const flame::Shown& now, float t, const Shift& s, float tanH,
                      float tanV, flame::Shown* out, Counts* n) {
    *out = now;
    if (!(now.strength > 0.0f)) return;
    const bool was = before.strength > 0.0f;
    const float dx = s.ok ? s.x * tanH / tanV : 0.0f;
    const float dy = s.ok ? s.y : 0.0f;
    const bool core = was && Near(before.core[0], before.core[1], now.core[0], now.core[1]) &&
                      Near(before.core[2], before.core[3], now.core[2], now.core[3]);
    for (int k = 0; k < 4; ++k) {
        out->core[k] = core ? Mix(before.core[k], now.core[k], t) : now.core[k] + ((k & 1) ? dy : dx);
    }
    uint32_t held = core ? 1u : 0u, shifted = core ? 0u : 1u;
    for (int i = 0; i < flame::kTongues; ++i) {
        const float* b = before.tongue[i];
        const float* w = now.tongue[i];
        float* o = out->tongue[i];
        if (was && Near(b[0], b[1], w[0], w[1]) && Near(b[2], b[3], w[2], w[3])) {
            for (int k = 0; k < 4; ++k) o[k] = Mix(b[k], w[k], t);
            ++held;
        } else {
            o[0] += dx, o[1] += dy, o[2] += dx, o[3] += dy;
            ++shifted;
        }
    }
    ++(held >= shifted ? n->held : n->shifted);
}

// --- Ikazuchi's lightning (BoltMath.h: X in Y's units) -------------------------------------------
// Each segment says which piece of which jag it is (its key: the scene's, so the same in both
// eyes). The same piece in both images is put halfway; a new jag's (every 40 ms), or one the
// earlier image did not have, is as the newer image has it, moved by the camera's turn. Both eyes
// make the same choice, so a made frame's bolt is one bolt too.

inline void HoldBolt(const bolt::Shown& before, const bolt::Shown& now, float t, const Shift& s, float tanH,
                     float tanV, bolt::Shown* out, Counts* n) {
    *out = now;
    if (!(now.strength > 0.0f)) return;
    const bool was = before.strength > 0.0f;
    const float dx = s.ok ? s.x * tanH / tanV : 0.0f;
    const float dy = s.ok ? s.y : 0.0f;
    uint32_t held = 0, shifted = 0;
    for (int i = 0; i < bolt::kSegments; ++i) {
        if (!(now.look[i][1] > 0.0f)) continue;
        const float* b = before.seg[i];
        const float* w = now.seg[i];
        float* o = out->seg[i];
        if (was && before.look[i][1] > 0.0f && now.key[i] != 0 && before.key[i] == now.key[i]) {
            for (int k = 0; k < 4; ++k) o[k] = Mix(b[k], w[k], t);
            out->look[i][0] = Mix(before.look[i][0], now.look[i][0], t);
            ++held;
        } else {
            o[0] += dx, o[1] += dy, o[2] += dx, o[3] += dy;
            ++shifted;
        }
    }
    ++(held >= shifted ? n->held : n->shifted);
}

// --- Kanashibari's realm (RealmMath.h: X in Y's units) -------------------------------------------
// Its marks and sprites by index: the same scene (one a pair) gives the same order in both images
// while the bound are the same; a capsule of another body, or one moved too far, is shifted.

inline void HoldRealm(const realm::Shown& before, const realm::Shown& now, float t, const Shift& s, float tanH,
                      float tanV, realm::Shown* out, Counts* n) {
    *out = now;
    if (!(now.strength > 0.0f)) return;
    const bool was = before.strength > 0.0f;
    const float dx = s.ok ? s.x * tanH / tanV : 0.0f;
    const float dy = s.ok ? s.y : 0.0f;
    uint32_t held = 0, shifted = 0;
    const int caps = now.capCount < 0 ? 0 : now.capCount > realm::kMostCaps ? realm::kMostCaps : now.capCount;
    const int hadCaps = before.capCount < 0 ? 0 : before.capCount > realm::kMostCaps ? realm::kMostCaps : before.capCount;
    for (int i = 0; i < caps; ++i) {
        if (!(now.capLook[i][0] > 0.0f)) continue;
        const float* b = before.cap[i];
        const float* w = now.cap[i];
        float* o = out->cap[i];
        if (was && i < hadCaps && before.capLook[i][0] > 0.0f && before.capLook[i][1] == now.capLook[i][1] &&
            Near(b[0], b[1], w[0], w[1]) && Near(b[2], b[3], w[2], w[3])) {
            for (int k = 0; k < 4; ++k) o[k] = Mix(b[k], w[k], t);
            out->capLook[i][0] = Mix(before.capLook[i][0], now.capLook[i][0], t);
            ++held;
        } else {
            o[0] += dx, o[1] += dy, o[2] += dx, o[3] += dy;
            ++shifted;
        }
    }
    if (now.sun[3] > 0.0f) {
        if (was && before.sun[3] > 0.0f && Near(before.sun[0], before.sun[1], now.sun[0], now.sun[1])) {
            out->sun[0] = Mix(before.sun[0], now.sun[0], t);
            out->sun[1] = Mix(before.sun[1], now.sun[1], t);
        } else {
            out->sun[0] += dx;
            out->sun[1] += dy;
        }
    }
    const int sprites = now.particleCount < 0 ? 0
                        : now.particleCount > realm::kMostParticles ? realm::kMostParticles
                                                                    : now.particleCount;
    const int had = before.particleCount < 0 ? 0
                    : before.particleCount > realm::kMostParticles ? realm::kMostParticles
                                                                   : before.particleCount;
    for (int i = 0; i < sprites; ++i) {
        if (!(now.particleLook[i][2] > 0.0f)) continue;
        const float* b = before.particle[i];
        const float* w = now.particle[i];
        float* o = out->particle[i];
        if (was && i < had && before.particleLook[i][2] > 0.0f && before.particleLook[i][0] == now.particleLook[i][0] &&
            Near(b[0], b[1], w[0], w[1])) {
            o[0] = Mix(b[0], w[0], t);
            o[1] = Mix(b[1], w[1], t);
            o[2] = Mix(b[2], w[2], t);
            // The turn the short way round.
            float turn = w[3] - b[3];
            if (turn > realm::kPi) turn -= 2.0f * realm::kPi;
            if (turn < -realm::kPi) turn += 2.0f * realm::kPi;
            o[3] = b[3] + turn * t;
            ++held;
        } else {
            o[0] += dx, o[1] += dy;
            ++shifted;
        }
    }
    ++(held >= shifted ? n->held : n->shifted);
}

// --- The gadget meshes (GadgetMeshData.h: clip = row . (p, 1), w = row 3) -------------------------

// Where a shape's origin is in its image (x over tanH, y over tanV), false when behind the eye.
inline bool OriginAt(const gadgetmesh::Instance& m, float* x, float* y) {
    const float w = m.row[3][3];
    if (!(w > gadgetmesh::kNearCm)) return false;
    *x = m.row[0][3] / w;
    *y = m.row[1][3] / w;
    return std::isfinite(*x) && std::isfinite(*y);
}

inline void HoldMeshes(const gadgetmesh::Shown& before, const gadgetmesh::Shown& now, float t, const Shift& s,
                       float tanH, float tanV, gadgetmesh::Shown* out, Counts* n) {
    *out = now;
    const int count = now.count < 0 ? 0 : now.count > gadgetmesh::kMostShown ? gadgetmesh::kMostShown : now.count;
    const int had = before.count < 0 ? 0 : before.count > gadgetmesh::kMostShown ? gadgetmesh::kMostShown : before.count;
    const float aspect = tanH / tanV;
    for (int i = 0; i < count; ++i) {
        const gadgetmesh::Instance& w = now.item[i];
        gadgetmesh::Instance& o = out->item[i];
        float bx = 0, by = 0, wx = 0, wy = 0;
        const bool same = i < had && before.item[i].shape == w.shape && OriginAt(before.item[i], &bx, &by) &&
                          OriginAt(w, &wx, &wy) && Near(bx * aspect, by, wx * aspect, wy);
        if (same) {
            const gadgetmesh::Instance& b = before.item[i];
            for (int r = 0; r < 4; ++r) {
                for (int k = 0; k < 4; ++k) o.row[r][k] = Mix(b.row[r][k], w.row[r][k], t);
            }
            for (int k = 0; k < 3; ++k) o.eye[k] = Mix(b.eye[k], w.eye[k], t);
            // Its light (`light`, `spot`) as the newer image has it: the light is read from that image.
            ++n->held;
        } else if (s.ok) {
            for (int k = 0; k < 4; ++k) {
                o.row[0][k] += s.x * w.row[3][k];
                o.row[1][k] += s.y * w.row[3][k];
            }
            ++n->shifted;
        }
    }
}

// --- Gofu's paper talismans (PaperMath.h: clip x, y, w of four vectors a sheet) --------------------
// The same sheet by its seed (their order is far to near, so it changes as they circle).

inline void HoldPaper(const paper::Shown& before, const paper::Shown& now, float t, const Shift& s, float tanH,
                      float tanV, paper::Shown* out, Counts* n) {
    *out = now;
    if (!(now.strength > 0.0f)) return;
    const auto most = [](int count) { return count < 0 ? 0 : count > paper::kSheets ? paper::kSheets : count; };
    const int count = most(now.count);
    const int had = before.strength > 0.0f ? most(before.count) : 0;
    const float aspect = tanH / tanV;
    uint32_t held = 0, shifted = 0;
    for (int i = 0; i < count; ++i) {
        const paper::Item& w = now.item[i];
        paper::Item& o = out->item[i];
        const paper::Item* b = nullptr;
        for (int k = 0; k < had && !b; ++k) {
            if (before.item[k].look[2] == w.look[2]) b = &before.item[k];
        }
        const float bw = b ? b->at[0][2] : 0.0f, ww = w.at[0][2];
        if (b && bw > paper::kNearCm && ww > paper::kNearCm &&
            Near(b->at[0][0] / bw * aspect, b->at[0][1] / bw, w.at[0][0] / ww * aspect, w.at[0][1] / ww)) {
            for (int r = 0; r < 4; ++r) {
                for (int k = 0; k < 4; ++k) o.at[r][k] = Mix(b->at[r][k], w.at[r][k], t);
            }
            for (int k = 0; k < 2; ++k) o.look[k] = Mix(b->look[k], w.look[k], t);  // its fade, its burn
            ++held;
        } else {
            for (int r = 0; r < 4 && s.ok; ++r) {
                o.at[r][0] += s.x * w.at[r][2];
                o.at[r][1] += s.y * w.at[r][2];
            }
            ++shifted;
        }
    }
    ++(held >= shifted ? n->held : n->shifted);
}

// --- One view's overlays --------------------------------------------------------------------------

// What a made frame's overlays got, by kind (the 10 s line).
struct ViewCounts {
    Counts glows, sparks, flame, meshes, realm, papers, bolt;
    uint32_t cuts = 0;  // made frames across a cut: the overlays as the newer image has them
};

// `View` has the fields of capture::RenderedView (render/FrameCapture.h) these read: tanH, tanV,
// cameraKnown, camera, scabbard, gadget, dropped[], markers[], kiMarks[] and kiDigits[] (Ki sense's
// marks and the Ki over them, game/KiSense.h; fix/ki-marks: before, a made frame showed the newer
// image's, half a step ahead: they shimmered), mount, meshes, sparks, flame, spirit[] and paper (the
// Spirit school's), jutsuFire and jutsuSpirit (Onibi's and Tsukumo's fire, held as Chi-Homura's),
// realm, bolt.
// `out` starts as `now` and gets the overlays held at `t`; the shift (also for the world prompts)
// is returned.
template <class View>
Shift HoldView(const View& before, const View& now, float t, View* out, ViewCounts* n) {
    *out = now;
    Shift s;
    if (!(t >= 0.0f) || t > 1.0f || !(now.tanH > 0.01f) || !(now.tanV > 0.01f)) return s;
    // fix/fg-holds-cuts: across a cut (Genjutsu's swap, a blink) the made frame is the newer image
    // (render/FgBodyHold.h), so its overlays are the newer image's.
    if (before.cameraKnown && now.cameraKnown && fgshadow::IsCut(before.camera, now.camera)) {
        ++n->cuts;
        return s;
    }
    if (before.cameraKnown && now.cameraKnown) s = CameraShift(before.camera, now.camera, t, now.tanH, now.tanV);
    // Two images drawn with other frusta (a zoom, the bow's aim) are not mixed.
    if (std::fabs(before.tanH - now.tanH) > 1.0e-3f || std::fabs(before.tanV - now.tanV) > 1.0e-3f) {
        View none = now;
        none.scabbard.strength = none.gadget.strength = none.mount.strength = 0.0f;
        for (auto& g : none.dropped) g.strength = 0.0f;
        for (auto& g : none.markers) g.strength = 0.0f;
        for (auto& g : none.kiMarks) g.strength = 0.0f;
        for (auto& g : none.kiDigits) g.strength = 0.0f;
        none.meshes.count = 0;
        none.sparks.strength = 0.0f;
        none.flame.strength = 0.0f;
        for (auto& f : none.spirit) f.strength = 0.0f;
        none.paper.strength = 0.0f;
        none.jutsuFire.strength = 0.0f;
        none.jutsuSpirit.strength = 0.0f;
        none.realm.strength = 0.0f;
        none.bolt.strength = 0.0f;
        return HoldView(none, now, t, out, n);
    }
    const float h = now.tanH, v = now.tanV;
    HoldGlow(before.scabbard, now.scabbard, t, s, h, v, &out->scabbard, &n->glows);
    HoldGlow(before.gadget, now.gadget, t, s, h, v, &out->gadget, &n->glows);
    HoldGlow(before.mount, now.mount, t, s, h, v, &out->mount, &n->glows);
    constexpr int kDropped = static_cast<int>(sizeof(now.dropped) / sizeof(now.dropped[0]));
    constexpr int kMarkers = static_cast<int>(sizeof(now.markers) / sizeof(now.markers[0]));
    for (int i = 0; i < kDropped; ++i) HoldGlow(before.dropped[i], now.dropped[i], t, s, h, v, &out->dropped[i], &n->glows);
    for (int i = 0; i < kMarkers; ++i) HoldGlow(before.markers[i], now.markers[i], t, s, h, v, &out->markers[i], &n->glows);
    // Ki sense's marks and their digits: each enemy keeps its place (KiSense.h Places), so a place's two
    // images are the same mark.
    constexpr int kKiMarks = static_cast<int>(sizeof(now.kiMarks) / sizeof(now.kiMarks[0]));
    constexpr int kKiDigits = static_cast<int>(sizeof(now.kiDigits) / sizeof(now.kiDigits[0]));
    for (int i = 0; i < kKiMarks; ++i) HoldGlow(before.kiMarks[i], now.kiMarks[i], t, s, h, v, &out->kiMarks[i], &n->glows);
    for (int i = 0; i < kKiDigits; ++i) HoldGlow(before.kiDigits[i], now.kiDigits[i], t, s, h, v, &out->kiDigits[i], &n->glows);
    HoldSparks(before.sparks, now.sparks, t, s, h, v, &out->sparks, &n->sparks);
    HoldFlame(before.flame, now.flame, t, s, h, v, &out->flame, &n->flame);
    // The Spirit school's lights (the jutsu's talismans and soul flames): the flame's own hold.
    constexpr int kSpirit = static_cast<int>(sizeof(now.spirit) / sizeof(now.spirit[0]));
    for (int i = 0; i < kSpirit; ++i) HoldFlame(before.spirit[i], now.spirit[i], t, s, h, v, &out->spirit[i], &n->flame);
    HoldPaper(before.paper, now.paper, t, s, h, v, &out->paper, &n->papers);
    HoldFlame(before.jutsuFire, now.jutsuFire, t, s, h, v, &out->jutsuFire, &n->flame);
    HoldFlame(before.jutsuSpirit, now.jutsuSpirit, t, s, h, v, &out->jutsuSpirit, &n->flame);
    HoldRealm(before.realm, now.realm, t, s, h, v, &out->realm, &n->realm);
    HoldBolt(before.bolt, now.bolt, t, s, h, v, &out->bolt, &n->bolt);
    HoldMeshes(before.meshes, now.meshes, t, s, h, v, &out->meshes, &n->meshes);
    return s;
}

}  // namespace tsv::fgoverlay
