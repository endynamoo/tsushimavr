#pragma once

// Hand-to-hand as a weapon class (the weapon system, docs/WEAPON-SYSTEM.md): a weapon worn on
// the hands and forearms, not held. The bare hands are one (unarmed::BareHands, from
// hand_to_hand.txt); iron claws and a gauntlet with a retractable blade are two more, data only
// for now. No game code here, so it can be tested on its own (hand_weapon_selftest).
//
// The owner, 2026-12-08: "H2H combat can be added to the weapon system class; we will add
// weapons for it like iron claws and gauntlets with retractable blades."
//
// A hand weapon is DATA (HandWeaponDef):
//   - its WeaponDef (Weapon.h: bladed false, nothing gripped or thrown);
//   - its STRIKE surfaces: capsules along the fingers from the wrist (the knuckles, a claw's
//     blades, a gauntlet's blade), each with its share of the katana's hit, its jab bonus, and
//     whether it cuts (edged) or bruises;
//   - its BLOCK surfaces: capsules along the forearm from the elbow (the arm guards), each with
//     its reach and the arm speeds of a soft and a perfect parry;
//   - its speed band (how a strike's speed scales it: light, firm, hard), its stagger, its guard
//     wear, and its haptics;
//   - its retractable BLADES (none on the bare hands): a strike surface that is live only while
//     its blade is out, its length growing with it (BladeState: extend, retract, in seconds).
// One set of functions serves every hand weapon (StrikeAmount, StrikeWear, StrikeStaggers,
// StrikeFeel, GuardGrade, SurfaceNow): the bare hands' punch and arm guard go through them, so
// a claw or a gauntlet goes through the same paths.

#include <cmath>
#include <cstdint>

#include "game/BladeBlock.h"
#include "game/Damage.h"
#include "game/Weapon.h"

namespace tsv::weapon {

// How a strike's speed scales it (cm/s against Jin's own motion): `weakest` at `light` and
// slower, 1 at `firm`, `strongest` at `hard` and faster, straight lines between.
struct SpeedBand {
    float light = 300.0f;
    float firm = 700.0f;
    float hard = 1100.0f;
    float weakest = 0.6f;
    float strongest = 1.5f;
};

// Which way of the arm a surface lies along.
enum class Along : uint8_t {
    Fingers,  // from the wrist along the fingers (the knuckles, a claw)
    Forearm,  // from the elbow toward the wrist (`to` past the wrist)
};

struct StrikeSurface {
    const char* name = "";
    ArmSegment segment;
    Along along = Along::Fingers;
    float damage = 0.5f;  // its share of the katana's hit at `firm`
    float jab = 1.25f;    // a jab along its way does this much more
    bool edged = false;   // it cuts (a blade, a claw), or it bruises (the knuckles)
    int blade = -1;       // the retractable blade it belongs to (live only while out), or -1
};

struct BlockSurface {
    const char* name = "";
    ArmSegment segment;
    Along along = Along::Forearm;
    float reach = 30.0f;     // cm from it an attack is met
    float soft = 300.0f;     // cm/s of the arm into the attack: a soft parry
    float perfect = 600.0f;  // a perfect parry
};

// A blade that comes out of the weapon and goes back in. Its strike surface's segment is the
// blade fully out; part way, only that share of it from its root (`segment.from`) is there.
struct RetractBlade {
    const char* name = "";
    float extend = 0.15f;   // s from in to out
    float retract = 0.20f;  // s from out to in
    bool startsOut = false;
};

struct StaggerRule {
    bool on = true;
    float from = 300.0f;      // cm/s: the slowest landed strike that also staggers him
    uint64_t quietMs = 800;   // one stagger a person this often at most
};

// How strongly the striking hand buzzes: `least` at the band's weakest, `least + span` at its
// strongest.
struct StrikeHaptics {
    float least = 0.35f;
    float span = 0.45f;
};

struct HandWeaponDef {
    static constexpr int kMostStrikes = 4;
    static constexpr int kMostBlocks = 2;
    static constexpr int kMostBlades = 2;

    WeaponDef base;  // bladed false, no grips, no throw
    StrikeSurface strikes[kMostStrikes];
    int strikeCount = 0;
    BlockSurface blocks[kMostBlocks];
    int blockCount = 0;
    RetractBlade blades[kMostBlades];
    int bladeCount = 0;
    SpeedBand speed;
    StaggerRule stagger;
    float wear = 0.15f;  // the share of his guard's block points a firm strike takes
    StrikeHaptics feel;
    bool equippable = false;  // the bare hands are always "worn"; others wait for a mesh
};

// --- The rules (one for every hand weapon) ---------------------------------------------------

// A strike's speed scale: weakest at `light` (and slower), 1 at `firm`, strongest at `hard`.
inline float ScaleAt(const SpeedBand& b, float speed) {
    if (!std::isfinite(speed) || speed <= b.light) {
        return b.weakest;
    }
    if (speed <= b.firm) {
        return b.weakest + (1.0f - b.weakest) * (speed - b.light) / (b.firm - b.light);
    }
    if (speed >= b.hard) {
        return b.strongest;
    }
    return 1.0f + (b.strongest - 1.0f) * (speed - b.firm) / (b.hard - b.firm);
}

// What a strike of surface `s` does, from the katana's hit there (`plain`): its share, by its
// speed, a jab's bonus and the part it lands on (`height` above his feet, cm; NaN: the body).
inline float StrikeAmount(const StrikeSurface& s, const SpeedBand& b, float plain, float speed,
                          bool jab, float height) {
    const float a = plain * s.damage * ScaleAt(b, speed) * (jab ? s.jab : 1.0f) *
                    damage::PartScale(damage::PartAt(height));
    return std::isfinite(a) && a > 0.0f ? a : 0.0f;
}

// Block damage of a landed strike on a guard of `most` block points, or 0.
inline float StrikeWear(const HandWeaponDef& d, float most, float speed) {
    if (!std::isfinite(most) || !(most > 0.0f) || !(d.wear > 0.0f)) {
        return 0.0f;
    }
    const float w = most * d.wear * ScaleAt(d.speed, speed);
    return std::isfinite(w) && w > 0.0f ? w : 0.0f;
}

// Whether a landed strike at `speed` staggers (the quiet time aside).
inline bool StrikeStaggers(const StaggerRule& r, float speed) {
    return r.on && std::isfinite(speed) && speed >= r.from;
}

// How strongly the striking hand buzzes.
inline float StrikeFeel(const HandWeaponDef& d, float speed) {
    const float t = (ScaleAt(d.speed, speed) - d.speed.weakest) / (d.speed.strongest - d.speed.weakest);
    return d.feel.least + d.feel.span * (t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t));
}

// What a block surface makes of an attack it crossed at `at` (blade::Cross with the surface as
// the player's blade), moving `arm` there (cm/s). Within its reach (times `reachScale`) it is
// met: a block, or, with `mayParry` and swung into the attack fast enough, a soft or a perfect
// parry (blade::Against: into the attack, not along it). `swing`, if not null: its speed there.
inline blade::Guard GuardGrade(const BlockSurface& s, const blade::Crossing& at, const float arm[3],
                               bool mayParry, float reachScale = 1.0f, float* swing = nullptr) {
    const float speed = std::sqrt(arm[0] * arm[0] + arm[1] * arm[1] + arm[2] * arm[2]);
    if (swing) {
        *swing = std::isfinite(speed) ? speed : 0.0f;
    }
    if (!(at.distance <= s.reach * reachScale)) {
        return blade::Guard::None;
    }
    if (!mayParry || !std::isfinite(speed)) {
        return blade::Guard::Block;
    }
    const blade::Guard guard = speed >= s.perfect ? blade::Guard::Perfect
                               : speed >= s.soft  ? blade::Guard::Soft
                                                  : blade::Guard::Block;
    return blade::Against(guard, arm, at.move);
}

// One stagger a person every `quietMs`: a flurry of jabs is not a stun lock.
class StaggerQuiet {
public:
    static constexpr int kKept = 8;
    // True (and noted) if `target` may stagger now.
    bool Take(uint64_t target, uint64_t now, uint64_t quietMs) {
        if (target == 0) {
            return false;
        }
        int slot = 0;
        for (int i = 0; i < kKept; ++i) {
            if (who_[i] == target) {
                if (now - at_[i] < quietMs) {
                    return false;
                }
                slot = i;
                break;
            }
            if (at_[i] < at_[slot]) {
                slot = i;  // the oldest (or an empty one)
            }
        }
        who_[slot] = target;
        at_[slot] = now;
        return true;
    }

private:
    uint64_t who_[kKept] = {};
    uint64_t at_[kKept] = {};
};

// --- Retractable blades ----------------------------------------------------------------------
// Each blade of one hand's weapon: how far out (0 in, 1 out) and which way it is going.
class BladeState {
public:
    static BladeState For(const HandWeaponDef& d) {
        BladeState s;
        for (int i = 0; i < d.bladeCount && i < HandWeaponDef::kMostBlades; ++i) {
            s.out_[i] = d.blades[i].startsOut ? 1.0f : 0.0f;
            s.want_[i] = d.blades[i].startsOut;
        }
        return s;
    }
    void Extend(int blade) { Want(blade, true); }
    void Retract(int blade) { Want(blade, false); }
    void Toggle(int blade) {
        if (Valid(blade)) {
            want_[blade] = !want_[blade];
        }
    }
    // Moves each blade toward where it is going by `dt` s, at its def's speeds.
    void Update(const HandWeaponDef& d, float dt) {
        if (!std::isfinite(dt) || dt <= 0.0f) {
            return;
        }
        for (int i = 0; i < d.bladeCount && i < HandWeaponDef::kMostBlades; ++i) {
            const float time = want_[i] ? d.blades[i].extend : d.blades[i].retract;
            const float step = time > 0.0f ? dt / time : 1.0f;
            out_[i] = want_[i] ? std::fmin(1.0f, out_[i] + step) : std::fmax(0.0f, out_[i] - step);
        }
    }
    float Fraction(int blade) const { return Valid(blade) ? out_[blade] : 0.0f; }
    bool Out(int blade) const { return Valid(blade) && out_[blade] >= 1.0f; }
    bool In(int blade) const { return !Valid(blade) || out_[blade] <= 0.0f; }
    bool Wanted(int blade) const { return Valid(blade) && want_[blade]; }

private:
    static bool Valid(int blade) { return blade >= 0 && blade < HandWeaponDef::kMostBlades; }
    void Want(int blade, bool out) {
        if (Valid(blade)) {
            want_[blade] = out;
        }
    }
    float out_[HandWeaponDef::kMostBlades] = {};
    bool want_[HandWeaponDef::kMostBlades] = {};
};

// Strike surface `i` as it is now: false if it is not there (out of range, or its blade is
// in); else its segment, a blade's only as far as it is out.
inline bool SurfaceNow(const HandWeaponDef& d, const BladeState& blades, int i, ArmSegment* out) {
    if (i < 0 || i >= d.strikeCount || i >= HandWeaponDef::kMostStrikes) {
        return false;
    }
    const StrikeSurface& s = d.strikes[i];
    *out = s.segment;
    if (s.blade < 0) {
        return true;
    }
    if (s.blade >= d.bladeCount) {
        return false;
    }
    const float f = blades.Fraction(s.blade);
    if (!(f > 0.0f)) {
        return false;
    }
    out->to = s.segment.from + (s.segment.to - s.segment.from) * f;
    return true;
}

// The first strike surface that is there now, or -1.
inline int FirstLiveStrike(const HandWeaponDef& d, const BladeState& blades) {
    ArmSegment unused;
    for (int i = 0; i < d.strikeCount; ++i) {
        if (SurfaceNow(d, blades, i, &unused)) {
            return i;
        }
    }
    return -1;
}

// --- The bare hands' geometry ------------------------------------------------------------------
// The knuckles sit about 9 cm from the wrist (ArrowHand.h kRestFromWrist, HandTouch.h); the
// forearm's capsule is SwordBody.h's (5 cm round), 3 cm past the wrist for the guard on the back
// of the hand.
inline constexpr float kKnucklesFrom = 5.0f;
inline constexpr float kKnucklesTo = 10.0f;
inline constexpr float kKnucklesRadius = 4.5f;
inline constexpr float kPastWrist = 3.0f;
inline constexpr float kForearmRadius = 5.0f;

// The WeaponDef of anything worn on the hands: no blade to hold, no grip, no throw.
inline WeaponDef WornDef(const char* name, const ArmSegment& strike, const ArmSegment& guard) {
    WeaponDef d;
    d.name = name;
    d.bladed = false;
    d.strike = strike;
    d.guard = guard;
    for (GripPose& g : d.grips) {
        g.allowed = false;  // nothing is held: no grip
    }
    d.meetReach = 0.0f;
    d.throwScale = 0.0f;
    return d;
}

// --- Stubs: data only, no mesh, not equippable yet ------------------------------------------
// Iron claws: three short blades past the knuckles, always out; they cut (edged) and take a
// little more than the fist; the armoured backs of the hands guard a little further.
inline HandWeaponDef IronClawsDef() {
    HandWeaponDef d;
    const ArmSegment claws{kKnucklesFrom, kKnucklesTo + 12.0f, 2.5f};
    const ArmSegment guard{0.0f, kPastWrist + 2.0f, kForearmRadius + 1.0f};
    d.base = WornDef("the iron claws", claws, guard);
    d.strikes[0] = StrikeSurface{"the claws", claws, Along::Fingers, 0.8f, 1.4f, true, -1};
    d.strikes[1] = StrikeSurface{"the knuckles", ArmSegment{kKnucklesFrom, kKnucklesTo, kKnucklesRadius},
                                 Along::Fingers, 0.5f, 1.25f, false, -1};
    d.strikeCount = 2;
    d.blocks[0] = BlockSurface{"the claw's back", guard, Along::Forearm, 35.0f, 300.0f, 600.0f};
    d.blockCount = 1;
    d.wear = 0.10f;  // claws cut more than they batter a guard
    d.feel = StrikeHaptics{0.40f, 0.45f};
    d.equippable = false;
    return d;
}

// A gauntlet with a retractable blade: an armoured forearm that guards further and parries a
// little more easily, the knuckles that bruise, and one blade under the wrist that extends past
// the fist (in at first).
inline HandWeaponDef GauntletDef() {
    HandWeaponDef d;
    const ArmSegment knuckles{kKnucklesFrom, kKnucklesTo, kKnucklesRadius + 0.5f};
    const ArmSegment plate{0.0f, kPastWrist + 4.0f, kForearmRadius + 2.0f};
    d.base = WornDef("the gauntlet", knuckles, plate);
    d.strikes[0] = StrikeSurface{"the armoured knuckles", knuckles, Along::Fingers, 0.6f, 1.25f, false, -1};
    d.strikes[1] = StrikeSurface{"the wrist blade", ArmSegment{2.0f, 32.0f, 1.5f}, Along::Fingers, 1.0f,
                                 1.5f, true, 0};
    d.strikeCount = 2;
    d.blocks[0] = BlockSurface{"the gauntlet's plate", plate, Along::Forearm, 40.0f, 280.0f, 560.0f};
    d.blockCount = 1;
    d.blades[0] = RetractBlade{"the wrist blade", 0.12f, 0.18f, false};
    d.bladeCount = 1;
    d.wear = 0.20f;  // an armoured fist batters a guard more
    d.feel = StrikeHaptics{0.40f, 0.50f};
    d.equippable = false;
    return d;
}

}  // namespace tsv::weapon
