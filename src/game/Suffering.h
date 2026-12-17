#pragma once

// Downed and suffering (docs/RAGDOLL.md "Downed is not dead", 2026-12-17). The owner, bout 368:
// "End suffering needs to be looked at it seems the rag doll can break end suffering resulting in
// an enemy making noise but not being visible to end their suffering." The pure part;
// SufferingGame.cpp writes the hit, RagdollGame.cpp follows the men.
//
// What went wrong: a killing blow of the mod's in Mushin left 58E4A419000 at life state 2, and the
// ragdoll took that for a death. The game went on with him (alive, moaning, crawling), while his
// body was drawn where the ragdoll lay: 2 m off after 5 s, 5 m after 50 s. The logs of 2026-12-16
// and 17 have 8 such men (79 were taken truly dead): all 8 fell to a blow in Mushin or a
// challenge's chain, and none was seen to die.
//
// LIFE STATES (person +0x3DFC; set by +0x69EE10(person, state, when, hit), the time at +0x3E00):
//   0  alive
//   1  set by +0x69EC70 when his +0x3EE0 reaches 3 while he is alive [static]; not seen yet
//   2  downed: no health, NOT dead. The game's own: he moans and crawls, and "end suffering" is
//      offered (GameMove.h kDowned)
//   3  dead
//
// HOW THE GAME CHOOSES 2 OR 3 [static, build v1053.9.1110.1020]: the damage function (+0x694180,
// at +0x694B0D, once his health is 0) goes to 3 when
//   - the hit's flag 0x00400000 is set (the hit's +0x90), or
//   - he may not be wounded (bit 4 of person +0x1084 clear), or his roster member says so,
// and to 2 otherwise. The damage step sets that flag at its end (+0x857DC0, asked of +0x84E860)
// for the game's own kills: a hit tagged Execute, Counter, Assassination, Brutal, ExMove, Ultimate,
// VulnerableStrike, HeadShot or a lethal poison, and ANY damaging hit on a man already at 2. A
// plain hit of Jin's never gets it, and the mod's hits are plain hits: so a man who may be wounded
// was only downed. The mod asks for the true death with the same flag, in the damage function's
// hook, where his health is made good already (HitsToKillGame.cpp).

#include <cmath>
#include <cstdint>

#include "game/GameMove.h"

namespace tsv::suffering {

inline constexpr char kName[] = "suffering";

// --- A true death ----------------------------------------------------------------------------------

inline constexpr uint32_t kTrueDeath = 0x00400000;  // the hit's flags (+0x90)
inline constexpr uint32_t kModHit = 0x10000000;     // the mod's own hit (+0x859C30)

// Whether a hit of the mod's is one that must kill for real: a special of its own (it goes through
// his guard: Mushin's strike, the dash-kills, the chain-slash, the Iai Flash, Kage-Kubi's kill and
// smoke), any blow in Mushin's focus or another slow beat, and a blow that ends his suffering. A
// plain swing in real time may still down him: the game's End Suffering plays then.
inline bool KillsForReal(bool throughGuard, bool focus, bool endsSuffering) {
    return throughGuard || focus || endsSuffering;
}

// The hit's flags as they should be. `asked`: such a hit of the mod's on him is under way; `bound`:
// he is bound by Kanashibari (one strike kills him, whoever of the onryo's blows it is).
inline uint32_t FlagsFor(uint32_t flags, bool byJin, bool asked, bool bound) {
    return byJin && ((asked && (flags & kModHit)) || bound) ? flags | kTrueDeath : flags;
}

// The hits under way: the game's damage comes an image or more after the mod asked for it.
inline constexpr uint64_t kNoteMs = 1000;
class Notes {
public:
    void Add(uintptr_t target, const char* who, uint64_t now) {
        if (!target) return;
        Note* to = &notes_[0];
        for (Note& n : notes_) {
            if (n.target == target) {
                to = &n;
                break;
            }
            if (n.tick < to->tick) to = &n;
        }
        *to = {target, who, now};
    }
    // Who asked for his true death within kNoteMs, or null. Not used up: a chain's blows may come
    // in the same image.
    const char* Find(uintptr_t target, uint64_t now) const {
        for (const Note& n : notes_) {
            if (target && n.target == target && now >= n.tick && now - n.tick <= kNoteMs) return n.who;
        }
        return nullptr;
    }

private:
    struct Note {
        uintptr_t target = 0;
        const char* who = nullptr;
        uint64_t tick = 0;
    };
    Note notes_[16];
};

// --- His state's changes ----------------------------------------------------------------------------

enum class Step : uint8_t {
    None,
    Downed,  // alive to 2: the game has him, the ragdoll must not
    Ended,   // 2 to 3: his suffering is over, he is truly dead now
    Died,    // alive to 3: truly dead at once
    Up,      // 2 to alive: back up (or his place in memory is another man's now)
};
// `was` -1: not known (a man first seen at 2 or 3 has no step).
inline Step StepOf(int32_t was, int32_t now) {
    if (was < 0 || now < 0 || was == now) return Step::None;
    if (was < gamemove::kDowned) {
        return now == gamemove::kDowned ? Step::Downed : now == gamemove::kDead ? Step::Died : Step::None;
    }
    if (was == gamemove::kDowned) {
        return now == gamemove::kDead ? Step::Ended : now < gamemove::kDowned ? Step::Up : Step::None;
    }
    return Step::None;
}
// The steps after which the ragdoll may take him.
inline bool MayTake(Step s) { return s == Step::Died || s == Step::Ended; }

// A man who dies on the ground is not thrown as a standing one: a third of the blow's push, and
// none without a blow (he bled out, or the game's own move ended him).
inline constexpr float kGroundThrow = 0.35f;
inline float ThrowShare(Step s, bool blow) { return s != Step::Ended ? 1.0f : blow ? kGroundThrow : 0.0f; }

// --- Giving a body back -------------------------------------------------------------------------------

// The ragdoll's share while a downed man's pose goes back to the game, `since` s of real time after
// it began (Mushin slows the world's): 1 to 0, eased at both ends.
inline constexpr float kBackSeconds = 0.3f;
inline float BackWeight(double since) {
    if (!std::isfinite(since)) return 0.0f;
    const float t = static_cast<float>(since) / kBackSeconds;
    if (t <= 0.0f) return 1.0f;
    if (t >= 1.0f) return 0.0f;
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

// The safety net: a downed man drawn over kApartCm from where the game has him for over
// kApartSeconds is put back at once, whatever holds him.
inline constexpr float kApartCm = 50.0f;
inline constexpr double kApartSeconds = 1.0;
class Net {
public:
    bool Check(bool downed, float apartCm, double now) {
        if (!downed || !(apartCm > kApartCm)) {
            since_ = -1.0;
            return false;
        }
        if (since_ < 0.0) since_ = now;
        return now - since_ > kApartSeconds;
    }

private:
    double since_ = -1.0;
};

}  // namespace tsv::suffering
