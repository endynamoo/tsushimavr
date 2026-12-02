#pragma once

#include <cstdint>

// The game's own attack moves that a real swing hands Jin to: its finisher, its counter
// after a perfect parry, its dash strike after a perfect dodge, and (later) the strike of
// a standoff. The mod presses X; the game then has Jin's body (NativeFinisher.h) until the
// move has landed and played out, or has clearly missed. Pure logic, tested in
// tests/native_climb_selftest.cpp.
//
// Each kind has its own timing, from the logs of 2026-12-02: the finisher and the counter
// landed 0.25 s after X; the dodge's dash strike 0.80 to 0.83 s after it, so ending at
// 0.8 s cut it short and took Jin away from the game as it struck.
//
// The execution: a stab into an enemy whose guard is broken (Broken.h) is the game's
// attack too, whatever his health. Its finisher landed 250 to 262 ms after X in all 11
// logged, so it gets a little more than the finisher (the stagger may have pushed him a
// step away), and the same time after, for an attack that hits without killing.
//
// Ending the suffering: an enemy downed with no health but not dead (his life state at
// +0x3DFC is 2: 0 alive, 3 dead; bout 21, 25D7832F000 lay 27 s in it) is the game's
// "end suffering" on X (hit flags 03400001, the kill 547 ms after X). A stab into him is
// that move. His health is already 0, so it has landed when he is dead (MoveValue).
namespace tsv::gamemove {

inline constexpr uintptr_t kLifeState = 0x3DFC;  // int: 0 alive, 2 downed, 3 dead
inline constexpr int32_t kDowned = 2;
inline constexpr int32_t kDead = 3;

// Downed and suffering: no health, and not dead yet.
inline bool Suffering(int32_t life, float health) { return life == kDowned && !(health > 0.0f); }

enum class Kind { Finisher, Counter, DodgeDash, Standoff, Execution, EndSuffering };

struct Profile {
    const char* name;
    uint32_t landMs;   // it has landed by then, or it missed
    uint32_t afterMs;  // after it lands, the rest of the move
    bool pulls;        // the two float together (the dash moves Jin by itself)
};

inline Profile ProfileOf(Kind kind) {
    switch (kind) {
        // After it lands, the game's animation runs on: ending 0.4 s after the kill cut
        // every finisher and counter short (2026-12-02, bout 15).
        case Kind::Finisher: return {"finisher", 450, 1600, true};
        case Kind::Counter: return {"counter", 800, 1200, true};
        case Kind::DodgeDash: return {"dash strike", 1300, 1000, false};
        case Kind::Standoff: return {"standoff strike", 1500, 1600, false};
        case Kind::Execution: return {"execution", 550, 1600, true};
        // He lies on the ground: Jin goes to him by himself, and lifting a lying body
        // toward him would look wrong.
        case Kind::EndSuffering: return {"end-suffering", 1000, 1600, false};
    }
    return {"move", 450, 700, true};
}

// Which of the game's moves a real hit becomes (finishers.txt), or false for its own hit.
// A stab into a suffering enemy ends his suffering; then the game's slow motion after a
// perfect parry or dodge, a stab into a broken guard, and a swing that the game's own
// attack would kill.
inline bool Choose(bool slowMotion, bool dodge, bool thrust, bool broken, bool kills,
                   Kind* kind, bool suffering = false) {
    if (suffering) {
        if (!thrust) {
            return false;
        }
        *kind = Kind::EndSuffering;
    } else if (slowMotion) {
        *kind = dodge ? Kind::DodgeDash : Kind::Counter;
    } else if (thrust && broken) {
        *kind = Kind::Execution;
    } else if (kills) {
        *kind = Kind::Finisher;
    } else {
        return false;
    }
    return true;
}

// What GameMove::Update watches: his health, or for ending his suffering (health already
// 0) 1 until he is dead.
inline float MoveValue(Kind kind, float health, int32_t life) {
    if (kind == Kind::EndSuffering) {
        return life == kDead ? 0.0f : 1.0f;
    }
    return health;
}

inline constexpr uint32_t kAfterDeathMs = 400;  // the enemy is dead: a moment more
inline constexpr uint32_t kLongestMs = 3000;    // a safety net

enum class Phase { None, Waiting, Landed };
enum class Event { Nothing, Landed, Missed, Done };

class GameMove {
public:
    void Start(Kind kind, uint64_t now, float health) {
        kind_ = kind;
        profile_ = ProfileOf(kind);
        phase_ = Phase::Waiting;
        started_ = now;
        landed_ = 0;
        dead_ = 0;
        health_ = health;
    }

    // `health`: the target's now. Missed: the caller makes the player's own hit.
    Event Update(uint64_t now, float health) {
        if (phase_ == Phase::None) {
            return Event::Nothing;
        }
        if (now - started_ > kLongestMs) {
            phase_ = Phase::None;
            return Event::Done;
        }
        if (phase_ == Phase::Waiting) {
            if (health < health_) {
                phase_ = Phase::Landed;
                landed_ = now;
                if (!(health > 0.0f)) {
                    dead_ = now;  // a kill: the moment after it starts now
                }
                return Event::Landed;
            }
            if (now - started_ > profile_.landMs) {
                phase_ = Phase::None;
                return Event::Missed;
            }
            return Event::Nothing;
        }
        if (!(health > 0.0f) && !dead_) {
            dead_ = now;
        }
        if (now - landed_ > profile_.afterMs) {
            phase_ = Phase::None;
            return Event::Done;
        }
        return Event::Nothing;
    }

    void Stop() { phase_ = Phase::None; }
    bool running() const { return phase_ != Phase::None; }
    Phase phase() const { return phase_; }
    Kind kind() const { return kind_; }
    const Profile& profile() const { return profile_; }
    uint64_t landedAfter() const { return landed_ ? landed_ - started_ : 0; }

private:
    Kind kind_ = Kind::Finisher;
    Profile profile_ = ProfileOf(Kind::Finisher);
    Phase phase_ = Phase::None;
    uint64_t started_ = 0;
    uint64_t landed_ = 0;
    uint64_t dead_ = 0;
    float health_ = 0.0f;
};

}  // namespace tsv::gamemove
