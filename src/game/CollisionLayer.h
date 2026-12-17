#pragma once

// The collision layer class (docs/COLLISION-LAYER-AUDIT.md section 3): one collider per weapon,
// built from its def, that every layer reads. No game code here, so it can be tested on its own
// (collision_layer_selftest).
//
// The owner, 2026-12-14: "in the weapon system class that the enemy weapons would inherit, maybe
// we should have a class that gives them that collision layer as well [...] So when they inherit
// it, they automatically just pick up what they need to, so that they can collide with things.
// And then as we add weapons, we don't have to make custom colliders or anything, they would just
// work."
//
// A weapon gets its collider the way it gets its grab anchors: from its def (Weapon.h WeaponDef,
// its `spec` geometry and its `collision` part, CollisionSpec.h). ColliderOf is the only way to
// make one. Each layer keeps its own solver and takes its own view of the one collider:
//   TouchView  the world: walls, rocks, trees, the ground (BladeTouch.h);
//   BodyView   Jin's own body, his scabbard and sheath, a lying weapon (SwordBody.h);
//   PairView   two held weapons, one in each hand (WeaponCollide.h);
//   LyingCapsules  a weapon lying in the world, as an obstacle for every held one;
//   GuardSegment   a shield's guard (ShieldGuard.h), from the same face.
// A blade (the katana, the tanto, every sword) gets today's shapes, number for number (the
// golden test in collision_layer_selftest): the katana's feel is tuned in the headset, so its
// views must never move. A pole's body view runs its whole length (what ForeignWeapon.h
// BodyShapeOf did). With `shaped` (C4, the default; no_weapon_collide.txt brings back today's), a
// heavy weapon has its fat head and a shield its face: strips side by side across its X, with
// room left at the body (kShieldBodyRoom) so one held at the chest is not pushed every image.
//
// The curve of the katana (nativedraw::CurveY) is added by the caller, as before.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "game/BladeTouch.h"
#include "game/CollisionSpec.h"
#include "game/HeldBlade.h"
#include "game/Recoil.h"
#include "game/ShieldGuard.h"
#include "game/SwordBody.h"
#include "game/Weapon.h"
#include "game/WeaponCollide.h"

namespace tsv::collisionlayer {

// A pole's haft (cm), for the stops (P1b; was ForeignWeapon.h kHaftRadius).
inline constexpr float kHaftRadius = 2.0f;
// A shield's face (C4): how thick it is at its rim (cm: the radius of its points in the world and
// at the body), how much smaller the body sees it at every edge (cm), and its strips in a pair.
inline constexpr float kShieldRim = 3.0f;
inline constexpr float kShieldBodyRoom = 8.0f;
inline constexpr int kShieldStrips = weaponcollide::kMostStrips;
// The thinnest blade a strip must not let through between two strips (cm: the tanto's tip).
inline constexpr float kThinnestBlade = 0.6f;

struct Collider {
    const char* name = "";
    heldblade::Spec spec;          // its geometry (the views are made from it)
    Build build = Build::Blade;
    float headFrom = NAN;          // a pole's or a heavy's head (Weapon.h WeaponDef::headFrom)
    float headRadius = NAN;        // a heavy's head with `shaped`, else NAN (the blade's)
    float halfWidth = 0.0f;        // a shield's face, each way of its axis (cm); 0 not a shield
    float guardHigh = 0.0f, guardWide = 0.0f;  // a tall shield's guard (CollisionSpec.h)
    Material material = Material::Steel;
    Material haft = Material::Steel;
    uint32_t layers = kAll;
    bool shaped = true;            // C4's real shapes (false: today's, no_weapon_collide.txt)
    bool Whole() const { return build != Build::Blade && build != Build::Shield && std::isfinite(headFrom); }
    bool Face() const { return shaped && build == Build::Shield && halfWidth > 0.0f; }
    bool FatHead() const { return shaped && build == Build::Heavy && std::isfinite(headRadius) && headRadius > 0.0f; }
};

// The only way to make one: from a def.
inline Collider ColliderOf(const weapon::WeaponDef& d, bool shaped = true) {
    Collider c;
    c.name = d.name ? d.name : "";
    c.spec = d.spec;
    c.build = d.collision.build;
    c.headFrom = d.headFrom;
    c.headRadius = shaped ? d.collision.headRadius : NAN;
    c.halfWidth = std::isfinite(d.collision.width) && d.collision.width > 0.0f ? 0.5f * d.collision.width : 0.0f;
    c.guardHigh = d.collision.guardHigh;
    c.guardWide = d.collision.guardWide;
    c.material = d.collision.material;
    c.haft = d.collision.haft;
    c.layers = d.collision.layers;
    c.shaped = shaped;
    // A pole made before CollisionSpec had a build (a def with a head): its whole length.
    if (c.build == Build::Blade && std::isfinite(d.headFrom)) {
        c.build = Build::Pole;
    }
    return c;
}

// A blade's: the katana and the tanto as the game side has them (KatanaSpec, TantoHeldNow), with
// the def's name.
inline Collider ColliderOf(const heldblade::Spec& s, const char* name) {
    weapon::WeaponDef d;
    d.name = name;
    d.spec = s;
    return ColliderOf(d, true);
}

inline const char* NameOf(const Collider& c) { return c.name && *c.name ? c.name : heldblade::KindName(c.spec.kind); }

// --- The world (BladeTouch.h): six points along it, each with its radius --------------------
// A shield's face: its rim, its points in order along its Z as the world's solve wants them
// (its bottom, the hand, the left and right rims across the middle, above, its top).
inline void ShieldFace(const Collider& c, float* low, float* high, float* mid, float* across) {
    const heldblade::Spec& s = c.spec;
    *low = s.pommel + kShieldRim;
    *high = s.tip - kShieldRim;
    if (*low > *high) {
        *low = *high = 0.5f * (s.pommel + s.tip);
    }
    *mid = std::fmax(s.hand, std::fmin(*high, 0.5f * (s.pommel + s.tip)));
    *across = std::fmax(0.0f, c.halfWidth - kShieldRim);
}

inline bladetouch::Shape TouchView(const Collider& c) {
    if (c.Face()) {
        bladetouch::Shape shape;
        float low, high, mid, across;
        ShieldFace(c, &low, &high, &mid, &across);
        const float hand = std::fmax(low, std::fmin(mid, c.spec.hand));
        const float p[bladetouch::kPoints][3] = {{0.0f, 0.0f, low},   {0.0f, 0.0f, hand},
                                                 {-across, 0.0f, mid}, {across, 0.0f, mid},
                                                 {0.0f, 0.0f, 0.5f * (mid + high)}, {0.0f, 0.0f, high}};
        for (int i = 0; i < bladetouch::kPoints; ++i) {
            std::memcpy(shape.local[i], p[i], sizeof(p[i]));
            shape.radius[i] = kShieldRim;
        }
        return shape;
    }
    bladetouch::Shape shape = heldblade::TouchShape(c.spec);
    if (c.FatHead()) {
        for (int i = 2; i < bladetouch::kPoints; ++i) {  // the guard (where its head begins) to the tip
            shape.radius[i] = std::fmax(shape.radius[i], c.headRadius);
        }
    }
    return shape;
}

// --- Jin's body (SwordBody.h): ten places, each with its radius -------------------------------
inline swordbody::Shape BodyView(const Collider& c) {
    const heldblade::Spec& s = c.spec;
    if (c.Face()) {
        // Three strips of three, up, down and up again (the thin things between two places see
        // the lines between them), and the hand; kShieldBodyRoom in from every edge.
        swordbody::Shape shape;
        float low, high, mid, across;
        ShieldFace(c, &low, &high, &mid, &across);
        low = std::fmin(mid, low + kShieldBodyRoom);
        high = std::fmax(mid, high - kShieldBodyRoom);
        across = std::fmax(0.0f, across - kShieldBodyRoom);
        const float xs[3] = {-across, 0.0f, across};
        const float zs[3] = {low, mid, high};
        int n = 0;
        for (int col = 0; col < 3; ++col) {
            for (int row = 0; row < 3; ++row) {
                const int r = col % 2 == 0 ? row : 2 - row;
                shape.local[n][0] = xs[col];
                shape.local[n][2] = zs[r];
                shape.radius[n] = kShieldRim;
                ++n;
            }
        }
        shape.local[n][2] = std::fmax(low, std::fmin(high, s.hand));  // the middle again: the hand
        shape.radius[n] = kShieldRim;
        shape.hand[2] = s.hand;
        shape.most = swordbody::kMost * std::fmax(1.0f, (s.tip - s.pommel) / (swordbody::kTo - swordbody::kFrom));
        return shape;
    }
    if (!c.Whole()) {
        return heldblade::BodyShape(s);
    }
    // A pole's WHOLE length, the butt end too (held at the hip it must not pass through him), the
    // haft thin, the head as a blade (a heavy's: its own).
    swordbody::Shape shape;
    const float from = s.pommel, to = s.tip;
    for (int i = 0; i < swordbody::kSamples; ++i) {
        const float z = from + (to - from) * static_cast<float>(i) / (swordbody::kSamples - 1);
        shape.local[i][2] = z;
        const bool head = z >= c.headFrom;
        shape.radius[i] = i == swordbody::kSamples - 1 ? s.tipRadius : head ? s.bladeRadius : kHaftRadius;
        if (head && c.FatHead()) {
            shape.radius[i] = std::fmax(shape.radius[i], c.headRadius);
        }
    }
    shape.hand[2] = s.hand;
    shape.most = swordbody::kMost * std::fmax(1.0f, (to - from) / (swordbody::kTo - swordbody::kFrom));
    return shape;
}

// --- Held against held (WeaponCollide.h): a handle and three pieces --------------------------
inline weaponcollide::Shape PairView(const Collider& c) {
    weaponcollide::Shape shape = weaponcollide::ShapeOf(c.spec);
    if (c.Face()) {
        // Its face: kShieldStrips strips along its Z, side by side across its X, each as thick as
        // a blade may not pass between two of them.
        const heldblade::Spec& s = c.spec;
        const int n = kShieldStrips;
        // Strips at -w..w (w = halfWidth - r), n of them: apart 2w/(n-1); r covers half of that.
        const float r = std::fmax(kShieldRim, (c.halfWidth - (n - 1) * kThinnestBlade) / static_cast<float>(n));
        const float w = std::fmax(0.0f, c.halfWidth - r);
        float low = s.pommel + r, high = s.tip - r;
        if (low > high) {
            low = high = 0.5f * (s.pommel + s.tip);
        }
        for (int i = 0; i < weaponcollide::kPoints; ++i) {
            shape.local[i][0] = shape.local[i][1] = 0.0f;
            shape.local[i][2] = low + (high - low) * static_cast<float>(i) / (weaponcollide::kPoints - 1);
        }
        for (int i = 0; i < weaponcollide::kPieces; ++i) {
            shape.radius[i] = r;
        }
        shape.strips = n;
        for (int k = 0; k < n; ++k) {
            shape.stripX[k] = n > 1 ? -w + 2.0f * w * static_cast<float>(k) / (n - 1) : 0.0f;
        }
        // What stops a blade (WeaponCollide.h Plate): a round one its disc; a tall one its whole 126 by
        // 83 cm, its long side along X (the strips covered 83 of the 126: a blade passed over and under).
        shape.plate.on = true;
        shape.plate.round = !(c.guardHigh > 0.0f);
        shape.plate.halfX = c.guardHigh > 0.0f ? c.guardHigh : c.halfWidth;
        shape.plate.halfZ = 0.5f * (s.tip - s.pommel);
        shape.plate.midZ = 0.5f * (s.tip + s.pommel);
        shape.plate.half = kShieldRim;
        return shape;
    }
    if (c.FatHead()) {
        for (int i = 1; i < weaponcollide::kPieces; ++i) {  // its head: the guard to the tip
            shape.radius[i] = std::fmax(shape.radius[i], c.headRadius);
        }
    }
    return shape;
}

// --- Lying in the world: capsules for every held weapon (SwordBody.h kOtherBlade) --------------
// `frame`: where it lies (rows X, Y, Z and its place; in the space the capsules are wanted in).
// A blade from its guard to its tip; a pole from its butt to its tip (its haft thin, its head as
// its head is); a shield's face as strips. Returns how many were written (at most `most`).
inline int LyingCapsules(const Collider& c, const float frame[16], swordbody::Capsule* out, int most) {
    const heldblade::Spec& s = c.spec;
    int n = 0;
    const auto put = [&](float ax, float az, float bx, float bz, float radius) {
        if (n >= most) return;
        const float a[3] = {ax, 0.0f, az}, b[3] = {bx, 0.0f, bz};
        float pa[3], pb[3];
        bladetouch::ToWorld(a, frame, pa);
        bladetouch::ToWorld(b, frame, pb);
        swordbody::Set(pa, pb, radius, &out[n++]);
    };
    if (c.Face()) {
        // Three strips (the lying set is small), each as thick as a blade may not pass between.
        const int strips = 3 < most ? 3 : most;
        const float r = std::fmax(kShieldRim, (c.halfWidth - (strips - 1) * kThinnestBlade) / static_cast<float>(strips));
        const float w = std::fmax(0.0f, c.halfWidth - r);
        float low = s.pommel + r, high = s.tip - r;
        if (low > high) {
            low = high = 0.5f * (s.pommel + s.tip);
        }
        for (int k = 0; k < strips; ++k) {
            const float x = strips > 1 ? -w + 2.0f * w * static_cast<float>(k) / (strips - 1) : 0.0f;
            put(x, low, x, high, r);
        }
        return n;
    }
    if (c.Whole()) {
        const float head = std::fmax(s.pommel, std::fmin(s.tip, c.headFrom));
        put(0.0f, s.pommel, 0.0f, head, kHaftRadius);
        put(0.0f, head, 0.0f, s.tip, c.FatHead() ? std::fmax(s.bladeRadius, c.headRadius) : s.bladeRadius);
        return n;
    }
    put(0.0f, s.guard, 0.0f, s.tip, s.bladeRadius);
    return n;
}

// --- A shield's guard (ShieldGuard.h), from the same face -------------------------------------
// Its segment along its Z and its reach: the face's half width (the guard's numbers as before).
inline bool GuardSegment(const Collider& c, float from[3], float to[3], float* radius) {
    if (c.build == Build::Shield && shieldguard::TallSegment(c.spec.pommel, c.spec.tip, c.guardHigh, c.guardWide, from, to)) {
        *radius = c.guardWide;
        return true;
    }
    *radius = c.halfWidth;
    return c.build == Build::Shield && shieldguard::Segment(c.spec.pommel, c.spec.tip, c.halfWidth, from, to);
}

// --- At a clash ----------------------------------------------------------------------------------
// What it is to the other weapon's recoil (Recoil.h: how hard it strikes).
inline recoil::Weapon RecoilClass(const Collider& c) {
    switch (c.build) {
        case Build::Pole: return recoil::Weapon::Pole;
        case Build::Heavy: return recoil::Weapon::Heavy;
        case Build::Shield: return recoil::Weapon::Shield;
        default: return recoil::Weapon::Sword;
    }
}

// A piece's material (WeaponCollide.h's pieces: 0 the handle or haft, 1 to 3 the blade or head).
inline Material MaterialOf(const Collider& c, int piece) {
    if (c.build == Build::Shield) {
        return c.material;
    }
    return piece == weaponcollide::kHandle ? c.haft : c.material;
}

// The game's surface the sparks are made as (ContactSparks.h): SolidMetal (3) for steel or iron,
// Wood (7) for wood or hide.
inline constexpr int kSurfaceMetal = 3;
inline constexpr int kSurfaceWood = 7;
inline int SparkSurface(Material m) {
    return m == Material::Wood || m == Material::Hide ? kSurfaceWood : kSurfaceMetal;
}
// For a pair: the softer of the two meeting pieces (wood on steel rings as wood).
inline int SparkSurface(const Collider& a, int pieceA, const Collider& b, int pieceB) {
    const int sa = SparkSurface(MaterialOf(a, pieceA < 0 ? 1 : pieceA));
    const int sb = SparkSurface(MaterialOf(b, pieceB < 0 ? 1 : pieceB));
    return sa == kSurfaceWood || sb == kSurfaceWood ? kSurfaceWood : kSurfaceMetal;
}

// One line for the log: "an enemy's round shield: shield, 5 strips 62 cm across, wood".
inline int Describe(const Collider& c, char* out, size_t size) {
    const weaponcollide::Shape p = PairView(c);
    if (c.Face()) {
        return std::snprintf(out, size, "%s: shield, %d strips %.0f cm across (%.1f cm each), %s, %.0f cm room at the body",
                             NameOf(c), p.strips, static_cast<double>(2.0f * c.halfWidth), static_cast<double>(p.radius[0]),
                             MaterialName(c.material), static_cast<double>(kShieldBodyRoom));
    }
    if (c.FatHead()) {
        return std::snprintf(out, size, "%s: heavy, its head %.0f cm thick from %.0f cm, %s on %s", NameOf(c),
                             static_cast<double>(2.0f * c.headRadius), static_cast<double>(c.headFrom),
                             MaterialName(c.material), MaterialName(c.haft));
    }
    return std::snprintf(out, size, "%s: %s, %.0f to %.0f cm, %s%s", NameOf(c), BuildName(c.build),
                         static_cast<double>(c.spec.pommel), static_cast<double>(c.spec.tip), MaterialName(c.material),
                         c.shaped ? "" : " (today's shapes: no_weapon_collide.txt)");
}

}  // namespace tsv::collisionlayer
