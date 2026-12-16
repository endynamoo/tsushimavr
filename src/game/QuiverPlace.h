#pragma once

// The game's quiver across the lower back (back_slot.txt's quiver_* words; 2026-12-16). No game
// or Windows code here, so it is tested on its own (tests/quiver_place_selftest.cpp);
// CameraProbe.cpp MoveQuiver reads and writes the game with it.
//
// The owner (2026-12-16, headset): "When riding the horse the quiver on the back clips through;
// this needs to be fixed, and we need to trace the quiver model to attach it to the lower back
// instead so it can be seen".
//
// What was wrong (docs/RE-NOTES.md "The quiver across the lower back"):
//   - The game hangs its quiver (Jin's carried thing of type 13) on joint 5, the lower spine, at
//     its own local place (-11.5, 17.0, -18.2) cm with its own turn: its mouth up behind the
//     right hip, the rest of it hanging down past the hip joint toward the thigh.
//   - Since 2026-12-06 the mod moved it every image so that its mouth sat on the hip quiver's
//     grab spot, a child of the BELT anchor: joint 3's place turned with the CHEST's heading made
//     level. In the saddle that heading swings with the chest (the spine follow, the riding
//     lean): the 08:38 ride of 2026-12-16 put the spot at (-14, 30, 98) and (-10, -27, 98) in his
//     model space, 30 cm to his left and 27 to his right, and the quiver, still hanging down
//     with the game's turn, went through the saddle and the horse.
//
// What the mod does now (MoveQuiver):
//   1. Two ways, by where he is. ON FOOT (the owner, 12:35 the same day: "the quiver needs to be
//      BOTTOM-RIGHT — right now it feels like bottom-left/centre"): at the right hip, behind it,
//      its mouth up and leaning back, in his hips' place along his chest's level heading: the
//      frame the belt's gadgets hang in (BeltFrameWorld), which follows where the player faces.
//      The game's pelvis does not: in the bow's stance it turned the hips' right-back point to
//      behind his middle. IN THE SADDLE: level across the lower back, rigid on one of Jin's
//      joints (`quiver_joint`, 3 the hips: the pelvis, which sits in the saddle and which the
//      mod's spine follow never turns), so it never swings into the saddle or the horse as the
//      chest turns. That joint's own axes are matched to his body's forward, left and up once
//      (SnapAxes, against the chest's axes, as joint 10 has them: +X up the spine, +Y his right,
//      +Z forward); live, joint 3 matched the same way.
//   2. The quiver's mouth (where the hand takes arrows) at the way's offset, cm forward, left
//      and up in that frame, its length (+Z, the mouth's way) by its turn (rise, sweep back,
//      roll). Its face (the way its X and Y lie round its length) is the game's own, turned the
//      short way from the game's own length (OwnInBody, Plan).
//   3. Written as the game hangs it: the local place (+0x120) and turn (+0x110, a quaternion)
//      in the game's own joint (5), so the game draws it there, lit and shadowed. Each image,
//      from the posed joints; the game's own put back when the switch goes or a place cannot be
//      read. Whether the game takes the turn is watched (TurnWatch): drawn as written, the other
//      way round once (the quaternion's conjugate), or kept the game's own (said once). Live
//      (12-16, bout 358): drawn as written, as read, within 1 deg.
//   4. The grab spot, the bow's reach (MeasureBowReach), the grab system's quiver handle, the
//      drawn arrows (quiver_mesh.txt) and the arrow that waits in the quiver all follow the
//      quiver's mouth as drawn (from +0x150), or as planned when that cannot be read.
//
// back_slot.txt words for it (one a line, # comments; the back slot's own words are its own and
// the back slot ignores these):
//   quiver_lower_back 0        the old way: the mouth on the belt's hip spot, the game's turn
//   quiver_offset <f> <l> <u>  on foot: the mouth, cm forward, left and up of his hip joint
//                              along his chest (default -20 -30 28: behind the right hip)
//   quiver_turn <rise> [<back> [<roll>]]  on foot, degrees: the mouth's rise over level, its
//                              sweep from straight right toward his back, its roll about its
//                              own length (default 75 90 0: up, leaning 15 deg back)
//   quiver_joint <n>           in the saddle, the joint it is rigid on (default 3, the hips)
//   quiver_saddle_offset <f> <l> <u>  in the saddle, the mouth from that joint in his body's
//                              terms (default -21 -24 14: 21 behind, 24 to his right, 14 up)
//   quiver_saddle_turn <rise> [<back> [<roll>]]  in the saddle (default 0 0 0: level, across)
//
// Jin's model space: cm, X forward, Y left, Z up. Matrices are the game's: rows X, Y, Z and the
// place (row vectors).

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <string>

#include "game/NativeDraw.h"  // ToQuaternion (+0x110's way, as foreignweapon's QuaternionWay)
#include "game/QuiverMesh.h"  // LocalFor, Length
#include "game/TorsoGadgets.h"  // the belt frame on foot

namespace tsv::quiverplace {

struct Settings {
    bool lowerBack = true;  // quiver_lower_back: the mod's own places (0: the old belt spot)
    int joint = 3;          // quiver_joint: the joint it is rigid on in the saddle
    // On foot (the owner, 12:35: "the quiver needs to be BOTTOM-RIGHT"): at the right hip,
    // behind it, its mouth up and leaning back, in his hips' place along his chest's level
    // heading (the gadgets' belt frame, torsogadgets::Anchor::Belt).
    float offset[3] = {-20.0f, -30.0f, 28.0f};  // quiver_offset: forward, left, up (cm)
    float turn[3] = {75.0f, 90.0f, 0.0f};       // quiver_turn: rise, back, roll (deg)
    // In the saddle: level across the lower back, rigid on `joint` (clear of the saddle).
    float saddleOffset[3] = {-21.0f, -24.0f, 14.0f};  // quiver_saddle_offset
    float saddleTurn[3] = {0.0f, 0.0f, 0.0f};         // quiver_saddle_turn
};

// The way it is worn now: on foot or in the saddle.
struct Wear {
    const float* offset;
    const float* turn;
};
inline Wear Worn(const Settings& s, bool saddle) {
    return saddle ? Wear{s.saddleOffset, s.saddleTurn} : Wear{s.offset, s.turn};
}

inline constexpr int kGameJoint = 5;        // where the game hangs it (and the bow), put away
inline constexpr int kMostJoint = 1023;     // Jin has about 640
inline constexpr float kMostOffset = 60.0f;  // cm, each way
inline constexpr float kMostLocal = 70.0f;   // cm from the game's joint: further is a bad read

// back_slot.txt's text: only the quiver_* words; everything else is the back slot's.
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
        if (name == "quiver_lower_back" && n >= 1) {
            s.lowerBack = v[0] != 0.0f;
        } else if (name == "quiver_joint" && n >= 1 && v[0] >= 0.0f && v[0] <= kMostJoint &&
                   v[0] == std::floor(v[0])) {
            s.joint = static_cast<int>(v[0]);
        } else if ((name == "quiver_offset" || name == "quiver_saddle_offset") && n == 3 &&
                   std::fabs(v[0]) <= kMostOffset && std::fabs(v[1]) <= kMostOffset &&
                   std::fabs(v[2]) <= kMostOffset) {
            float* to = name == "quiver_offset" ? s.offset : s.saddleOffset;
            for (int k = 0; k < 3; ++k) to[k] = v[k];
        } else if ((name == "quiver_turn" || name == "quiver_saddle_turn") && n >= 1) {
            // Each number in its range, or the whole word is left (as quiver_offset).
            const bool ok = std::fabs(v[0]) <= 90.0f && (n < 2 || std::fabs(v[1]) <= 90.0f) &&
                            (n < 3 || std::fabs(v[2]) <= 180.0f);
            float* to = name == "quiver_turn" ? s.turn : s.saddleTurn;
            if (ok) {
                for (int k = 0; k < 3; ++k) to[k] = k < n ? v[k] : 0.0f;
            }
        }
    }
    return s;
}

inline bool Same(const Settings& a, const Settings& b) {
    return a.lowerBack == b.lowerBack && a.joint == b.joint &&
           std::memcmp(a.offset, b.offset, sizeof(a.offset)) == 0 &&
           std::memcmp(a.turn, b.turn, sizeof(a.turn)) == 0 &&
           std::memcmp(a.saddleOffset, b.saddleOffset, sizeof(a.saddleOffset)) == 0 &&
           std::memcmp(a.saddleTurn, b.saddleTurn, sizeof(a.saddleTurn)) == 0;
}

// ---------------------------------------------------------------------------------------
// Small vector helpers.

inline float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline void Cross(const float a[3], const float b[3], float out[3]) {
    const float r[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    out[0] = r[0];
    out[1] = r[1];
    out[2] = r[2];
}
inline bool Unit(float v[3]) {
    const float l = std::sqrt(Dot(v, v));
    if (!(l > 1.0e-5f) || !std::isfinite(l)) return false;
    for (int k = 0; k < 3; ++k) v[k] /= l;
    return true;
}
inline bool Finite3(const float v[3]) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); }

// ---------------------------------------------------------------------------------------
// The joint's axes against his body.

// Which of a joint's rows (and which way) is his body's forward, left and up: body axis b is
// sign[b] * row index[b] of the joint's matrix.
struct Axes {
    bool known = false;
    int index[3] = {0, 1, 2};
    float sign[3] = {1.0f, 1.0f, 1.0f};
    float least = 0.0f;  // the worst match (cos) when it was taken
};

// Each of the body's axes within this of one of the joint's (cos 0.8: 37 deg): a joint turned
// further from the chest (a twist past it) is not matched now, and is tried again later.
inline constexpr float kSnapLeast = 0.8f;

// Matches the joint's rows (any length) to the body's `forward`, `left`, `up` (unit, the same
// space): each body axis to the row nearest it. False (and `out` untouched) unless all three are
// within `least`, each a different row, and they make a turn, not a mirror.
inline bool SnapAxes(const float joint[16], const float forward[3], const float left[3],
                     const float up[3], float least, Axes* out) {
    float rows[3][3];
    for (int r = 0; r < 3; ++r) {
        for (int k = 0; k < 3; ++k) rows[r][k] = joint[r * 4 + k];
        if (!Unit(rows[r])) return false;
    }
    {
        // The joint's own rows a turn (X x Y = Z), not a mirror: a mirrored joint has no
        // quaternion for the game's +0x110.
        float xy[3];
        Cross(rows[0], rows[1], xy);
        if (!(Dot(xy, rows[2]) > 0.5f)) return false;
    }
    const float* body[3] = {forward, left, up};
    Axes a;
    a.least = 1.0f;
    for (int b = 0; b < 3; ++b) {
        int best = -1;
        float bestDot = 0.0f;
        for (int r = 0; r < 3; ++r) {
            const float d = Dot(rows[r], body[b]);
            if (best < 0 || std::fabs(d) > std::fabs(bestDot)) {
                best = r;
                bestDot = d;
            }
        }
        if (!(std::fabs(bestDot) >= least)) return false;
        a.index[b] = best;
        a.sign[b] = bestDot < 0.0f ? -1.0f : 1.0f;
        a.least = std::fmin(a.least, std::fabs(bestDot));
    }
    if (a.index[0] == a.index[1] || a.index[0] == a.index[2] || a.index[1] == a.index[2]) return false;
    // forward x left must be up (as his body's), with the joint's own rows right-handed.
    float f[3], l[3], u[3], fl[3];
    for (int k = 0; k < 3; ++k) {
        f[k] = a.sign[0] * rows[a.index[0]][k];
        l[k] = a.sign[1] * rows[a.index[1]][k];
        u[k] = a.sign[2] * rows[a.index[2]][k];
    }
    Cross(f, l, fl);
    if (!(Dot(fl, u) > 0.5f)) return false;
    a.known = true;
    *out = a;
    return true;
}

// Whether 16 floats read as a joint's matrix look like one: three rows of about unit length,
// square to each other, a finite place (a joint index past his skeleton reads something else).
inline bool JointLike(const float m[16]) {
    for (int r = 0; r < 3; ++r) {
        const float l = std::sqrt(Dot(m + r * 4, m + r * 4));
        if (!(l > 0.5f && l < 2.0f)) return false;
        for (int s = r + 1; s < 3; ++s) {
            const float ls = std::sqrt(Dot(m + s * 4, m + s * 4));
            if (!(std::fabs(Dot(m + r * 4, m + s * 4)) <= 0.1f * l * ls)) return false;
        }
    }
    return Finite3(m + 12) && std::fabs(m[12]) < 1.0e7f && std::fabs(m[13]) < 1.0e7f && std::fabs(m[14]) < 1.0e7f;
}

// "+Z" for the log: the joint's row (and way) that is a body axis.
inline void AxisName(const Axes& a, int body, char out[3]) {
    out[0] = a.sign[body] < 0.0f ? '-' : '+';
    out[1] = "XYZ"[a.index[body] & 3];
    out[2] = '\0';
}

// A frame in his body's terms on a joint: its place and his forward, left and up as the joint is
// turned now (unit, square: up from the joint, forward made square to it, left = up x forward).
struct Frame {
    float at[3] = {};
    float forward[3] = {1.0f, 0.0f, 0.0f};
    float left[3] = {0.0f, 1.0f, 0.0f};
    float up[3] = {0.0f, 0.0f, 1.0f};
};

inline bool JointFrame(const float joint[16], const Axes& a, Frame* out) {
    if (!a.known || !Finite3(joint + 12)) return false;
    Frame f;
    for (int k = 0; k < 3; ++k) {
        f.at[k] = joint[12 + k];
        f.forward[k] = a.sign[0] * joint[a.index[0] * 4 + k];
        f.up[k] = a.sign[2] * joint[a.index[2] * 4 + k];
    }
    if (!Unit(f.up)) return false;
    const float along = Dot(f.forward, f.up);
    for (int k = 0; k < 3; ++k) f.forward[k] -= along * f.up[k];
    if (!Unit(f.forward)) return false;
    Cross(f.up, f.forward, f.left);
    *out = f;
    return true;
}

// On foot: his hips (joint 3) along his chest's level heading, the frame the belt's gadgets hang
// in (torsogadgets::Anchor::Belt), from his model space into the world through `root` (his world
// matrix: rows forward, left, up and his place). The game's pelvis turns away from where the
// player faces (the bow's stance, the walk): the 12:19 reaches of 2026-12-16 found the hips'
// right-back point 6 cm LEFT of the middle along his chest, and the owner felt the quiver
// "bottom-left/centre". The gadgets in this frame feel where they are.
inline bool BeltFrameWorld(const torsogadgets::Body& body, const float root[16], Frame* out) {
    torsogadgets::Frame b;
    if (!torsogadgets::AnchorFrame(body, torsogadgets::Anchor::Belt, &b)) return false;
    Frame f;
    for (int k = 0; k < 3; ++k) {
        f.at[k] = root[12 + k] + b.at[0] * root[k] + b.at[1] * root[4 + k] + b.at[2] * root[8 + k];
        f.forward[k] = b.forward[0] * root[k] + b.forward[1] * root[4 + k] + b.forward[2] * root[8 + k];
        f.left[k] = b.left[0] * root[k] + b.left[1] * root[4 + k] + b.left[2] * root[8 + k];
        f.up[k] = b.up[0] * root[k] + b.up[1] * root[4 + k] + b.up[2] * root[8 + k];
    }
    if (!Unit(f.forward) || !Unit(f.left) || !Unit(f.up) || !Finite3(f.at)) return false;
    *out = f;
    return true;
}

// A direction in the frame's terms (forward, left, up) in its space.
inline void FromBody(const Frame& f, const float b[3], float out[3]) {
    for (int k = 0; k < 3; ++k) out[k] = b[0] * f.forward[k] + b[1] * f.left[k] + b[2] * f.up[k];
}
// A direction in its space in the frame's terms.
inline void ToBody(const Frame& f, const float v[3], float out[3]) {
    const float r[3] = {Dot(v, f.forward), Dot(v, f.left), Dot(v, f.up)};
    out[0] = r[0];
    out[1] = r[1];
    out[2] = r[2];
}

// ---------------------------------------------------------------------------------------
// The quiver's place.

// Its length's way (+Z, out of the mouth) in his body's terms: to his right (-left), risen by
// `rise` deg toward his up and swept `back` deg toward his back.
inline void MouthWay(const float turn[3], float out[3]) {
    constexpr float kDeg = 0.0174532925f;
    const float rise = turn[0] * kDeg, back = turn[1] * kDeg;
    out[0] = -std::cos(rise) * std::sin(back);
    out[1] = -std::cos(rise) * std::cos(back);
    out[2] = std::sin(rise);
}

// Turns `v` by the short turn that takes unit `from` to unit `to` (Rodrigues). Half a turn about
// an axis square to `from` when they are opposite.
inline void TurnShortWay(const float from[3], const float to[3], const float v[3], float out[3]) {
    float axis[3];
    Cross(from, to, axis);
    const float c = Dot(from, to);
    if (c < -0.9999f) {
        // Opposite: half a turn about any axis square to `from`.
        const float pick[3] = {std::fabs(from[0]) < 0.9f ? 1.0f : 0.0f, std::fabs(from[0]) < 0.9f ? 0.0f : 1.0f, 0.0f};
        Cross(from, pick, axis);
        Unit(axis);
        const float along = Dot(axis, v);
        for (int k = 0; k < 3; ++k) out[k] = 2.0f * along * axis[k] - v[k];
        return;
    }
    float ax[3];
    Cross(axis, v, ax);
    const float av = Dot(axis, v);
    const float k1 = 1.0f / (1.0f + c);
    const float r[3] = {v[0] * c + ax[0] + axis[0] * av * k1, v[1] * c + ax[1] + axis[1] * av * k1,
                        v[2] * c + ax[2] + axis[2] * av * k1};
    out[0] = r[0];
    out[1] = r[1];
    out[2] = r[2];
}

// Turns `v` about unit `axis` by `deg`.
inline void TurnAbout(const float axis[3], float deg, const float v[3], float out[3]) {
    const float a = deg * 0.0174532925f, c = std::cos(a), s = std::sin(a);
    float ax[3];
    Cross(axis, v, ax);
    const float av = Dot(axis, v);
    const float r[3] = {v[0] * c + ax[0] * s + axis[0] * av * (1.0f - c),
                        v[1] * c + ax[1] * s + axis[1] * av * (1.0f - c),
                        v[2] * c + ax[2] * s + axis[2] * av * (1.0f - c)};
    out[0] = r[0];
    out[1] = r[1];
    out[2] = r[2];
}

// The game's own quiver's X and Z in his body's terms (its face and its length as the game hangs
// it), from its drawn rows and the frame: kept once per quiver, so its face stays the game's.
struct Own {
    bool known = false;
    float x[3] = {-1.0f, 0.0f, 0.0f};  // without it: its X to his back
    float z[3] = {0.0f, 0.0f, 1.0f};
};

inline bool OwnInBody(const Frame& f, const float drawn[16], Own* out) {
    Own o;
    ToBody(f, drawn, o.x);
    ToBody(f, drawn + 8, o.z);
    if (!Unit(o.z)) return false;
    const float along = Dot(o.x, o.z);
    for (int k = 0; k < 3; ++k) o.x[k] -= along * o.z[k];
    if (!Unit(o.x)) return false;
    o.known = true;
    *out = o;
    return true;
}

// Where the quiver goes: its rows (X, Y, Z unit) and its origin, the mouth `mouthCm` up its Z
// from the origin (quiver_mesh.txt's mouth).
struct Place {
    float mouth[3] = {};
    float rows[16] = {};  // X, Y, Z; the origin at 12..14
};

inline bool Plan(const Frame& f, const Wear& w, float mouthCm, const Own& own, Place* out) {
    if (!std::isfinite(mouthCm) || !w.offset || !w.turn) return false;
    float zb[3], xb[3];
    MouthWay(w.turn, zb);
    if (own.known) {
        TurnShortWay(own.z, zb, own.x, xb);
    } else {
        for (int k = 0; k < 3; ++k) xb[k] = own.x[k];
    }
    // Square to the length, then the roll.
    const float along = Dot(xb, zb);
    for (int k = 0; k < 3; ++k) xb[k] -= along * zb[k];
    if (!Unit(xb)) {
        // Its face along its length: any way square to it (his up, or his back).
        const float up[3] = {0.0f, 0.0f, 1.0f}, backward[3] = {-1.0f, 0.0f, 0.0f};
        const float* pick = std::fabs(zb[2]) < 0.9f ? up : backward;
        const float a = Dot(pick, zb);
        for (int k = 0; k < 3; ++k) xb[k] = pick[k] - a * zb[k];
        if (!Unit(xb)) return false;
    }
    if (w.turn[2] != 0.0f) TurnAbout(zb, w.turn[2], xb, xb);
    float yb[3];
    Cross(zb, xb, yb);
    Place p;
    FromBody(f, xb, p.rows);
    FromBody(f, yb, p.rows + 4);
    FromBody(f, zb, p.rows + 8);
    for (int k = 0; k < 3; ++k) {
        p.mouth[k] = f.at[k] + w.offset[0] * f.forward[k] + w.offset[1] * f.left[k] + w.offset[2] * f.up[k];
        p.rows[12 + k] = p.mouth[k] - mouthCm * p.rows[8 + k];
    }
    p.rows[3] = p.rows[7] = p.rows[11] = 0.0f;
    p.rows[15] = 1.0f;
    if (!Finite3(p.mouth) || !Finite3(p.rows + 12)) return false;
    *out = p;
    return true;
}

// ---------------------------------------------------------------------------------------
// Into the game's joint.

// The local place and turn (rows in the joint's axes, unit) that put a thing hung on `parent`
// (the game's joint matrix: rows X, Y, Z and the place) at `world` (rows X, Y, Z unit, origin at
// 12..14): its place solved as GetPosition composes it (quivermesh::LocalFor), its turn against
// the joint's unit rows. False when the joint cannot be inverted.
inline bool LocalIn(const float parent[16], const float world[16], float local[3], float rows[16]) {
    if (!quivermesh::LocalFor(parent, world + 12, local)) return false;
    float axis[3][3];
    for (int r = 0; r < 3; ++r) {
        for (int k = 0; k < 3; ++k) axis[r][k] = parent[r * 4 + k];
        if (!Unit(axis[r])) return false;
    }
    for (int i = 0; i < 3; ++i) {
        for (int k = 0; k < 3; ++k) rows[i * 4 + k] = Dot(world + i * 4, axis[k]);
        rows[i * 4 + 3] = 0.0f;
    }
    rows[12] = rows[13] = rows[14] = 0.0f;
    rows[15] = 1.0f;
    return Finite3(local);
}

// The world rows of a local turn on `parent` (the other way round of LocalIn's turn).
inline bool WorldOf(const float parent[16], const float rows[16], float world[16]) {
    float axis[3][3];
    for (int r = 0; r < 3; ++r) {
        for (int k = 0; k < 3; ++k) axis[r][k] = parent[r * 4 + k];
        if (!Unit(axis[r])) return false;
    }
    for (int i = 0; i < 3; ++i) {
        for (int k = 0; k < 3; ++k) {
            world[i * 4 + k] = rows[i * 4] * axis[0][k] + rows[i * 4 + 1] * axis[1][k] + rows[i * 4 + 2] * axis[2][k];
        }
        world[i * 4 + 3] = 0.0f;
    }
    return true;
}

// Whether a local place is one to write: finite and within kMostLocal of the game's joint.
inline bool LocalOk(const float local[3]) {
    return Finite3(local) && quivermesh::Length(local) <= kMostLocal;
}

// The local turn as +0x110 holds it (x y z w): nativedraw::ToQuaternion of the rows, made unit;
// `way` -1 its conjugate (foreignweapon::QuaternionWay's two ways).
inline void QuatFromRows(int way, const float rows[16], float q[4]) {
    nativedraw::ToQuaternion(rows, q);
    const float l = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for (int k = 0; k < 4; ++k) q[k] = l > 0.0f ? q[k] / l : (k == 3 ? 1.0f : 0.0f);
    if (way < 0) {
        q[0] = -q[0];
        q[1] = -q[1];
        q[2] = -q[2];
    }
    if (q[3] < 0.0f) {  // one of the two signs, so a write is the same each image
        for (int k = 0; k < 4; ++k) q[k] = -q[k];
    }
}

// The rows of a turn as +0x110 holds it, read `way` (QuatFromRows' other way round).
inline bool RowsFromQuat(int way, const float qIn[4], float rows[16]) {
    float q[4] = {qIn[0], qIn[1], qIn[2], qIn[3]};
    const float l = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!(l > 0.5f) || !std::isfinite(l)) return false;
    for (float& c : q) c /= l;
    if (way < 0) {
        q[0] = -q[0];
        q[1] = -q[1];
        q[2] = -q[2];
    }
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    rows[0] = 1.0f - 2.0f * (y * y + z * z);
    rows[1] = 2.0f * (x * y + w * z);
    rows[2] = 2.0f * (x * z - w * y);
    rows[4] = 2.0f * (x * y - w * z);
    rows[5] = 1.0f - 2.0f * (x * x + z * z);
    rows[6] = 2.0f * (y * z + w * x);
    rows[8] = 2.0f * (x * z + w * y);
    rows[9] = 2.0f * (y * z - w * x);
    rows[10] = 1.0f - 2.0f * (x * x + y * y);
    rows[3] = rows[7] = rows[11] = rows[12] = rows[13] = rows[14] = 0.0f;
    rows[15] = 1.0f;
    return true;
}

// How +0x110 reads against the local rows the game draws it with: +1 as QuatFromRows(+1), -1
// its conjugate, 0 not told (neither within `least`, as |cos| of the half angle, or the turn
// too small to tell them apart).
inline int TurnWay(const float game[4], const float rows[16], float least) {
    float q[4];
    QuatFromRows(1, rows, q);
    const float gl = std::sqrt(game[0] * game[0] + game[1] * game[1] + game[2] * game[2] + game[3] * game[3]);
    if (!(gl > 0.5f) || !std::isfinite(gl)) return 0;
    const float same = std::fabs((game[0] * q[0] + game[1] * q[1] + game[2] * q[2] + game[3] * q[3]) / gl);
    const float conj = std::fabs((-game[0] * q[0] - game[1] * q[1] - game[2] * q[2] + game[3] * q[3]) / gl);
    if (std::fabs(same - conj) < 0.02f) return 0;
    if (same >= least && same > conj) return 1;
    if (conj >= least && conj > same) return -1;
    return 0;
}
inline constexpr float kWayLeast = 0.99f;  // half-angle cos: 16 deg (the joint and +0x150 a frame apart)

// The angle between two directions (deg).
inline float AngleDeg(const float a[3], const float b[3]) {
    const float la = std::sqrt(Dot(a, a)), lb = std::sqrt(Dot(b, b));
    if (!(la > 1.0e-5f) || !(lb > 1.0e-5f)) return 180.0f;
    const float c = std::fmax(-1.0f, std::fmin(1.0f, Dot(a, b) / (la * lb)));
    return std::acos(c) * 57.2957795f;
}

// Whether the game draws the turn written at +0x110: each image the drawn Z (+0x150) against the
// Z written (deg) and the drawn origin against the origin written (cm). Only images where the
// place followed count (the place is +0x120's, known to be drawn each image since 2026-12-06).
class TurnWatch {
public:
    enum class Say { Nothing, Took, Flip, Kept };
    static constexpr int kTookImages = 10;
    static constexpr int kBadImages = 60;  // about half a second at 90 to 120 images a second
    static constexpr float kTookDeg = 12.0f;
    static constexpr float kBadDeg = 30.0f;
    static constexpr float kPlaceCm = 6.0f;

    Say Add(float degOff, float cmOff) {
        if (kept_ || !std::isfinite(degOff) || !std::isfinite(cmOff) || cmOff > kPlaceCm) {
            good_ = bad_ = 0;
            return Say::Nothing;
        }
        if (degOff <= kTookDeg) {
            bad_ = 0;
            if (++good_ == kTookImages && !took_) {
                took_ = true;
                return Say::Took;
            }
            return Say::Nothing;
        }
        good_ = 0;
        if (degOff >= kBadDeg && ++bad_ >= kBadImages) {
            bad_ = 0;
            took_ = false;
            if (!flipped_) {
                flipped_ = true;
                return Say::Flip;
            }
            kept_ = true;
            return Say::Kept;
        }
        return Say::Nothing;
    }
    bool kept() const { return kept_; }
    bool took() const { return took_; }
    bool flipped() const { return flipped_; }
    void Reset() { *this = TurnWatch(); }

private:
    int good_ = 0, bad_ = 0;
    bool took_ = false, flipped_ = false, kept_ = false;
};

// ---------------------------------------------------------------------------------------
// For the log: how low the quiver reaches.

// The quiver's body below its origin (cm along -Z to its closed end) and its radius: NOT read
// from the game (its mesh's box is not known; docs/RE-NOTES.md), a guess from the grabs (the
// mouth 17 cm up from the origin) for the log's lowest point and the selftest's saddle.
inline constexpr float kBodyBelowOrigin = 28.0f;
inline constexpr float kRadius = 5.5f;

// Its closed end: `below` cm down its Z from its origin.
inline void ClosedEnd(const Place& p, float below, float out[3]) {
    for (int k = 0; k < 3; ++k) out[k] = p.rows[12 + k] - below * p.rows[8 + k];
}

// The lowest point of the quiver's body (a capsule from its closed end to its mouth, `radius`
// round) along `up` from `from` (cm): how far above `from` it reaches down to. NAN for no up.
inline float LowestOver(const Place& p, const float up[3], const float from[3],
                        float below = kBodyBelowOrigin, float radius = kRadius) {
    float closed[3];
    ClosedEnd(p, below, closed);
    const float d1[3] = {closed[0] - from[0], closed[1] - from[1], closed[2] - from[2]};
    const float d2[3] = {p.mouth[0] - from[0], p.mouth[1] - from[1], p.mouth[2] - from[2]};
    float u[3] = {up[0], up[1], up[2]};
    if (!Unit(u)) return NAN;
    return std::fmin(Dot(d1, u), Dot(d2, u)) - radius;
}

// The game's arrow while it waits in the quiver (bow_grips.txt's 6th number; joint 637, the arrow
// along its joint's +X, ArrowNock.h kArrowAxis): its tip down the quiver (+X = -z), its joint
// `outCm` out of the mouth (WaitingOut), its other two rows the hand's (`held`) made square.
// Until 2026-12-16 it only took the quiver's origin, keeping the hand's turn, so it stood out of
// the quiver any way the right hand pointed. False when `z` is no way.
inline constexpr float kNockOut = 4.0f;  // the least its joint stands out of the mouth (cm)

// How far its joint stands out of the mouth so that its front (`front` cm ahead of the joint:
// ArrowNock.h kArrowReach, 72) stops at the quiver's closed end (`mouthCm` + `below` in from the
// mouth), not through it: at 12:19 of 2026-12-16 the game's arrow, its joint 4 cm out, came out
// of the closed end by the left hip, by the bow hand.
inline float WaitingOut(float front, float mouthCm, float below = kBodyBelowOrigin) {
    const float out = front - (mouthCm + below);
    return std::isfinite(out) && out > kNockOut ? out : kNockOut;
}

inline bool WaitingArrow(const float held[16], const float mouth[3], const float zIn[3], float outCm,
                         float out[16]) {
    float x[3] = {-zIn[0], -zIn[1], -zIn[2]};
    if (!Unit(x) || !Finite3(mouth)) return false;
    float y[3] = {held[4], held[5], held[6]};
    float a = Dot(y, x);
    for (int k = 0; k < 3; ++k) y[k] -= a * x[k];
    if (!Unit(y)) {
        // The hand's Y along the quiver: take its Z instead.
        for (int k = 0; k < 3; ++k) y[k] = held[8 + k];
        a = Dot(y, x);
        for (int k = 0; k < 3; ++k) y[k] -= a * x[k];
        if (!Unit(y)) {
            const float pick[3] = {std::fabs(x[2]) < 0.9f ? 0.0f : 1.0f, 0.0f, std::fabs(x[2]) < 0.9f ? 1.0f : 0.0f};
            Cross(pick, x, y);
            if (!Unit(y)) return false;
        }
    }
    float z[3];
    Cross(x, y, z);
    for (int k = 0; k < 3; ++k) {
        out[k] = x[k];
        out[4 + k] = y[k];
        out[8 + k] = z[k];
        out[12 + k] = mouth[k] - (std::isfinite(outCm) ? outCm : kNockOut) * x[k];
    }
    out[3] = held[3];
    out[7] = held[7];
    out[11] = held[11];
    out[15] = held[15];
    return true;
}

// The quiver as the game draws it (+0x150: rows X, Y, Z and its origin): its mouth `mouthCm` up
// its Z, and its Z made unit. False when it is not a frame.
inline bool DrawnMouth(const float drawn[16], float mouthCm, float mouth[3], float z[3]) {
    for (int k = 0; k < 3; ++k) z[k] = drawn[8 + k];
    if (!Unit(z) || !Finite3(drawn + 12) || !std::isfinite(mouthCm)) return false;
    for (int k = 0; k < 3; ++k) mouth[k] = drawn[12 + k] + mouthCm * z[k];
    return true;
}

}  // namespace tsv::quiverplace
