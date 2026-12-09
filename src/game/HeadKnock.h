#pragma once

// The head punch knock-down (the owner, 2026-12-08): "When you punch somebody in the head, I
// want it to ragdoll the enemy. But it has to be a decent punch: a straight, hook or uppercut,
// doesn't matter. Give it the same threshold of force it takes to get a heavy attack with the
// katana."
//
// Decided:
//   - The head is the body part rule every hit uses (Damage.h PartAt: kHeadAbove over his feet).
//     Any direction of punch counts (a jab, a hook, an uppercut).
//   - The force: first the katana heavy attack's, met on the fist's band (700 cm/s). The owner,
//     2026-12-08: "700 cm/s is crazy fast. Way lower, like 35, maybe even 20". So the fist's own
//     speed against Jin, at least `head_speed` (35 cm/s), no longer derived from the katana.
//   - The game has no ragdoll or knock-down call for a LIVING person (ragdoll.txt takes only
//     corpses; captures/HAND-TO-HAND-RESEARCH-2026-12-07.md section 3). The knock-down is the
//     parry kick's (ParryKick.h EffectFor): a normal enemy plays his own Stun reaction and is
//     knocked back `head_knock` m; an elite his guard break and half of it; a boss only a heavy
//     stagger (a blocked-tag hit), no knock-back.
//
//   - 2026-12-09 (the owner: "knock an enemy DOWN, a fall to the ground and get up"): the game's
//     own knock-down is asked for (KnockDown.h, KnockDownGame.cpp): a normal enemy a Throw
//     along the punch, an elite a Stumble, a boss the heavy stagger as before. If the game's
//     call cannot be made, the Stun and knock-back above stay the fallback.
//
// hand_to_hand.txt (Unarmed.h Parse): `head_ragdoll on|off` (on), `head_speed <cm/s>` (10 to
// 2000; 35), `head_knock down|stun` (down: the game's knock-down; stun: the Stun and
// knock-back only), `head_knock <m>` (0 to 10; 1.5, the fallback's distance). No game or
// Windows code here (fist_gate_selftest, knockdown_selftest).

#include <cmath>

#include "game/Damage.h"
#include "game/EliteBoss.h"

namespace tsv::headknock {

inline constexpr float kKnockDefault = 1.5f;    // m knocked back (a normal enemy)
inline constexpr float kKnockSeconds = 0.4f;
inline constexpr float kSpeedDefault = 35.0f;  // cm/s, the slowest head punch that knocks down

enum class Mode { Down, Stun };

struct Settings {
    bool on = true;               // head_ragdoll
    float knock = kKnockDefault;  // head_knock <m>
    float speed = kSpeedDefault;  // head_speed <cm/s>
    Mode mode = Mode::Down;       // head_knock down|stun
};

// What a Knock asks the game for (KnockDown.h): a Throw (a fall and get-up), a Stumble, or
// nothing of the game's (the Stun and knock-back fallback).
enum class Ask { Throw, Stumble, Fallback };

inline Ask AskFor(const Settings& s, eliteboss::Rank rank) {
    if (s.mode != Mode::Down) {
        return Ask::Fallback;
    }
    return rank == eliteboss::Rank::Normal ? Ask::Throw
           : rank == eliteboss::Rank::Elite ? Ask::Stumble
                                             : Ask::Fallback;
}

inline const char* AskName(Ask a) {
    switch (a) {
        case Ask::Throw: return "a Throw (knocked down)";
        case Ask::Stumble: return "a Stumble";
        case Ask::Fallback: return "the Stun and knock-back";
    }
    return "?";
}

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
        case Result::TooSoft: return "too soft (under head_speed)";
        case Result::Knock: return "KNOCKED DOWN";
        case Result::Stagger: return "a heavy STAGGER (a boss)";
    }
    return "?";
}

// `height` where the fist met him over his feet (cm; NaN: unknown, the body), `speed` the fist's
// (cm/s against Jin).
inline Result Decide(const Settings& s, float height, float speed, eliteboss::Rank rank,
                     bool animal, bool killed) {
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
    if (!(std::isfinite(speed) && speed >= s.speed)) {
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
