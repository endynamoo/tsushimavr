#pragma once

#include <cstdint>

// The game's own knock-down and stumble, the game's side (KnockDown.h has what the game does).
// Every address is checked the first time it is needed (its bytes, and the hit pool's globals
// through the game's own code); one that is not as expected leaves the head punch on its Stun
// and knock-back fallback, with a `knockdown:` line saying which. A call into the game that
// faults turns it off until the game restarts.
namespace tsv::knockdown {

// The game thread (RealHit's head punch). `velocity` cm/s, world, w 0 (KnockDown.h
// ThrowVelocity). nullptr if the game took the request; else why not (the fallback plays).
const char* RequestThrow(uintptr_t person, const float velocity[4]);
// The same for a Stumble along `way` (unit, KnockDown.h StumbleWay).
const char* RequestStumble(uintptr_t person, const float way[4]);
// The same for a Flinch, the light reaction that each of the game's own combo hits gives: `where`
// he was hit (world, cm) and `way` the blow went (unit).
const char* RequestFlinch(uintptr_t person, const float where[4], const float way[4]);
// The same Stumble on Jin himself (the lock break's stagger out of a kill move, LockBreak.h): the
// game's own reaction to a hit. A fault turns only this off until the game restarts.
const char* RequestHeroStumble(uintptr_t jin, const float way[4]);

// The game thread, at the start of the game's damage function (+0x694180(target, hit), from
// HitLog's hook). Read-only: logs the stun kind the game gave a person (`stun:` lines), so a
// sticky bomb, the Wind kick or a heavy bolt shows which kinds and launch speeds the game
// uses. At most a few lines a second and 300 a session.
void OnDamage(uintptr_t target, uintptr_t hit);

}  // namespace tsv::knockdown
