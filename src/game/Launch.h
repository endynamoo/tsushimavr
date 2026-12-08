#pragma once

// The launch (hand-to-hand H3, docs/WEAPON-SYSTEM.md): the charged punch sends a person flying.
// No game or Windows code here, so it can be tested on its own (charge_selftest).
//
// The game has no launch, ragdoll or impulse call for people (captures/HAND-TO-HAND-RESEARCH-
// 2026-12-07.md section 3); its knock-back is a reaction clip's root motion. The one lever proven
// to move an enemy is the mod's own position add in the move commit (RoomMove.cpp, as the
// finisher pull's OnFoe): his next position (+0x220) gets the push's step, each of his updates,
// before the game copies it. So a launch is a push along the way from Jin to him, `distance` cm
// over `seconds`, eased out (fast at first, slowing to a stop), up to kMost people at once.
//
// The add comes after the game's own wall check, so it could push him through a wall: a ray
// ahead of him (the camera update, CastSolid) finds the wall, and the push stops kStandOff short
// of it. At a ledge it keeps going: falling off is fun, and the game grounds him.
//
// For the owner's calibration (the game's own knock-back is not measured yet: probe P3), each
// flight is followed for kSettle s after the push: how far he went, the push's share and the
// game's own (its reaction's root motion), and the fastest he moved.

#include <cmath>
#include <cstdint>

namespace tsv::launch {

inline constexpr int kMost = 4;
inline constexpr float kStandOff = 40.0f;  // cm short of a wall: about half his body
inline constexpr float kSettle = 0.5f;     // s followed after the push (the game's reaction)
inline constexpr float kLongestStep = 0.1f;
inline constexpr float kRayHeight = 80.0f; // cm over his feet: his hips, over kerbs and steps
inline constexpr float kNoWall = 1.0e9f;

// How far along the push is at `t` of `seconds` (cm): eased out, 0 at the start, `distance` at
// the end, its speed falling evenly from twice the mean to nothing.
inline float Profile(float t, float seconds, float distance) {
    if (!(seconds > 0.0f) || !std::isfinite(t)) {
        return distance;
    }
    const float u = std::fmax(0.0f, std::fmin(1.0f, t / seconds));
    return distance * (1.0f - (1.0f - u) * (1.0f - u));
}

struct Flight {
    uint64_t who = 0;
    float start[3] = {};     // his place as it began (cm)
    float way[2] = {1.0f, 0.0f};
    float distance = 0.0f;   // cm the push is to make
    float seconds = 0.0f;
    float elapsed = 0.0f;    // s of the push
    float pushed = 0.0f;     // cm the push made
    float game = 0.0f;       // cm along the way the game moved him itself
    float wall = kNoWall;    // cm along the way from the start: a wall there
    bool walled = false;     // the push stopped at it
    bool pushing = false;
    bool begun = false;      // his first update was seen (its dt is not known)
    float after = 0.0f;      // s followed after the push
    float peak = 0.0f;       // cm/s, the fastest he went
    float last[2] = {};
    float along = 0.0f;      // cm along the way from the start, now
    float travelled = 0.0f;  // cm from the start, now (flat)
    float time = 0.0f;       // s since it began
};

// A new flight. `way` need not be one long (X and Y); false if it has no length or the numbers
// are not sane.
inline bool Begin(Flight* f, uint64_t who, const float start[3], const float way[2],
                  float distance, float seconds) {
    const float size = std::sqrt(way[0] * way[0] + way[1] * way[1]);
    if (!f || !who || !(size > 1.0e-3f) || !std::isfinite(size) ||
        !std::isfinite(start[0] + start[1] + start[2]) || !std::isfinite(distance) ||
        !(distance >= 0.0f) || !std::isfinite(seconds) || !(seconds > 0.0f)) {
        return false;
    }
    *f = Flight{};
    f->who = who;
    for (int k = 0; k < 3; ++k) {
        f->start[k] = start[k];
    }
    f->way[0] = way[0] / size;
    f->way[1] = way[1] / size;
    f->distance = distance;
    f->seconds = seconds;
    f->pushing = distance > 0.0f;
    f->last[0] = start[0];
    f->last[1] = start[1];
    return true;
}

// A wall met `along` cm from the start along the way: the nearest is kept.
inline void SetWall(Flight& f, float along) {
    if (std::isfinite(along) && along < f.wall) {
        f.wall = std::fmax(0.0f, along);
    }
}

// Where to look for a wall (the camera update): from him at kRayHeight over `here` (his place
// now) along the way, as far as the push still goes and kStandOff more. False when it no longer
// pushes.
inline bool WallRay(const Flight& f, const float here[3], float from[3], float to[3]) {
    if (!f.pushing || !std::isfinite(here[0] + here[1] + here[2])) {
        return false;
    }
    const float left = std::fmax(0.0f, f.distance - f.pushed) + kStandOff;
    from[0] = here[0];
    from[1] = here[1];
    from[2] = here[2] + kRayHeight;
    to[0] = here[0] + f.way[0] * left;
    to[1] = here[1] + f.way[1] * left;
    to[2] = from[2];
    return true;
}

// How far along the way from the start a place is (cm).
inline float AlongOf(const Flight& f, const float at[2]) {
    return (at[0] - f.start[0]) * f.way[0] + (at[1] - f.start[1]) * f.way[1];
}

// One update of his in the move commit: `now` his place, `next` where the game puts him (X, Y,
// before the push), `dt` since his last. `add` gets the push's step (X, Y).
inline void Step(Flight& f, const float now[2], const float next[2], float dt, float add[2]) {
    add[0] = add[1] = 0.0f;
    if (!std::isfinite(now[0] + now[1] + next[0] + next[1])) {
        return;
    }
    const bool timed = f.begun && std::isfinite(dt) && dt > 0.0f;
    const float step = timed ? std::fmin(dt, kLongestStep) : 0.0f;
    f.begun = true;
    f.game += (next[0] - now[0]) * f.way[0] + (next[1] - now[1]) * f.way[1];
    if (f.pushing) {
        f.elapsed += step;
        float want = Profile(f.elapsed, f.seconds, f.distance) - f.pushed;
        if (f.wall < kNoWall) {
            const float room = f.wall - kStandOff - AlongOf(f, next);
            if (want >= room) {
                want = std::fmax(0.0f, room);
                f.walled = true;
                f.pushing = false;
            }
        }
        want = std::fmax(0.0f, want);
        add[0] = f.way[0] * want;
        add[1] = f.way[1] * want;
        f.pushed += want;
        if (f.elapsed >= f.seconds) {
            f.pushing = false;
        }
    } else {
        f.after += step;
    }
    f.time += step;
    const float at[2] = {next[0] + add[0], next[1] + add[1]};
    if (step > 0.0f) {
        const float moved = std::sqrt((at[0] - f.last[0]) * (at[0] - f.last[0]) +
                                      (at[1] - f.last[1]) * (at[1] - f.last[1]));
        f.peak = std::fmax(f.peak, moved / step);
    }
    f.last[0] = at[0];
    f.last[1] = at[1];
    f.along = AlongOf(f, at);
    f.travelled = std::sqrt((at[0] - f.start[0]) * (at[0] - f.start[0]) +
                            (at[1] - f.start[1]) * (at[1] - f.start[1]));
}

// The push is over and he was followed kSettle s more.
inline bool Over(const Flight& f) { return !f.pushing && f.after >= kSettle; }

// Up to kMost flights at once. A person launched again replaces his own; a fifth, the oldest.
class Table {
public:
    Flight* Add(uint64_t who) {
        int slot = -1;
        for (int i = 0; i < kMost && slot < 0; ++i) {
            if (used_[i] && flights_[i].who == who) {
                slot = i;
            }
        }
        for (int i = 0; i < kMost && slot < 0; ++i) {
            if (!used_[i]) {
                slot = i;
            }
        }
        if (slot < 0) {
            slot = 0;
            for (int i = 1; i < kMost; ++i) {
                if (order_[i] < order_[slot]) {
                    slot = i;
                }
            }
        }
        used_[slot] = true;
        order_[slot] = ++next_;
        return &flights_[slot];
    }
    Flight* Find(uint64_t who) {
        for (int i = 0; i < kMost; ++i) {
            if (used_[i] && flights_[i].who == who) {
                return &flights_[i];
            }
        }
        return nullptr;
    }
    void Remove(uint64_t who) {
        for (int i = 0; i < kMost; ++i) {
            if (used_[i] && flights_[i].who == who) {
                used_[i] = false;
            }
        }
    }
    int Count() const {
        int n = 0;
        for (int i = 0; i < kMost; ++i) {
            n += used_[i] ? 1 : 0;
        }
        return n;
    }
    bool Used(int i) const { return i >= 0 && i < kMost && used_[i]; }
    Flight& At(int i) { return flights_[i]; }

private:
    Flight flights_[kMost];
    bool used_[kMost] = {};
    uint64_t order_[kMost] = {};
    uint64_t next_ = 0;
};

}  // namespace tsv::launch
