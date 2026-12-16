#pragma once

// The lock break (docs/RESCUE-AGGRESSION.md "The lock break"). The owner, 2026-12-16 ~14:50, in
// the headset: "Investigate how I ended up in that animation lock - it killed me", then "Break
// the lock."
//
// What the log showed (14:48:25): X for the game's finisher on a DualSword went in while his own
// two-hit attack was already coming. His first blow landed 24 ms after X (53.9 -> 20.1); the game
// played Jin's hit reaction, and the mod took that change of Jin's action for the finisher's
// start, so for 1.6 s it held his body as a kill move: no guard of the mod's, no blade, the move's
// view backed up, three rescuers sent in. The same enemy's second blow came 630 ms later, met no
// guard (20.1 -> 0.0), and the down was final. No rescuer had landed a hit.
//
// The rule: a strike that reaches the samurai while one of the samurai's kill moves has the body
// (a finisher, an execution, the end of suffering, an assassination, a Kage-Kubi cut, the tanto
// impale, a backstab: the set MoveFollow.h Follows knows) BREAKS the move, whoever struck (a
// rescuer, the victim, anyone): the mod hands the body back at once, the game's move is ended and
// the game's own stumble staggers the samurai out of it; the victim is killed if the move had
// landed, else freed (his half of the pair let go) and staggered. That strike, and every strike
// after it until the samurai can act again and kResumeMs more, does a tenth of its damage and
// never the lethal blow. Only a REAL kill move (Confirmed): a hit before that means the move did
// not start at all (HitBeforeStart), and the mod lets go of it at once. Owner 2026-12-16 ~15:25:
// "Fix detection + break lock", any enemy's strike, the victim's own included. Pure logic, no
// game or Windows code (lock_break_selftest).

#include <cmath>
#include <cstdint>

#include "game/GameMove.h"

namespace tsv::lockbreak {

inline constexpr float kDamageScale = 0.1f;   // a strike on the locked samurai: a tenth
inline constexpr float kKeepHealth = 1.0f;    // never below this: never the lethal blow
inline constexpr uint64_t kResumeMs = 300;    // full damage this long after the samurai can act
inline constexpr uint64_t kLeastStaggerMs = 200;  // the stagger is never over sooner than this
inline constexpr uint64_t kMostShieldMs = 2500;   // the shield never lasts longer than this
inline constexpr uint64_t kAttackerFreshMs = 400;  // the noted attacker is this strike's

// The samurai's kill moves (as MoveFollow.h Follows; lock_break_selftest checks they match).
inline bool IsKillMove(gamemove::Kind kind) {
    switch (kind) {
        case gamemove::Kind::Finisher:
        case gamemove::Kind::Execution:
        case gamemove::Kind::EndSuffering:
        case gamemove::Kind::Assassination:
        case gamemove::Kind::KageKubi:
        case gamemove::Kind::TantoImpale:
        case gamemove::Kind::Backstab:
            return true;
        default:
            return false;
    }
}

// The root of 14:48:25: a kill move counts as started only when the game's move really has the
// two of them: its blow landed, or its enemy is in a pair with the samurai. Until then the mod's
// X is only asked for, and Jin's action changing may be his hit reaction, not the move.
inline bool Confirmed(bool landed, bool victimPaired) { return landed || victimPaired; }

// A hit on the samurai (his health fell from `healthAtX`, as the move's X went in, to `healthNow`)
// before the move was confirmed: the move did NOT start. The mod hands back at once: his guard,
// blade and view stay his, no rescue wave, and the hit is the game's in full.
inline bool HitBeforeStart(bool waiting, bool confirmed, float healthAtX, float healthNow) {
    return waiting && !confirmed && std::isfinite(healthAtX) && std::isfinite(healthNow) &&
           healthAtX > 0.0f && healthNow < healthAtX - 0.01f;
}

// The damage of a shielded strike: `damage` times `scale`, and never so much that `health` falls
// below kKeepHealth. Nothing (0 or less) or a value that is not a number: as it is.
inline float ShieldedDamage(float damage, float health, float scale = kDamageScale) {
    if (!std::isfinite(damage) || !(damage > 0.0f)) return damage;
    const float s = std::isfinite(scale) && scale >= 0.0f ? scale : kDamageScale;
    float d = damage * s;
    if (std::isfinite(health)) {
        const float room = health - kKeepHealth;
        if (!(room > 0.0f)) return 0.0f;
        if (d > room) d = room;
    }
    return d;
}

enum class Verdict : uint8_t {
    Full,       // not shielded: the game's damage
    Interrupt,  // the first strike in a kill move: it breaks the move (shielded)
    Shielded,   // a strike while the samurai is still locked or staggered (shielded)
};

inline const char* VerdictName(Verdict v) {
    switch (v) {
        case Verdict::Full: return "full";
        case Verdict::Interrupt: return "INTERRUPT";
        case Verdict::Shielded: return "shielded";
    }
    return "?";
}

struct Strike {
    Verdict verdict = Verdict::Full;
    float damage = 0.0f;  // the damage to do instead
};

// One break at a time. The damage step asks OnStrike; each image calls Update.
class Breaker {
public:
    enum class Step : uint8_t { None, Free, Resumed };

    // A strike of `damage` on the samurai, `health` left. `lock`: the kill move that has the body
    // now, as a number of its own (its start time; 0: none). The first strike in a lock breaks it
    // (once per lock); every strike from then until Shielded ends is shielded.
    Strike OnStrike(uint64_t now, uint64_t lock, float damage, float health) {
        if (!std::isfinite(damage) || !(damage > 0.0f)) return {Verdict::Full, damage};
        if (lock != 0 && lock != brokenLock_) {
            brokenLock_ = lock;
            brokenAt_ = now;
            freeAt_ = 0;
            ++breaks_;
            return {Verdict::Interrupt, ShieldedDamage(damage, health)};
        }
        if (lock != 0 || Shielded(now)) return {Verdict::Shielded, ShieldedDamage(damage, health)};
        return {Verdict::Full, damage};
    }

    // Each image: `locked` a kill move still has the body (the break is not made yet), `busy` a
    // move of the game's still has it (the stagger). Free: the samurai can act again (full damage
    // kResumeMs later); Resumed: the shield is over.
    Step Update(uint64_t now, bool locked, bool busy) {
        if (!brokenAt_) return Step::None;
        if (now - brokenAt_ >= kMostShieldMs || (freeAt_ && now - freeAt_ >= kResumeMs)) {
            brokenAt_ = 0;
            freeAt_ = 0;
            return Step::Resumed;
        }
        if (!freeAt_ && !locked && !busy && now - brokenAt_ >= kLeastStaggerMs) {
            freeAt_ = now;
            return Step::Free;
        }
        return Step::None;
    }

    bool Shielded(uint64_t now) const {
        if (!brokenAt_ || now - brokenAt_ >= kMostShieldMs) return false;
        return !(freeAt_ && now - freeAt_ >= kResumeMs);
    }
    bool active() const { return brokenAt_ != 0; }
    uint64_t brokenAt() const { return brokenAt_; }
    uint64_t freeAt() const { return freeAt_; }
    uint32_t breaks() const { return breaks_; }

private:
    uint64_t brokenLock_ = 0;  // the lock broken last (each is broken once)
    uint64_t brokenAt_ = 0;    // 0: no shield
    uint64_t freeAt_ = 0;
    uint32_t breaks_ = 0;
};

// What becomes of the victim of the broken move.
enum class Fate : uint8_t {
    None,    // no victim known
    Dead,    // dead already
    Killed,  // the move had landed: he is killed
    Freed,   // it had not: he is let go of and staggered
};

inline Fate VictimFate(bool known, bool alive, bool landed) {
    if (!known) return Fate::None;
    if (!alive) return Fate::Dead;
    return landed ? Fate::Killed : Fate::Freed;
}

inline const char* FateName(Fate f) {
    switch (f) {
        case Fate::None: return "no victim known";
        case Fate::Dead: return "dead already";
        case Fate::Killed: return "KILLED (the move had landed)";
        case Fate::Freed: return "FREED (the move had not landed)";
    }
    return "?";
}

// Whether the game's move on the samurai is ended by the mod (SetMoveState -1): when the victim
// is still in a pair (never left in a half-played pair), or when a move of the samurai's runs that
// is not the game's own reaction to the strike. A move of his that began from kOwnReactionMs
// before the strike on is that reaction: it is the stagger, and stays.
inline constexpr uint64_t kOwnReactionMs = 30;
inline bool EndsGameMove(bool victimPaired, bool samuraiMoving, uint64_t lastMoveStartMs,
                         uint64_t strikeMs) {
    if (victimPaired) return true;
    if (!samuraiMoving) return false;
    const bool reaction = lastMoveStartMs != 0 && lastMoveStartMs + kOwnReactionMs >= strikeMs;
    return !reaction;
}

// The way to stagger someone: along (dx, dy) on the flat, as a unit; (0, 0) when it is too short
// to tell (the game's own knock-down call goes with none).
inline void Way(float dx, float dy, float out[2]) {
    const float len = std::sqrt(dx * dx + dy * dy);
    if (std::isfinite(len) && len > 1.0f) {
        out[0] = dx / len;
        out[1] = dy / len;
    } else {
        out[0] = 0.0f;
        out[1] = 0.0f;
    }
}

}  // namespace tsv::lockbreak
