#pragma once

// A holding hand in the gadget meshes' depth (the owner, 2026-12-16, in the headset: "Kunai Z
// depth buffer needs to be implemented - currently it doesn't respect VRIK depth and game depth;
// looks flat"). No game code here: tests/gadget_mesh_selftest.cpp checks it.
//
// The meshes are drawn over the game's image with a depth of their own; the game's depth hides a
// pixel only when the game's surface is in front of it by more than its bias (game_depth.txt, 3 cm,
// as Jin's hand moves between the game's frame and the meshes'), and the stand-ins of his arms
// are left out where the game's depth is used. A finger is under 2 cm thick: a kunai between the
// fingers, or the handle in the fist, was drawn over the fingers in front of it.
//
// Now a hand that holds what the meshes draw (a gadget, kunai held together, extra arrows) has
// its five fingers in the meshes' own depth, drawn first and never seen (GadgetMeshData.h
// kOccluderFinger): each bone a tube from joint to joint (and on to the tip), a little past each
// joint so the bones meet, as thick as the game's finger. The fingers are the IK's own, as posed
// (game/CameraProbe.cpp PublishHandSlots reads them after the fingers are posed, kept in the
// frame of the hand's target, and MeasureGadgets puts them on the next image's target, as the
// slots between the fingers). So a kunai behind a finger is hidden there and one in front of it
// shows: the hand and what it holds are posed together, whatever the game's depth says.
//
// And the fist's shade on what it holds (render/GadgetShade.h FistOcclusion, FistShadow): a
// sphere at the shape's grip (HoldIn).

#include <cmath>
#include <cstring>

#include "render/GadgetMeshData.h"

namespace tsv::handdepth {

inline constexpr int kFingers = 5;      // index, middle, ring, little, thumb (FingerPose.h)
inline constexpr int kPoints = 4;       // a finger's three joints and its tip
inline constexpr float kTipCm = 2.0f;   // FingerPose.h kTip
inline constexpr float kFingerCm = 0.95f;  // FingerPose.h kRadius (0.8) and the glove
inline constexpr float kThumbCm = 1.1f;
inline constexpr float kPastJoint = 0.5f;  // of the radius, each bone runs on past its joints
inline constexpr float kFistCm = 4.0f;     // a fist round a handle
inline constexpr float kPinchCm = 3.0f;    // fingers round an arrow's shaft
inline constexpr float kFarthestCm = 25.0f;  // a finger's point this far from the wrist is not one

inline float Radius(int finger) { return finger == kFingers - 1 ? kThumbCm : kFingerCm; }

// The tip past the last joint at `joint`, whose matrix's X row is `m[0..2]`: away from the hand
// along X on the left hand, against it on the right (FingerPose.h Read).
inline void Tip(const float joint[3], const float* m, int side, float out[3]) {
    const float s = side == 0 ? 1.0f : -1.0f;
    for (int k = 0; k < 3; ++k) out[k] = joint[k] + s * m[k] * kTipCm;
}

inline float Distance(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

// The fingers in the hand's target frame (the wrist at 0): every point finite and within
// kFarthestCm of the wrist, each bone 0.3 to 8 cm long.
inline bool ChainsSane(const float chains[kFingers][kPoints][3]) {
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    for (int f = 0; f < kFingers; ++f) {
        for (int j = 0; j < kPoints; ++j) {
            for (int k = 0; k < 3; ++k) {
                if (!std::isfinite(chains[f][j][k])) return false;
            }
            if (Distance(chains[f][j], zero) > kFarthestCm) return false;
            if (j > 0) {
                const float l = Distance(chains[f][j - 1], chains[f][j]);
                if (!(l >= 0.3f && l <= 8.0f)) return false;
            }
        }
    }
    return true;
}

// A bone as the tube's placement (GadgetMeshData.h: radius 1, Z 0 to 1): from `a` to `b`, a
// little past each, `radius` thick. False for a bone of no length.
struct Bone {
    float origin[3] = {};
    float x[3] = {};
    float y[3] = {};
    float z[3] = {};
};

inline bool BoneFrom(const float a[3], const float b[3], float radius, Bone* out) {
    const float length = Distance(a, b);
    if (!(length > 0.05f) || !std::isfinite(length) || !(radius > 0.0f)) return false;
    const float u[3] = {(b[0] - a[0]) / length, (b[1] - a[1]) / length, (b[2] - a[2]) / length};
    const float past = kPastJoint * radius;
    // Any two axes square to it.
    float h[3] = {0.0f, 0.0f, 1.0f};
    if (std::fabs(u[2]) > 0.9f) {
        h[0] = 1.0f;
        h[2] = 0.0f;
    }
    float x[3] = {h[1] * u[2] - h[2] * u[1], h[2] * u[0] - h[0] * u[2], h[0] * u[1] - h[1] * u[0]};
    const float xl = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
    for (int k = 0; k < 3; ++k) x[k] /= xl;
    const float y[3] = {u[1] * x[2] - u[2] * x[1], u[2] * x[0] - u[0] * x[2], u[0] * x[1] - u[1] * x[0]};
    for (int k = 0; k < 3; ++k) {
        out->origin[k] = a[k] - u[k] * past;
        out->z[k] = u[k] * (length + 2.0f * past);
        out->x[k] = x[k] * radius;
        out->y[k] = y[k] * radius;
    }
    return true;
}

// A shape held in a fist (placed in the world already): the fist round its 0.
inline void HoldIn(gadgetmesh::Placed* p, float radius) {
    std::memcpy(p->fist, p->origin, sizeof(p->origin));
    p->fist[3] = radius;
}

}  // namespace tsv::handdepth
