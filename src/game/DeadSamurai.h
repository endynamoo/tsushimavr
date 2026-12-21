#pragma once

// The dead samurai and the weapons beside it, at the spirit start (docs/SPIRIT-CREATOR.md stage B;
// the owner, 2026-12-18: "we put their starting weapons with a dead jin nearby (ship this off)").
// spirit_creator.txt's `body` and `weapons` words (SpiritCreator.h Config), both left out unless the
// file says so.
//
// The body: the game's own lying samurai body (corpse_samurai_<a|b>_face_<down|up>_a_geom: static,
// already posed meshes of gapack_meshes.psarc), read from the player's install at runtime as the
// inventory v2 reads an item (ItemModelLoad.h; nothing of the game's in the repo), turned into the
// gadget painter's vertices (render/GadgetMeshData.h kDeadBody, SetRuntimeShape) and drawn by the mod
// over the game's image: both eyes from one place in the world (native stereo: each eye projects it
// with its own camera), lit by the game's sun and the image's light there (GadgetShade.h), hidden by
// the game's depth, never in the game's collision. No texture: each part has a colour of its own
// (PartColour, a guess).
//
// Where: a few metres from the samurai, the way the player looks first (the gaze at the moment's
// ask), else turned 45 degrees at a time; each try is three rays straight down (the body's middle and
// its two ends) that must meet ground, not water, near his feet's height and flat enough.
//
// The weapons: the katana and the tanto dropped from just above the ground between the samurai and
// the body; they fall and land as a dropped blade does (the three-ray landing) and are Dropped: the
// pick-up and the force pull take them, the finder marks them. Until then the samurai has none to
// draw (the katana's scabbard and the tanto's sheath stay on the belt, empty). The game's save is not
// touched: the game's katana and tanto stay its own (CameraProbe.cpp, NativeDraw.h PlaceDropped).
//
// Pure: no game, Windows or D3D code (dead_samurai_selftest). The game side: DeadSamuraiGame.cpp.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "game/ItemModel.h"
#include "render/FlameMath.h"
#include "render/GadgetMeshData.h"

namespace tsv::deadsamurai {

namespace gm = tsv::gadgetmesh;

inline constexpr float kPi = 3.14159265f;
inline constexpr int kCandidates = 8;            // headings tried, 45 degrees apart
inline constexpr float kRayAboveCm = 150.0f;     // the rays start this far above his feet
inline constexpr float kRayBelowCm = 300.0f;     // and end this far below them
inline constexpr float kMostFromFeetCm = 80.0f;  // a ground this far above or below his feet: not there
inline constexpr float kMostSpreadCm = 30.0f;    // the three rays' heights at most this far apart
inline constexpr float kSinkCm = 3.0f;           // the body sits this far into the ground
inline constexpr float kWeaponDropCm = 35.0f;    // the blades start this far above the ground
inline constexpr float kMostShownCm = 6000.0f;   // not drawn farther than this from the eye (was 150 m: the
                                                 // owner's bout 407 drew him every image from 56 m away)
// Its own game-depth bias (gm::Placed::depthBias): 2 cm and 0.4 cm a metre off, not game_depth.txt's 12 cm
// (made for the gadgets on his own arms): grass, stones and the ground in front of him hide him (bout 407:
// "does not cull in relation to the correct geometry").
inline constexpr float kBodyBiasCm = 2.0f;
inline constexpr float kBodyBiasPerMetreCm = 0.4f;
inline constexpr int kMostTriangles = 40000;     // the finest detail class within this
inline constexpr int kWater = 6, kPuddle = 21;   // WeaponPhysics.h kSurfaces

// The headings tried (radians): the gaze first, then 45, -45, 90, -90, 135, -135 and 180 degrees off it.
inline void Headings(float gaze, float out[kCandidates]) {
    static constexpr int kSteps[kCandidates] = {0, 1, -1, 2, -2, 3, -3, 4};
    for (int i = 0; i < kCandidates; ++i) out[i] = gaze + static_cast<float>(kSteps[i]) * (kPi / 4.0f);
}

// A heading's forward (away from the samurai) and across (to the right of it), on the ground.
struct Frame {
    float forward[3] = {1.0f, 0.0f, 0.0f};
    float across[3] = {0.0f, -1.0f, 0.0f};
};
inline Frame FrameOf(float heading) {
    Frame f;
    f.forward[0] = std::cos(heading);
    f.forward[1] = std::sin(heading);
    f.forward[2] = 0.0f;
    f.across[0] = std::sin(heading);
    f.across[1] = -std::cos(heading);
    f.across[2] = 0.0f;
    return f;
}

// The three rays' places (xy) for a heading: the body's middle, `distance` ahead of his feet, and its
// two ends `half` along `across` (the body lies across the way he looks: seen whole).
inline void RaySpots(const float feet[3], float heading, float distance, float half, float out[3][2]) {
    const Frame f = FrameOf(heading);
    const float mid[2] = {feet[0] + f.forward[0] * distance, feet[1] + f.forward[1] * distance};
    out[0][0] = mid[0];
    out[0][1] = mid[1];
    for (int k = 0; k < 2; ++k) {
        out[1][k] = mid[k] + f.across[k] * half;
        out[2][k] = mid[k] - f.across[k] * half;
    }
}

// One ray's answer.
struct Ground {
    bool hit = false;
    float z = 0.0f;
    int surface = -1;
};

// The ground for the body from its three rays: the middle's height. False (`why`) when a ray met
// nothing, met water, met a ground too far above or below his feet, or the three are not flat enough.
inline bool Usable(const Ground g[3], float feetZ, float* z, const char** why) {
    float lo = 1.0e30f, hi = -1.0e30f;
    for (int i = 0; i < 3; ++i) {
        if (!g[i].hit || !std::isfinite(g[i].z)) return (*why = "a ray met no ground", false);
        if (g[i].surface == kWater || g[i].surface == kPuddle) return (*why = "water", false);
        if (std::fabs(g[i].z - feetZ) > kMostFromFeetCm) return (*why = "the ground is too far above or below the feet", false);
        lo = std::min(lo, g[i].z);
        hi = std::max(hi, g[i].z);
    }
    if (hi - lo > kMostSpreadCm) return (*why = "not flat enough", false);
    *z = g[0].z;
    *why = "";
    return true;
}

// Where everything lies: the body's place and axes (its X across the way he looks, Y away from him,
// Z up), and the two blades' starting places (rows x, y, z, place: the game's frames, as
// nativesword::Rigid wants; the blade along its Z), just above the ground between him and the body.
struct Layout {
    bool known = false;
    float heading = 0.0f;
    float groundZ = 0.0f;
    float origin[3] = {};
    float x[3] = {1.0f, 0.0f, 0.0f};
    float y[3] = {0.0f, 1.0f, 0.0f};
    float z[3] = {0.0f, 0.0f, 1.0f};
    float katana[16] = {};
    float tanto[16] = {};
};

inline void SetFrame(float m[16], const float x[3], const float y[3], const float z[3], const float at[3]) {
    for (int k = 0; k < 3; ++k) {
        m[k] = x[k];
        m[4 + k] = y[k];
        m[8 + k] = z[k];
        m[12 + k] = at[k];
    }
    m[3] = m[7] = m[11] = 0.0f;
    m[15] = 1.0f;
}

inline Layout Lay(const float feet[3], float heading, float distance, float groundZ) {
    Layout l;
    const Frame f = FrameOf(heading);
    const float up[3] = {0.0f, 0.0f, 1.0f};
    l.known = true;
    l.heading = heading;
    l.groundZ = groundZ;
    for (int k = 0; k < 3; ++k) {
        l.origin[k] = feet[k] + f.forward[k] * distance;
        l.x[k] = f.across[k];
        l.y[k] = f.forward[k];
        l.z[k] = up[k];
    }
    l.origin[2] = groundZ - kSinkCm;
    // The katana nearer him and to the right, along the body; the tanto to the left, pointing at it.
    float at[3];
    for (int k = 0; k < 3; ++k) at[k] = l.origin[k] - f.forward[k] * 75.0f + f.across[k] * 25.0f;
    at[2] = groundZ + kWeaponDropCm;
    SetFrame(l.katana, f.forward, up, f.across, at);  // forward x up = across
    for (int k = 0; k < 3; ++k) at[k] = l.origin[k] - f.forward[k] * 65.0f - f.across[k] * 45.0f;
    at[2] = groundZ + kWeaponDropCm;
    SetFrame(l.tanto, up, f.across, f.forward, at);  // up x across = forward
    return l;
}

// The blades moved clear of a fallen body (FallenRagdoll.h): `nearY` the body's edge toward the samurai (its
// frame's Y, cm; negative), each blade dropped from kWeaponDropCm over its own ground (`katanaGround`,
// `tantoGround`: world z). Their frames are kept; they only move further toward the samurai when the body
// reaches past their usual places.
inline void LayBlades(Layout* l, float nearY, float katanaGround, float tantoGround) {
    const float ky = std::min(-75.0f, nearY - 25.0f), ty = std::min(-65.0f, nearY - 20.0f);
    for (int k = 0; k < 2; ++k) {
        l->katana[12 + k] = l->origin[k] + l->y[k] * ky + l->x[k] * 25.0f;
        l->tanto[12 + k] = l->origin[k] + l->y[k] * ty - l->x[k] * 45.0f;
    }
    l->katana[14] = katanaGround + kWeaponDropCm;
    l->tanto[14] = tantoGround + kWeaponDropCm;
}

// The body for the painter (shape kDeadBody).
inline gm::Placed BodyPlaced(const Layout& l) {
    gm::Placed p;
    p.shape = gm::kDeadBody;
    for (int k = 0; k < 3; ++k) {
        p.origin[k] = l.origin[k];
        p.x[k] = l.x[k];
        p.y[k] = l.y[k];
        p.z[k] = l.z[k];
    }
    p.depthBias[0] = kBodyBiasCm;
    p.depthBias[1] = kBodyBiasPerMetreCm;
    return p;
}

// Drawn only within kMostShownCm of the eye (the shore; nothing far off costs the GPU).
inline bool InSight(const Layout& l, const float eye[3]) {
    if (!l.known) return false;
    const float d[3] = {eye[0] - l.origin[0], eye[1] - l.origin[1], eye[2] - l.origin[2]};
    const float d2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    return std::isfinite(d2) && d2 <= kMostShownCm * kMostShownCm;
}

// Whether an image draws him (`camera` rows forward, left, up, the eye; its half-angle tangents): within
// kMostShownCm and his ball (his origin, `radiusCm`: his farthest vertex, his shade on the ground
// included) in its view. Else why not.
enum class Sight { kDrawn, kFar, kOutOfView };
inline Sight BodySight(const Layout& l, float radiusCm, const float camera[16], float tanH, float tanV) {
    if (!InSight(l, camera + 12)) return Sight::kFar;
    return gm::SphereInView(l.origin, radiusCm, camera, tanH, tanV) ? Sight::kDrawn : Sight::kOutOfView;
}

// What a respawn (the samurai alive again after a death) does to the body (the owner, bout 407: "it should
// only spawn during the spirit start and not every time you respawn but this is a good way to test it"):
// shipped, the body is the spirit start's alone and goes at the first respawn after it (he had respawned
// beside it, on the shore, so it looked laid there again); spirit_creator.txt `test` lays it again beside
// the samurai at every respawn, to test it.
enum class AtRespawn { kNothing, kClear, kLayAgain };
inline AtRespawn OnRespawn(bool test, bool bodyOn, bool laid) {
    if (!bodyOn) return AtRespawn::kNothing;
    if (test) return AtRespawn::kLayAgain;
    return laid ? AtRespawn::kClear : AtRespawn::kNothing;
}
inline const char* AtRespawnName(AtRespawn a) {
    return a == AtRespawn::kClear ? "cleared (the body is the spirit start's alone)"
           : a == AtRespawn::kLayAgain ? "laid again beside the samurai (TEST: spirit_creator.txt test)"
                                        : "nothing";
}

// Each part's colour (sRGB, as the painter draws a vertex's colour): a guess, no texture is read. The
// game's lying bodies are cut by region (torso, legs, arms, head: dead_samurai_selftest --install
// prints them), in an order that differs between meshes: a small compact part (the head) is skin and
// hair, the others take dark lacquered armour, faded indigo cloth and worn leather in turn.
inline void PartColour(int part, float c[3]) {
    static constexpr float kColours[3][3] = {{0.17f, 0.14f, 0.12f}, {0.20f, 0.22f, 0.29f}, {0.30f, 0.22f, 0.16f}};
    const float* k = kColours[(part % 3 + 3) % 3];
    for (int i = 0; i < 3; ++i) c[i] = k[i];
}
inline constexpr float kSkin[3] = {0.42f, 0.32f, 0.26f};
inline constexpr float kHeadShare = 0.15f;   // a part with less of the triangles than this,
inline constexpr float kHeadMostCm = 45.0f;  // and no side longer than this, is the head

struct BodyInfo {
    int triangles = 0;
    float length = 0.0f, width = 0.0f, height = 0.0f;  // its box, cm (length along its X)
    bool turned = false;  // the mesh's longest side was its Y: turned a quarter about Z
};

// The painter's vertices (three a triangle) from the model: its box's middle at 0 across and along,
// its lowest point at Z 0, its longest side along X (a quarter turn about Z if it was Y), each part's
// colour (`partEnds`: the model's index count after each part; empty: one part). False when empty
// or too big.
inline bool BuildBody(const itemmodel::Model& m, const std::vector<uint32_t>& partEnds,
                      std::vector<gm::Vertex>* out, BodyInfo* info) {
    out->clear();
    if (m.Empty() || m.index.size() > gm::kMostRuntimeVertices) return false;
    const float ext[3] = {m.hi[0] - m.lo[0], m.hi[1] - m.lo[1], m.hi[2] - m.lo[2]};
    const float mid[2] = {0.5f * (m.lo[0] + m.hi[0]), 0.5f * (m.lo[1] + m.hi[1])};
    const bool turned = ext[1] > ext[0];
    info->turned = turned;
    info->length = turned ? ext[1] : ext[0];
    info->width = turned ? ext[0] : ext[1];
    info->height = ext[2];
    // A quarter turn about Z (x, y) -> (y, -x): a rotation, so the normals turn the same way.
    const auto place = [&](const float* p, float* q) {
        const float x = p[0] - mid[0], y = p[1] - mid[1];
        q[0] = turned ? y : x;
        q[1] = turned ? -x : y;
        q[2] = p[2] - m.lo[2];
    };
    const auto turn = [&](const float* n, float* q) {
        q[0] = turned ? n[1] : n[0];
        q[1] = turned ? -n[0] : n[1];
        q[2] = n[2];
    };
    // The parts' colours: the head's skin, the rest in turn.
    const size_t parts = partEnds.empty() ? 1 : partEnds.size();
    std::vector<std::array<float, 3>> colours(parts);
    int other = 0;
    for (size_t k = 0; k < parts; ++k) {
        const uint32_t from = k == 0 ? 0u : partEnds[k - 1];
        const uint32_t to = partEnds.empty() ? static_cast<uint32_t>(m.index.size())
                                             : std::min<uint32_t>(partEnds[k], static_cast<uint32_t>(m.index.size()));
        float lo[3] = {1.0e30f, 1.0e30f, 1.0e30f}, hi[3] = {-1.0e30f, -1.0e30f, -1.0e30f};
        for (uint32_t i = from; i < to; ++i) {
            const uint32_t v = m.index[i];
            if (3u * v + 2u >= m.p.size()) continue;
            for (int c = 0; c < 3; ++c) {
                lo[c] = std::min(lo[c], m.p[3u * v + c]);
                hi[c] = std::max(hi[c], m.p[3u * v + c]);
            }
        }
        const float most = std::max({hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]});
        const bool head = parts > 1 && to > from &&
                          static_cast<float>(to - from) < kHeadShare * static_cast<float>(m.index.size()) &&
                          most <= kHeadMostCm;
        if (head) {
            for (int c = 0; c < 3; ++c) colours[k][c] = kSkin[c];
        } else {
            PartColour(other++, colours[k].data());
        }
    }
    out->reserve(m.index.size());
    size_t part = 0;
    for (size_t i = 0; i < m.index.size(); ++i) {
        while (part + 1 < parts && i >= partEnds[part]) ++part;
        const uint32_t v = m.index[i];
        if (3u * v + 2u >= m.p.size() || 3u * v + 2u >= m.n.size()) return (out->clear(), false);
        gm::Vertex x{};
        place(&m.p[3u * v], x.p);
        turn(&m.n[3u * v], x.n);
        for (int k = 0; k < 3; ++k) x.c[k] = colours[part][k];
        x.m = 0.0f;
        out->push_back(x);
    }
    info->triangles = static_cast<int>(out->size() / 3);
    return true;
}

// --- The beat after Rise (stage C) -----------------------------------------------------------------------

// The samurai's spirit leaving the body: pale spirit fire (the onryō's "spirit" ramp, as Tsukumo's wisps)
// rising from along the body for kWakeSeconds after Rise, while the game's spawn-in sound plays at the
// body (the cue to look there; the blades lying beside it carry the finder's marks).
inline constexpr float kWakeSeconds = 6.0f;
inline constexpr int kWakeTongues = 5;

// The wake's tongues `seconds` after it began, along the body (`half`: half its length, along the
// layout's X): their brightness rises over the first second, holds, and fades over the last 2.5 s;
// they grow from 30 to 150 cm high. Returns how many (0: over, or before it began).
inline int WakeTongues(const Layout& l, float half, float seconds, flame::Tongue out[kWakeTongues]) {
    if (!l.known || !(seconds >= 0.0f) || seconds >= kWakeSeconds) return 0;
    const float in = std::min(1.0f, seconds / 1.0f);
    const float outFade = std::min(1.0f, (kWakeSeconds - seconds) / 2.5f);
    const float envelope = in * outFade;
    const float grow = std::min(1.0f, seconds / 4.0f);
    const float reach = std::max(20.0f, std::min(half, 120.0f)) * 0.75f;
    for (int i = 0; i < kWakeTongues; ++i) {
        const float along = kWakeTongues > 1 ? static_cast<float>(i) / (kWakeTongues - 1) : 0.5f;
        const float offset = (along * 2.0f - 1.0f) * reach;
        flame::Tongue& t = out[i];
        t = flame::Tongue();
        for (int k = 0; k < 3; ++k) t.at[k] = l.origin[k] + l.x[k] * offset + l.z[k] * 15.0f;
        t.height = 30.0f + 120.0f * grow * (0.7f + 0.3f * std::sin(1.7f * i + 0.5f));
        t.radius = 13.0f + 3.0f * (i % 2);
        t.bright = 0.8f * envelope;
        t.seed = 1.37f * static_cast<float>(i + 1);
        t.along = along;
        t.ember = 0.3f * envelope;
    }
    return kWakeTongues;
}

}  // namespace tsv::deadsamurai
