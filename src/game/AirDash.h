#pragma once

// The air dash (2026-12-17; docs/TANTO.md "The air dash"). Pure logic, no game or Windows code,
// tested in tests/air_dash_selftest.cpp.
//
// The owner, bout 370: "When I Jump off the horse with rt held or when I'm in the air dash me into
// the enemy with slow motion so I can hit the assassination/finisher but pick it up to real time
// when it connects."
//
// The rule, each image with a blade in the hand, off the horse and off the ground, the right
// trigger held:
//   - who: of the living enemies within `reach` cm (3D) and not more than kMostUp over the feet,
//     the one looked at (within `gaze` degrees, the nearest to the line of sight; a far one a
//     little behind a near one), else the nearest within kAheadDeg of the gaze; one with a wall
//     in between is passed over;
//   - the dash: a LEAP (the owner, bout 372: "Make the air dash more of an arc that reacts to
//     gravity so it feels more like a natural target instead of a fly to vampire attack"): the
//     parabola under `gravity` from where the samurai is to a point `stand` cm in front of them
//     and `over` cm above their feet, about `speed` cm/s over the ground in real time, up first
//     when there is time for it and never down faster than a fall (FlightTime). It is aimed anew
//     each update, so one who walks is still met. The view never turns. In the jump's flight it is
//     the flight's own velocity, so the game's walls stop it (BigJumpGame.cpp OnAir); in any other
//     fall his move commit (RoomMove.cpp OnCopy). There he just falls on, to his feet;
//   - the slow motion: the world x`slow` from the dash's first image (eased in over kEaseIn), at
//     most `time` s of real time, the samurai at real speed (as Kage-Kubi's slowdown);
//   - the strike: the blade that meets anybody ends it, at real time again (RealHit.cpp
//     AirDashStrike). With none `auto` s after he arrived it strikes the chosen enemy by itself
//     (the owner, bout 371: "I can do it with a stab but that should be easier if not automatic"),
//     never a boss. Once a flight. Nor does the chosen enemy sidestep it.
// The trigger let go while he flies: the dash ends. Let go after he arrived: nothing (the strike
// stays open, a swing may loosen the finger).
//
// tanto.txt words (read live; on with no word), for both blades: `air dash on|off`, `air dash
// reach <cm>` (200 to 3000), `speed <cm/s>` (300 to 4000), `gravity <cm/s2>` (300 to 4000), `slow <x>` (0.1 to 1, 1: none), `time
// <s>` (0.3 to 4), `stand <cm>` (60 to 300, the katana), `stand_tanto <cm>` (50 to 300), `over
// <cm>` (0 to 250), `gaze <deg>` (5 to 90), `wait <s>` (0 to 1, after leaving the ground), `auto
// <s>` (0 to 4: the strike by itself this long after he arrived; 4: never, the stab is yours).

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace tsv::airdash {

inline constexpr const char* kName = "air dash";

inline constexpr float kAheadDeg = 75.0f;       // either side of the gaze, when none is looked at
inline constexpr float kDegPerCm = 0.005f;      // a far enemy counts 6 degrees more at 12 m
inline constexpr float kMostUp = 200.0f;        // cm: an enemy higher over the feet is no target
inline constexpr float kLeastFlight = 0.32f;    // s: even a near one is leapt at
inline constexpr float kMostFlight = 1.1f;      // s: a far one is leapt at faster (a fall may be longer)
inline constexpr float kMostFall = 1.5f;        // s
inline constexpr float kArrive = 30.0f;         // cm from the point: there
inline constexpr float kNearFoe = 120.0f;       // cm past `stand`: near enough for the strike
inline constexpr float kSkipFactor = 4.0f;       // how fast the kill's first `skip` s pass
inline constexpr uint64_t kStuckMs = 250;       // no nearer for this long: something in the way
inline constexpr uint64_t kLetGoMs = 120;       // the trigger up this long is let go
inline constexpr uint64_t kGroundMs = 150;      // on the ground this long is landed
inline constexpr uint64_t kEaseInMs = 120;      // of real time
inline constexpr uint64_t kEaseOutMs = 250;     // after a miss; none after a strike
inline constexpr uint64_t kPlainFallMs = 300;   // off the ground with no jump: this long and falling
inline constexpr float kPlainFallSpeed = -200.0f;  // cm/s
inline constexpr uint64_t kFreshMs = 100;       // what one thread says to the others
inline constexpr float kRestSpeed = 200.0f;     // cm/s on the flat, once the dash is over

struct Settings {
    bool on = true;
    float reach = 1200.0f;
    float speed = 1150.0f;
    float gravity = 1500.0f;  // the jump's own
    float slow = 0.35f;
    float time = 2.0f;
    float stand = 100.0f;
    float standTanto = 95.0f;
    float over = 60.0f;
    float gaze = 25.0f;
    float wait = 0.15f;
    float autoStrike = 0.0f;
    float early = 0.06f;  // s of the leap still to fly: the strike is due already (the kill closes the rest)
    float skip = 0.35f;   // s of the kill's clip passed over at its start
    bool operator==(const Settings& o) const {
        return on == o.on && reach == o.reach && speed == o.speed && slow == o.slow && time == o.time &&
               stand == o.stand && standTanto == o.standTanto && over == o.over && gaze == o.gaze &&
               wait == o.wait && gravity == o.gravity && autoStrike == o.autoStrike && early == o.early && skip == o.skip;
    }
    bool operator!=(const Settings& o) const { return !(*this == o); }
};

// The word after `air dash` at words[i] == "dash": how many after it were used.
inline int ParseWords(const std::string* words, int count, int i, Settings* s) {
    if (i + 1 >= count) return 0;
    const std::string& w = words[i + 1];
    if (w == "on" || w == "off") {
        s->on = w == "on";
        return 1;
    }
    if (i + 2 >= count) return 0;
    struct Number {
        const char* word;
        float* to;
        float low, high;
    };
    const Number numbers[] = {
        {"reach", &s->reach, 200.0f, 3000.0f}, {"speed", &s->speed, 300.0f, 4000.0f},
        {"slow", &s->slow, 0.1f, 1.0f},        {"time", &s->time, 0.3f, 4.0f},
        {"stand", &s->stand, 60.0f, 300.0f},   {"stand_tanto", &s->standTanto, 50.0f, 300.0f},
        {"gravity", &s->gravity, 300.0f, 4000.0f},
        {"over", &s->over, 0.0f, 250.0f},      {"gaze", &s->gaze, 5.0f, 90.0f},
        {"wait", &s->wait, 0.0f, 1.0f},        {"auto", &s->autoStrike, 0.0f, 4.0f},
        {"early", &s->early, 0.0f, 0.5f},      {"skip", &s->skip, 0.0f, 1.0f},
    };
    for (const Number& n : numbers) {
        if (w != n.word) continue;
        char* end = nullptr;
        const float x = std::strtof(words[i + 2].c_str(), &end);
        if (end && *end == '\0' && x >= n.low && x <= n.high) *n.to = x;
        return 2;
    }
    return 0;
}

// --- Who -----------------------------------------------------------------------------------------
struct Foe {
    uint64_t id = 0;
    float feet[3] = {};
    bool boss = false;
    bool blocked = false;  // something of the world is in between (the caller's ray)
};

struct Choice {
    int foe = -1;
    bool gazed = false;   // looked at; else the nearest ahead (or the nearest, no gaze known)
    float off = 0.0f;     // degrees off the gaze
    float apart = 0.0f;   // cm, 3D
    int inReach = 0;         // enemies in reach at all
};

inline Choice Pick(const Settings& s, const float me[3], bool headingKnown, float heading,
                   const Foe* foes, int n) {
    Choice best;
    float bestScore = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float d[3] = {foes[i].feet[0] - me[0], foes[i].feet[1] - me[1], foes[i].feet[2] - me[2]};
        const float flat = std::hypot(d[0], d[1]);
        const float apart = std::hypot(flat, d[2]);
        if (!foes[i].id || !std::isfinite(apart) || apart > s.reach || d[2] > kMostUp) continue;
        ++best.inReach;
        if (foes[i].blocked) continue;
        float off = 0.0f;
        if (headingKnown && flat > 30.0f) {  // right under the feet: no way to be off it
            const float turn = std::remainder(std::atan2(d[1], d[0]) - heading, 6.2831853f);
            off = std::fabs(turn) * 57.29578f;
        }
        const bool gazed = headingKnown && off <= s.gaze;
        if (headingKnown && !gazed && off > kAheadDeg) continue;
        const float score = gazed ? off + apart * kDegPerCm : apart;
        if (best.foe >= 0 && (best.gazed && !gazed)) continue;
        if (best.foe < 0 || (gazed && !best.gazed) || score < bestScore) {
            best.foe = i;
            best.gazed = gazed;
            best.off = off;
            best.apart = apart;
            bestScore = score;
        }
    }
    return best;
}

// Where he arrives: `stand` cm from his feet on the samurai's side (never drawn back out when he
// is nearer already, but not inside him), `over` cm above them. Right above him: in front, against
// the gaze.
inline void ArrivalPoint(const float me[3], const float feet[3], float stand, float over,
                         bool headingKnown, float heading, float out[3]) {
    float x = me[0] - feet[0], y = me[1] - feet[1];
    const float flat = std::hypot(x, y);
    if (flat > 20.0f) {
        x /= flat;
        y /= flat;
    } else {
        x = headingKnown ? -std::cos(heading) : 1.0f;
        y = headingKnown ? -std::sin(heading) : 0.0f;
    }
    const float r = std::fmin(stand, std::fmax(flat, 0.6f * stand));
    out[0] = feet[0] + x * r;
    out[1] = feet[1] + y * r;
    out[2] = feet[2] + over;
}

// --- The flight ----------------------------------------------------------------------------------
// How long the leap from `at` to `to` takes, s of real time: at `speed` over the ground, and never
// so short that he would have to be thrown down (a free fall of the height is the fastest way down).
inline float FlightTime(const Settings& s, const float at[3], const float to[3]) {
    const float flat = std::hypot(to[0] - at[0], to[1] - at[1]);
    float t = std::fmin(std::fmax(flat / std::fmax(s.speed, 1.0f), kLeastFlight), kMostFlight);
    const float drop = at[2] - to[2];
    if (drop > 0.0f) t = std::fmax(t, std::fmin(std::sqrt(2.0f * drop / s.gravity), kMostFall));
    return std::isfinite(t) ? t : kLeastFlight;
}

// This update's move, `dt` s of real time, on the parabola under `gravity` (above 0) that is at
// `to` in `left` s: aimed anew from where he is, which is the same parabola while nothing moved.
inline void ArcStep(const float at[3], const float to[3], float left, float gravity, float dt, float out[3]) {
    out[0] = out[1] = out[2] = 0.0f;
    if (!(dt > 0.0f) || !std::isfinite(left)) return;
    if (dt > 0.05f) dt = 0.05f;
    const float t = std::fmax(left, dt);
    for (int k = 0; k < 3; ++k) out[k] = (to[k] - at[k]) / t * dt;
    out[2] += 0.5f * gravity * (t - dt) * dt;
    // One who was moved far off (a game move of theirs): no jerk after them.
    const float flat = std::hypot(out[0], out[1]), most = 2500.0f * dt;
    if (flat > most) {
        out[0] *= most / flat;
        out[1] *= most / flat;
    }
}

// The velocity that makes `move` of the jump's ballistic step over its own dt (+0xC1B450 with no
// damping: p += (v + g dt/2) dt), `gravity` its z (below 0). False: no dt to divide by.
inline bool VelocityFor(const float move[3], float dt, float gravity, float out[3]) {
    if (!(dt > 1.0e-4f) || !(dt < 0.5f)) return false;
    if (!std::isfinite(gravity)) gravity = 0.0f;
    for (int k = 0; k < 3; ++k) out[k] = move[k] / dt;
    out[2] -= 0.5f * gravity * dt;
    return std::isfinite(out[0] + out[1] + out[2]);
}

// The dash over, in the air: what is left of its speed over the ground; the fall goes on as it was.
inline void Rest(const float vel[3], float out[3]) {
    const float flat = std::hypot(vel[0], vel[1]);
    const float k = flat > kRestSpeed ? kRestSpeed / flat : 1.0f;
    out[0] = vel[0] * k;
    out[1] = vel[1] * k;
    out[2] = std::fmin(std::fmax(vel[2], -900.0f), 0.0f);
}

// --- One dash ------------------------------------------------------------------------------------
enum class End : uint8_t { None, Struck, TimeOver, LetGo, Gone, InTheWay, Landed, Taken };

inline const char* EndName(End e) {
    switch (e) {
        case End::None: return "not over";
        case End::Struck: return "the strike connected";
        case End::TimeOver: return "the time ran out with no strike";
        case End::LetGo: return "the trigger was let go on the way";
        case End::Gone: return "the enemy is dead or gone";
        case End::InTheWay: return "something was in the way";
        case End::Landed: return "he came down short of the enemy";
        case End::Taken: return "a game move, a scene, a menu or another slow motion has him";
    }
    return "?";
}

struct Image {
    uint64_t now = 0;
    bool airborne = false;  // off the ground, and not on the horse
    bool trigger = false;
    bool armed = false;     // a blade in the hand, alive, no game move, scene, Mushin or challenge
    bool foe = false;       // the target still lives; its feet
    float at[3] = {};
    float feet[3] = {};
};

struct Step {
    bool live = false;
    bool flies = false;     // he is moved to `to` now
    bool arrived = false;   // this image
    float began = 0.0f;     // this image is the leap's first: its flight, s
    End ended = End::None;  // this image
    float to[3] = {};
    float left = 0.0f;      // cm to the point
};

class Dash {
public:
    void Begin(uint64_t target, uint64_t now, float stand, const Settings& s, bool headingKnown,
               float heading) {
        *this = Dash{};
        target_ = target;
        at_ = now;
        bestAt_ = triggerAt_ = airAt_ = now;
        stand_ = stand;
        s_ = s;
        headingKnown_ = headingKnown;
        heading_ = heading;
        live_ = true;
    }

    Step Update(const Image& in) {
        Step out;
        if (!live_) return out;
        if (in.trigger) triggerAt_ = in.now;
        if (in.airborne) airAt_ = in.now;
        const uint64_t since = in.now - at_;
        if (!in.armed) return Finish(in.now, End::Taken, out);
        if (!in.foe) return Finish(in.now, End::Gone, out);
        if (since >= static_cast<uint64_t>(s_.time * 1000.0f)) return Finish(in.now, End::TimeOver, out);
        ArrivalPoint(in.at, in.feet, stand_, s_.over, headingKnown_, heading_, out.to);
        const float flat = std::hypot(out.to[0] - in.at[0], out.to[1] - in.at[1]);
        out.left = std::hypot(flat, out.to[2] - in.at[2]);
        const bool beside = std::hypot(in.feet[0] - in.at[0], in.feet[1] - in.at[1]) <= stand_ + kNearFoe &&
                          std::fabs(in.at[2] - in.feet[2]) <= 250.0f;
        const bool down = in.now - airAt_ >= kGroundMs;
        if (flight_ <= 0.0f) flight_ = out.began = FlightTime(s_, in.at, out.to);
        if (!arrived_) {
            if (in.now - triggerAt_ >= kLetGoMs) return Finish(in.now, End::LetGo, out);
            // Over the ground only: a leap goes up first. Near the point there is no more to gain.
            if (best_ < 0.0f || flat < best_ - 5.0f || flat < 60.0f) {
                best_ = flat;
                bestAt_ = in.now;
            }
            const bool late = since >= static_cast<uint64_t>(flight_ * 1000.0f) + kStuckMs;
            const bool stuck = late || in.now - bestAt_ >= kStuckMs;
            if (out.left <= std::fmax(kArrive, s_.early * s_.speed) || ((stuck || down) && beside)) {
                arrived_ = out.arrived = true;
                arrivedAt_ = in.now;
            } else if (down) {
                return Finish(in.now, End::Landed, out);
            } else if (stuck) {
                return Finish(in.now, End::InTheWay, out);
            }
        }
        out.live = true;
        out.flies = in.airborne && !arrived_;  // there: the fall is the game's again
        return out;
    }

    // The player's blade met somebody (or the caller ends it): real time at once.
    void Struck(uint64_t now) {
        Step none;
        if (live_) Finish(now, End::Struck, none);
    }

    // The world's scale now, in steps of 0.05 (each other value is a write to the game's clock).
    float Scale(uint64_t now) const {
        float k = 0.0f;  // 1: fully slowed
        if (live_) {
            const uint64_t t = now - at_;
            k = t >= kEaseInMs ? 1.0f : static_cast<float>(t) / static_cast<float>(kEaseInMs);
        } else if (endAt_ != 0 && end_ != End::Struck && end_ != End::Taken && now - endAt_ < kEaseOutMs) {
            k = 1.0f - static_cast<float>(now - endAt_) / static_cast<float>(kEaseOutMs);
        }
        if (!(k > 0.0f) || !(s_.slow < 1.0f)) return 1.0f;
        if (k >= 1.0f) return s_.slow;
        const float x = 1.0f + (s_.slow - 1.0f) * k;
        return std::fmin(1.0f, std::fmax(s_.slow, std::round(x * 20.0f) / 20.0f));
    }

    // He is there, and the player has not struck yet: the strike by itself is due. 4 s: never.
    bool AutoDue(uint64_t now) const {
        return live_ && arrived_ && s_.autoStrike < 4.0f &&
               now - arrivedAt_ >= static_cast<uint64_t>(s_.autoStrike * 1000.0f);
    }

    bool live() const { return live_; }
    bool arrived() const { return arrived_; }
    uint64_t target() const { return target_; }
    uint64_t since(uint64_t now) const { return now - at_; }
    uint64_t arrivedAfter() const { return arrived_ ? arrivedAt_ - at_ : 0; }
    End end() const { return end_; }

private:
    Step Finish(uint64_t now, End why, Step out) {
        live_ = false;
        end_ = why;
        endAt_ = now;
        out.live = out.flies = false;
        out.ended = why;
        return out;
    }

    Settings s_;
    uint64_t target_ = 0, at_ = 0, bestAt_ = 0, triggerAt_ = 0, airAt_ = 0, arrivedAt_ = 0, endAt_ = 0;
    float stand_ = 0.0f, heading_ = 0.0f, best_ = -1.0f, flight_ = 0.0f;
    bool live_ = false, arrived_ = false, headingKnown_ = false;
    End end_ = End::None;
};

// Whether a dash may begin: in the air long enough, in the jump's flight, or falling for real (a
// step off a stair, the climb and the saddle's getting off are none).
class Air {
public:
    void Update(bool airborne, uint64_t now) {
        // A flicker of the ground in one flight (under kGroundMs) is no new flight.
        if (airborne && !was_ && (downAt_ == 0 || now - downAt_ >= kGroundMs)) {
            since_ = now;
            spent_ = false;
        }
        if (!airborne && was_) downAt_ = now;
        was_ = airborne;
    }
    // One dash a flight.
    void Spend() { spent_ = true; }
    bool spent() const { return spent_; }
    uint64_t flight() const { return since_; }  // this flight's start: its id for the log
    bool Ready(const Settings& s, uint64_t now, bool jumpFlight, float vz) const {
        if (!was_ || spent_) return false;
        const uint64_t t = now - since_;
        if (t < static_cast<uint64_t>(s.wait * 1000.0f)) return false;
        return jumpFlight || (t >= kPlainFallMs && vz <= kPlainFallSpeed);
    }

private:
    uint64_t since_ = 0, downAt_ = 0;
    bool was_ = false, spent_ = false;
};

// --- Between the threads: the camera update decides; the jump's flight (BigJumpGame.cpp), the
// move commit (RoomMove.cpp) and the pad (HeadTracking.cpp) read -----------------------------------
struct Shared {
    std::atomic<uint64_t> flyAt{0};     // GetTickCount64 of the last image he flies, 0 none
    std::atomic<float> x{0.0f}, y{0.0f}, z{0.0f}, gravity{1500.0f};
    std::atomic<float> left{0.0f};      // s of the leap still to fly: set as it begins, spent by its mover
    std::atomic<uint64_t> flightAt{0};  // the jump's flight ran (OnAir)
    std::atomic<uint64_t> bladeAt{0};   // off the ground with a blade in the hand: RT is the dash's
    std::atomic<uint64_t> target{0};    // the enemy he flies at, 0 none: that one never sidesteps
    std::atomic<uint32_t> byFlight{0}, byCommit{0};  // updates moved each way, for the log
};
inline Shared& Live() {
    static Shared s;
    return s;
}
inline bool Fresh(uint64_t at, uint64_t now) { return at != 0 && now - at <= kFreshMs; }
// One update of the leap, `dt` s of real time, from `at`: its move. False: he does not fly now.
inline bool Fly(uint64_t now, const float at[3], float dt, float move[3]) {
    float to[3];
    Shared& s = Live();
    if (!Fresh(s.flyAt.load(std::memory_order_acquire), now)) return false;
    to[0] = s.x.load(std::memory_order_relaxed);
    to[1] = s.y.load(std::memory_order_relaxed);
    to[2] = s.z.load(std::memory_order_relaxed);
    const float left = s.left.load(std::memory_order_relaxed);
    ArcStep(at, to, left, s.gravity.load(std::memory_order_relaxed), dt, move);
    if (dt > 0.0f) s.left.store(left - std::fmin(dt, 0.05f), std::memory_order_relaxed);
    return true;
}
inline bool InJumpFlight(uint64_t now) {
    return Fresh(Live().flightAt.load(std::memory_order_relaxed), now);
}

// The right trigger off the game's pad: pressed (or still held) in the air with a blade in the
// hand, until it is let go. The pad's thread.
class KeepTrigger {
public:
    bool Update(bool held, bool airWithBlade) {
        keeps_ = held && (keeps_ || airWithBlade);
        return keeps_;
    }

private:
    bool keeps_ = false;
};

}  // namespace tsv::airdash
