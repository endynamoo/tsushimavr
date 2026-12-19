#pragma once

// Enemy sidesteps against VR swings, the pure part (2026-12-06). The game part is in
// EnemyDodge.cpp; enemy_sidestep_selftest checks this file.
//
// Why: the evades of enemy_dodge.txt almost never played. In the logs of 2026-12-06 (the ten
// tsushimavr.N.log and bout 218) about 300 swings asked for one and 2 played: the enemy's
// melee node had no reactions in its list ("his node had no reactions at all") nearly every
// time, so there was nothing of his to play.
//
// What instead: every enemy has an AI movement controller (his component of class 0x21D),
// and the game's own dodge step (+0xAA0250, a step of class 10, movement kind 7) plays a
// dodge through it: the controller's movement of kind 7 (+0xB59050), asked for without
// starting it (+0xB5A320, 1), its first action prepared (+0xB5A790), turned toward a world
// direction (+0xA2CCB0, for actions of class 0x13E or 0x13F), then started (+0xB5A870). The
// mod plays the same five calls with its own direction, away from the blade's path. Facts
// from a clean-room spec, each address checked against the game in EnemyDodge.cpp.
//
// The pitfall: his AI asks the controller for its next movement about 15 ms later, and that
// ends the dodge. So while the dodge is still his controller's action, his AI's other
// requests wait (Holds below); longer than that, or past kHoldMs, they go through again (the
// spec warns that holding them too long leaves him in a T-pose).
//
// Units are the game's: cm, Z up, x and y on the ground.

#include <cmath>
#include <cstdint>

namespace tsv::sidestep {

// Whether a swing's sidestep starts, and if not, why.
enum class Gate { Go, Dead, Attacking, Reacting, Behind, Cooldown, Chance };

inline const char* GateText(Gate g) {
    switch (g) {
        case Gate::Go: return "goes";
        case Gate::Dead: return "he is dead";
        case Gate::Attacking: return "he is attacking";
        case Gate::Reacting: return "he is in a reaction (a block, a parry or a stagger)";
        case Gate::Behind: return "Jin is behind him";
        case Gate::Cooldown: return "his cooldown";
        case Gate::Chance: return "the chance said no";
    }
    return "?";
}

// What the mod reads of him when a swing comes toward him.
struct Foe {
    int moveState = -1;          // his melee component +0x500: -1 when he is not attacking
    int pairState = -1;          // +0x10B0: -1 when he is in no reaction with anybody
    int dead = 0;                // person +0x3DFC: 0 alive
    float front[2] = {1.0f, 0.0f};  // the first row of his matrix (+0x150), x and y
    float toJin[2] = {0.0f, 0.0f};  // Jin's place less his, x and y
};

// He sees the swing come when Jin is within about 100 degrees of his front (RE-NOTES: an
// enemy's front pointed within 90 degrees of Jin in 90% of a fight's moments).
constexpr float kSeesCos = -0.17f;

inline bool Sees(const float front[2], const float toJin[2]) {
    const float f = std::sqrt(front[0] * front[0] + front[1] * front[1]);
    const float j = std::sqrt(toJin[0] * toJin[0] + toJin[1] * toJin[1]);
    if (!(f > 1e-3f) || !(j > 1e-3f)) {
        return true;  // too close to tell, or no front read: he sees it
    }
    return (front[0] * toJin[0] + front[1] * toJin[1]) / (f * j) >= kSeesCos;
}

// sinceLastMs: since his last sidestep (or a large number). roll: in [0, 1).
inline Gate Decide(const Foe& f, uint64_t sinceLastMs, uint64_t cooldownMs, float roll,
                   float chance) {
    if (f.dead != 0) {
        return Gate::Dead;
    }
    if (f.moveState != -1) {
        return Gate::Attacking;
    }
    if (f.pairState != -1) {
        return Gate::Reacting;
    }
    if (!Sees(f.front, f.toJin)) {
        return Gate::Behind;
    }
    if (sinceLastMs < cooldownMs) {
        return Gate::Cooldown;
    }
    if (!(roll < chance)) {
        return Gate::Chance;
    }
    return Gate::Go;
}

// The tip moving slower than this (cm/s) has no path to step out of: he steps back.
constexpr float kSlowCmS = 50.0f;
// Closer than this (cm) to the line the tip moves along, he is in its path: he steps aside.
constexpr float kCenteredCm = 15.0f;
// How much of "away from Jin" goes into every sidestep, so he gives ground as he steps.
constexpr float kBack = 0.5f;

// The way he steps (a unit vector, x and y): away from the line the blade's tip moves along,
// with some of "away from Jin" in it, and never toward Jin. A thrust or a chop at him moves him
// aside; a sideways cut in front of him moves him back. tip, velocity, him, jin: x and y.
// leftIfCentered: the side he takes when he stands right in the path. False when nothing can
// be told (he stands on Jin and the tip does not move).
inline bool Away(const float tip[2], const float velocity[2], const float him[2],
                 const float jin[2], bool leftIfCentered, float out[2]) {
    float back[2] = {him[0] - jin[0], him[1] - jin[1]};
    const float backLength = std::sqrt(back[0] * back[0] + back[1] * back[1]);
    const float speed = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1]);
    if (!std::isfinite(backLength) || !std::isfinite(speed)) {
        return false;
    }
    if (backLength > 1e-3f) {
        back[0] /= backLength;
        back[1] /= backLength;
    }
    if (!(speed >= kSlowCmS)) {
        if (!(backLength > 1e-3f)) {
            return false;
        }
        out[0] = back[0];
        out[1] = back[1];
        return true;
    }
    const float along[2] = {velocity[0] / speed, velocity[1] / speed};
    const float d[2] = {him[0] - tip[0], him[1] - tip[1]};
    const float a = d[0] * along[0] + d[1] * along[1];
    float side[2] = {d[0] - a * along[0], d[1] - a * along[1]};
    const float sideLength = std::sqrt(side[0] * side[0] + side[1] * side[1]);
    if (sideLength >= kCenteredCm) {
        side[0] /= sideLength;
        side[1] /= sideLength;
    } else {
        // In the path: square to it, on the side asked for (counterclockwise is "left" of the
        // tip's way).
        const float s = leftIfCentered ? 1.0f : -1.0f;
        side[0] = -along[1] * s;
        side[1] = along[0] * s;
    }
    float dir[2] = {side[0] + kBack * back[0], side[1] + kBack * back[1]};
    if (backLength > 1e-3f) {
        const float toward = dir[0] * back[0] + dir[1] * back[1];
        if (toward < 0.0f) {  // never toward Jin: only the part across
            dir[0] -= toward * back[0];
            dir[1] -= toward * back[1];
        }
    }
    const float length = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1]);
    if (!(length > 1e-3f)) {
        if (!(backLength > 1e-3f)) {
            return false;
        }
        out[0] = back[0];
        out[1] = back[1];
        return true;
    }
    out[0] = dir[0] / length;
    out[1] = dir[1] / length;
    return true;
}

// Degrees from "away from Jin" to dir, -180 to 180 (positive counterclockwise), for the log.
inline float DegreesFromBack(const float dir[2], const float him[2], const float jin[2]) {
    const float back[2] = {him[0] - jin[0], him[1] - jin[1]};
    const float cross = back[0] * dir[1] - back[1] * dir[0];
    const float dot = back[0] * dir[0] + back[1] * dir[1];
    return std::atan2(cross, dot) * 57.29578f;
}

inline const char* Words(float degreesFromBack) {
    const float a = std::fabs(degreesFromBack);
    return a < 30.0f ? "back" : (a < 60.0f ? "back and aside" : "aside");
}

// His AI's requests wait while his dodge is still his controller's action, at most this long.
constexpr uint64_t kHoldMs = 1500;

// Whether a request to his controller waits. dodge: the action his dodge started with (his
// controller's +0x170 then); now: his controller's +0x170 at this request; ours: the
// request is for the dodge's own movement (it goes through).
//
// `dressed`: the request asks for the action unstarted (its third argument is 1). Such a caller
// (three of the 42: the posted archer's step +0xA9A8E2, kind 0x16's +0xA9CA18, the dodge step's own
// +0xAA0302) takes slot 0's action right after the call and sets it up as the kind it asked for, so
// it must get that action: it never waits, and the dodge ends there. Waiting, it dressed the DODGE's
// action as another kind and wrote over his memory: the crash of 2026-12-17, bout 371 (+0xB5A58B, an
// archer 0.8 s into a sidestep).
inline bool Hold(uintptr_t dodge, uintptr_t now, bool ours, uint64_t ageMs, bool dressed = false) {
    return dodge != 0 && now == dodge && !ours && !dressed && ageMs < kHoldMs;
}

// The dodges running now, one per controller.
struct Holds {
    static constexpr int kMost = 16;
    struct Entry {
        uintptr_t ctrl = 0;
        uintptr_t person = 0;
        uintptr_t action = 0;  // the dodge's action
        uintptr_t movement = 0;  // the movement of kind 7 it was asked for with
        uint64_t since = 0;
        int held = 0;          // his AI's requests that waited
        // Where he stood when it started (x, y, z), for "how far it carried him" at its end
        // (enemy_react.txt dodge_cm, 2026-12-18); `stretch` the direction's length asked.
        float from[3] = {};
        bool fromKnown = false;
        float stretch = 1.0f;
    };
    Entry entries[kMost];

    Entry* Find(uintptr_t ctrl) {
        if (!ctrl) {
            return nullptr;
        }
        for (Entry& e : entries) {
            if (e.ctrl == ctrl) {
                return &e;
            }
        }
        return nullptr;
    }
    // A new dodge of this controller replaces its old one; with no room, the oldest goes.
    Entry* Add(uintptr_t ctrl, uintptr_t person, uintptr_t action, uintptr_t movement,
               uint64_t now) {
        if (!ctrl || !action) {
            return nullptr;
        }
        Entry* slot = Find(ctrl);
        if (!slot) {
            for (Entry& e : entries) {
                if (!e.ctrl) {
                    slot = &e;
                    break;
                }
            }
        }
        if (!slot) {
            slot = &entries[0];
            for (Entry& e : entries) {
                if (e.since < slot->since) {
                    slot = &e;
                }
            }
        }
        *slot = Entry{};
        slot->ctrl = ctrl;
        slot->person = person;
        slot->action = action;
        slot->movement = movement;
        slot->since = now;
        return slot;
    }
    void Remove(Entry* e) {
        if (e) {
            *e = Entry{};
        }
    }
    int Count() const {
        int n = 0;
        for (const Entry& e : entries) {
            n += e.ctrl != 0;
        }
        return n;
    }
};

}  // namespace tsv::sidestep
