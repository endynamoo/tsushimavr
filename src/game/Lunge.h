#pragma once

// The attack lunge (lunge.txt, docs/ATTACK-LUNGE.md). The owner, 2026-12-10: "when you swing, you
// get a soft push towards your target whenever you attack ... not with the bow ... whether it's
// your hands or any other weapon ... the raycast that we're engaged on for the enemy, that's where
// we want to move when we swing."
//
// Each melee swing (the held blade's: katana, tanto or a taken enemy weapon; a fist's punch; a
// held scabbard's blow) pushes Jin along the ground toward the enemy he is engaged with (his
// attack target, else the nearest foe in the gaze cone), or along the gaze when there is none.
// A light swing pushes kLeast, a hard one kMost, eased out over `time`; never closer than
// `stop_short` to the enemy (the fists' own, nearer), one lunge per swing, and not again within `cooldown`.
//
// The push is the mod's own add to Jin's move commit (RoomMove.cpp, after the game's wall check,
// as the finisher pull and the own dash): Push::Step here gives each update's share. A wall ray
// at the start (the camera update, as the launch's) holds it kStandOff short of a wall.
//
// No game or Windows code here, so it can be tested on its own (lunge_selftest).

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>

namespace tsv::lunge {

// --- lunge.txt -----------------------------------------------------------------------------------
//   on | off               the lunge (a file with no words is on)
//   distance <min> <max>   m: the push of the lightest swing and of a hard one (0 to 2; 0.5 1.0)
//   time <light> <hard>    s: how long it takes; one number for both (0.05 to 1; 0.15 0.25)
//   min_speed <blade> [<fist>]   cm/s: the slowest swing that lunges (50 to 5000; 1000 300)
//   hard_speed <blade> [<fist>]  cm/s: a swing this fast gets the most (above min_speed; 3000 1100)
//   stop_short <blade> [<fist>]  m: never nearer the target than this, from his middle (0.3 to
//                          3; 0.9 0.45). One number is the blade's (and the scabbard's) only: the
//                          fists keep their own, inside a punch's reach (the owner, 2026-12-11:
//                          at 0.9 m short of him the fists never reached him).
//   cooldown <s>           no new lunge this soon after the last (0 to 3; 0.35)
//   reach <m>              an enemy farther than this is no target: the gaze's way (0.5 to 10; 3.5)
// Blade speeds are the tip's; the fists' are the knuckles' (Unarmed.h); a scabbard's are the
// blade's. The blade's 1,000 is Swing.h's "clearly meant" cut (kGuardedTouch): raising the blade to
// guard reached 945 (2026-12-02), and meant cuts were 1,034 to 5,220. No lunge within kAfterGuard
// of a guard press (LB or B): the blade then is often still on its way to a block.

// The owner, 2026-12-11: "0.5 m up to 1.0 m depending on how hard you swing", blade and fist.
inline constexpr float kLeastDefault = 50.0f;  // cm
inline constexpr float kMostDefault = 100.0f;  // cm
inline constexpr float kQuickDefault = 0.15f;  // s
inline constexpr float kSlowDefault = 0.25f;   // s
inline constexpr float kStandOff = 40.0f;      // cm short of a wall (Launch.h's)
inline constexpr float kRayHeight = 80.0f;     // cm over his feet: his hips (Launch.h's)
inline constexpr float kEngagedCos = 0.2588f;  // the attack target within 75 degrees of the gaze
inline constexpr float kConeCos = 0.7071f;     // another foe within 45 degrees (Iai's PickTarget)
inline constexpr float kFistConeCos = 0.5f;    // a fist's: within 60 degrees (PunchAssist.h)
inline constexpr float kRaiseStep = 50.0f;     // cm/s more of the peak before a lunge is raised
inline constexpr float kLongestStep = 0.1f;    // s: a longer update is taken as this long
inline constexpr unsigned long long kAfterGuardMs = 700;  // Swing.h kAfterGuardMs
inline constexpr float kNoWall = 1.0e9f;

struct Config {
    bool on = true;
    float least = kLeastDefault;  // cm
    float most = kMostDefault;    // cm
    float quick = kQuickDefault;  // s, a light swing
    float slow = kSlowDefault;    // s, a hard one
    float bladeMin = 1000.0f;     // cm/s (Swing.h kGuardedTouch: a clearly meant cut)
    float fistMin = 300.0f;       // cm/s (Unarmed.h: firm 700, stagger 300)
    float bladeHard = 3000.0f;
    float fistHard = 1100.0f;     // Unarmed.h's hard
    float stopShort = 90.0f;      // cm, the blade's and the scabbard's
    float fistStopShort = 45.0f;  // cm, the fists': a punch reaches about 0.6 m from his middle
    float cooldown = 0.35f;       // s
    float reach = 350.0f;         // cm
};

namespace detail {
inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline bool Number(std::istringstream& in, float* out) {
    std::string word;
    if (!(in >> word)) return false;
    char* end = nullptr;
    const float v = std::strtof(word.c_str(), &end);
    if (end == word.c_str() || *end != '\0' || !std::isfinite(v)) return false;
    *out = v;
    return true;
}
}  // namespace detail

// The file's words; `present`: the file is there (or the run says on). Unknown words are skipped.
inline Config Parse(const std::string& text, bool present) {
    Config c;
    c.on = present;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream in(line);
        std::string word;
        if (!(in >> word)) continue;
        for (char& ch : word) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        float a = 0.0f, b = 0.0f;
        if (word == "off") {
            c.on = false;
        } else if (word == "on") {
            c.on = present;
        } else if (word == "distance") {
            if (detail::Number(in, &a)) {
                c.least = detail::Clamp(a, 0.0f, 2.0f) * 100.0f;
                c.most = detail::Number(in, &b) ? detail::Clamp(b, 0.0f, 2.0f) * 100.0f : c.least;
                if (c.most < c.least) c.most = c.least;
            }
        } else if (word == "time") {
            if (detail::Number(in, &a)) {
                c.quick = detail::Clamp(a, 0.05f, 1.0f);
                c.slow = detail::Number(in, &b) ? detail::Clamp(b, 0.05f, 1.0f) : c.quick;
            }
        } else if (word == "min_speed") {
            if (detail::Number(in, &a)) c.bladeMin = detail::Clamp(a, 50.0f, 5000.0f);
            if (detail::Number(in, &b)) c.fistMin = detail::Clamp(b, 50.0f, 5000.0f);
        } else if (word == "hard_speed") {
            if (detail::Number(in, &a)) c.bladeHard = detail::Clamp(a, 50.0f, 10000.0f);
            if (detail::Number(in, &b)) c.fistHard = detail::Clamp(b, 50.0f, 10000.0f);
        } else if (word == "stop_short") {
            if (detail::Number(in, &a)) c.stopShort = detail::Clamp(a, 0.3f, 3.0f) * 100.0f;
            if (detail::Number(in, &b)) c.fistStopShort = detail::Clamp(b, 0.3f, 3.0f) * 100.0f;
        } else if (word == "cooldown") {
            if (detail::Number(in, &a)) c.cooldown = detail::Clamp(a, 0.0f, 3.0f);
        } else if (word == "reach") {
            if (detail::Number(in, &a)) c.reach = detail::Clamp(a, 0.5f, 10.0f) * 100.0f;
        }
    }
    // A hard swing is always faster than the slowest that lunges.
    if (c.bladeHard < c.bladeMin + 1.0f) c.bladeHard = c.bladeMin + 1.0f;
    if (c.fistHard < c.fistMin + 1.0f) c.fistHard = c.fistMin + 1.0f;
    return c;
}

// What swung: the held blade's main track, the right or left fist, the held scabbard.
enum class Source : uint8_t { Blade, Fist, LeftFist, Blunt };
inline constexpr int kSources = 4;
inline bool IsFist(Source s) { return s == Source::Fist || s == Source::LeftFist; }
inline const char* SourceName(Source s) {
    switch (s) {
        case Source::Blade: return "swing";
        case Source::Fist: return "right punch";
        case Source::LeftFist: return "left punch";
        case Source::Blunt: return "blow";
    }
    return "swing";
}

inline float MinSpeed(const Config& c, Source s) { return IsFist(s) ? c.fistMin : c.bladeMin; }
inline float HardSpeed(const Config& c, Source s) { return IsFist(s) ? c.fistHard : c.bladeHard; }
inline float StopShort(const Config& c, Source s) { return IsFist(s) ? c.fistStopShort : c.stopShort; }

// How hard a swing is, 0 (the slowest that lunges) to 1 (hard_speed or more).
inline float Strength(const Config& c, Source s, float speed) {
    if (!std::isfinite(speed)) return 0.0f;
    const float lo = MinSpeed(c, s), hi = HardSpeed(c, s);
    return detail::Clamp((speed - lo) / (hi - lo), 0.0f, 1.0f);
}
inline float DistanceFor(const Config& c, Source s, float speed) {
    return c.least + (c.most - c.least) * Strength(c, s, speed);
}
inline float SecondsFor(const Config& c, Source s, float speed) {
    return c.quick + (c.slow - c.quick) * Strength(c, s, speed);
}

// How far along the push is at `t` of `seconds` (cm): eased out (Launch.h Profile), 0 at the start,
// `distance` at the end.
inline float Profile(float t, float seconds, float distance) {
    if (!(seconds > 0.0f) || !std::isfinite(t)) return distance;
    const float u = detail::Clamp(t / seconds, 0.0f, 1.0f);
    return distance * (1.0f - (1.0f - u) * (1.0f - u));
}

// --- Swings from a speed alone (the fists, the scabbard) -----------------------------------------
// One swing from when the speed reaches `start` until it falls under kEndShare of it: a number for
// each, from 1.
inline constexpr float kEndShare = 0.35f;
class Episode {
public:
    // True while a swing lasts; number() is its number.
    bool Update(float speed, float start) {
        const bool fast = std::isfinite(speed) && speed >= start;
        if (!active_ && fast) {
            active_ = true;
            ++number_;
            peak_ = 0.0f;
        } else if (active_ && !(std::isfinite(speed) && speed >= kEndShare * start)) {
            active_ = false;
        }
        if (active_ && speed > peak_) peak_ = speed;
        return active_;
    }
    uint32_t number() const { return number_; }
    bool active() const { return active_; }
    float peak() const { return peak_; }  // cm/s, the fastest of this swing (or the last)

private:
    bool active_ = false;
    uint32_t number_ = 0;
    float peak_ = 0.0f;
};

// --- One lunge per swing --------------------------------------------------------------------------
enum class Act : uint8_t { None, Begin, Raise };
struct Ask {
    Act act = Act::None;
    Source source = Source::Blade;
    uint32_t number = 0;
    float speed = 0.0f;     // cm/s, the swing's peak so far
    float distance = 0.0f;  // cm
    float seconds = 0.0f;
};

// Each update of each source: `number` the swing's (a new one for each), `active` while it lasts,
// `peak` its fastest so far (cm/s), `now` in seconds. Begin once per swing, at the first update
// fast enough and out of the cooldown; Raise while that lunge may still run, as the swing gets
// faster.
class Trigger {
public:
    Ask Update(Source s, uint32_t number, bool active, float peak, double now, const Config& c) {
        Ask ask;
        ask.source = s;
        ask.number = number;
        ask.speed = peak;
        const int i = static_cast<int>(s);
        if (number != number_[i]) {
            number_[i] = number;
            lunged_[i] = false;
        }
        if (!c.on || !active || !std::isfinite(peak) || !std::isfinite(now)) return ask;
        if (!lunged_[i]) {
            if (peak < MinSpeed(c, s)) return ask;
            if (known_ && now - last_ < c.cooldown) return ask;
            lunged_[i] = true;
            known_ = true;
            last_ = now;
            lastSource_ = s;
            lastNumber_ = number;
            raised_ = peak;
            ask.act = Act::Begin;
        } else {
            // Only the lunge last begun, while it may still run, and only by a clear step.
            if (lastSource_ != s || lastNumber_ != number || !(peak >= raised_ + kRaiseStep)) return ask;
            ask.seconds = SecondsFor(c, s, peak);
            if (now - last_ >= ask.seconds) return ask;
            raised_ = peak;
            ask.act = Act::Raise;
        }
        ask.distance = DistanceFor(c, s, peak);
        ask.seconds = SecondsFor(c, s, peak);
        return ask;
    }
    void Reset() { *this = Trigger{}; }

private:
    uint32_t number_[kSources] = {};
    bool lunged_[kSources] = {};
    bool known_ = false;
    double last_ = 0.0;
    Source lastSource_ = Source::Blade;
    uint32_t lastNumber_ = 0;
    float raised_ = 0.0f;
};

// --- Where to: the engaged enemy, a foe in the gaze cone, or the gaze ------------------------------
struct Foe {
    uint64_t who = 0;
    float at[2] = {};  // the world's X and Y, cm
};
enum class Toward : uint8_t { None, Engaged, Cone, Gaze };
inline const char* TowardName(Toward t) {
    switch (t) {
        case Toward::Engaged: return "his attack target";
        case Toward::Cone: return "the foe in the gaze cone";
        case Toward::Gaze: return "the gaze (no target)";
        case Toward::None: break;
    }
    return "nowhere";
}
struct Aim {
    Toward toward = Toward::None;
    uint64_t who = 0;
    float way[2] = {1.0f, 0.0f};  // unit, X and Y
    float gap = -1.0f;            // cm to him (flat), -1 with no target
};

// `jin` his place; `gaze` the head's heading (radians), when `gazeKnown`; `engaged` his attack
// target (0: none) at `engagedAt`; `foes` the others near. Out of reach or behind is no target.
// A `fist` takes a foe in a wider cone, and with none goes nowhere (bout 292, 2026-12-11: every
// running arm swing was "right punch 53 (610 cm/s) -> 0.69 m along the gaze (no target)").
inline Aim Choose(const float jin[2], bool gazeKnown, float gaze, uint64_t engaged,
                  const float engagedAt[2], const Foe* foes, int n, const Config& c,
                  bool fist = false) {
    Aim aim;
    const float look[2] = {std::cos(gaze), std::sin(gaze)};
    const auto fits = [&](const float at[2], float cone, float* gap, float way[2]) {
        const float d[2] = {at[0] - jin[0], at[1] - jin[1]};
        const float flat = std::sqrt(d[0] * d[0] + d[1] * d[1]);
        if (!std::isfinite(flat) || flat > c.reach) return false;
        if (flat < 1.0f) {
            if (!gazeKnown) return false;
            way[0] = look[0];
            way[1] = look[1];
        } else {
            way[0] = d[0] / flat;
            way[1] = d[1] / flat;
            if (gazeKnown && way[0] * look[0] + way[1] * look[1] < cone) return false;
        }
        *gap = flat;
        return true;
    };
    float gap = 0.0f, way[2] = {};
    if (engaged && engagedAt && fits(engagedAt, kEngagedCos, &gap, way)) {
        aim.toward = Toward::Engaged;
        aim.who = engaged;
        aim.gap = gap;
        aim.way[0] = way[0];
        aim.way[1] = way[1];
        return aim;
    }
    for (int i = 0; i < n && foes; ++i) {
        if (!foes[i].who || !fits(foes[i].at, fist ? kFistConeCos : kConeCos, &gap, way)) continue;
        if (aim.toward == Toward::Cone && gap >= aim.gap) continue;
        aim.toward = Toward::Cone;
        aim.who = foes[i].who;
        aim.gap = gap;
        aim.way[0] = way[0];
        aim.way[1] = way[1];
    }
    if (aim.toward != Toward::None || fist) return aim;
    if (gazeKnown && std::isfinite(gaze)) {
        aim.toward = Toward::Gaze;
        aim.way[0] = look[0];
        aim.way[1] = look[1];
    }
    return aim;
}

// --- The push in the move commit ------------------------------------------------------------------
// Why it does not push (at its start: it is refused; later: it is cut short).
enum class Gate : uint8_t {
    Open,
    NotOnFoot,  // riding or climbing
    Pair,       // a pair of the game's moves him (a block, a parry, a hit reaction)
    Finisher,
    Dash,       // the mod's own dash or Mushin's strike dash
    NotGround,  // not his walk/run or standing on the ground: in the air, a dodge, a roll, a game move
    RoomWall,   // room scale is blocked by a wall that way
};
inline constexpr int kGateCount = 7;
inline const char* GateName(Gate g) {
    switch (g) {
        case Gate::Open: return "open";
        case Gate::NotOnFoot: return "riding or climbing";
        case Gate::Pair: return "a pair moves him";
        case Gate::Finisher: return "a finisher";
        case Gate::Dash: return "a dash";
        case Gate::NotGround: return "not walking or standing on the ground (air, dodge, roll, game move)";
        case Gate::RoomWall: return "a room-scale wall that way";
    }
    return "?";
}

struct GateIn {
    bool onFoot = true;
    bool pair = false;
    bool finisher = false;
    bool dash = false;
    bool ground = true;
    bool roomBlocked = false;     // room scale is blocked by a wall
    float roomWay[2] = {};        // the way to it (unit)
};
inline constexpr float kRoomWallCos = 0.3f;  // the push goes this much toward that wall
inline Gate GateOf(const GateIn& g, const float way[2]) {
    if (!g.onFoot) return Gate::NotOnFoot;
    if (g.pair) return Gate::Pair;
    if (g.finisher) return Gate::Finisher;
    if (g.dash) return Gate::Dash;
    if (!g.ground) return Gate::NotGround;
    if (g.roomBlocked && g.roomWay[0] * way[0] + g.roomWay[1] * way[1] > kRoomWallCos) {
        return Gate::RoomWall;
    }
    return Gate::Open;
}

enum class End : uint8_t { Running, Full, Short, Wall, Gated, Lost };
inline const char* EndName(End e) {
    switch (e) {
        case End::Running: return "running";
        case End::Full: return "the whole push";
        case End::Short: return "stopped short of him";
        case End::Wall: return "stopped short of a wall";
        case End::Gated: return "cut short";
        case End::Lost: return "lost";
    }
    return "?";
}

struct Request {
    Aim aim;
    Source source = Source::Blade;
    uint32_t number = 0;
    float speed = 0.0f;
    float distance = 0.0f;   // cm
    float seconds = 0.0f;
    float stopShort = 90.0f;  // cm
};

class Push {
public:
    bool running() const { return running_; }
    const Request& request() const { return r_; }
    float pushed() const { return pushed_; }
    float elapsed() const { return elapsed_; }
    float gapLeft() const { return gapLeft_; }   // cm to him at the last update (-1: no target)
    float wall() const { return wall_; }
    Gate gate() const { return gate_; }
    End end() const { return end_; }

    void Begin(const Request& r, const float start[2]) {
        *this = Push{};
        r_ = r;
        start_[0] = start[0];
        start_[1] = start[1];
        way_[0] = r.aim.way[0];
        way_[1] = r.aim.way[1];
        running_ = r.distance > 0.0f && r.seconds > 0.0f;
        end_ = running_ ? End::Running : End::Full;
    }
    // The same swing got faster: a longer push (never shorter, never less time).
    void Raise(Source s, uint32_t number, float distance, float seconds, float speed) {
        if (!running_ || s != r_.source || number != r_.number) return;
        if (std::isfinite(distance) && distance > r_.distance) r_.distance = distance;
        if (std::isfinite(seconds) && seconds > r_.seconds) r_.seconds = seconds;
        if (std::isfinite(speed) && speed > r_.speed) r_.speed = speed;
    }
    // A wall `along` cm from the start along the way (the camera update's ray): the nearest kept.
    void SetWall(float along) {
        if (std::isfinite(along) && along < wall_) wall_ = std::fmax(0.0f, along);
    }
    const float* way() const { return way_; }
    const float* start() const { return start_; }

    // One update of Jin's in the move commit: `next` where the game puts him (X, Y, with the mod's
    // other adds), `target` his target's place when `targetKnown`, `dt` since the last update.
    // `add` gets the push's step. Returns how it stands.
    End Step(const float next[2], bool targetKnown, const float target[2], float dt,
             const GateIn& gates, float add[2]) {
        add[0] = add[1] = 0.0f;
        if (!running_) return end_;
        if (!std::isfinite(next[0] + next[1])) return Finish(End::Lost);
        // Toward him as he moves; the way is kept when he is on top of Jin or not known.
        float gap = -1.0f;
        if (r_.aim.who && targetKnown && std::isfinite(target[0] + target[1])) {
            const float d[2] = {target[0] - next[0], target[1] - next[1]};
            gap = std::sqrt(d[0] * d[0] + d[1] * d[1]);
            if (gap > 1.0f) {
                way_[0] = d[0] / gap;
                way_[1] = d[1] / gap;
            }
        }
        gapLeft_ = gap;
        gate_ = GateOf(gates, way_);
        if (gate_ != Gate::Open) return Finish(End::Gated);
        const bool timed = begun_ && std::isfinite(dt) && dt > 0.0f;
        begun_ = true;
        elapsed_ += timed ? std::fmin(dt, kLongestStep) : 0.0f;
        float want = std::fmax(0.0f, Profile(elapsed_, r_.seconds, r_.distance) - pushed_);
        End end = elapsed_ >= r_.seconds ? End::Full : End::Running;
        if (gap >= 0.0f) {
            const float room = gap - r_.stopShort;
            if (want >= room) {
                want = std::fmax(0.0f, room);
                end = End::Short;
            }
        }
        if (wall_ < kNoWall) {
            const float along = (next[0] - start_[0]) * way_[0] + (next[1] - start_[1]) * way_[1];
            const float room = wall_ - kStandOff - along;
            if (want >= room) {
                want = std::fmax(0.0f, room);
                end = End::Wall;
            }
        }
        add[0] = way_[0] * want;
        add[1] = way_[1] * want;
        pushed_ += want;
        if (gap >= 0.0f) gapLeft_ = std::fmax(0.0f, gap - want);
        return end == End::Running ? end : Finish(end);
    }
    // No update came for too long (a load, a cutscene).
    void Lose() {
        if (running_) Finish(End::Lost);
    }

private:
    End Finish(End e) {
        running_ = false;
        end_ = e;
        return e;
    }
    Request r_;
    float start_[2] = {};
    float way_[2] = {1.0f, 0.0f};
    float pushed_ = 0.0f;
    float elapsed_ = 0.0f;
    float gapLeft_ = -1.0f;
    float wall_ = kNoWall;
    Gate gate_ = Gate::Open;
    End end_ = End::Full;
    bool running_ = false;
    bool begun_ = false;
};

// Where to look for a wall at the start: from his hips along the way, the push's length and
// kStandOff more.
inline void WallRay(const float jin[3], const float way[2], float distance, float from[3],
                    float to[3]) {
    from[0] = jin[0];
    from[1] = jin[1];
    from[2] = jin[2] + kRayHeight;
    const float len = std::fmax(0.0f, distance) + kStandOff;
    to[0] = jin[0] + way[0] * len;
    to[1] = jin[1] + way[1] * len;
    to[2] = from[2];
}

}  // namespace tsv::lunge
