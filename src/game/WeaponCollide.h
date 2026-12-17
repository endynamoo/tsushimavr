#pragma once

// The weapon system's collision layer (docs/WEAPON-SYSTEM.md): two held weapons meet. No game
// code here, so it can be tested on its own (weapon_collide_selftest).
//
// The owner, 2026-12-07: "For the weapon system class, make sure we have some sort of physics
// layer that allows weapons to collide with each other even when you're dual wielding them,
// and they should also follow the same rules that we've already built. They shouldn't pass
// through our own body, so on and so forth."
//
// Every weapon is the same here: its WeaponDef's geometry (heldblade::Spec: the pommel, the
// guard, the tip and their radii, its mass) makes its SHAPE, a handle and three pieces of
// blade, each a capsule along its own +Z. No weapon has code of its own.
//
// Two held weapons (one in each hand: dual wielding) are a PAIR. Each image the pair finds
// the nearest two pieces (a blade on a blade, or a blade on the other's handle; never the two
// handles, which are the player's own fists) and, where they overlap, pushes them apart along
// the way between them, each by its share (the lighter weapon, and the one in one hand rather
// than two, gives more). The push is a plane for each weapon, solved as the world's and Jin's
// own stops are (BladeTouch.h Solve: turned round the hand, and moved), so the hand that holds
// it is drawn where its stopped weapon is held.
//
// Each blade stays on its own side: the pair remembers which side of the other each was on
// (the way between them, from the shown weapons, every image), so a fast swing that would
// carry one blade through the other in a single image stops at its near side. A push needing
// more than kMost cm (or kMostTurn) lets them pass, as Jin's body does, until they are apart.
// Two weapons that begin overlapping (one taken across the other) are not stopped until they
// are apart. Letting go glides back to the player's hands (kFade), with no jump.
//
// A shield is a PLATE (2026-12-17, the owner, headset, bout 370: "You can slowly pass the katana
// through it when it should be blocked but when a fast swing approaches it is correctly blocked").
// It was five capsules side by side, and three things let a blade past them: a blade lying along them
// (within 15 degrees) was pushed out along the way between the two nearest lines, so on the FAR side
// once it was past the middle (the selftest has it); a push of more than 30 cm let go (five times in 5 s
// in that bout's log); and a tall shield's covered 83 of its 126 cm. Now its face is one flat thing with two sides and a rim. The
// blade stays on the side it was on however slowly or deep it is pushed (up to Plate::most), and gets
// to the other side only round the rim, which stops it edge on.
//
// A new contact is a CLASH when they came together at kClash cm/s or more (sparks, the clash
// in both controllers and a recoil, in CameraProbe.cpp), else a TOUCH (the contact buzz).

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "game/BladeTouch.h"
#include "game/HeldBlade.h"
#include "game/Weapon.h"

namespace tsv::weaponcollide {

using bladetouch::Correction;
using bladetouch::Distance;
using bladetouch::Dot;

inline constexpr int kPieces = 4;  // the handle, and three along the blade
inline constexpr int kPoints = kPieces + 1;
inline constexpr int kHandle = 0;  // piece 0: from the pommel to the guard
inline constexpr float kClash = 150.0f;    // cm/s together: a clash (ContactSparks.h kImpact)
inline constexpr float kMost = 30.0f;      // cm of any point from the player's: let through
inline constexpr float kMostTurn = 1.2f;   // rad (69 deg): too
inline constexpr float kFade = bladetouch::kFade;  // s to glide back after letting go
inline constexpr float kJump = 60.0f;      // cm of a hand in one image: starts again
inline constexpr float kBothHands = 1.6f;  // a weapon in two hands is that much firmer
inline constexpr float kParallel = 0.25f;  // below this sine the two lie along each other
inline constexpr float kEdge = 1.0e-3f;    // of a piece: its end, not inside it
inline constexpr float kSlop = 0.01f;      // cm of overlap that is no contact
inline constexpr int kRounds = 3;
// A face (a shield's, CollisionLayer.h): its chain repeated side by side, at most this many.
inline constexpr int kMostStrips = 5;

// A shield's face, in its own space: flat across X and Z, its two sides along Y.
struct Plate {
    bool on = false;
    bool round = false;   // an ellipse, else a rectangle
    float halfX = 0.0f, halfZ = 0.0f;
    float midX = 0.0f, midZ = 0.0f;
    float y = 0.0f;       // where the board is along Y
    float half = 0.0f;    // half its thickness
    float most = 60.0f;   // cm the player's blade is past the face or the rim: let through
};
inline constexpr float kPlateTurn = 1.75f;  // rad (100 deg): too
inline constexpr int kPlateRounds = 6;

// A weapon's shape, in its own space (+Z from the handle to the tip): its points from the
// pommel through the guard to the tip, each piece's radius, the hand (what it turns round)
// and how heavy it is (heldblade::Spec mass: the katana 1).
struct Shape {
    float local[kPoints][3] = {};
    float radius[kPieces] = {};
    float hand[3] = {};
    float mass = 1.0f;
    // A face (a shield, CollisionLayer.h PairView): the chain above repeated `strips` times side
    // by side, each `stripX` cm along the weapon's own X. 1, at 0 (every blade): the chain itself.
    int strips = 1;
    float stripX[kMostStrips] = {};
    Plate plate;  // a shield's face: what stops a blade (two shields meet by their strips)
};

inline int Strips(const Shape& s) { return s.strips < 1 ? 1 : s.strips > kMostStrips ? kMostStrips : s.strips; }

// From any weapon's geometry. Straight: the caller may add a curve to local[i][1] (the
// katana's nativedraw::CurveY, as for its other shapes), and to hand[1].
inline Shape ShapeOf(const heldblade::Spec& s) {
    Shape shape;
    const float z[kPoints] = {s.pommel, s.guard, s.guard + (s.tip - s.guard) / 3.0f,
                              s.guard + (s.tip - s.guard) * 2.0f / 3.0f, s.tip};
    for (int i = 0; i < kPoints; ++i) {
        shape.local[i][2] = z[i];
    }
    shape.radius[kHandle] = s.pommelRadius;
    shape.radius[1] = s.bladeRadius;
    shape.radius[2] = s.bladeRadius;
    shape.radius[3] = 0.5f * (s.bladeRadius + s.tipRadius);
    shape.hand[2] = s.hand;
    shape.mass = std::isfinite(s.mass) && s.mass > 0.01f ? s.mass : 1.0f;
    return shape;
}

inline Shape ShapeOf(const weapon::WeaponDef& d) { return ShapeOf(d.spec); }

// Whether two held weapons are a pair at all: each in a hand, not the same hand. A weapon in
// two hands has no other weapon, so two-handing is never touched by this layer.
inline bool Collides(int handA, int handB) { return handA >= 0 && handB >= 0 && handA != handB; }

// Which of Jin's arms stop a held weapon (SwordBody.h), for any weapon in either hand: never
// the forearm and palm of the hand that holds it (`hand`) or of a second hand on it
// (`support`: two hands, the katana's left as its second, the blade wipe's pinch; -1 none);
// never the upper arm of its own hand when it is held in reverse (its blade lies along that
// forearm). The other hand's forearm and palm (free, or holding the other weapon) do.
struct ArmStops {
    bool upperArm[2] = {};
    bool forearm[2] = {};
};

inline ArmStops ArmStopsFor(int hand, bool reverse, int support, const bool fresh[2]) {
    ArmStops out;
    for (int side = 0; side < 2; ++side) {
        out.upperArm[side] = fresh[side] && !(reverse && side == hand);
        out.forearm[side] = fresh[side] && side != hand && side != support;
    }
    return out;
}

// --- Geometry --------------------------------------------------------------------------------
inline void Cross(const float a[3], const float b[3], float out[3]) { bladetouch::Cross(a, b, out); }

inline void Lerp(const float a[3], const float b[3], float t, float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = a[k] + (b[k] - a[k]) * t;
    }
}

// The nearest points of segments p1-q1 and p2-q2 (Ericson, Real-Time Collision Detection
// 5.1.9): their places along each (0 to 1) and the points. Returns the distance.
inline float Closest(const float p1[3], const float q1[3], const float p2[3], const float q2[3],
                     float* s, float* t, float c1[3], float c2[3]) {
    float d1[3], d2[3], r[3];
    for (int k = 0; k < 3; ++k) {
        d1[k] = q1[k] - p1[k];
        d2[k] = q2[k] - p2[k];
        r[k] = p1[k] - p2[k];
    }
    const float a = Dot(d1, d1), e = Dot(d2, d2), f = Dot(d2, r);
    constexpr float kTiny = 1.0e-8f;
    float ss = 0.0f, tt = 0.0f;
    if (a <= kTiny && e <= kTiny) {
        ss = tt = 0.0f;
    } else if (a <= kTiny) {
        tt = std::fmin(1.0f, std::fmax(0.0f, f / e));
    } else {
        const float c = Dot(d1, r);
        if (e <= kTiny) {
            ss = std::fmin(1.0f, std::fmax(0.0f, -c / a));
        } else {
            const float b = Dot(d1, d2);
            const float denom = a * e - b * b;
            ss = denom > kTiny * a * e ? std::fmin(1.0f, std::fmax(0.0f, (b * f - c * e) / denom))
                                       : 0.0f;
            tt = (b * ss + f) / e;
            if (tt < 0.0f) {
                tt = 0.0f;
                ss = std::fmin(1.0f, std::fmax(0.0f, -c / a));
            } else if (tt > 1.0f) {
                tt = 1.0f;
                ss = std::fmin(1.0f, std::fmax(0.0f, (b - c) / a));
            }
        }
    }
    Lerp(p1, q1, ss, c1);
    Lerp(p2, q2, tt, c2);
    *s = ss;
    *t = tt;
    return Distance(c1, c2);
}

// The points of a weapon where it is (`frame`, rows X, Y, Z, place), with a correction round
// its hand (bladetouch::Place; none for the player's own).
// `strip`: which of a face's strips (Shape::stripX); a blade's only one is 0, at its own axis.
inline void PointsOf(const Shape& shape, int strip, const float frame[16], const Correction& fix,
                     float out[kPoints][3]) {
    float pivot[3];
    bladetouch::ToWorld(shape.hand, frame, pivot);
    const float dx = strip >= 0 && strip < kMostStrips ? shape.stripX[strip] : 0.0f;
    for (int i = 0; i < kPoints; ++i) {
        float p[3];
        if (dx == 0.0f) {
            bladetouch::ToWorld(shape.local[i], frame, p);
        } else {
            const float at[3] = {shape.local[i][0] + dx, shape.local[i][1], shape.local[i][2]};
            bladetouch::ToWorld(at, frame, p);
        }
        bladetouch::Place(fix, pivot, p, out[i]);
    }
}

inline void Points(const Shape& shape, const float frame[16], const Correction& fix,
                   float out[kPoints][3]) {
    PointsOf(shape, 0, frame, fix, out);
}

// The two nearest pieces of A and B, and which side of B A is on.
struct Near {
    bool found = false;
    int a = -1, b = -1;   // the pieces
    float s = 0.0f, t = 0.0f;  // along each piece, 0 to 1
    float atA[3] = {}, atB[3] = {};  // on their axes
    float n[3] = {0.0f, 0.0f, 1.0f};  // the way from B toward A: A's side
    float gap = 1.0e9f;   // cm between their surfaces along n; below 0 they overlap (or crossed)
    float rA = 0.0f, rB = 0.0f;
    int sa = 0, sb = 0;   // which strip of each (a face's; a blade's is 0)
};

// `side` (if known): the way from B toward A one image ago. Where two pieces cross inside
// both, the way between them is across both (their cross product), turned to that side: once
// a blade has gone through the other, its gap is below 0 by how far through it went. At an end
// (going round a tip) or lying along each other, it is the way between the nearest points.
inline Near Nearest(const float A[kPoints][3], const Shape& sa, const float B[kPoints][3],
                    const Shape& sb, const float side[3], bool sideKnown) {
    Near best;
    for (int i = 0; i < kPieces; ++i) {
        for (int j = 0; j < kPieces; ++j) {
            if (i == kHandle && j == kHandle) {
                continue;  // the two fists: the player's own hands
            }
            Near n;
            n.a = i;
            n.b = j;
            n.rA = sa.radius[i];
            n.rB = sb.radius[j];
            const float dist = Closest(A[i], A[i + 1], B[j], B[j + 1], &n.s, &n.t, n.atA, n.atB);
            if (!std::isfinite(dist)) {
                continue;
            }
            float d[3], ua[3], ub[3], c[3];
            for (int k = 0; k < 3; ++k) {
                d[k] = n.atA[k] - n.atB[k];
                ua[k] = A[i + 1][k] - A[i][k];
                ub[k] = B[j + 1][k] - B[j][k];
            }
            Cross(ua, ub, c);
            const float la = std::sqrt(Dot(ua, ua)), lb = std::sqrt(Dot(ub, ub));
            const float lc = std::sqrt(Dot(c, c));
            const bool inside = n.s > kEdge && n.s < 1.0f - kEdge && n.t > kEdge && n.t < 1.0f - kEdge;
            float sep = dist;
            if (inside && la > 1.0e-4f && lb > 1.0e-4f && lc > kParallel * la * lb) {
                const float* ref = sideKnown ? side : d;
                const float sign = Dot(c, ref) < 0.0f ? -1.0f : 1.0f;
                for (int k = 0; k < 3; ++k) {
                    n.n[k] = sign * c[k] / lc;
                }
                sep = Dot(d, n.n);
            } else if (dist > 1.0e-4f) {
                for (int k = 0; k < 3; ++k) {
                    n.n[k] = d[k] / dist;
                }
            } else if (sideKnown) {
                std::memcpy(n.n, side, sizeof(n.n));
                sep = 0.0f;
            }
            n.gap = sep - n.rA - n.rB;
            n.found = true;
            if (n.gap < best.gap) {
                best = n;
            }
        }
    }
    return best;
}

// The nearest two pieces over every strip of each (a blade has one: Nearest itself).
inline Near NearestStrips(const float A[][kPoints][3], int nA, const Shape& sa, const float B[][kPoints][3],
                          int nB, const Shape& sb, const float side[3], bool sideKnown) {
    if (nA == 1 && nB == 1) {
        return Nearest(A[0], sa, B[0], sb, side, sideKnown);
    }
    Near best;
    for (int i = 0; i < nA; ++i) {
        for (int j = 0; j < nB; ++j) {
            Near n = Nearest(A[i], sa, B[j], sb, side, sideKnown);
            n.sa = i;
            n.sb = j;
            if (n.found && (!best.found || n.gap < best.gap)) {
                best = n;
            }
        }
    }
    return best;
}

// --- A blade and a shield's face -----------------------------------------------------------------
// A point of the world (or a model space) in a frame's own (rows X, Y, Z: orthonormal).
inline void LocalIn(const float p[3], const float frame[16], float out[3]) {
    const float d[3] = {p[0] - frame[12], p[1] - frame[13], p[2] - frame[14]};
    for (int row = 0; row < 3; ++row) {
        out[row] = d[0] * frame[row * 4] + d[1] * frame[row * 4 + 1] + d[2] * frame[row * 4 + 2];
    }
}

// A weapon's frame, moved by its correction round its hand.
inline void FrameWith(const Shape& shape, const float frame[16], const Correction& fix, float out[16]) {
    float pivot[3];
    bladetouch::ToWorld(shape.hand, frame, pivot);
    std::memcpy(out, frame, 16 * sizeof(float));
    for (int row = 0; row < 3; ++row) {
        bladetouch::PlaceDirection(fix, frame + row * 4, out + row * 4);
    }
    bladetouch::Place(fix, pivot, frame + 12, out + 12);
}

struct PlateHit {
    float gap = 1.0e9f;   // cm between the blade and the face (or the rim); below 0 it is past it
    int piece = -1;       // of the blade
    float s = 0.0f;       // along that piece, 0 to 1
    float on[3] = {};     // where, on the shield, in its own space
    float n[3] = {};      // the way out for the blade, the frame's space
    float radius = 0.0f;  // the blade's there, and half the board
};

inline bool OverPlate(const Plate& p, float x, float z, float grow = 1.0f) {
    const float a = (x - p.midX) / (p.halfX * grow), b = (z - p.midZ) / (p.halfZ * grow);
    return p.round ? a * a + b * b <= 1.0f : std::fabs(a) <= 1.0f && std::fabs(b) <= 1.0f;
}

// The part of a piece (shield space, `a` to `b`) over the outline, 0 to 1. False: none.
inline bool ClipToPlate(const Plate& p, const float a[3], const float b[3], float* t0, float* t1) {
    const float ax = (a[0] - p.midX) / p.halfX, az = (a[2] - p.midZ) / p.halfZ;
    const float dx = (b[0] - a[0]) / p.halfX, dz = (b[2] - a[2]) / p.halfZ;
    *t0 = 0.0f;
    *t1 = 1.0f;
    if (p.round) {
        const float A = dx * dx + dz * dz, B = ax * dx + az * dz, C = ax * ax + az * az - 1.0f;
        if (A < 1.0e-9f) {
            return C <= 0.0f;
        }
        const float D = B * B - A * C;
        if (!(D > 0.0f)) {
            return false;
        }
        const float root = std::sqrt(D);
        *t0 = std::fmax(0.0f, (-B - root) / A);
        *t1 = std::fmin(1.0f, (-B + root) / A);
        return *t0 <= *t1;
    }
    const float from[2] = {ax, az}, way[2] = {dx, dz};
    for (int k = 0; k < 2; ++k) {
        if (std::fabs(way[k]) < 1.0e-9f) {
            if (std::fabs(from[k]) > 1.0f) {
                return false;
            }
            continue;
        }
        const float u = (-1.0f - from[k]) / way[k], v = (1.0f - from[k]) / way[k];
        *t0 = std::fmax(*t0, std::fmin(u, v));
        *t1 = std::fmin(*t1, std::fmax(u, v));
    }
    return *t0 <= *t1;
}

// The blade (its points in the shield's space, `local`) against the face, held to `side` (+1 the
// shield's +Y, -1 the other): its deepest place over the outline. Not its handle: that is a fist.
inline PlateHit FaceOf(const float local[kPoints][3], const Shape& blade, const Plate& p, float side,
                       const float frame[16]) {
    PlateHit best;
    for (int i = 1; i < kPieces; ++i) {
        float t[2];
        if (!ClipToPlate(p, local[i], local[i + 1], &t[0], &t[1])) {
            continue;
        }
        for (const float s : t) {
            float at[3];
            Lerp(local[i], local[i + 1], s, at);
            const float gap = side * (at[1] - p.y) - p.half - blade.radius[i];
            if (gap < best.gap) {
                best.gap = gap;
                best.piece = i;
                best.s = s;
                best.on[0] = at[0];
                best.on[1] = p.y;
                best.on[2] = at[2];
                best.radius = blade.radius[i] + p.half;
            }
        }
    }
    for (int k = 0; k < 3; ++k) {
        best.n[k] = side * frame[4 + k];
    }
    return best;
}

// The blade edge on into the rim: where it goes through the board, pushed out past the nearest rim.
inline PlateHit RimOf(const float local[kPoints][3], const Shape& blade, const Plate& p, const float frame[16]) {
    PlateHit best;
    for (int i = 1; i < kPieces; ++i) {
        const float y0 = local[i][1] - p.y, y1 = local[i + 1][1] - p.y;
        if ((y0 > 0.0f) == (y1 > 0.0f)) {
            continue;
        }
        float at[3];
        const float s = y0 / (y0 - y1);
        Lerp(local[i], local[i + 1], s, at);
        if (!OverPlate(p, at[0], at[2])) {
            continue;
        }
        const float x = at[0] - p.midX, z = at[2] - p.midZ;
        float way[2], in;
        if (p.round) {
            const float gx = x / (p.halfX * p.halfX), gz = z / (p.halfZ * p.halfZ);
            const float g = std::sqrt(gx * gx + gz * gz);
            way[0] = g > 1.0e-9f ? gx / g : 1.0f;
            way[1] = g > 1.0e-9f ? gz / g : 0.0f;
            const float out = std::sqrt(x * x / (p.halfX * p.halfX) + z * z / (p.halfZ * p.halfZ));
            in = (1.0f - out) * std::fmin(p.halfX, p.halfZ);
        } else {
            const float dx = p.halfX - std::fabs(x), dz = p.halfZ - std::fabs(z);
            way[0] = dx < dz ? (x < 0.0f ? -1.0f : 1.0f) : 0.0f;
            way[1] = dx < dz ? 0.0f : (z < 0.0f ? -1.0f : 1.0f);
            in = std::fmin(dx, dz);
        }
        best.gap = -(in + blade.radius[i]);
        best.piece = i;
        best.s = s;
        best.on[0] = at[0] + way[0] * in;
        best.on[1] = p.y;
        best.on[2] = at[2] + way[1] * in;
        best.radius = blade.radius[i];
        for (int k = 0; k < 3; ++k) {
            best.n[k] = way[0] * frame[k] + way[1] * frame[8 + k];
        }
        break;
    }
    return best;
}

// Which side of the board a blade that is not over it (or is clear of it) is on: the side with the
// more room, or, beside it, its own place nearest the board's middle.
inline float SideOf(const float local[kPoints][3], const Shape& blade, const Plate& p, const float frame[16]) {
    const float up = FaceOf(local, blade, p, 1.0f, frame).gap, down = FaceOf(local, blade, p, -1.0f, frame).gap;
    if (up < 1.0e8f || down < 1.0e8f) {
        return up >= down ? 1.0f : -1.0f;
    }
    float least = 1.0e9f, y = 1.0f;
    for (int i = 1; i < kPoints; ++i) {
        const float x = (local[i][0] - p.midX) / p.halfX, z = (local[i][2] - p.midZ) / p.halfZ;
        if (x * x + z * z < least) {
            least = x * x + z * z;
            y = local[i][1] - p.y;
        }
    }
    return y < 0.0f ? -1.0f : 1.0f;
}

// --- The pair ----------------------------------------------------------------------------------
enum class Event : uint8_t { None, Touch, Clash, Through };

inline const char* EventName(Event e) {
    switch (e) {
        case Event::Touch: return "touch";
        case Event::Clash: return "clash";
        case Event::Through: return "let through";
        default: return "none";
    }
}

struct Result {
    Correction fix[2];        // A's and B's, round their hands (bladetouch::Place)
    float pivot[2][3] = {};   // the player's hand points on A and B
    bool touching = false;    // held apart now
    Event event = Event::None;  // this image's: a new contact, or let through
    float speed = 0.0f;       // cm/s they came together at, there (a new contact's)
    float push = 0.0f;        // cm: the furthest point of either from the player's
    float along = 0.0f;       // cm along A from its hand to where they meet
    float at[3] = {};         // where they meet, between the two surfaces
    float n[3] = {};          // the way from B toward A there
    int pieceA = -1, pieceB = -1;  // the pieces that met (a new contact's or a held one's)
};

class Pair {
public:
    bool touching() const { return touching_; }
    bool passing() const { return passing_; }
    unsigned through() const { return through_; }
    unsigned started() const { return started_; }

    // `frameA` and `frameB`: the two weapons as the player holds them (the same space, e.g.
    // Jin's model space), their shapes, and how many hands hold each (1 or 2). `active`: both
    // in hand and allowed to stop. `dt` in s; `turnLength` as BladeTouch.h's.
    Result Update(const float frameA[16], const Shape& a, float handsA, const float frameB[16],
                  const Shape& b, float handsB, bool active, float dt, float turnLength) {
        Result out;
        bool ok = dt >= 0.0f && dt <= 0.5f;
        for (int k = 0; k < 16; ++k) {
            ok = ok && std::isfinite(frameA[k]) && std::isfinite(frameB[k]);
        }
        const int nA = Strips(a), nB = Strips(b);
        float PA[kMostStrips][kPoints][3], PB[kMostStrips][kPoints][3];
        for (int s = 0; s < nA; ++s) {
            PointsOf(a, s, frameA, Correction(), PA[s]);
        }
        for (int s = 0; s < nB; ++s) {
            PointsOf(b, s, frameB, Correction(), PB[s]);
        }
        bladetouch::ToWorld(a.hand, frameA, out.pivot[0]);
        bladetouch::ToWorld(b.hand, frameB, out.pivot[1]);
        if (!ok || (valid_ && (!(Distance(out.pivot[0], lastPivot_[0]) < kJump) ||
                               !(Distance(out.pivot[1], lastPivot_[1]) < kJump)))) {
            Reset();
            return out;
        }
        std::memcpy(lastPivot_, out.pivot, sizeof(lastPivot_));
        const float keep = std::exp(-dt / kFade);
        for (int w = 0; w < 2; ++w) {
            for (int k = 0; k < 3; ++k) {
                glide_[w].turn[k] *= keep;
                glide_[w].move[k] *= keep;
            }
        }
        // How fast each point moved: from the last pose that differs (the second eye of a
        // stereo pair repeats the first's).
        since_ += dt;
        bool moved = !speedKnown_;
        for (int i = 0; i < kPoints && !moved; ++i) {
            moved = Distance(PA[0][i], lastA_[0][i]) > 1.0e-3f || Distance(PB[0][i], lastB_[0][i]) > 1.0e-3f;
            for (int s = 1; s < nA && !moved; ++s) {
                moved = Distance(PA[s][i], lastA_[s][i]) > 1.0e-3f;
            }
            for (int s = 1; s < nB && !moved; ++s) {
                moved = Distance(PB[s][i], lastB_[s][i]) > 1.0e-3f;
            }
        }
        const bool speedOk = speedKnown_ && since_ > 1.0e-4f && since_ <= 0.25f;
        if (!active) {
            LetGo();
            touching_ = false;
            passing_ = false;
            valid_ = false;
            sideKnown_ = false;
            Remember(PA, nA, PB, nB, moved, frameA, frameB);
            return Finish(out, a, frameA, b, frameB);
        }
        if (a.plate.on != b.plate.on) {
            Against(&out, frameA, a, handsA, frameB, b, handsB, PA, PB, moved && speedOk, turnLength);
            Remember(PA, nA, PB, nB, moved, frameA, frameB);
            return Finish(out, a, frameA, b, frameB);
        }
        Near meet = NearestStrips(PA, nA, a, PB, nB, b, side_, sideKnown_);
        if (!valid_) {
            valid_ = true;
            if (meet.found && meet.gap < -kSlop) {
                passing_ = true;  // began in each other: not stopped until they are apart
                ++started_;
            }
        }
        if (passing_ && (!meet.found || meet.gap > 0.0f)) {
            passing_ = false;
        }
        const bool contact = meet.found && meet.gap < -kSlop && !passing_;
        Correction fix[2];
        if (contact) {
            const float mA = a.mass * Hands(handsA), mB = b.mass * Hands(handsB);
            const float shareA = mB / (mA + mB), shareB = 1.0f - shareA;
            bladetouch::Plane planes[2][kRounds];
            int count = 0;
            float n[3];
            std::memcpy(n, meet.n, sizeof(n));
            for (int round = 0; round < kRounds; ++round) {
                float DA[kMostStrips][kPoints][3], DB[kMostStrips][kPoints][3];
                for (int s = 0; s < nA; ++s) {
                    PointsOf(a, s, frameA, fix[0], DA[s]);
                }
                for (int s = 0; s < nB; ++s) {
                    PointsOf(b, s, frameB, fix[1], DB[s]);
                }
                const Near now = round == 0 ? meet : NearestStrips(DA, nA, a, DB, nB, b, n, true);
                if (!now.found || !(now.gap < -kSlop)) {
                    break;
                }
                const float depth = -now.gap;
                float drawnA[3], drawnB[3], playerA[3], playerB[3];
                Lerp(DA[now.sa][now.a], DA[now.sa][now.a + 1], now.s, drawnA);
                Lerp(DB[now.sb][now.b], DB[now.sb][now.b + 1], now.t, drawnB);
                Lerp(PA[now.sa][now.a], PA[now.sa][now.a + 1], now.s, playerA);
                Lerp(PB[now.sb][now.b], PB[now.sb][now.b + 1], now.t, playerB);
                bladetouch::Plane& pa = planes[0][count];
                bladetouch::Plane& pb = planes[1][count];
                ++count;
                Local(playerA, frameA, pa.local);
                Local(playerB, frameB, pb.local);
                pa.radius = pb.radius = now.rA + now.rB;
                for (int k = 0; k < 3; ++k) {
                    // Where the other will be once it has given its share, along n.
                    pa.at[k] = drawnB[k] - now.n[k] * depth * shareB;
                    pa.out[k] = now.n[k];
                    pb.at[k] = drawnA[k] + now.n[k] * depth * shareA;
                    pb.out[k] = -now.n[k];
                }
                bladetouch::Shape turnA, turnB;
                std::memcpy(turnA.local[bladetouch::kHand], a.hand, sizeof(a.hand));
                std::memcpy(turnB.local[bladetouch::kHand], b.hand, sizeof(b.hand));
                fix[0] = bladetouch::Solve(frameA, turnA, planes[0], count, Correction(), turnLength);
                fix[1] = bladetouch::Solve(frameB, turnB, planes[1], count, Correction(), turnLength);
            }
            float size = 0.0f;
            for (int w = 0; w < 2; ++w) {
                size = std::fmax(size, Moved(w == 0 ? a : b, w == 0 ? frameA : frameB, fix[w]));
            }
            const bool tooFar = !(size <= kMost) || !(bladetouch::Angle(fix[0]) <= kMostTurn) ||
                                !(bladetouch::Angle(fix[1]) <= kMostTurn);
            if (tooFar) {
                // Pushed too far through: they pass, and glide there; the side is the new one.
                passing_ = true;
                ++through_;
                fix[0] = fix[1] = Correction();
                for (int k = 0; k < 3; ++k) {
                    side_[k] = -meet.n[k];
                }
                sideKnown_ = true;
                out.event = Event::Through;
                LetGo();
                touching_ = false;
            } else {
                // Where they meet, how far along A, and how fast they came together.
                float playerA[3], playerB[3];
                Lerp(PA[meet.sa][meet.a], PA[meet.sa][meet.a + 1], meet.s, playerA);
                Lerp(PB[meet.sb][meet.b], PB[meet.sb][meet.b + 1], meet.t, playerB);
                out.pieceA = meet.a;
                out.pieceB = meet.b;
                if (moved && speedOk) {
                    float wasA[3], wasB[3], closing = 0.0f;
                    Lerp(lastA_[meet.sa][meet.a], lastA_[meet.sa][meet.a + 1], meet.s, wasA);
                    Lerp(lastB_[meet.sb][meet.b], lastB_[meet.sb][meet.b + 1], meet.t, wasB);
                    for (int k = 0; k < 3; ++k) {
                        const float vA = (playerA[k] - wasA[k]) / since_;
                        const float vB = (playerB[k] - wasB[k]) / since_;
                        closing -= (vA - vB) * meet.n[k];
                    }
                    speed_ = std::fmax(0.0f, closing);
                }
                if (!touching_) {
                    out.event = speed_ >= kClash ? Event::Clash : Event::Touch;
                }
                out.speed = speed_;
                touching_ = true;
                float along[3];
                for (int k = 0; k < 3; ++k) {
                    along[k] = playerA[k] - out.pivot[0][k];
                    out.at[k] = playerA[k] - meet.n[k] * meet.rA;
                    out.n[k] = meet.n[k];
                }
                float axis[3];
                for (int k = 0; k < 3; ++k) {
                    axis[k] = frameA[8 + k];
                }
                out.along = Dot(along, axis);
                std::memcpy(side_, meet.n, sizeof(side_));
                sideKnown_ = true;
                glide_[0] = glide_[1] = Correction();  // held again: from where the planes have it
                fix_[0] = fix[0];
                fix_[1] = fix[1];
            }
        } else {
            if (touching_) {
                LetGo();
            }
            touching_ = false;
            if (meet.found) {
                std::memcpy(side_, meet.n, sizeof(side_));
                sideKnown_ = true;
            }
            if (moved && speedOk) {
                speed_ = 0.0f;  // only a contact's own approach counts
            }
        }
        out.touching = touching_;
        Remember(PA, nA, PB, nB, moved, frameA, frameB);
        return Finish(out, a, frameA, b, frameB);
    }

    // The caller has had enough of it (ShieldStopGame.cpp): they pass until they are apart.
    void Pass() {
        if (!touching_) return;
        passing_ = true;
        rim_ = false;
        touching_ = false;
        ++through_;
        LetGo();
    }

    void Reset() {
        Pair fresh;  // the counts only count up, for the log
        fresh.through_ = through_;
        fresh.started_ = started_;
        *this = fresh;
    }

private:
    // A blade and a shield (one of the two is a plate): the blade stays on its side of the board.
    void Against(Result* out, const float frameA[16], const Shape& a, float handsA, const float frameB[16],
                 const Shape& b, float handsB, const float PA[][kPoints][3], const float PB[][kPoints][3],
                 bool speedOk, float turnLength) {
        const int shield = b.plate.on ? 1 : 0, blade = 1 - shield;
        const Shape* shapes[2] = {&a, &b};
        const float* frames[2] = {frameA, frameB};
        const Plate& plate = shapes[shield]->plate;
        const Shape& edge = *shapes[blade];
        const float(*player)[3] = blade == 0 ? PA[0] : PB[0];
        const float(*before)[3] = blade == 0 ? lastA_[0] : lastB_[0];
        float now[kPoints][3];
        for (int i = 0; i < kPoints; ++i) {
            LocalIn(player[i], frames[shield], now[i]);
        }
        const auto meetNow = [&](const float local[kPoints][3], const float frame[16]) {
            return rim_ ? RimOf(local, edge, plate, frame) : FaceOf(local, edge, plate, board_, frame);
        };
        if (!valid_) {
            valid_ = true;
            rim_ = false;
            board_ = now[1][1] < plate.y ? -1.0f : 1.0f;  // the side its guard is on
            if (FaceOf(now, edge, plate, board_, frames[shield]).gap < -kSlop) {
                passing_ = true;  // began in it: not stopped until they are apart
                ++started_;
            }
        }
        if (passing_) {
            const float side = SideOf(now, edge, plate, frames[shield]);
            if (FaceOf(now, edge, plate, side, frames[shield]).gap > 0.0f) {
                passing_ = false;
                board_ = side;
            }
        }
        PlateHit hit;
        if (!passing_) {
            hit = meetNow(now, frames[shield]);
            if (!touching_ && hit.gap < -kSlop && speedKnown_) {
                // Through the face, or round the rim? Where that place of the blade was last image.
                float was[kPoints][3], from[3], to[3];
                for (int i = 0; i < kPoints; ++i) {
                    LocalIn(before[i], lastFrame_[shield], was[i]);
                }
                Lerp(was[hit.piece], was[hit.piece + 1], hit.s, from);
                Lerp(now[hit.piece], now[hit.piece + 1], hit.s, to);
                const float d0 = board_ * (from[1] - plate.y), d1 = board_ * (to[1] - plate.y);
                bool round = d0 <= 0.0f;
                if (!round && d1 < 0.0f) {
                    const float f = d0 / (d0 - d1);
                    round = !OverPlate(plate, from[0] + (to[0] - from[0]) * f, from[2] + (to[2] - from[2]) * f, 1.02f);
                }
                if (round) {
                    hit = RimOf(now, edge, plate, frames[shield]);
                    rim_ = hit.gap < -kSlop;
                    if (!rim_) {
                        board_ = SideOf(now, edge, plate, frames[shield]);
                        hit = FaceOf(now, edge, plate, board_, frames[shield]);
                    }
                }
            }
        }
        if (passing_ || !(hit.gap < -kSlop)) {
            if (touching_) {
                LetGo();
            }
            touching_ = false;
            rim_ = false;
            if (!passing_) {
                board_ = SideOf(now, edge, plate, frames[shield]);
            }
            if (speedOk) {
                speed_ = 0.0f;
            }
            return;
        }
        const float mA = a.mass * Hands(handsA), mB = b.mass * Hands(handsB);
        const float share[2] = {mB / (mA + mB), mA / (mA + mB)};
        bladetouch::Plane planes[2][kPlateRounds];
        Correction fix[2];
        for (int round = 0; round < kPlateRounds; ++round) {
            float drawn[kPoints][3], local[kPoints][3], board[16];
            PointsOf(edge, 0, frames[blade], fix[blade], drawn);
            FrameWith(*shapes[shield], frames[shield], fix[shield], board);
            for (int i = 0; i < kPoints; ++i) {
                LocalIn(drawn[i], board, local[i]);
            }
            const PlateHit h = meetNow(local, board);
            if (!(h.gap < -kSlop)) {
                break;
            }
            float own[3], onBlade[3], onBoard[3];
            Lerp(player[h.piece], player[h.piece + 1], h.s, own);
            Lerp(drawn[h.piece], drawn[h.piece + 1], h.s, onBlade);
            bladetouch::ToWorld(h.on, board, onBoard);
            bladetouch::Plane& pe = planes[blade][round];
            bladetouch::Plane& pb = planes[shield][round];
            LocalIn(own, frames[blade], pe.local);
            std::memcpy(pb.local, h.on, sizeof(pb.local));
            pe.radius = pb.radius = h.radius;
            for (int k = 0; k < 3; ++k) {
                pe.at[k] = onBoard[k] + h.n[k] * h.gap * share[shield];  // once the board has given its share
                pe.out[k] = h.n[k];
                pb.at[k] = onBlade[k] - h.n[k] * h.gap * share[blade];
                pb.out[k] = -h.n[k];
            }
            for (int w = 0; w < 2; ++w) {
                bladetouch::Shape turn;
                std::memcpy(turn.local[bladetouch::kHand], shapes[w]->hand, sizeof(shapes[w]->hand));
                fix[w] = bladetouch::Solve(frames[w], turn, planes[w], round + 1, Correction(), turnLength);
            }
        }
        if (!(-hit.gap <= plate.most) || !(bladetouch::Angle(fix[0]) <= kPlateTurn) ||
            !(bladetouch::Angle(fix[1]) <= kPlateTurn)) {
            passing_ = true;
            rim_ = false;
            ++through_;
            out->event = Event::Through;
            LetGo();
            touching_ = false;
            return;
        }
        float at[3];
        Lerp(player[hit.piece], player[hit.piece + 1], hit.s, at);
        if (speedOk) {
            float was[3], board[3], boardWas[3], closing = 0.0f;
            Lerp(before[hit.piece], before[hit.piece + 1], hit.s, was);
            bladetouch::ToWorld(hit.on, frames[shield], board);
            bladetouch::ToWorld(hit.on, lastFrame_[shield], boardWas);
            for (int k = 0; k < 3; ++k) {
                closing -= ((at[k] - was[k]) - (board[k] - boardWas[k])) / since_ * hit.n[k];
            }
            speed_ = std::fmax(0.0f, closing);
        }
        if (!touching_) {
            out->event = speed_ >= kClash ? Event::Clash : Event::Touch;
        }
        out->speed = speed_;
        out->touching = touching_ = true;
        out->pieceA = blade == 0 ? hit.piece : 1;
        out->pieceB = blade == 1 ? hit.piece : 1;
        const float* axis = frames[0] + 8;
        for (int k = 0; k < 3; ++k) {
            out->n[k] = blade == 0 ? hit.n[k] : -hit.n[k];
            out->at[k] = at[k] - hit.n[k] * edge.radius[hit.piece];
            out->along += (at[k] - out->pivot[0][k]) * axis[k];
        }
        glide_[0] = glide_[1] = Correction();
        fix_[0] = fix[0];
        fix_[1] = fix[1];
    }

    static float Hands(float hands) {
        return std::isfinite(hands) && hands > 1.0f ? 1.0f + (kBothHands - 1.0f) * std::fmin(1.0f, hands - 1.0f)
                                                   : 1.0f;
    }

    static void Local(const float p[3], const float frame[16], float out[3]) { LocalIn(p, frame, out); }

    static float Moved(const Shape& s, const float frame[16], const Correction& fix) {
        float most = 0.0f;
        for (int strip = 0; strip < Strips(s); ++strip) {
            float player[kPoints][3], drawn[kPoints][3];
            PointsOf(s, strip, frame, Correction(), player);
            PointsOf(s, strip, frame, fix, drawn);
            for (int i = 0; i < kPoints; ++i) {
                most = std::fmax(most, Distance(player[i], drawn[i]));
            }
        }
        return most;
    }

    void LetGo() {
        for (int w = 0; w < 2; ++w) {
            for (int k = 0; k < 3; ++k) {
                glide_[w].turn[k] += fix_[w].turn[k];
                glide_[w].move[k] += fix_[w].move[k];
            }
            fix_[w] = Correction();
        }
    }

    void Remember(const float PA[][kPoints][3], int nA, const float PB[][kPoints][3], int nB, bool moved,
                  const float frameA[16], const float frameB[16]) {
        if (moved) {
            std::memcpy(lastFrame_[0], frameA, sizeof(lastFrame_[0]));
            std::memcpy(lastFrame_[1], frameB, sizeof(lastFrame_[1]));
            std::memcpy(lastA_, PA, sizeof(lastA_[0]) * static_cast<size_t>(nA));
            std::memcpy(lastB_, PB, sizeof(lastB_[0]) * static_cast<size_t>(nB));
            since_ = 0.0f;
            speedKnown_ = true;
        }
    }

    Result& Finish(Result& out, const Shape& a, const float frameA[16], const Shape& b,
                   const float frameB[16]) {
        for (int w = 0; w < 2; ++w) {
            for (int k = 0; k < 3; ++k) {
                out.fix[w].turn[k] = (touching_ ? fix_[w].turn[k] : 0.0f) + glide_[w].turn[k];
                out.fix[w].move[k] = (touching_ ? fix_[w].move[k] : 0.0f) + glide_[w].move[k];
            }
        }
        out.push = std::fmax(Moved(a, frameA, out.fix[0]), Moved(b, frameB, out.fix[1]));
        return out;
    }

    bool valid_ = false;
    bool sideKnown_ = false;
    bool touching_ = false;
    bool passing_ = false;
    bool speedKnown_ = false;
    float side_[3] = {0.0f, 0.0f, 1.0f};
    float lastPivot_[2][3] = {};
    float lastA_[kMostStrips][kPoints][3] = {};
    float lastB_[kMostStrips][kPoints][3] = {};
    float lastFrame_[2][16] = {};
    float board_ = 1.0f;  // the side of a shield's board the blade is on
    bool rim_ = false;    // it stopped at the rim, not at the face
    float since_ = 0.0f;
    float speed_ = 0.0f;
    Correction fix_[2];
    Correction glide_[2];
    unsigned through_ = 0;
    unsigned started_ = 0;
};

// --- The log -----------------------------------------------------------------------------------
// "collide: the katana x the tanto at 42 cm along, push 1.8 cm, clash": `along` is how far
// along A from its hand they met.
inline int Format(char* out, size_t size, const char* nameA, const char* nameB, float along,
                  float push, bool clash) {
    return std::snprintf(out, size, "collide: %s x %s at %.0f cm along, push %.1f cm, %s", nameA,
                         nameB, static_cast<double>(along), static_cast<double>(push),
                         clash ? "clash" : "touch");
}

// At most one line in `gap` ms (the log's rate limit), counting what it held back.
class Gate {
public:
    explicit Gate(uint64_t gap = 250) : gap_(gap) {}
    bool Allow(uint64_t now) {
        if (last_ != 0 && now - last_ < gap_) {
            ++held_;
            return false;
        }
        last_ = now == 0 ? 1 : now;
        return true;
    }
    unsigned TakeHeld() {
        const unsigned h = held_;
        held_ = 0;
        return h;
    }

private:
    uint64_t gap_;
    uint64_t last_ = 0;
    unsigned held_ = 0;
};

// --- Guard surfaces: which of Jin's guards meets an enemy's attack (hand-to-hand H2) -----------
// Every held weapon and the bare hands' forearms (Unarmed.h) are guard surfaces; each judges an
// attack by its own reach and grade (BladeBlock.h for a blade or a scabbard, unarmed::ArmGrade
// for a forearm). Which one meets it is one rule for all: the NEAREST of those that met it, so
// a blade nearer the attack than an arm keeps it, and an arm nearer than the blade takes it. A
// tie goes to the one listed first (the blade before the arms).
enum class GuardKind : uint8_t { Blade, SecondBlade, Scabbard, Forearm };

inline const char* GuardKindName(GuardKind k) {
    switch (k) {
        case GuardKind::SecondBlade:
            return "the second blade";
        case GuardKind::Scabbard:
            return "the held scabbard";
        case GuardKind::Forearm:
            return "a forearm";
        default:
            return "the blade";
    }
}

struct GuardHit {
    GuardKind kind = GuardKind::Blade;
    int side = -1;              // a forearm's: 0 the left, 1 the right
    bool met = false;           // within its reach, and graded (not None)
    float distance = 1.0e9f;    // cm from the attack's weapon, where they were nearest
};

// The index of the guard that meets the attack, or -1 if none met it.
inline int PickGuard(const GuardHit* hits, int count) {
    int best = -1;
    for (int i = 0; i < count; ++i) {
        if (!hits[i].met || !std::isfinite(hits[i].distance)) {
            continue;
        }
        if (best < 0 || hits[i].distance < hits[best].distance) {
            best = i;
        }
    }
    return best;
}

}  // namespace tsv::weaponcollide
