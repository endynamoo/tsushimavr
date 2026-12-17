#pragma once

// The back slot for a taken enemy weapon (back_slot.txt; the owner, 2026-12-14: "Back right
// shoulder, but we have to move the smoke bomb"). A weapon taken from an enemy (ForeignWeapon.h)
// let go with the hand behind the right shoulder is slung there instead of dropped: a pole across
// the back, a sword hilt up, a mace or an axe head up; a shield flat across the back, its outer face
// out. A free hand gripping behind the right shoulder takes it back into that hand.
//
// TWO slots, each on its own (the owner, 2026-12-17: a shield "got stuck in my hand when try to
// stow it with a weapon already stowed"): the weapon's (swords, poles, maces, axes) and the
// shield's. Slinging one never touches the other. Into the same full slot the new one goes on and
// the old one falls (the hand is open: nothing comes into a hand that does not grip; SlingInto).
// With both full, the right hand takes the weapon and the left the shield (TakeFrom). Saved with
// the mod's equipment record (Equipment.h), both as `mounted back`.
//
// The shield hung on the left forearm until 2026-12-17 (the owner: "its stowed backwards on the left
// arm, or you can just stow it on the back to avoid confusion of it actually being equipped"): now
// on the back, where it does not guard. A hand holding a shield may also let it go behind the LEFT
// shoulder (LeftZoneDistance): a let-go takes nothing from the bow there, which needs a press. A
// slung weapon then hangs over the shield (SlungFrame `over`).
//
// No game or Windows code here (backslot_selftest). The game's side is ForeignWeaponGame.cpp
// (the slot's game object, written each image as a held one is) and CameraProbe.cpp (the zone,
// the presses, the place).
//
// back_slot.txt: on with no file. Words: "off"; "reach <cm>" (the zone round the spot, 8 to 40);
// "slow <cm/s>" (a let-go faster than this is a throw, not a sling; 50 to 1000). The same file's
// quiver_* lines (quiver_lower_back, quiver_offset, quiver_turn, quiver_joint, quiver_saddle_offset,
// quiver_saddle_turn) place the game's quiver (QuiverPlace.h), and its bow_* lines (bow_place,
// bow_offset, bow_turn, bow_saddle_offset, bow_saddle_turn) the game's bow (BowPlace.h); this parser
// passes over them. The stowed shield's place, live (cm forward, left and up of the chest joint to
// its handle, and degrees its lower end stands out from the back): "shield_offset -33 6 -38",
// "shield_lean 5" (the tall shield on foot), "shield_saddle_offset -37 6 -15", "shield_saddle_lean
// 12" (the tall shield in the saddle), "round_shield_offset -33 0 -12", "round_shield_lean 3" (the
// round shield and the buckler, both ways).

#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>

#include "game/BowGrips.h"
#include "game/TorsoGadgets.h"

namespace tsv::backslot {

struct Config {
    bool on = true;
    // 2026-12-15 (the owner, 12-14: "make it easier to holster weapons on back shoulder"): 22 to
    // 32 cm and 300 to 450 cm/s. The halberd's misses on 12-14 were "out of the zone" at 22 to
    // 27 cm; the zone stays right of the spine (kRightOf) and yields to the bow and the quiver
    // when a hand is nearer them (Yields).
    float reach = 32.0f;  // cm round kSpot
    float slow = 450.0f;  // cm/s
    // The stowed shield's handle (forward, left, up cm of the chest joint) and its lean (deg).
    struct Wear {
        float offset[3];
        float lean;
        bool operator==(const Wear&) const = default;
    };
    Wear tall = {{-33.0f, 6.0f, -38.0f}, 5.0f};
    Wear tallSaddle = {{-37.0f, 6.0f, -15.0f}, 12.0f};
    Wear round = {{-33.0f, 0.0f, -12.0f}, 3.0f};
    bool operator==(const Config&) const = default;
};
inline constexpr float kMostShieldOffset = 80.0f;  // cm, each way
inline constexpr float kMostShieldLean = 60.0f;    // deg, either way

inline Config Parse(const std::string& text) {
    Config c;
    std::istringstream in(text);
    std::string word;
    while (in >> word) {
        for (char& ch : word) {
            ch = static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch);
        }
        if (word == "off") {
            c.on = false;
        } else if (word == "on") {
            c.on = true;
        } else if (word == "reach" || word == "slow") {
            float v = NAN;
            if (in >> v && std::isfinite(v)) {
                if (word == "reach") {
                    c.reach = std::fmax(8.0f, std::fmin(40.0f, v));
                } else {
                    c.slow = std::fmax(50.0f, std::fmin(1000.0f, v));
                }
            } else {
                in.clear();
            }
        } else if (word == "shield_offset" || word == "shield_saddle_offset" || word == "round_shield_offset") {
            float v[3] = {NAN, NAN, NAN};
            bool ok = true;
            for (int i = 0; i < 3 && ok; ++i) {
                ok = static_cast<bool>(in >> v[i]) && std::fabs(v[i]) <= kMostShieldOffset;
            }
            if (ok) {
                Config::Wear& w = word[0] == 'r' ? c.round : word == "shield_offset" ? c.tall : c.tallSaddle;
                for (int i = 0; i < 3; ++i) w.offset[i] = v[i];
            }
            in.clear();
        } else if (word == "shield_lean" || word == "shield_saddle_lean" || word == "round_shield_lean") {
            float v = NAN;
            if (in >> v && std::fabs(v) <= kMostShieldLean) {
                (word[0] == 'r' ? c.round : word == "shield_lean" ? c.tall : c.tallSaddle).lean = v;
            }
            in.clear();
        }
    }
    return c;
}

// --- The zone ----------------------------------------------------------------------------------
// Behind the right shoulder, in the chest's frame (forward, left, up cm from joint 10): where the
// smoke bomb hung before it went to the belt (bout 121, {-6.6, -12.9, 34.4}), a little further
// back and lower, so the reach is over the shoulder to the back.
inline constexpr float kSpot[3] = {-12.0f, -15.0f, 28.0f};
// The hand must be behind this (cm along the chest's forward): a hand by the ear in front of the
// shoulder is not reaching back.
inline constexpr float kBehind = 2.0f;
// And right of this (cm along the chest's left; the spine is 0): the zone is behind the RIGHT
// shoulder, so however wide the reach, a hand behind the left shoulder (the bow's, BowGrips.h
// kBowSpot, 35 cm from kSpot) is never in it.
inline constexpr float kRightOf = 2.0f;

// How far the grip at `grip` (Jin's model space) is from the spot (cm), or -1 when it cannot be
// told or the hand is not behind the shoulder.
inline float ZoneDistance(const torsogadgets::Body& body, const float grip[3]) {
    torsogadgets::Frame f;
    if (!grip || !std::isfinite(grip[0] + grip[1] + grip[2]) ||
        !torsogadgets::AnchorFrame(body, torsogadgets::Anchor::Chest, &f)) {
        return -1.0f;
    }
    float d[3];
    for (int i = 0; i < 3; ++i) d[i] = grip[i] - f.at[i];
    const float fw = d[0] * f.forward[0] + d[1] * f.forward[1] + d[2] * f.forward[2];
    const float lf = d[0] * f.left[0] + d[1] * f.left[1] + d[2] * f.left[2];
    const float up = d[0] * f.up[0] + d[1] * f.up[1] + d[2] * f.up[2];
    if (!(fw <= kBehind) || !(lf <= kRightOf)) return -1.0f;
    const float a = fw - kSpot[0], b = lf - kSpot[1], c = up - kSpot[2];
    return std::sqrt(a * a + b * b + c * c);
}

// Behind the LEFT shoulder, kSpot's mirror: only for a held shield's let-go (the presses there are
// the bow's).
inline float LeftZoneDistance(const torsogadgets::Body& body, const float grip[3]) {
    torsogadgets::Body mirrored = body;  // the same place with left and right exchanged
    for (float& v : mirrored.left) v = -v;
    return ZoneDistance(mirrored, grip);
}

inline bool InZone(const Config& c, float cm) { return c.on && cm >= 0.0f && cm <= c.reach; }

// --- The neighbours: nearest wins ----------------------------------------------------------------
// A press in the zone takes the slung weapon back (MayUnsling). Other things are taken by a press
// near the zone: the bow behind the left shoulder, and the quiver (behind the right shoulder,
// 14 cm from kSpot, or on the right hip, 46 cm). Their spheres overlap the zone's, so a press
// there goes to the one the hand is nearer (as the gourd and the quiver settle it,
// torsogadgets::GourdFirst). The belt's gadgets (the gourd, the smoke bomb, the sticky bomb), the
// satchel and the scabbard's hip are 60 cm or more below the spot, out of any reach the zone can
// have (40): backslot_selftest checks it, so they are not rivals here.
struct Rival {
    const char* name = nullptr;
    float cm = -1.0f;     // the hand's distance to its spot (-1 not known)
    float reach = 0.0f;   // its own reach (cm)
};
inline constexpr int kMostRivals = 2;

// The bow and the quiver (bow_grips.txt's choice, its reaches) as rivals of a grip at `grip`
// (Jin's model space). `quiverAt`: where the quiver's handle is measured now (its mouth across the
// lower back, QuiverPlace.h; Jin's model space), or null for bow_grips.txt's spot; `bowAt` the
// same for the bow (its grip as it sits over the left shoulder, BowPlace.h), or null for kBowSpot.
// Returns how many were filled in `out`.
inline int Rivals(const torsogadgets::Body& body, const float grip[3], bowgrips::Quiver quiver, float bowReach,
                  float quiverReach, Rival out[kMostRivals], const float* quiverAt = nullptr,
                  const float* bowAt = nullptr) {
    int n = 0;
    if (!grip || !std::isfinite(grip[0] + grip[1] + grip[2])) return 0;
    auto addAt = [&](const char* name, const float at[3], float reach) {
        if (n >= kMostRivals) return;
        const float d[3] = {grip[0] - at[0], grip[1] - at[1], grip[2] - at[2]};
        out[n].name = name;
        out[n].cm = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        out[n].reach = reach;
        ++n;
    };
    auto add = [&](const char* name, const bowgrips::Spot& spot, float reach) {
        float at[3];
        if (bowgrips::SpotPoint(body, spot, at)) addAt(name, at, reach);
    };
    if (bowAt && std::isfinite(bowAt[0] + bowAt[1] + bowAt[2])) {
        addAt("bow", bowAt, bowReach);
    } else {
        add("bow", bowgrips::kBowSpot, bowReach);
    }
    if (quiver != bowgrips::Quiver::None) {
        if (quiverAt && std::isfinite(quiverAt[0] + quiverAt[1] + quiverAt[2])) {
            addAt("quiver", quiverAt, quiverReach);
        } else {
            add("quiver", bowgrips::QuiverSpot(quiver), quiverReach);
        }
    }
    return n;
}

// The rival a press `backCm` from the spot leaves the slot to: one within its own reach and
// nearer than the spot (null: the slot's). `n` at most kMostRivals.
inline const Rival* Yields(float backCm, const Rival* rivals, int n) {
    const Rival* best = nullptr;
    for (int i = 0; rivals && i < n && i < kMostRivals; ++i) {
        const Rival& r = rivals[i];
        if (!(r.cm >= 0.0f) || r.cm > r.reach || !(r.cm < backCm)) continue;
        if (!best || r.cm < best->cm) best = &r;
    }
    return best;
}

// 2026-12-14 (the owner, of a halberd let go over the shoulder: "it didn't work"): a long weapon
// is held far down its haft, so the hand may be nowhere near the spot while the haft lies over the
// shoulder. The nearest any point of its stretch from `a` to `b` (Jin's model space: the butt to
// the middle) comes to the spot, behind the shoulder (ZoneDistance), or -1.
inline constexpr int kStretchSteps = 24;
inline float StretchZoneDistance(const torsogadgets::Body& body, const float a[3], const float b[3]) {
    if (!a || !b) return -1.0f;
    float best = -1.0f;
    for (int i = 0; i <= kStretchSteps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kStretchSteps);
        const float p[3] = {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t};
        const float d = ZoneDistance(body, p);
        if (d >= 0.0f && (best < 0.0f || d < best)) best = d;
    }
    return best;
}

// The let-go's distance: the releasing hand's, or the weapon's stretch's when that is nearer.
inline float LetGoDistance(float handCm, float stretchCm) {
    if (handCm < 0.0f) return stretchCm;
    if (stretchCm < 0.0f) return handCm;
    return handCm < stretchCm ? handCm : stretchCm;
}

// Why a let-go was not slung (for the log), or null when it is.
inline const char* MissWhy(const Config& c, bool gripLet, float cm, float speed) {
    if (!c.on) return "back_slot.txt is off";
    if (!gripLet) return "not the grip's let-go";
    if (cm < 0.0f) return "neither the hand nor the haft is behind the right shoulder";
    if (cm > c.reach) return "out of the zone";
    if (std::isfinite(speed) && speed > c.slow) return "too fast (a throw)";
    return nullptr;
}

// --- How it hangs --------------------------------------------------------------------------------
enum class Hang : uint8_t {
    Diagonal,  // a pole: across the back, its head over the right shoulder
    HiltUp,    // a sword: its hilt behind the right shoulder, the blade down to the left
    HeadUp,    // a mace or an axe: its head behind the right shoulder, the haft down the back
    Shield,    // a shield: flat across the back, its outer face out (ShieldPlane, not SlungFrame)
};

inline Hang HangOf(bool pole, bool heavy, bool shield) {
    if (shield) return Hang::Shield;
    if (heavy) return Hang::HeadUp;
    if (pole) return Hang::Diagonal;
    return Hang::HiltUp;
}

inline const char* HangName(Hang h) {
    switch (h) {
        case Hang::Diagonal: return "across the back";
        case Hang::HiltUp: return "on the back, hilt up";
        case Hang::HeadUp: return "on the back, head up";
        case Hang::Shield: return "across the back, its face out";
    }
    return "?";
}

// The slot a weapon goes into: its own.
enum class Slot : uint8_t { Back = 0, Shield = 1 };
inline constexpr int kSlots = 2;
inline Slot SlotOf(bool shield) { return shield ? Slot::Shield : Slot::Back; }
inline const char* SlotName(Slot s) { return s == Slot::Shield ? "the shield's place on the back" : "the back"; }

// The numbers of each way (chest frame: forward, left, up cm; tilt deg from straight up/down).
struct Way {
    float at[3];      // the anchor point
    float tilt;       // deg toward his left (HiltUp: the blade's tip) or right (head up)
    bool down;        // its +Z points down
};
inline constexpr Way kHiltUp = {{-15.0f, -13.0f, 14.0f}, 20.0f, true};   // the hand's place on it
inline constexpr Way kHeadUp = {{-17.0f, -6.0f, -5.0f}, 15.0f, false};   // its middle
inline constexpr Way kDiagonal = {{-18.0f, 0.0f, -8.0f}, 35.0f, false};  // its middle

inline bool Unit3(float v[3]) {
    const float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (!(n > 1.0e-4f) || !std::isfinite(n)) return false;
    for (int i = 0; i < 3; ++i) v[i] /= n;
    return true;
}

// Rows X, Y, Z from Z and a wanted Y (made square to Z); X = Y x Z.
inline bool Rows(const float zIn[3], const float yWant[3], float out[16]) {
    float z[3] = {zIn[0], zIn[1], zIn[2]};
    if (!Unit3(z)) return false;
    const float along = yWant[0] * z[0] + yWant[1] * z[1] + yWant[2] * z[2];
    float y[3] = {yWant[0] - along * z[0], yWant[1] - along * z[1], yWant[2] - along * z[2]};
    if (!Unit3(y)) return false;
    const float x[3] = {y[1] * z[2] - y[2] * z[1], y[2] * z[0] - y[0] * z[2], y[0] * z[1] - y[1] * z[0]};
    for (int i = 0; i < 3; ++i) {
        out[i] = x[i];
        out[4 + i] = y[i];
        out[8 + i] = z[i];
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
    return true;
}

// --- The shield across the back ------------------------------------------------------------------
// A shield's own axes, measured (2026-12-17) from the game's meshes (mongol_shield_heavy_geom,
// mongol_shield_rank1_geom; the sizes by the box along Z in the logs) and the held shields of bouts
// 355 and 369: +Y its inner side (the handle), -Y its outer face; X along the handle's bar; Z across.
//   The tall shield (18): 126 cm along X, its rings at the +X end, 83 across Z, a hollow 33 deep:
//   its edges 13 to 16 cm to the inner side of the handle, its ridge and bosses 13 to 17 out.
//   The round one (17): 62 cm, its rim level with the handle, its dome 17 out, its cutout at -X.
// So upright is the rings up for the tall one and the cutout up for the round one, as both are held.
inline constexpr int32_t kTallShield = 18;
struct ShieldShape {
    float half;   // cm along X, each way of the handle
    float out;    // cm from the handle to its outermost, outward
    bool flip;    // its +X down
};
inline constexpr ShieldShape kTallShape = {63.0f, 16.0f, false};
inline constexpr ShieldShape kRoundShape = {31.0f, 17.0f, true};
inline const ShieldShape& ShieldShapeOf(int32_t type) { return type == kTallShield ? kTallShape : kRoundShape; }
// A slung weapon's line this far off the shield's outermost (the thickness of a blade or a haft).
inline constexpr float kOverShield = 4.0f;
// Its lowest edge kept this far over the ground on foot (a crouch would put it through), by a lift
// of at most kMostLift.
inline constexpr float kOverGround = 8.0f;
inline constexpr float kMostLift = 45.0f;

// Where the shield hangs: its handle and the way up, forward (into the back) and left along it.
struct ShieldPlane {
    float at[3] = {};
    float up[3] = {}, forward[3] = {}, left[3] = {};
    float out = 0.0f;  // the shape's
    bool flip = false;
};
// `saddle`: 0 on foot to 1 in the saddle (eased by the caller). Jin's model space: the ground on
// foot is its 0.
inline bool PlaneOf(const torsogadgets::Body& body, const Config& c, int32_t type, float saddle, ShieldPlane* out) {
    torsogadgets::Frame f;
    if (!torsogadgets::AnchorFrame(body, torsogadgets::Anchor::Chest, &f)) return false;
    const bool tall = type == kTallShield;
    const Config::Wear& a = tall ? c.tall : c.round;
    const Config::Wear& b = tall ? c.tallSaddle : c.round;
    const float t = std::isfinite(saddle) ? std::fmax(0.0f, std::fmin(1.0f, saddle)) : 0.0f;
    const ShieldShape& shape = ShieldShapeOf(type);
    ShieldPlane p;
    p.out = shape.out;
    p.flip = shape.flip;
    const float lean = (a.lean + (b.lean - a.lean) * t) * 0.0174532925f, cs = std::cos(lean), sn = std::sin(lean);
    for (int i = 0; i < 3; ++i) {
        p.up[i] = cs * f.up[i] + sn * f.forward[i];  // its top toward the back, its foot off it
        p.forward[i] = cs * f.forward[i] - sn * f.up[i];
        p.left[i] = f.left[i];
        float o[3];
        for (int k = 0; k < 3; ++k) o[k] = a.offset[k] + (b.offset[k] - a.offset[k]) * t;
        p.at[i] = f.at[i] + o[0] * f.forward[i] + o[1] * f.left[i] + o[2] * f.up[i];
    }
    const float low = p.at[2] - shape.half * std::fabs(p.up[2]);
    const float lift = std::fmax(0.0f, std::fmin(kMostLift, kOverGround - low)) * (1.0f - t);
    p.at[2] += lift;
    if (!std::isfinite(p.at[0] + p.at[1] + p.at[2] + p.up[0] + p.up[1] + p.up[2])) return false;
    *out = p;
    return true;
}
// The shield's own frame there (unit rows X, Y, Z and the handle's place).
inline void ShieldFrame(const ShieldPlane& p, float out[16]) {
    const float s = p.flip ? -1.0f : 1.0f;
    for (int i = 0; i < 3; ++i) {
        out[i] = s * p.up[i];
        out[4 + i] = p.forward[i];
        out[8 + i] = s * p.left[i];
        out[12 + i] = p.at[i];
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}
// How far `q` is from the stowed shield (cm; about: its outline, and its inner side as deep as it is
// at that side of the back; 0 in it): for the view.
inline float ShieldDistance(const ShieldPlane& p, int32_t type, const float q[3]) {
    const float d[3] = {q[0] - p.at[0], q[1] - p.at[1], q[2] - p.at[2]};
    const bool tall = type == kTallShield;
    const float half[2] = {ShieldShapeOf(type).half, tall ? 41.5f : 31.0f};
    float u = 0.0f, f = 0.0f, l = 0.0f;
    for (int i = 0; i < 3; ++i) {
        u += d[i] * p.up[i];
        f += d[i] * p.forward[i];
        l += d[i] * p.left[i];
    }
    const float side = std::fmin(1.0f, std::fabs(l) / half[1]);
    const float inner = tall ? -5.0f + 21.0f * side * side : 1.0f;  // the hollow, to its side edges
    const float a = std::fmax(0.0f, std::fabs(u) - half[0]), b = std::fmax(0.0f, std::fabs(l) - half[1]);
    const float c = std::fmax(0.0f, std::fmax(f - inner, -p.out - f));
    return std::sqrt(a * a + b * b + c * c);
}

// A weapon's frame (the def's: +Z along it, unit rows, Jin's model space) where it hangs:
// `low`/`high` its ends along Z, `hand` where a hand holds it (a sword's). `over`: the stowed shield
// it hangs over, by `share` (0 on the back itself, 1 over it). False when the body is not known, or
// for a shield (ShieldFrame).
inline bool SlungFrame(const torsogadgets::Body& body, Hang hang, float low, float high, float hand,
                       float out[16], const ShieldPlane* over = nullptr, float share = 1.0f) {
    if (hang == Hang::Shield || !std::isfinite(low) || !std::isfinite(high) || !(high > low)) return false;
    torsogadgets::Frame f;
    if (!torsogadgets::AnchorFrame(body, torsogadgets::Anchor::Chest, &f)) return false;
    const Way& w = hang == Hang::HiltUp ? kHiltUp : hang == Hang::HeadUp ? kHeadUp : kDiagonal;
    float up[3], forward[3], at[3];
    for (int i = 0; i < 3; ++i) {
        up[i] = f.up[i];
        forward[i] = f.forward[i];
        at[i] = f.at[i] + w.at[0] * f.forward[i] + w.at[1] * f.left[i] + w.at[2] * f.up[i];
    }
    const float s = over && std::isfinite(share) ? std::fmax(0.0f, std::fmin(1.0f, share)) : 0.0f;
    if (s > 0.0f) {
        // Off the shield's outer side, along its lean, at the same height and side of the back.
        float lateral = 0.0f, height = 0.0f;
        for (int i = 0; i < 3; ++i) {
            lateral += (at[i] - over->at[i]) * over->left[i];
            height += (at[i] - over->at[i]) * over->up[i];
        }
        for (int i = 0; i < 3; ++i) {
            const float there = over->at[i] + lateral * over->left[i] + height * over->up[i] -
                                (over->out + kOverShield) * over->forward[i];
            at[i] += s * (there - at[i]);
            up[i] += s * (over->up[i] - up[i]);
            forward[i] += s * (over->forward[i] - forward[i]);
        }
        if (!Unit3(up) || !Unit3(forward)) return false;
    }
    const float t = w.tilt * 0.0174532925f, c = std::cos(t), sn = std::sin(t);
    float z[3], back[3];
    for (int i = 0; i < 3; ++i) {
        // Down and to his left (a sword's tip), or up and to his right (a head over the shoulder).
        z[i] = w.down ? -c * up[i] + sn * f.left[i] : c * up[i] - sn * f.left[i];
        back[i] = -forward[i];  // its flat against the back
    }
    if (!Rows(z, back, out)) return false;
    const float anchor = hang == Hang::HiltUp ? (std::isfinite(hand) ? hand : 0.0f) : 0.5f * (low + high);
    for (int i = 0; i < 3; ++i) out[12 + i] = at[i] - anchor * out[8 + i];
    return true;
}

// --- The let-go and the slot ---------------------------------------------------------------------
enum class LetGo : uint8_t { Drop, Sling };

// A held enemy weapon let go by its grip (`gripLet`; not the katana into the hand, a death, the
// saddle) within the zone (`cm`, ZoneDistance), its hand slower than `slow` (cm/s, NAN unknown:
// still slung), is slung; anything else drops as before.
inline LetGo OnLetGo(const Config& c, bool gripLet, float cm, float speed) {
    if (!c.on || !gripLet || !InZone(c, cm)) return LetGo::Drop;
    if (std::isfinite(speed) && speed > c.slow) return LetGo::Drop;
    return LetGo::Sling;
}

// A grip pressed to take it back: the slot holds one, the hand is free and in the zone (one place
// to reach for both slots).
inline bool MayUnsling(const Config& c, bool slotFull, bool handFree, bool pressed, float cm) {
    return c.on && slotFull && handFree && pressed && InZone(c, cm);
}

// Which slot a press behind the shoulder takes from: the one that holds something; with both, the
// left hand the shield and the right hand the weapon. False: both are empty.
inline bool TakeFrom(int side, bool backFull, bool shieldFull, Slot* out) {
    if (!backFull && !shieldFull) return false;
    const Slot first = side == 0 ? Slot::Shield : Slot::Back;
    const bool firstFull = first == Slot::Shield ? shieldFull : backFull;
    *out = firstFull ? first : first == Slot::Shield ? Slot::Back : Slot::Shield;
    return true;
}

// A sling into its own slot (`full`: that slot's, never the other's). Empty: it is put there. Full:
// the new one goes on, as the player did it, and the old one falls where it hung (the game's
// physics) when the hand is open, which a sling's let-go always is; only a hand that grips again
// (`gripClosed`) gets the old one. Never a weapon into an open hand (2026-12-17, bout 368).
enum class Into : uint8_t { Put, SwapFalls, SwapToHand };
inline Into SlingInto(bool full, bool gripClosed) {
    return !full ? Into::Put : gripClosed ? Into::SwapToHand : Into::SwapFalls;
}

// The equipment record's kind for it (Equipment.h kKinds).
inline const char* EquipKind(bool pole, bool heavy, bool shield) {
    if (shield) return "enemy_shield";
    if (heavy) return "enemy_heavy";
    if (pole) return "enemy_spear";
    return "enemy_sword";
}

// After a load: can a weapon of the game's `type` be made again? Not by this build: the mod has
// no way yet to make one of the game's weapon objects, so a slung one is logged and dropped from
// the record (the owner, 2026-12-14: "restored on load if that weapon type can be made again;
// otherwise log it and drop it").
inline bool CanRemake(int32_t type) {
    (void)type;
    return false;
}

}  // namespace tsv::backslot
