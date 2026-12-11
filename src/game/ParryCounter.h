#pragma once

// The katana's own counter after a perfect parry the game did not honour (2026-12-11). No game
// code here, so it is tested on its own (parry_counter_selftest).
//
// The owner: "I got a perfect parry, but it didn't kick off the actual attack." Live log
// 11:19:48-11:19:54: the mod judged perfect parries against poles and red (unblockable) attacks,
// and the game's grades refused each ("the game's perfect: no (the attack is unblockable ...: a
// dodge only)", "... (no attack of that enemy came at Jin then ...: nothing to grade)"); the game
// slowed nothing, so there was no counter window and no swing became the game's counter. When the
// game DOES make it its perfect (11:19:45.844 "the game's perfect: yes"), its slow motion opens and
// a swing that meets him presses X for the game's own counter, which plays (11:19:47.358).
//
// Now (dodge_counter.txt `parry_counter own`, the default): the mod's perfect parry with the
// katana arms the mod's own counter window (DefenseEvents.h ModWindow, as the tanto's own). The
// game's own perfect (its slow motion) supersedes it; while the game's grade of a judged attack
// is forced toward its perfect (ParryWindow.h Outcome::Forced) the window waits. Otherwise, from
// kWaitMs after the parry for kWindowMs, the first swing of the dodge counter's `speed` (600 cm/s)
// or more, not the swing that made the parry, strikes the attacker if he is within reach (else
// the nearest enemy within reach in the view): the Iai Flash's own cut (RealHit.cpp
// TantoOwnStrike: rays from Jin to him, `damage` times the katana's hit, through his guard), his
// own hit reaction with it. `parry_counter game`: the game's counter alone, as before.

#include <cstdint>

#include "game/DefenseEvents.h"
#include "game/DodgeCounter.h"

namespace tsv::parrycounter {

inline constexpr char kName[] = "parry counter";

// The game's own slow motion starts 90 to 300 ms after the guard (SlowMotion.h): wait past it.
inline constexpr uint32_t kWaitMs = 400;
// Long enough for an attack the mod met late (live: 537 ms after the guard) and a swing after it.
inline constexpr uint32_t kWindowMs = 1500;
inline constexpr float kCone = 70.0f;  // degrees of the view, for an enemy other than the attacker

// The ModWindow's rules from dodge_counter.txt: no window with `parry_counter game`.
inline defense::Rules RulesOf(const dodgecounter::Config& c) {
    defense::Rules r = defense::kKatana;
    r.counterSpeed = c.speed;
    r.fallback = defense::Fallback::Own;
    r.fallbackReach = c.parryCounterReach;
    r.fallbackDamage = c.parryCounterDamage;
    r.modWaitMs = kWaitMs;
    r.modWindowMs = c.parryCounter == dodgecounter::ParryCounter::Own ? kWindowMs : 0;
    return r;
}

// Whether the katana's window reads this event: the game's own perfects (they supersede it) and
// the mod's perfect parries with a katana, either hand. The tanto has its own window
// (TantoImpale.h), the bare hands the parry kick, an enemy's weapon none.
inline bool Reads(const defense::Event& e) {
    if (e.source == defense::Source::Game) return true;
    return e.kind == defense::Kind::PerfectParry && e.weapon == defense::Weapon::Katana;
}

// Whom the counter strikes: the attacker when he can be struck within reach, else the nearest
// in the view within reach, else nobody. `attackerApart`: cm on the flat, below 0 if he cannot
// be struck or read.
enum class Target : uint8_t { Attacker, Nearest, None };

inline Target Choose(float attackerApart, float reach, bool nearestFound) {
    if (attackerApart >= 0.0f && attackerApart <= reach) return Target::Attacker;
    return nearestFound ? Target::Nearest : Target::None;
}

// Why a swing in the live window strikes or not (the gate before a target is sought).
enum class Why : uint8_t { Strike, Slow, TantoInHand, Moving };

inline Why Gate(float speed, float needed, bool tantoInHand, bool movingOrDead) {
    if (tantoInHand) return Why::TantoInHand;  // the tanto's own window answers it
    if (movingOrDead) return Why::Moving;
    if (!(speed >= needed)) return Why::Slow;
    return Why::Strike;
}

inline const char* WhyText(Why w) {
    switch (w) {
        case Why::Strike: return "strike";
        case Why::Slow: return "the swing is too slow";
        case Why::TantoInHand: return "the tanto is in the hand: its own counter";
        case Why::Moving: return "a game move has Jin's body, or he is dead";
    }
    return "?";
}

}  // namespace tsv::parrycounter
