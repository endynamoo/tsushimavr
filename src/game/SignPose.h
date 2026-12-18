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
// The character poses (2026-12-18, the owner: "The other jutsu hand poses need as much character
// as the up and down hand pose we need unique poses for clap, nuetral, out/in"): the forward and
// back shapes above stay; the rest get their own (StanceShapes, SealShape):
// - the clap (the clap forming, and the stance's first kClapBeatS before any sign): GASSHO, the
//   palms pressed flat, the fingers straight and arched back a little, the thumbs crossed;
// - neutral in the clap's stance (no tip, after the clap's beat): SPIRE, both index fingers
//   straight up pressed together, the rest interlaced, the thumbs side by side;
// - out (the clap's both-hands tip or the one-hand seal's): WING, the hand flung open and fanned
//   (the index bent back, each next finger curled more, the little most), the thumb stretched away;
// - in: TALON, every finger curled evenly at all three joints (a claw), the thumb opposed;
// - the one-hand seal held with no tip (the fist at the chest): CANDLE, the index straight up out of
//   the fist, the thumb over the middle finger. Its forward and back take the clap's right hand's
//   shapes (BLADE, VEIL); the fist seal (both fists) shows the same shape on both hands.
// While the clap's stance wants a tip (out or in), each palm follows its controller (Palms'
// `release`): the tip is the hands' own sideways turn, which the held palm would hide.
// hand_signs.txt `poses classic` turns these off (a test): the 12-11 shapes only, the clasp
// throughout, nothing on the one-hand seal, the palms held during tips.
//
// Pure: tests/sign_pose_selftest.cpp. The palms on the XR thread (xr/HeadTracking.cpp), the
// fingers on the game's (CameraProbe.cpp PoseFingers).

#include <cmath>
#include <cstring>

#include "game/FingerPose.h"
#include "game/HandSigns.h"
#include "game/OneHandSeal.h"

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
    // The character poses (2026-12-18); after the 12-11 ones so their numbers stay.
    Gassho,   // the clap: palms pressed flat, fingers straight and arched back, thumbs crossed
    Spire,    // neutral: index straight up (pressed to the other's), the rest interlaced
    Wing,     // out: flung open and fanned, the little curled most, the thumb stretched away
    Talon,    // in: every joint curled evenly, a claw, the thumb opposed
    Candle,   // the one-hand seal held: index straight up out of the fist, thumb over the middle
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
        case Shape::Gassho: return "GASSHO (palms pressed flat, fingers arched back, thumbs crossed)";
        case Shape::Spire: return "SPIRE (index fingers straight up together, the rest interlaced)";
        case Shape::Wing: return "WING (flung open and fanned, the thumb stretched away)";
        case Shape::Talon: return "TALON (every finger curled evenly, a claw)";
        case Shape::Candle: return "CANDLE (index straight up out of the fist)";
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
    {{70, 5, 3}, {70, 5, 3}, {70, 5, 3}, {70, 5, 3}, {0, 0, 0}},
    // Gassho: the fingers pressed flat on the other hand's, so arched a little back at the
    // knuckles and tips (a finger's middle joint does not go past straight); the thumb at its
    // most bend at the base, across the other thumb.
    {{-6, 0, -6}, {-6, 0, -6}, {-4, 2, -4}, {-2, 4, -2}, {28, 20, 12}},
    // Spire: the index straight; the rest round the other hand's back, a little more than the
    // clasp; the thumbs nearly straight, side by side.
    {{0, 0, 0}, {55, 45, 22}, {57, 47, 24}, {60, 50, 26}, {4, 2, 2}},
    // Wing: the index bent back at the knuckle, the middle straight, the ring and the little
    // curled more and more; the thumb bent back as far as it goes.
    {{-15, 0, -8}, {-4, 3, 0}, {22, 28, 14}, {40, 46, 24}, {-9, -5, -9}},
    // Talon: about half of each joint's reach, a little more toward the little finger; the
    // thumb bent toward the fingers' tips.
    {{38, 52, 42}, {40, 55, 44}, {42, 58, 46}, {44, 60, 48}, {22, 28, 34}},
    // Candle: the fist (FingerPose.h kFist) with the index out of it.
    {{0, 2, 0}, {78, 92, 58}, {80, 94, 60}, {80, 95, 61}, {26, 32, 38}}};

// The 12-11 shapes and the character poses (2026-12-18): `poses classic` shows only the former.
inline bool IsCharacter(Shape s) {
    const int i = static_cast<int>(s);
    return i >= static_cast<int>(Shape::Gassho) && i < kShapes;
}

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

// --- The character poses (2026-12-18) -----------------------------------------------------

inline constexpr float kClapBeatS = 0.35f;  // s of the stance shown as the clap before neutral

// The clap's stance now (HandSigns.h): what StanceShapes needs.
struct ClapView {
    bool forming = false;  // the clap held, not yet the stance (State::Building)
    bool stance = false;   // the stance
    int chain = 0;         // signs in the chain
    int state[2] = {0, 0}; // each palm's sign (Palms: StateOf the bin)
    int tip[2] = {0, 0};   // each hand's out (+1) or in (-1) tip while one is wanted, else 0
};

// The two hands' shapes in the clap (`beat`: the clap's first moments, no sign yet). Without
// `character`: ShapesFor, as on 12-11.
inline Pair StanceShapes(const ClapView& v, bool beat, bool character) {
    if (!character) return ShapesFor(v.state[0], v.state[1]);
    if (!v.stance) return {Shape::Gassho, Shape::Gassho};  // the clap forming
    Pair p = ShapesFor(v.state[0], v.state[1]);
    if (p.left == Shape::Clasp && p.right == Shape::Clasp) {
        p = beat ? Pair{Shape::Gassho, Shape::Gassho} : Pair{Shape::Spire, Shape::Spire};
    }
    Shape* hand[2] = {&p.left, &p.right};
    for (int s = 0; s < 2; ++s) {
        if (v.tip[s] > 0) *hand[s] = Shape::Wing;
        if (v.tip[s] < 0) *hand[s] = Shape::Talon;
    }
    return p;
}

// The clap's shapes over time: the beat counted from the stance's start.
class ClapPoses {
public:
    struct Out {
        bool active = false;  // the fingers take `pair`
        Pair pair{Shape::Clasp, Shape::Clasp};
    };
    Out Update(const ClapView& v, bool character, float dt) {
        if (!v.stance) {
            since_ = 0.0f;
        } else if (dt >= 0.0f && dt <= 0.5f) {  // not NAN
            since_ += dt;
        }
        Out o;
        o.active = v.stance || (character && v.forming);
        o.pair = StanceShapes(v, v.chain == 0 && since_ < kClapBeatS, character);
        return o;
    }

private:
    float since_ = 0.0f;
};

// The one-hand seal's (and the fist seal's) shape for a tip (None: held, no tip).
inline Shape SealShape(onehandseal::Tip t) {
    switch (t) {
        case onehandseal::Tip::Forward: return Shape::Blade;
        case onehandseal::Tip::Back: return Shape::Veil;
        case onehandseal::Tip::Out: return Shape::Wing;
        case onehandseal::Tip::In: return Shape::Talon;
        default: return Shape::Candle;
    }
}

// The one-hand seal now (OneHandSeal.h Output).
struct SealView {
    bool seal = false;     // State::Seal (not forming, not after)
    bool fist = false;     // the fist seal: both hands
    int side = -1;         // the sealing hand (the fist seal: 1, its in and out the right hand's)
    float fwd = 0.0f;      // the tip now, degrees (Output::fwd, sideDeg)
    float sideDeg = 0.0f;
};

// The seal's shapes: the tip the hand is at (OneHandSeal.h Classify), kept between tips until
// the hand is upright again (no flicker on the way), CANDLE upright. Nothing without `character`.
class SealPoses {
public:
    struct Out {
        bool active[2] = {false, false};
        Shape shape[2] = {Shape::Candle, Shape::Candle};
    };
    Out Update(const SealView& v, bool character) {
        Out o;
        if (!character || !v.seal || v.side < 0 || v.side > 1) {
            tip_ = onehandseal::Tip::None;
            return o;
        }
        bool upright = false;
        const onehandseal::Tip t = onehandseal::Classify(v.fwd, v.sideDeg, v.side, &upright);
        if (t != onehandseal::Tip::None) {
            tip_ = t;
        } else if (upright) {
            tip_ = onehandseal::Tip::None;
        }
        const Shape s = SealShape(tip_);
        for (int h = 0; h < 2; ++h) {
            if (h != v.side && !v.fist) continue;
            o.active[h] = true;
            o.shape[h] = s;
        }
        return o;
    }

private:
    onehandseal::Tip tip_ = onehandseal::Tip::None;
};

// Each shape's first time this session (the log says it once).
class FirstSeen {
public:
    bool Note(Shape s) {
        const int i = static_cast<int>(s);
        if (i < 0 || i >= kShapes || seen_[i]) return false;
        seen_[i] = true;
        return true;
    }

private:
    bool seen_[kShapes] = {};
};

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
    float hold[2] = {0.0f, 0.0f};   // each palm's own: the weight, less its `release`
    float shown[2] = {0.0f, 0.0f};  // degrees
    int state[2] = {0, 0};          // -1, 0, +1 (StateOf the bin's angle)
    bool active = false;            // weight > 0
};

class Palms {
public:
    // `stance`: in the seal stance; `bin`: each hand's bin (HandSigns.h HandState::bin);
    // `step`: the table's step; `on`: hand_signs.txt's `poses`; `release` (optional): each palm
    // let go to its controller (in kSnapS) while true, held again (in kSnapS) after.
    PalmsOut Update(bool stance, bool on, const int bin[2], float step, float dt,
                    const bool release[2] = nullptr) {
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
            const float let = release_[side].Update(in && release && release[side], dt);
            out.hold[side] = out.weight * (1.0f - let);
        }
        out.active = out.weight > 0.0f;
        return out;
    }

private:
    Fade fade_;
    Fade release_[2];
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
