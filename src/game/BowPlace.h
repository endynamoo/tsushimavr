#pragma once

// The game's bow on his back, sitting where the left grip takes it (back_slot.txt's bow_* words;
// 2026-12-16). No game or Windows code here, so it is tested on its own
// (tests/bow_place_selftest.cpp); CameraProbe.cpp MoveBow reads and writes the game with it.
//
// The owner (2026-12-16): "The bow needs to be a TOP-LEFT grab anchor" (12:35); at 14:00 the take
// over the left shoulder worked (BowGrips.h kBowSpot, then 5 behind, 15 left of and 48 over the
// chest joint), but the bow still SAT where the game hangs it, in the middle of the back, so the
// player saw it low and in the middle and reached top-left blind.
//
// Where the game hangs it (the 13:54 log, "bow: on his back as the game hangs it (joint 5), in his
// chest's frame"): its grip at -17 -12 -4 cm (forward, left, up of the chest joint: the middle of
// the back), its length +Z (-0.03, 0.47, 0.88) (rising to his upper left, 28 deg from upright),
// its string side -X (-0.34, 0.82, -0.45) (flat on the back toward his lower left, 20 deg out
// from it), its tips about -27 44 56 and -22 -31 -85. A 164 cm bow (box Z -79.5..84.5).
//
// What the mod does now (MoveBow):
//   1. The same diagonal, moved up so its GRIP sits behind the left shoulder, beside and behind
//      the head: the upper limb rises over the left shoulder, the lower limb runs across the back
//      toward the right hip. In the CHEST's frame (joint 10: it follows the torso as it leans and
//      turns), as the bow's grab spot already was.
//   2. Its grip `offset` cm forward, left and up of the chest joint along the chest; its length by
//      `turn`: tilt (from his up toward his left), lean (the upper limb forward over the shoulder,
//      so the lower limb stands off the back) and roll (the string side from flat on the back
//      toward his back). The defaults clear a modeled head, neck, back, shoulders and arms by 6.8
//      cm or more, and the view by 9 cm or more however the player turns or leans the head; its
//      upper tip stays behind and beside the head (bow_place_selftest).
//   3. In the saddle (HeroRiding) its own place, raised and more across the back (the foot's
//      place, a modeled saddle and a rider leaning back, would touch the rear arch), eased in and
//      out over kBlendSeconds.
//   4. Written as the game hangs it: the local place (+0x120) and turn (+0x110) in the game's own
//      joint (5), each image, only while it is on joint 5. Whether the game draws the turn is
//      watched (quiverplace::TurnWatch: as written, the conjugate once, or the game's own kept).
//      The game's own put back when the switch goes or its place cannot be solved; when it is in
//      the hand only if what is there is still what the mod wrote (the game set its own for the
//      hand otherwise).
//   5. The grab spot (BowGrips.h's kBowSpot, the default grip) is the bow's grip as the game draws
//      it (as planned until the game has drawn it there), so the hand goes where the bow is seen.
//
// back_slot.txt words for it (one a line, # comments; the back slot's and the quiver's words are
// their own and pass over these):
//   bow_place 0                 the game's own place (the middle of the back), as before
//   bow_offset <f> <l> <u>      on foot: its grip, cm forward, left and up of his chest joint
//                               along his chest (default -16 15 47: behind the left shoulder,
//                               beside the head)
//   bow_turn <tilt> [<lean> [<roll>]]  on foot, degrees: its length's tilt from his up toward his
//                               left, the upper limb's lean forward, the string side's roll from
//                               flat on the back toward his back (default 31 6 20; the game's own
//                               is about 28 -2 20). Numbers left out keep their defaults.
//   bow_saddle_offset <f> <l> <u>  in the saddle (default -16 15 58: 11 cm higher)
//   bow_saddle_turn <tilt> [<lean> [<roll>]]  in the saddle (default 38 6 20: more across)
//
// Jin's model space: cm, X forward, Y left, Z up. Matrices are the game's: rows X, Y, Z and the
// place (row vectors). The bow's own axes: Z along its length (+Z the upper limb), -X the string
// side (CameraProbe.cpp's 13:54 log line), Y = Z x X.

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <string>

#include "game/QuiverPlace.h"   // Frame, vector helpers, LocalIn, QuatFromRows, TurnWatch
#include "game/TorsoGadgets.h"  // the chest's frame

namespace tsv::bowplace {

namespace qp = quiverplace;

struct Settings {
    bool on = true;                                   // bow_place
    float offset[3] = {-16.0f, 15.0f, 47.0f};         // bow_offset: the grip (cm)
    float turn[3] = {31.0f, 6.0f, 20.0f};             // bow_turn: tilt, lean, roll (deg)
    float saddleOffset[3] = {-16.0f, 15.0f, 58.0f};   // bow_saddle_offset
    float saddleTurn[3] = {38.0f, 6.0f, 20.0f};       // bow_saddle_turn
};

inline constexpr float kMostOffset = 80.0f;  // cm, each way
inline constexpr float kMostTilt = 85.0f;    // deg either way (negative: toward his right)
inline constexpr float kMostLean = 60.0f;    // deg either way
inline constexpr float kMostRoll = 180.0f;
// Its grip from the game's joint 5 (the lower spine): the grip over the shoulder is 70 to 90 cm
// from it; further than this is a bad read.
inline constexpr float kMostLocal = 130.0f;
// From the foot's place to the saddle's (and back), seconds.
inline constexpr float kBlendSeconds = 0.4f;
// The grip as drawn this near the plan counts as drawn there (cm): the grab spot is the drawn grip.
inline constexpr float kOnPlanCm = 6.0f;

// The bow's shape for the clearance (not read from the game: its box is 164 cm along Z; its brace
// is a guess from the box and the bow in the hand, BowNock.h's 20 cm): each tip `kTipAlong` cm up
// or down its length from the grip and `kBrace` toward the string side; each limb `kLimbBend` cm
// toward the string at half its length; the string from tip to tip; all of it kRadius round.
inline constexpr float kTipAlong = 80.0f;
inline constexpr float kBrace = 22.0f;
inline constexpr float kLimbBend = 6.0f;
inline constexpr float kRadius = 2.0f;

// back_slot.txt's text: only the bow_* words; everything else is the back slot's or the quiver's.
inline Settings Parse(const std::string& text) {
    Settings s;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream words(line);
        std::string name;
        if (!(words >> name)) continue;
        for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        float v[3] = {NAN, NAN, NAN};
        int n = 0;
        while (n < 3 && (words >> v[n]) && std::isfinite(v[n])) ++n;
        if (name == "bow_place" && n >= 1) {
            s.on = v[0] != 0.0f;
        } else if ((name == "bow_offset" || name == "bow_saddle_offset") && n == 3 &&
                   std::fabs(v[0]) <= kMostOffset && std::fabs(v[1]) <= kMostOffset &&
                   std::fabs(v[2]) <= kMostOffset) {
            float* to = name == "bow_offset" ? s.offset : s.saddleOffset;
            for (int k = 0; k < 3; ++k) to[k] = v[k];
        } else if ((name == "bow_turn" || name == "bow_saddle_turn") && n >= 1) {
            // Each number in its range, or the whole word is left; numbers left out keep theirs.
            const bool ok = std::fabs(v[0]) <= kMostTilt && (n < 2 || std::fabs(v[1]) <= kMostLean) &&
                            (n < 3 || std::fabs(v[2]) <= kMostRoll);
            float* to = name == "bow_turn" ? s.turn : s.saddleTurn;
            if (ok) {
                for (int k = 0; k < n; ++k) to[k] = v[k];
            }
        }
    }
    return s;
}

inline bool Same(const Settings& a, const Settings& b) {
    return a.on == b.on && std::memcmp(a.offset, b.offset, sizeof(a.offset)) == 0 &&
           std::memcmp(a.turn, b.turn, sizeof(a.turn)) == 0 &&
           std::memcmp(a.saddleOffset, b.saddleOffset, sizeof(a.saddleOffset)) == 0 &&
           std::memcmp(a.saddleTurn, b.saddleTurn, sizeof(a.saddleTurn)) == 0;
}

// The way it is worn now: `saddle` 0 on foot, 1 in the saddle, between while it eases over.
struct Wear {
    float offset[3] = {};
    float turn[3] = {};
};
inline Wear Worn(const Settings& s, float saddle) {
    const float t = std::isfinite(saddle) ? std::fmax(0.0f, std::fmin(1.0f, saddle)) : 0.0f;
    Wear w;
    for (int k = 0; k < 3; ++k) {
        w.offset[k] = s.offset[k] + (s.saddleOffset[k] - s.offset[k]) * t;
        w.turn[k] = s.turn[k] + (s.saddleTurn[k] - s.turn[k]) * t;
    }
    return w;
}

// The ease toward the saddle's place (1) or the foot's (0) after `seconds`.
inline float Ease(float share, bool saddle, float seconds) {
    if (!std::isfinite(share)) share = saddle ? 1.0f : 0.0f;
    const float step = std::isfinite(seconds) && seconds > 0.0f ? seconds / kBlendSeconds : 0.0f;
    return saddle ? std::fmin(1.0f, share + step) : std::fmax(0.0f, share - step);
}

// Its length (+Z, the upper limb) and its string side (-X) in his body's terms (forward, left,
// up) for a turn (tilt, lean, roll in deg). False when they make no frame.
inline bool Axes(const float turn[3], float length[3], float string[3]) {
    constexpr float kDeg = 0.0174532925f;
    const float tilt = turn[0] * kDeg, lean = turn[1] * kDeg, roll = turn[2] * kDeg;
    float z[3] = {std::sin(lean), std::cos(lean) * std::sin(tilt), std::cos(lean) * std::cos(tilt)};
    if (!qp::Unit(z)) return false;
    // Flat on the back: square to the length and to his forward, toward his left (z x forward).
    float flat[3] = {0.0f, z[2], -z[1]};
    if (!qp::Unit(flat)) return false;
    // His back, made square to the length.
    const float back[3] = {-1.0f, 0.0f, 0.0f};
    const float along = qp::Dot(back, z);
    float out[3] = {back[0] - along * z[0], back[1] - along * z[1], back[2] - along * z[2]};
    if (!qp::Unit(out)) return false;
    const float c = std::cos(roll), s = std::sin(roll);
    for (int k = 0; k < 3; ++k) {
        length[k] = z[k];
        string[k] = c * flat[k] + s * out[k];
    }
    return qp::Unit(string);
}

// Where the bow goes: its rows (X, Y, Z unit) with its grip (its origin) at 12..14.
struct Place {
    float grip[3] = {};
    float rows[16] = {};
};

// The place in `f`'s space (his model space for the chest's frame).
inline bool Plan(const qp::Frame& f, const Wear& w, Place* out) {
    float zb[3], sb[3];
    if (!Axes(w.turn, zb, sb)) return false;
    const float xb[3] = {-sb[0], -sb[1], -sb[2]};
    float yb[3];
    qp::Cross(zb, xb, yb);
    Place p;
    qp::FromBody(f, xb, p.rows);
    qp::FromBody(f, yb, p.rows + 4);
    qp::FromBody(f, zb, p.rows + 8);
    for (int k = 0; k < 3; ++k) {
        p.grip[k] = f.at[k] + w.offset[0] * f.forward[k] + w.offset[1] * f.left[k] + w.offset[2] * f.up[k];
        p.rows[12 + k] = p.grip[k];
    }
    p.rows[3] = p.rows[7] = p.rows[11] = 0.0f;
    p.rows[15] = 1.0f;
    if (!qp::Finite3(p.grip) || !qp::Finite3(p.rows) || !qp::Finite3(p.rows + 4) || !qp::Finite3(p.rows + 8)) {
        return false;
    }
    *out = p;
    return true;
}

// The chest's frame (torsogadgets::Anchor::Chest) as a quiverplace frame, in his model space.
inline bool ChestFrame(const torsogadgets::Body& body, qp::Frame* out) {
    torsogadgets::Frame c;
    if (!torsogadgets::AnchorFrame(body, torsogadgets::Anchor::Chest, &c)) return false;
    qp::Frame f;
    for (int k = 0; k < 3; ++k) {
        f.at[k] = c.at[k];
        f.forward[k] = c.forward[k];
        f.left[k] = c.left[k];
        f.up[k] = c.up[k];
    }
    if (!qp::Unit(f.forward) || !qp::Unit(f.left) || !qp::Unit(f.up) || !qp::Finite3(f.at)) return false;
    *out = f;
    return true;
}

// The place in the world: its rows and grip through `root` (his world matrix: rows forward, left,
// up and his place).
inline void ToWorld(const float root[16], const Place& model, float world[16]) {
    for (int r = 0; r < 3; ++r) {
        for (int k = 0; k < 3; ++k) {
            world[r * 4 + k] = model.rows[r * 4] * root[k] + model.rows[r * 4 + 1] * root[4 + k] +
                               model.rows[r * 4 + 2] * root[8 + k];
        }
        world[r * 4 + 3] = 0.0f;
    }
    for (int k = 0; k < 3; ++k) {
        world[12 + k] = root[12 + k] + model.grip[0] * root[k] + model.grip[1] * root[4 + k] +
                        model.grip[2] * root[8 + k];
    }
    world[15] = 1.0f;
}

// Whether a local place is one to write: finite and within kMostLocal of the game's joint.
inline bool LocalOk(const float local[3]) {
    return qp::Finite3(local) &&
           std::sqrt(local[0] * local[0] + local[1] * local[1] + local[2] * local[2]) <= kMostLocal;
}

// ---------------------------------------------------------------------------------------
// Its shape, for the clearance.

enum Point { kGrip, kUpperMid, kUpperTip, kLowerMid, kLowerTip, kPoints };

// The shape's points (in the place's space).
inline void Points(const Place& p, float out[kPoints][3]) {
    const float* z = p.rows + 8;
    float s[3] = {-p.rows[0], -p.rows[1], -p.rows[2]};  // the string side
    for (int k = 0; k < 3; ++k) {
        out[kGrip][k] = p.grip[k];
        out[kUpperMid][k] = p.grip[k] + 0.5f * kTipAlong * z[k] + kLimbBend * s[k];
        out[kUpperTip][k] = p.grip[k] + kTipAlong * z[k] + kBrace * s[k];
        out[kLowerMid][k] = p.grip[k] - 0.5f * kTipAlong * z[k] + kLimbBend * s[k];
        out[kLowerTip][k] = p.grip[k] - kTipAlong * z[k] + kBrace * s[k];
    }
}

inline constexpr int kSegments = 5;
inline constexpr int kSegment[kSegments][2] = {
    {kGrip, kUpperMid}, {kUpperMid, kUpperTip}, {kGrip, kLowerMid}, {kLowerMid, kLowerTip},
    {kUpperTip, kLowerTip},  // the string
};

// How far `q` is from the segment a to b.
inline float SegmentDistance(const float q[3], const float a[3], const float b[3]) {
    const float ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const float aq[3] = {q[0] - a[0], q[1] - a[1], q[2] - a[2]};
    const float l2 = qp::Dot(ab, ab);
    float t = l2 > 1.0e-6f ? qp::Dot(aq, ab) / l2 : 0.0f;
    t = std::fmax(0.0f, std::fmin(1.0f, t));
    const float d[3] = {aq[0] - t * ab[0], aq[1] - t * ab[1], aq[2] - t * ab[2]};
    return std::sqrt(qp::Dot(d, d));
}

// The room between the bow (its whole shape, kRadius round) and a point: cm, negative inside.
inline float Room(const Place& p, const float q[3]) {
    float pts[kPoints][3];
    Points(p, pts);
    float least = 1.0e9f;
    for (const auto& seg : kSegment) {
        least = std::fmin(least, SegmentDistance(q, pts[seg[0]], pts[seg[1]]));
    }
    return least - kRadius;
}

// Its lowest point along `up` over `from` (cm): how far above `from` it reaches down to.
inline float LowestOver(const Place& p, const float up[3], const float from[3]) {
    float u[3] = {up[0], up[1], up[2]};
    if (!qp::Unit(u)) return NAN;
    float pts[kPoints][3];
    Points(p, pts);
    float least = 1.0e9f;
    for (const auto& q : pts) {
        const float d[3] = {q[0] - from[0], q[1] - from[1], q[2] - from[2]};
        least = std::fmin(least, qp::Dot(d, u));
    }
    return least - kRadius;
}

// A point in the frame's terms (forward, left, up of its place).
inline void InFrame(const qp::Frame& f, const float p[3], float out[3]) {
    const float d[3] = {p[0] - f.at[0], p[1] - f.at[1], p[2] - f.at[2]};
    qp::ToBody(f, d, out);
}

}  // namespace tsv::bowplace
