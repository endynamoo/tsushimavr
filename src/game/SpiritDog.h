#pragma once

#include <cstdint>

// The Spirit Dog (docs/JUTSU.md 2.2 spell 6, the Legends Ronin's "Spirit Animal: summons a friendly
// dog companion for a short time"), 2026-12-09, a stretch. The sign: the left hand tipped back,
// the right forward (`L-90R+90`). 2 Resolve, paid when the dog appears and is turned; cooldown
// 45 s (Jutsu.h).
//
// The game side (JutsuGame.cpp DogStep, the camera update):
//   1. The kind: the roster kinds the horde's hooks have seen (enemies::RosterKinds, read only)
//      whose spawned person is a dog (archetype 4), else a wolf (24), else an Oni dog (54), and
//      that the spawn manager may spawn now (MaySpawn: its prefab is loaded). The Legends Ronin's
//      own spirit dog is not a kind the mod knows: a dog of the world's stands in for it. None
//      resident: the spell refuses, logged, the cooldown given back, nothing spent.
//   2. Made through the spawn system (spawnsys::Spawn, caller Spirit, Faction::Ally: not hostile,
//      no census, no death feed) as legends `spawn` makes an Oni: a copy of a hostile fighter's
//      roster entry near Jin with the dog's kind.
//   3. It appears: turned to Jin's side as Ghost Host's clones are (faction Japanese, hero
//      relationship Buddy, GhostClones.cpp), paid, and Jin's blade passes it (RealHit IsAlly).
//   4. After kOutMs, or Jin down, it is let go: spawnsys::Release (the game's own defeat, never
//      freed). Never appearing (the spawn system's kAppearMs): the cooldown is given back.
//
// Pure: tests/jutsu_selftest.cpp.
namespace tsv::jutsu::spiritdog {

inline constexpr const char* kName = "spirit dog";
inline constexpr uint64_t kOutMs = 20000;
inline constexpr uint64_t kAskFreshMs = 1000;
inline constexpr float kHostNearCm = 4000.0f;  // a hostile fighter's roster within 40 m

// The archetypes a spirit dog may be made of, the first the best (AnimalKind.h).
inline constexpr int32_t kDog = 4, kWolf = 24, kOniDog = 54;
inline constexpr int32_t kKinds[3] = {kDog, kWolf, kOniDog};

inline int Rank(int32_t archetype) {
    for (int i = 0; i < 3; ++i) {
        if (kKinds[i] == archetype) return i;
    }
    return -1;
}

inline const char* ArchetypeName(int32_t a) {
    return a == kDog ? "dog" : a == kWolf ? "wolf" : a == kOniDog ? "Oni dog" : "?";
}

struct Candidate {
    uint64_t kind = 0;
    int32_t archetype = -1;  // what a member of the kind spawned as (-1 not seen)
    bool maySpawn = false;   // the spawn manager's answer now
};

// The best candidate: a dog before a wolf before an Oni dog, each only if the spawn manager
// may spawn it. -1 if none.
inline int Pick(const Candidate* c, int n) {
    int best = -1, bestRank = 99;
    for (int i = 0; i < n; ++i) {
        const int r = Rank(c[i].archetype);
        if (r < 0 || !c[i].kind || !c[i].maySpawn) continue;
        if (r < bestRank) {
            best = i;
            bestRank = r;
        }
    }
    return best;
}

// --- Its life ---------------------------------------------------------------------------------

enum class State : uint8_t { Idle, Waiting, Out };

struct In {
    uint64_t now = 0;
    bool appeared = false;  // the spawn system's note: its person appeared
    bool died = false;      // ... it died (or its roster went)
    bool never = false;     // ... it never appeared (retired by the spawn system)
    bool jinDown = false;
};

enum class Do : uint8_t {
    Nothing,
    Turn,     // it appeared: turn it to Jin's side and pay
    Release,  // its time is over (or Jin is down): let it go
    Gone,     // it died: forget it
    Refund,   // it never appeared: the cooldown back, nothing paid
};

class Life {
public:
    // `outMs`: how long it stays out (kOutMs; an empowered cast's longer, Jutsu.h PowerOf).
    void Made(uint64_t now, uint64_t outMs = kOutMs) {
        state_ = State::Waiting;
        madeAt_ = now;
        outAt_ = 0;
        outMs_ = outMs;
    }
    uint64_t outMs() const { return outMs_; }
    State state() const { return state_; }
    uint64_t outAt() const { return outAt_; }

    Do Step(const In& in) {
        switch (state_) {
            case State::Idle:
                return Do::Nothing;
            case State::Waiting:
                if (in.never || in.died) {
                    state_ = State::Idle;
                    return Do::Refund;
                }
                if (in.appeared) {
                    state_ = State::Out;
                    outAt_ = in.now;
                    return Do::Turn;
                }
                if (in.jinDown) {
                    state_ = State::Idle;
                    return Do::Release;  // not out yet: the spawn system retires it
                }
                return Do::Nothing;
            case State::Out:
                if (in.died) {
                    state_ = State::Idle;
                    return Do::Gone;
                }
                if (in.jinDown || (in.now >= outAt_ && in.now - outAt_ >= outMs_)) {
                    state_ = State::Idle;
                    return Do::Release;
                }
                return Do::Nothing;
        }
        return Do::Nothing;
    }

private:
    State state_ = State::Idle;
    uint64_t madeAt_ = 0;
    uint64_t outAt_ = 0;
    uint64_t outMs_ = kOutMs;
};

}  // namespace tsv::jutsu::spiritdog
