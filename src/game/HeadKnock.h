#pragma once

// The head punch knock-down (the owner, 2026-12-08): "When you punch somebody in the head, I
// want it to ragdoll the enemy. But it has to be a decent punch: a straight, hook or uppercut,
// doesn't matter. Give it the same threshold of force it takes to get a heavy attack with the
// katana."
//
// Decided:
//   - The head is the body part rule every hit uses (Damage.h PartAt: kHeadAbove over his feet).
//     Any direction of punch counts (a jab, a hook, an uppercut).
//   - "The same force as a katana heavy attack": the katana's heavy attack starts at
//     heavy::kTwoHandSpeed (HeavySwing.h, the tip's speed with both hands). A fist never moves
//     that fast (3 to 10 m/s against a blade's 16 to 53), so the force is compared, not the
//     speed: the katana's hit scale at that speed (damage::SpeedScale) is the force a heavy
//     attack has, and the punch needs the same scale on the fist's own band (HandWeapon.h
//     ScaleAt, hand_to_hand.txt light/firm/hard). Both come from those constants, no copy:
//     today 2500 cm/s is the katana's `firm` (scale 1), so the fist's `firm`, 700 cm/s.
//   - The game has no ragdoll or knock-down call for a LIVING person (ragdoll.txt takes only
//     corpses; captures/HAND-TO-HAND-RESEARCH-2026-12-07.md section 3). The knock-down is the
//     parry kick's (ParryKick.h EffectFor): a normal enemy plays his own Stun reaction and is
//     knocked back `head_knock` m; an elite his guard break and half of it; a boss only a heavy
//     stagger (a blocked-tag hit), no knock-back.
//
// hand_to_hand.txt (Unarmed.h Parse): `head_ragdoll on|off` (on), `head_knock <m>` (0 to 10;
// 1.5). No game or Windows code here (fist_gate_selftest).

#include <cmath>

#include "game/Damage.h"
#include "game/EliteBoss.h"
#include "game/HandWeapon.h"
#include "game/HeavySwing.h"

namespace tsv::headknock {

inline constexpr float kKnockDefault = 1.5f;    // m knocked back (a normal enemy)
inline constexpr float kKnockSeconds = 0.4f;

struct Settings {
    bool on = true;               // head_ragdoll
    float knock = kKnockDefault;  // head_knock <m>
};

// The force of the katana's heavy attack: its hit scale at heavy::kTwoHandSpeed.
inline float HeavyScale() { return damage::SpeedScale(heavy::kTwoHandSpeed); }

// The slowest fist (cm/s) whose scale on `band` reaches `scale` (the inverse of ScaleAt).
inline float SpeedFor(const weapon::SpeedBand& band, float scale) {
    if (scale <= band.weakest) {
        return band.light;
    }
    if (scale <= 1.0f) {
        return band.light + (band.firm - band.light) * (scale - band.weakest) / (1.0f - band.weakest);
    }
    if (scale >= band.strongest) {
        return band.hard;
    }
    return band.firm + (band.hard - band.firm) * (scale - 1.0f) / (band.strongest - 1.0f);
}

// The head punch's threshold on this fist's band (cm/s).
inline float Threshold(const weapon::SpeedBand& band) { return SpeedFor(band, HeavyScale()); }

enum class Result {
    Off,       // head_ragdoll off
    NotHead,   // the punch landed below his head
    Animal,    // an animal: no reaction of a person's
    Killed,    // the punch killed him (the death ragdoll is ragdoll.txt's)
    TooSoft,   // under the heavy attack's force
    Knock,     // a normal enemy or an elite: knocked down
    Stagger,   // a boss: a heavy stagger
};

inline const char* Name(Result r) {
    switch (r) {
        case Result::Off: return "off (head_ragdoll off)";
        case Result::NotHead: return "not the head";
        case Result::Animal: return "an animal";
        case Result::Killed: return "it killed him";
        case Result::TooSoft: return "too soft (under a katana heavy attack's force)";
        case Result::Knock: return "KNOCKED DOWN";
        case Result::Stagger: return "a heavy STAGGER (a boss)";
    }
    return "?";
}

// `height` where the fist met him over his feet (cm; NaN: unknown, the body), `speed` the fist's
// (cm/s against Jin), `band` the fist's speed band.
inline Result Decide(const Settings& s, float height, float speed, const weapon::SpeedBand& band,
                     eliteboss::Rank rank, bool animal, bool killed) {
    if (!s.on) {
        return Result::Off;
    }
    if (damage::PartAt(height) != damage::Part::Head) {
        return Result::NotHead;
    }
    if (animal) {
        return Result::Animal;
    }
    if (killed) {
        return Result::Killed;
    }
    if (!(std::isfinite(speed) && weapon::ScaleAt(band, speed) >= HeavyScale())) {
        return Result::TooSoft;
    }
    return rank == eliteboss::Rank::Boss ? Result::Stagger : Result::Knock;
}

// How far a knocked-down enemy goes (cm): an elite half of it.
inline float KnockDistance(const Settings& s, eliteboss::Rank rank) {
    const float m = rank == eliteboss::Rank::Elite ? 0.5f * s.knock
                    : rank == eliteboss::Rank::Boss ? 0.0f
                                                    : s.knock;
    return m * 100.0f;
}

}  // namespace tsv::headknock
