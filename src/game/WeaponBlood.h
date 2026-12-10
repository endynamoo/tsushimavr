#pragma once

// The weapon system's blade blood (docs/WEAPON-SYSTEM.md): which blade a real hit bloodies, and
// where on that blade its spots go, as ONE profile per blade in ONE table, beside the weapon
// table (WeaponObjects.h). gash.txt's blade blood (Gash.h PlanBlade, GashGame.cpp BloodyBlade)
// and the wipe's strips read only this: a new blade gets its blood by adding a profile.
//
// The owner, 2026-12-08: "The tanto blade also needs to get bloody. It doesn't get blood on the
// blade right now. Pull the code from the katana and change it for the shape of the tanto, and
// build it in the weapon system class, so we can apply it to more weapons as we go along."
// Before this, the katana's blood was the katana's only (Gash.h's kSwordFromZ, kGuardZ, kTipZ and
// its spread), and a hit by the tanto or by the second hand logged "none from the tanto's or the
// second hand's hits (their model is not known here)".
//
// How a blade's model is found (GashGame.cpp BladeThing): every blade Jin carries is one of his
// things, [Jin + 0x9C8] + 0x40 (a list, its count at +0x48), each a weapon (vtable +0x1208CB0,
// RE-NOTES.md "Jin's things") whose type is [[thing + 0x28] + 0x330] - 7 the katana, 6 the tanto
// (amount 20, its box -9.4 to 36.1 cm on Z: Tanto.h) - and whose model is [thing + 0x2E8], as the
// katana's. The katana's is also the game's hit weapon (RealHit Hit::weapon, FindKatana: the
// mod's real hits are all made with it, the tanto's too), so for the katana that is used as
// before; any other blade is looked up in the list by its type.
//
// No game code here, so it is tested on its own (weapon_blood_selftest).

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/WeaponObjects.h"

namespace tsv::weapon {

// Which blade made a hit (RealHit's track: the main hand's or the second hand's).
enum class BladeId : uint8_t { Katana = 0, Tanto = 1, Foreign = 2 };
inline constexpr int kBloodBlades = 2;     // the profiles (Katana, Tanto); Foreign has none yet
inline constexpr int kMostBloodSpots = 8;  // the most spots one hit puts on a blade

inline const char* BladeName(BladeId b) {
    switch (b) {
        case BladeId::Katana: return "the katana";
        case BladeId::Tanto: return "the tanto";
        default: return "an enemy's weapon";
    }
}

// Which hands' hits count for the blade in that hand (bits): the main track (the right hand, or
// whichever holds the first blade) and the second (dual_wield.txt's other hand).
inline constexpr uint8_t kMainHand = 1;
inline constexpr uint8_t kSecondHand = 2;

struct BloodProfile {
    BladeId id = BladeId::Katana;
    const char* name = "";   // as the "gash:" lines name it ("the katana")
    int object = -1;         // its entry in the weapon table (WeaponObjects.h Objects())
    int32_t thingType = -1;  // the type of Jin's thing that is it ([[thing + 0x28] + 0x330])
    bool hitWeapon = false;  // the game's hit weapon (Blow::weapon) is this blade itself
    // Along its own Z (cm): realhit's first and last blade points (the hit's `hilt` and
    // `hilt + blade`), its guard and its tip.
    float fromZ = 0.0f, toZ = 0.0f, guardZ = 0.0f, tipZ = 0.0f;
    // The hilt's far end (the pommel) along its Z: a wipe cleans the hilt from here to the guard
    // (BladeCleaning.h HiltStrips).
    float hiltZ = 0.0f;
    // The measured blade (the hit's first to last point) sets toZ and tipZ when it is within
    // [0.6, 1.6] of the profile's (the tanto's tip comes from its box, live: Tanto.h TipOf).
    bool fitLength = false;
    // The edge's side in its own frame (a unit vector square to Z), and how far off the axis
    // toward it the spots go. 0: on the axis, as built and seen in the headset (bout 234).
    // The edge is also what the arm wipe keeps off the arm (BladeCleaning.h SpineFacing): -Y on
    // the katana (2026-12-10, [static]: its curve bends the tip to +Y, NativeDraw.h CurveY and
    // the boxes ending at +5.6 cm on Y, and the right hand's palm sits on +Y with the fingers
    // curling to -Y, HiltAnchor.h; a katana's back is the inside of its curve, the palm's side).
    float edge[3] = {0.0f, 0.0f, 0.0f};
    float edgeOff = 0.0f;
    int spots = 0;            // a hit that does not kill
    int killSpots = 0;        // a killing one
    float spreadFrom = 0.0f;  // of the blade from the guard: the first spot's even place
    float spreadTo = 0.0f;    // the last's
    float focus = 0.0f;       // the cutting part, of the blade from the guard: the bloodiest
    float pull = 0.0f;        // how far each spot is drawn toward the focus
    float radius = 0.0f;      // cm sent (blood.txt's katana_size then)
    float limit = 0.0f;       // how far one spot raises its level
    float sameFrameCm = 0.0f; // the measured ends this near (0, 0, Z): its own frame
    uint8_t hands = kMainHand | kSecondHand;
};

// The katana (Gash.h until 2026-12-08, bout 234's numbers, unchanged): realhit's points 5 to
// 85 cm along the sword, the guard at 9 and the tip at 85.6 (BladeTouch.h kAlong, SwordBody.h);
// 6 spots a hit, 8 a kill, from 20% to 100% of the blade, drawn 15% toward the monouchi (68%).
inline BloodProfile KatanaBlood() {
    BloodProfile p;
    p.id = BladeId::Katana;
    p.name = "the katana";
    p.object = kKatanaObject;
    p.thingType = 7;
    p.hitWeapon = true;
    p.fromZ = 5.0f;
    p.toZ = 85.0f;
    p.guardZ = 9.0f;
    p.tipZ = 85.6f;
    p.hiltZ = -20.0f;  // HiltAnchor.h kBottom
    p.edge[1] = -1.0f;
    p.fitLength = false;
    p.spots = 6;
    p.killSpots = 8;
    p.spreadFrom = 0.2f;
    p.spreadTo = 1.0f;
    p.focus = 0.68f;
    p.pull = 0.15f;
    p.radius = 4.0f;
    p.limit = 0.5f;
    p.sameFrameCm = 12.0f;
    return p;
}

// The tanto (Tanto.h, HeldBlade.h Tanto): its guard at its 0 and its tip at 26 cm (kTipEnd; its
// box's high Z when read), realhit's points from 1 cm past the guard to the tip (HeldBlade.h
// swingFrom/swingTo). A blade a third of the katana's: fewer, smaller spots (4 a hit, 6 a kill,
// 3 cm), from 20% to 100% of it, gathered at 60% (a stabbing blade: its cutting part nearer the
// middle than a katana's monouchi, a thrust draws it toward the tip as for the katana).
inline BloodProfile TantoBlood() {
    BloodProfile p;
    p.id = BladeId::Tanto;
    p.name = "the tanto";
    p.object = kTantoObject;
    p.thingType = 6;
    p.hitWeapon = false;
    p.fromZ = 1.0f;
    p.toZ = 26.0f;
    p.guardZ = 0.0f;
    p.tipZ = 26.0f;
    p.hiltZ = -10.0f;  // Tanto.h kHandleEnd (a guess when its box is not read)
    p.edge[1] = -1.0f; // [guess] as the katana's: its held frame is the katana's grip frame
    p.fitLength = true;
    p.spots = 4;
    p.killSpots = 6;
    p.spreadFrom = 0.2f;
    p.spreadTo = 1.0f;
    p.focus = 0.6f;
    p.pull = 0.15f;
    p.radius = 3.0f;
    p.limit = 0.5f;
    p.sameFrameCm = 8.0f;
    return p;
}

struct BloodTable {
    BloodProfile defs[kBloodBlades];
    int count = 0;
    int Add(const BloodProfile& p) {
        if (count >= kBloodBlades) return -1;
        defs[count] = p;
        return count++;
    }
    const BloodProfile* Of(BladeId b) const {
        for (int i = 0; i < count; ++i) {
            if (defs[i].id == b) return &defs[i];
        }
        return nullptr;
    }
};

inline BloodTable DefaultBlood() {
    BloodTable t;
    t.Add(KatanaBlood());
    t.Add(TantoBlood());
    return t;
}

// The one table the game uses.
inline const BloodTable& Blood() {
    static const BloodTable table = DefaultBlood();
    return table;
}

// --- The blade as it is now -----------------------------------------------------------------------

inline BloodProfile FitTip(const BloodProfile& p, float tip);

// A blade's live tip (cm on its own Z, as the game shows it: the tanto's box high, Tanto.h TipOf),
// NAN while not known. Set by the pose that shows it (CameraProbe), read through LiveProfile by
// everything that cleans it, so the cleaning spans the blade the hits bloody.
inline std::atomic<float>& LiveTipOf(BladeId b) {
    static std::atomic<float> tips[kBloodBlades + 1] = {NAN, NAN, NAN};
    const int i = static_cast<int>(b);
    return tips[i >= 0 && i < kBloodBlades ? i : kBloodBlades];
}
inline void NoteLiveTip(BladeId b, float tip) {
    if (static_cast<int>(b) < kBloodBlades) LiveTipOf(b).store(tip, std::memory_order_relaxed);
}

// The blade's profile fitted to its live tip (FitTip), or false when it has none.
inline bool LiveProfile(const BloodTable& t, BladeId b, BloodProfile* out) {
    const BloodProfile* p = t.Of(b);
    if (!p) return false;
    *out = FitTip(*p, LiveTipOf(b).load(std::memory_order_relaxed));
    return true;
}

// Which blade a hit bloodies: the blade on the track that made it (RealHit: the tanto's flag,
// an enemy's weapon's damage scale, else the katana), in whichever hand.
inline BladeId BladeOfHit(bool tanto, bool foreign) {
    return foreign ? BladeId::Foreign : tanto ? BladeId::Tanto : BladeId::Katana;
}

// The profile that a hit by `blade` in the hand `second` (the second track) bloodies, or null
// with `why`.
inline const BloodProfile* ProfileForHit(const BloodTable& t, BladeId blade, bool second,
                                         const char** why) {
    const BloodProfile* p = t.Of(blade);
    if (!p) {
        if (why) *why = "no blood profile for it in the weapon table";
        return nullptr;
    }
    if (!(p->hands & (second ? kSecondHand : kMainHand))) {
        if (why) *why = second ? "its profile leaves the second hand's hits out"
                               : "its profile leaves the main hand's hits out";
        return nullptr;
    }
    if (why) *why = "";
    return p;
}

// --- Where on the blade --------------------------------------------------------------------------

inline float BloodLen3(const float v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

// The profile fitted to the measured blade (realhit's first to last point, cm): toZ and tipZ
// moved with it when `fitLength` and it is near the profile's; else the profile as it is.
inline BloodProfile FitBlade(const BloodProfile& p, float measured) {
    BloodProfile f = p;
    const float want = p.toZ - p.fromZ;
    if (!p.fitLength || !std::isfinite(measured) || !(want > 0.0f) || measured < 0.6f * want ||
        measured > 1.6f * want) {
        return f;
    }
    const float beyond = p.tipZ - p.toZ;
    f.toZ = p.fromZ + measured;
    f.tipZ = f.toZ + beyond;
    return f;
}

// The profile fitted to the blade's live tip (cm on its Z: the tanto's box high, Tanto.h TipOf),
// as a hit fits it to its measured points (FitBlade). Every user of a blade's range (the hit's
// spots, the flick's, the wipe's and the arm wipe's strips) takes this one, so they all span the
// same blade: until 2026-12-10 the hits fitted the tanto to its box (tip 36.1, its spots at Z 12
// to 32) and the cleaning kept the profile's 26 (its strips stopped there).
inline BloodProfile FitTip(const BloodProfile& p, float tip) {
    return std::isfinite(tip) ? FitBlade(p, tip - p.fromZ) : p;
}

// Whether every Z in `z` (n of them) lies on the blade: past the guard and no further than its tip.
inline bool OnBlade(const BloodProfile& p, const float* z, int n) {
    for (int i = 0; i < n; ++i) {
        if (!std::isfinite(z[i]) || z[i] < p.guardZ || z[i] > p.tipZ + 1.0e-3f) return false;
    }
    return n > 0;
}

// Z along the blade of a share of it from the guard (0) to the tip (1).
inline float BladeZ(const BloodProfile& p, float share) { return p.guardZ + (p.tipZ - p.guardZ) * share; }
// The share of realhit's blade points (0 its first point, 1 its last) at Z along the blade.
inline float PointShare(const BloodProfile& p, float z) { return (z - p.fromZ) / (p.toZ - p.fromZ); }

// Where the spots gather: the focus, a quarter of the way toward where it met (`met`, a share of
// the blade, NAN when not known), a thrust 0.1 toward the tip; 0.5 to 0.85 of the blade.
inline float BladeFocus(const BloodProfile& p, float met, bool thrust) {
    float focus = p.focus;
    if (std::isfinite(met)) focus += 0.25f * (met - p.focus);
    if (thrust) focus += 0.1f;
    return focus < 0.5f ? 0.5f : focus > 0.85f ? 0.85f : focus;
}

// Where `n` spots go, as shares of the blade from the guard: evenly from spreadFrom to spreadTo,
// then each drawn `pull` toward the focus. Never at the hilt, never all at the tip.
inline void Spread(const BloodProfile& p, int n, float focus, float* out) {
    for (int i = 0; i < n; ++i) {
        const float even = p.spreadFrom + (p.spreadTo - p.spreadFrom) *
                                              (static_cast<float>(i) + 0.5f) / static_cast<float>(n);
        out[i] = even + p.pull * (focus - even);
    }
}

// How much of a hit's amount a spot at `share` gets: x1.25 at the focus, down to x0.75 at 0.4 of
// the blade from it, so the cutting part is the bloodiest.
inline float BladeWeight(float share, float focus) {
    const float w = 1.0f - std::fmin(1.0f, std::fabs(share - focus) / 0.4f);
    return 0.75f + 0.5f * w;
}

// Where it met, as a share of the blade from the guard (0 to 1), or NAN: `at` (world) on the
// blade from `hilt` (realhit's first point) along `blade` (to its last).
inline float MetShare(const BloodProfile& p, const float hilt[3], const float blade[3], const float at[3]) {
    const float length = BloodLen3(blade);
    if (!std::isfinite(at[0] + at[1] + at[2]) || !std::isfinite(length) || length < 1.0e-3f) return NAN;
    const float rel[3] = {at[0] - hilt[0], at[1] - hilt[1], at[2] - hilt[2]};
    const float t = (rel[0] * blade[0] + rel[1] * blade[1] + rel[2] * blade[2]) / (length * length);
    const float z = p.fromZ + (p.toZ - p.fromZ) * t;
    const float met = (z - p.guardZ) / (p.tipZ - p.guardZ);
    return met < 0.0f ? 0.0f : met > 1.0f ? 1.0f : met;
}

// --- The blade's own frame -------------------------------------------------------------------------
//
// A matrix as the game keeps it: 16 floats, rows the X, Y and Z axes and the place (a point p is
// x * row0 + y * row1 + z * row2 + row3), as the renderer applies a joint's (+0x9D96EF).

// The point in the matrix's own frame, or false (not invertible, or not a number).
inline bool ToLocal(const float m[16], const float world[3], float out[3]) {
    const float a = m[0], b = m[1], cc = m[2];
    const float d = m[4], e = m[5], f = m[6];
    const float g = m[8], h = m[9], i = m[10];
    const float det = a * (e * i - f * h) - b * (d * i - f * g) + cc * (d * h - e * g);
    if (!std::isfinite(det) || std::fabs(det) < 1.0e-6f) return false;
    const float r[3] = {world[0] - m[12], world[1] - m[13], world[2] - m[14]};
    const float inv[9] = {(e * i - f * h) / det,  -(b * i - cc * h) / det, (b * f - cc * e) / det,
                          -(d * i - f * g) / det, (a * i - cc * g) / det,  -(a * f - cc * d) / det,
                          (d * h - e * g) / det,  -(a * h - b * g) / det,  (a * e - b * d) / det};
    for (int k = 0; k < 3; ++k) {
        out[k] = r[0] * inv[0 * 3 + k] + r[1] * inv[1 * 3 + k] + r[2] * inv[2 * 3 + k];
    }
    return std::isfinite(out[0] + out[1] + out[2]);
}

inline void ToWorld(const float m[16], const float local[3], float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = local[0] * m[k] + local[1] * m[4 + k] + local[2] * m[8 + k] + m[12 + k];
    }
}

// How the blade lies in its entity's own frame (its root, [[model +0x68] +0x278] [0]).
enum class FrameKind {
    None,      // not known: the spots go as world places
    Sword,     // the entity's frame is the blade's own (Z along the blade): exact Z
    Measured,  // another frame: the blade's two ends as measured in it at the hit
};

inline const char* FrameName(FrameKind k) {
    switch (k) {
        case FrameKind::Sword: return "the blade's own frame (Z along the blade)";
        case FrameKind::Measured: return "its frame as measured";
        default: return "world places (its frame not known)";
    }
}

struct BladeLocal {
    FrameKind kind = FrameKind::None;
    float from[3] = {};  // realhit's first blade point (fromZ), in the entity's frame
    float to[3] = {};    // and its last (toZ)
    float off = NAN;     // cm: the measured ends from where the blade's frame puts them (the worse)
};

inline constexpr float kMeasuredSlack = 0.25f;  // the measured blade's length within 25% of the profile's

// The blade in the entity's frame `root` (16 floats), from realhit's blade points `from` and `to`
// (world). Its own frame when both ends lie within sameFrameCm of (0, 0, Z); else the measured
// ends when the blade is about its length; else None.
inline BladeLocal LocateBlade(const BloodProfile& p, const float root[16], const float from[3],
                              const float to[3]) {
    BladeLocal b;
    float lf[3], lt[3];
    if (!ToLocal(root, from, lf) || !ToLocal(root, to, lt)) return b;
    const float df[3] = {lf[0], lf[1], lf[2] - p.fromZ};
    const float dt[3] = {lt[0], lt[1], lt[2] - p.toZ};
    b.off = std::fmax(BloodLen3(df), BloodLen3(dt));
    std::memcpy(b.from, lf, sizeof(lf));
    std::memcpy(b.to, lt, sizeof(lt));
    if (b.off <= p.sameFrameCm) {
        b.kind = FrameKind::Sword;
        return b;
    }
    const float d[3] = {lt[0] - lf[0], lt[1] - lf[1], lt[2] - lf[2]};
    const float length = BloodLen3(d);
    const float want = p.toZ - p.fromZ;
    if (std::isfinite(length) && std::fabs(length - want) <= kMeasuredSlack * want) {
        b.kind = FrameKind::Measured;
    }
    return b;
}

// The place at Z along the blade in the entity's frame (false with FrameKind::None), moved
// edgeOff toward the edge in its own frame.
inline bool LocalAt(const BloodProfile& p, const BladeLocal& b, float z, float out[3]) {
    if (b.kind == FrameKind::Sword) {
        out[0] = p.edge[0] * p.edgeOff;
        out[1] = p.edge[1] * p.edgeOff;
        out[2] = z;
        return true;
    }
    if (b.kind == FrameKind::Measured) {
        const float t = PointShare(p, z);
        for (int k = 0; k < 3; ++k) out[k] = b.from[k] + (b.to[k] - b.from[k]) * t;
        return true;
    }
    return false;
}

// The blade's direction in the entity's frame (from the guard to the tip), for a spot's.
inline void LocalAxis(const BladeLocal& b, float out[3]) {
    out[0] = 0.0f;
    out[1] = 0.0f;
    out[2] = 1.0f;
    if (b.kind != FrameKind::Measured) return;
    const float d[3] = {b.to[0] - b.from[0], b.to[1] - b.from[1], b.to[2] - b.from[2]};
    const float l = BloodLen3(d);
    if (std::isfinite(l) && l > 1.0e-3f) {
        for (int k = 0; k < 3; ++k) out[k] = d[k] / l;
    }
}

}  // namespace tsv::weapon
