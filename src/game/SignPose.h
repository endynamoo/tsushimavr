#pragma once

// Jin's hands in the seal stance (HandSigns.h, docs/JUTSU.md "Sign poses"). The owner,
// 2026-12-11: "The hands should be interlocked together for the initial, and then you can kind
// of just move the fingers around ... whichever direction the player turns the controller, just
// change ... the palm that turns, change that palm's direction. So you can do them independently
// and just make them do like really rigid, defined shapes that are symmetrical so that they can
// fit into each other."
//
// - The stance with no sign: both hands CLASPED, the fingers interlaced round the back of the
//   other hand, the thumbs side by side.
// - Each hand on its own: its palm is held at its baseline (the turn it had when the stance
//   began) tipped by exactly its sign's step (bin x step: 0, +90 or -90 with the beta's table),
//   not by the controller's own turn, and snaps to the next step in kSnapS once the recognizer
//   puts it there. Its fingers take the shape of the sign the two hands make now (ShapesFor).
// - The shapes are bends in each hand's own joints (FingerPose.h: + closes, on both hands), so a
//   shape on the left hand is the mirror image of the same shape on the right; a sign made by
//   both hands the same way gives both the same shape, and they fit together.
// - The stance over: everything eases back to the hands as they were, in kSnapS.
//
// Pure: tests/sign_pose_selftest.cpp. The palms on the XR thread (xr/HeadTracking.cpp), the
// fingers on the game's (CameraProbe.cpp PoseFingers).

#include <cmath>
#include <cstring>

#include "game/FingerPose.h"
#include "game/HandSigns.h"

namespace tsv::signpose {

inline constexpr float kSnapS = 0.08f;  // s: a palm's snap, a shape's change, in and out

// The shapes. Names are the mod's own.
enum class Shape : int {
    Clasp,    // the stance: fingers interlaced round the other hand's back, thumbs side by side
    Wall,     // the hand that stays upright while the other tips: flat, for it to press on
    Blade,    // index and middle straight together, ring and little closed, thumb over them
    Ring,     // index curled to meet the thumb's tip, the other three straight
    Veil,     // all four straight and together, slightly cupped, thumb folded into the palm
    Lantern,  // index straight, the other three closed, the thumb straight up
    Fang,     // index and little straight, middle and ring closed under the thumb
    Hook,     // all four hooked at the middle joints, so two hands lock into each other
    Muzzle,   // all four bent square at the knuckles and straight after, thumb straight under
    Count
};
inline constexpr int kShapes = static_cast<int>(Shape::Count);

inline const char* ShapeName(Shape s) {
    switch (s) {
        case Shape::Clasp: return "CLASP (fingers interlaced, thumbs side by side)";
        case Shape::Wall: return "WALL (flat, the other hand presses on it)";
        case Shape::Blade: return "BLADE (index and middle straight, the rest closed)";
        case Shape::Ring: return "RING (index to the thumb, the rest straight)";
        case Shape::Veil: return "VEIL (four straight together, thumb folded in)";
        case Shape::Lantern: return "LANTERN (index straight, thumb up, the rest closed)";
        case Shape::Fang: return "FANG (index and little straight, middle and ring closed)";
        case Shape::Hook: return "HOOK (four hooked, the hands locked together)";
        case Shape::Muzzle: return "MUZZLE (four bent square at the knuckles)";
        default: return "?";
    }
}

// Degrees each joint is bent: index, middle, ring, little, thumb; each from the knuckle out.
// Within FingerPose.h's kMostBend (closing) and kMostBack (past straight) for every joint.
inline constexpr float kBends[kShapes][fingers::kFingers][3] = {
    // Clasp: each finger wraps the back of the other hand, a little more toward the little
    // finger, as a clasp does; the thumbs nearly straight, pressed side by side.
    {{50, 40, 20}, {52, 42, 20}, {54, 44, 22}, {56, 46, 24}, {6, 4, 4}},
    // Wall
    {{2, 4, 2}, {2, 4, 2}, {2, 4, 2}, {2, 4, 2}, {10, 5, 5}},
    // Blade
    {{0, 2, 0}, {0, 2, 0}, {78, 92, 58}, {80, 94, 60}, {26, 32, 38}},
    // Ring
    {{45, 60, 35}, {5, 6, 3}, {8, 8, 4}, {10, 10, 5}, {20, 25, 30}},
    // Veil
    {{12, 10, 6}, {12, 10, 6}, {12, 10, 6}, {12, 10, 6}, {28, 34, 38}},
    // Lantern
    {{0, 0, 0}, {78, 92, 58}, {80, 94, 60}, {80, 95, 61}, {0, 0, 0}},
    // Fang
    {{0, 2, 0}, {78, 92, 58}, {80, 94, 60}, {0, 2, 0}, {26, 32, 38}},
    // Hook
    {{0, 90, 55}, {0, 90, 55}, {0, 90, 55}, {0, 90, 55}, {15, 20, 20}},
    // Muzzle
    {{70, 5, 3}, {70, 5, 3}, {70, 5, 3}, {70, 5, 3}, {0, 0, 0}}};

// A hand's state from its sign angle (degrees): +1 tipped forward (45..135), -1 back, else 0
// (upright, or turned right round).
inline int StateOf(float degrees) {
    if (!std::isfinite(degrees)) return 0;
    const float a = std::fabs(degrees);
    if (a < 45.0f || a > 135.0f) return 0;
    return degrees > 0.0f ? 1 : -1;
}

struct Pair {
    Shape left;
    Shape right;
};

// The two hands' shapes for the sign (left state, right state), each -1, 0 or +1. The beta's
// spells (HandSigns.h kBetaTable): Ghost Host R+90, Chi-Homura L+90, Kemuri R-90, the guide
// L-90, Hachiman's Fury L-90R-90 then L+90R+90, the Spirit Dog L-90R+90, Genjutsu L+90R+90.
inline Pair ShapesFor(int left, int right) {
    left = left > 0 ? 1 : left < 0 ? -1 : 0;
    right = right > 0 ? 1 : right < 0 ? -1 : 0;
    if (left == 0 && right == 0) return {Shape::Clasp, Shape::Clasp};
    if (left == 0) return {Shape::Wall, right > 0 ? Shape::Blade : Shape::Veil};
    if (right == 0) return {left > 0 ? Shape::Ring : Shape::Lantern, Shape::Wall};
    if (left == right) return left > 0 ? Pair{Shape::Hook, Shape::Hook} : Pair{Shape::Fang, Shape::Fang};
    return {Shape::Muzzle, Shape::Muzzle};  // one forward, one back: L-90R+90 and its mirror
}

// --- The palms (the XR thread) ------------------------------------------------------------

// Rises 0 -> 1 (or falls) over kSnapS, smoothstepped.
class Fade {
public:
    float Update(bool in, float dt) {
        if (dt >= 0.0f && dt <= 0.5f) {  // not NAN
            t_ = in ? std::fmin(1.0f, t_ + dt / kSnapS) : std::fmax(0.0f, t_ - dt / kSnapS);
        }
        return t_ * t_ * (3.0f - 2.0f * t_);
    }
    void Reset() { t_ = 0.0f; }

private:
    float t_ = 0.0f;
};

// An angle that snaps to its target over kSnapS (smoothstepped from where it was).
class Snap {
public:
    float Update(float target, float dt) {
        if (!std::isfinite(target)) target = 0.0f;
        if (target != to_) {
            from_ = value_;
            to_ = target;
            t_ = 0.0f;
        }
        if (dt >= 0.0f && dt <= 0.5f) t_ = std::fmin(1.0f, t_ + dt / kSnapS);
        const float s = t_ * t_ * (3.0f - 2.0f * t_);
        value_ = from_ + (to_ - from_) * s;
        return value_;
    }
    void Reset(float at = 0.0f) { value_ = from_ = to_ = at; t_ = 1.0f; }
    float value() const { return value_; }

private:
    float value_ = 0.0f, from_ = 0.0f, to_ = 0.0f, t_ = 1.0f;
};

// The pose for a palm: the baseline `q0` tipped by `degrees` about the hand's own X (the sign's
// convention, HandSigns.h Angle: +90 the fingertips forward), with nothing else of the
// controller's turn; then moved from the controller's `q` to it by `weight` (0 to 1).
inline bool Palm(const float q0[4], const float q[4], float degrees, float weight, float out[4]) {
    float a[4], b[4];
    if (!handsigns::Normalized(q0, a) || !handsigns::Normalized(q, b)) return false;
    const float w = weight > 0.0f ? std::fmin(1.0f, weight) : 0.0f;  // not NAN
    const float half = -0.5f * degrees / handsigns::kDegrees;  // twist = -angle
    const float tip[4] = {std::sin(half), 0.0f, 0.0f, std::cos(half)};
    float target[4];
    handsigns::Multiply(a, tip, target);
    float dot = 0.0f;
    for (int i = 0; i < 4; ++i) dot += target[i] * b[i];
    const float way = dot < 0.0f ? -1.0f : 1.0f;  // the short way round
    // Slerp, falling back to a straight blend when the two are almost one.
    const float c = std::fmin(1.0f, std::fabs(dot));
    const float theta = std::acos(c);
    float kb = 1.0f - w, kt = w;
    if (theta > 1.0e-4f) {
        const float s = std::sin(theta);
        kb = std::sin((1.0f - w) * theta) / s;
        kt = std::sin(w * theta) / s;
    }
    float mixed[4];
    for (int i = 0; i < 4; ++i) mixed[i] = b[i] * kb + target[i] * way * kt;
    return handsigns::Normalized(mixed, out);
}

// Both palms through the stance: each hand's shown angle (its bin x step, snapped) and how far
// the pose holds it (in on the stance, out after).
struct PalmsOut {
    float weight = 0.0f;
    float shown[2] = {0.0f, 0.0f};  // degrees
    int state[2] = {0, 0};          // -1, 0, +1 (StateOf the bin's angle)
    bool active = false;            // weight > 0
};

class Palms {
public:
    // `stance`: in the seal stance; `bin`: each hand's bin (HandSigns.h HandState::bin);
    // `step`: the table's step; `on`: hand_signs.txt's `poses`.
    PalmsOut Update(bool stance, bool on, const int bin[2], float step, float dt) {
        PalmsOut out;
        const bool in = stance && on;
        out.weight = fade_.Update(in, dt);
        for (int side = 0; side < 2; ++side) {
            if (in) {
                float deg = static_cast<float>(bin[side]) * step;
                if (!std::isfinite(deg) || std::fabs(deg) > 180.0f) deg = 0.0f;
                state_[side] = StateOf(deg);
                target_[side] = deg;
            } else if (!(out.weight > 0.0f)) {
                state_[side] = 0;
                target_[side] = 0.0f;
                snap_[side].Reset();
            }
            out.shown[side] = snap_[side].Update(target_[side], dt);
            out.state[side] = state_[side];
        }
        out.active = out.weight > 0.0f;
        return out;
    }

private:
    Fade fade_;
    Snap snap_[2];
    float target_[2] = {0.0f, 0.0f};
    int state_[2] = {0, 0};
};

// --- The fingers (the game's thread) ------------------------------------------------------

// A hand's fingers: the shape now (degrees), moved to a new one over kSnapS, and how far it
// holds them (in while `active`, out after).
class Fingers {
public:
    // Returns the weight; `bends` gets the shape.
    float Update(bool active, Shape shape, float dt, float bends[fingers::kFingers][3]) {
        const int s = static_cast<int>(shape);
        const Shape to = s >= 0 && s < kShapes ? shape : Shape::Clasp;
        const float weight = fade_.Update(active, dt);
        if (!started_ || !(weight > 0.0f)) {
            // Out (or never in): the next stance starts at its shape, no blend from the last.
            std::memcpy(from_, kBends[static_cast<int>(to)], sizeof(from_));
            to_ = to;
            t_ = 1.0f;
            started_ = true;
        }
        if (active && to != to_) {
            Current(from_);
            to_ = to;
            t_ = 0.0f;
        }
        if (dt >= 0.0f && dt <= 0.5f) t_ = std::fmin(1.0f, t_ + dt / kSnapS);
        Current(bends);
        return weight;
    }
    Shape shape() const { return to_; }

private:
    void Current(float out[fingers::kFingers][3]) const {
        const float s = t_ * t_ * (3.0f - 2.0f * t_);
        const float(&to)[fingers::kFingers][3] = kBends[static_cast<int>(to_)];
        for (int f = 0; f < fingers::kFingers; ++f) {
            for (int k = 0; k < 3; ++k) out[f][k] = from_[f][k] + (to[f][k] - from_[f][k]) * s;
        }
    }

    Fade fade_;
    bool started_ = false;
    float from_[fingers::kFingers][3] = {};
    Shape to_ = Shape::Clasp;
    float t_ = 1.0f;
};

// Bends a hand's fingers toward `bends` (degrees) by `weight` (0 to 1), from however they are
// (the game's pose, or what PoseHand made of it). Returns whether it changed any.
inline bool PoseBends(float* joints, int side, const float bends[fingers::kFingers][3],
                      float weight) {
    const float w = weight > 0.0f ? std::fmin(1.0f, weight) : 0.0f;  // not NAN
    if (!(w > 0.0f)) return false;
    bool changed = false;
    for (int i = 0; i < fingers::kFingers; ++i) {
        fingers::Finger finger;
        if (!fingers::Read(joints, side, i, &finger)) continue;
        float turn[3];
        for (int k = 0; k < 3; ++k) {
            turn[k] = (bends[i][k] * fingers::kDegree - finger.bend[k]) * w;
        }
        fingers::ApplyTurns(joints, side, i, finger, turn);
        changed = true;
    }
    return changed;
}

}  // namespace tsv::signpose
