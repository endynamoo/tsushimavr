#pragma once

// Hand-to-hand: a perfect arm parry, then Jin's launching kick (parry_kick.txt). No game or
// Windows code here, so it can be tested on its own (parry_kick_selftest).
//
// The owner, 2026-12-07: "If you get a perfect parry with hand-to-hand [the forearm arm-guard
// parry], when you swing your arms, Jin should do that kick that he does to launch enemies, and
// the enemies should get launched with that kick." Research and plan:
// build/housekeeping/captures/H2H-PARRY-KICK-RESEARCH-2026-12-07.md (P0 probes, P1 mod kick).
//
// The rule (Machine), each image:
//   1. ARMED by a perfect arm parry (blockhit::LastArmPerfect, either path: the mod meets it, or
//      LB with the katana in a hand). The parried attacker is the only one it may kick.
//   2. Within `window` ms (not before `after` ms: the parry's own follow-through is no kick), the
//      fastest forearm against Jin's root at `swing` cm/s or more is the kick's swing. Either
//      arm counts; its flat way must point at him within `cone` degrees (a swing mostly up or
//      down counts by Jin's facing alone).
//   3. He must be alive, a person and no ally, within `reach` cm on the ground and within `cone`
//      of Jin's facing. If not, the swing does nothing and the window stays open.
//   4. Once per parry. Not while `busy` (Mushin, a standoff, a game move, the game's slow motion
//      after a blade parry, Jin down or finishing).
//
// What the kick does, by his rank (EffectFor; eliteboss::RankOf):
//   normal  the hand weapon's hardest strike x `damage`, through his guard; his Stun reaction;
//           launched `launch` cm over `launch_time` s;
//   elite   the same hit and the game's guard break (his Break reaction); half the launch;
//   boss    the same hit and a stagger only (duels and arenas are scripted): no launch.
// The hit is the bare hands' hardest knuckle strike (HandWeapon.h StrikeAmount at `hard`), so a
// claw or a gauntlet would kick through the same path.
//
// parry_kick.txt (OFF without it). Words on any line, a number after some:
//   off                as if the file were not there
//   probe              P0: logs only. A perfect arm parry, the swing and what the kick WOULD do;
//                      no hit, no reaction, no launch
//   ask                with probe, also asks the game's kick by key at him (probe K2: does the
//                      game start it, does it draw the katana), and logs what happened
//   key <hex>          the key `ask` asks (C558A7367555F00A, the Typhoon Kick)
//   window <ms>        how long after the parry a swing kicks (200 to 5000; 1200)
//   after <ms>         not sooner than this after it (0 to 1000; 120)
//   swing <cm/s>       the slowest arm swing that kicks (200 to 3000; 700, a firm punch)
//   cone <deg>         how far off him the swing and Jin's facing may be (10 to 180; 60)
//   reach <m>          how far he may be on the ground (0.5 to 6; 2.5)
//   damage <x>         of the hardest punch (0 to 10; 2)
//   launch <m> [<s>]   how far a normal enemy is launched (0 to 30; 4) and in how long (0.1 to
//                      3; 0.5)

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "game/EliteBoss.h"
#include "game/HandWeapon.h"

namespace tsv::parrykick {

inline constexpr uint64_t kTyphoonKick = 0xC558A7367555F00Aull;  // the Wind stance's heavy special

enum class Mode : uint8_t { Off, Probe, Kick };

inline const char* ModeName(Mode m) {
    return m == Mode::Kick ? "ON (the mod's kick)" : m == Mode::Probe ? "PROBE (logs only)" : "off";
}

struct Settings {
    Mode mode = Mode::Off;
    bool ask = false;
    uint64_t key = kTyphoonKick;
    uint32_t windowMs = 1200;
    uint32_t afterMs = 120;
    float swing = 700.0f;
    float cone = 60.0f;
    float reach = 250.0f;   // cm
    float damage = 2.0f;
    float launch = 400.0f;  // cm
    float launchTime = 0.5f;

    bool operator==(const Settings& o) const {
        return mode == o.mode && ask == o.ask && key == o.key && windowMs == o.windowMs &&
               afterMs == o.afterMs && swing == o.swing && cone == o.cone && reach == o.reach &&
               damage == o.damage && launch == o.launch && launchTime == o.launchTime;
    }
    bool operator!=(const Settings& o) const { return !(*this == o); }
};

// `exists`: the file is in the game folder; `text`, what is in it.
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    s.mode = exists ? Mode::Kick : Mode::Off;
    std::string words[64];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < 64; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',') {
            if (!word.empty()) {
                words[count++] = word;
                word.clear();
            }
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    const auto number = [&](int at, float low, float high, float* out) {
        if (at >= count) {
            return;
        }
        char* end = nullptr;
        const float v = std::strtof(words[at].c_str(), &end);
        if (end && *end == '\0' && std::isfinite(v) && v >= low && v <= high) {
            *out = v;
        }
    };
    bool off = false, probe = false;
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        float v = NAN;
        if (w == "off") {
            off = true;
        } else if (w == "probe") {
            probe = true;
        } else if (w == "ask") {
            s.ask = true;
        } else if (w == "key" && i + 1 < count) {
            char* end = nullptr;
            const unsigned long long k = std::strtoull(words[i + 1].c_str(), &end, 16);
            if (end && *end == '\0' && k != 0) {
                s.key = k;
            }
        } else if (w == "window") {
            number(i + 1, 200.0f, 5000.0f, &v);
            if (std::isfinite(v)) s.windowMs = static_cast<uint32_t>(v);
        } else if (w == "after") {
            number(i + 1, 0.0f, 1000.0f, &v);
            if (std::isfinite(v)) s.afterMs = static_cast<uint32_t>(v);
        } else if (w == "swing") {
            number(i + 1, 200.0f, 3000.0f, &s.swing);
        } else if (w == "cone") {
            number(i + 1, 10.0f, 180.0f, &s.cone);
        } else if (w == "reach") {
            number(i + 1, 0.5f, 6.0f, &v);
            if (std::isfinite(v)) s.reach = v * 100.0f;
        } else if (w == "damage") {
            number(i + 1, 0.0f, 10.0f, &s.damage);
        } else if (w == "launch") {
            number(i + 1, 0.0f, 30.0f, &v);
            if (std::isfinite(v)) s.launch = v * 100.0f;
            number(i + 2, 0.1f, 3.0f, &s.launchTime);
        }
    }
    if (s.afterMs >= s.windowMs) {
        s.afterMs = 0;
    }
    if (exists && probe) {
        s.mode = Mode::Probe;
    }
    if (off) {
        s.mode = Mode::Off;
    }
    if (s.mode != Mode::Probe) {
        s.ask = false;  // the game's kick is asked only by the probe (P3 is not built)
    }
    return s;
}

// --- What the kick does, by his rank -----------------------------------------------------------
inline constexpr int kReactionNone = -1;
inline constexpr int kReactionBreak = 1;  // the game's outcome codes (CombatArbiter.h OutcomeName)
inline constexpr int kReactionStun = 3;

struct Effect {
    int reaction = kReactionNone;  // his own reaction played (EnemyReactionGame.h OnKicked)
    bool guardBreak = false;       // the hit carries charge::kGuardBreak
    bool stagger = false;          // a no-damage blocked-tag hit (as a punch's stagger)
    float launchShare = 0.0f;      // of `launch`
};

inline Effect EffectFor(eliteboss::Rank rank) {
    Effect e;
    switch (rank) {
        case eliteboss::Rank::Normal:
            e.reaction = kReactionStun;
            e.launchShare = 1.0f;
            break;
        case eliteboss::Rank::Elite:
            e.reaction = kReactionBreak;
            e.guardBreak = true;
            e.launchShare = 0.5f;
            break;
        case eliteboss::Rank::Boss:
            e.stagger = true;
            break;
    }
    return e;
}

inline const char* ReactionName(int code) {
    return code == kReactionStun ? "his Stun reaction" : code == kReactionBreak ? "his guard break" : "no reaction";
}

// The kick's hit, from the katana's plain hit there: the hand weapon's hardest strike of its
// first live strike surface (the bare hands' knuckles) to the body, times `damage`.
inline float KickAmount(const weapon::HandWeaponDef& hands, float plain, const Settings& s) {
    if (hands.strikeCount < 1) {
        return 0.0f;
    }
    const float a = weapon::StrikeAmount(hands.strikes[0], hands.speed, plain, hands.speed.hard, false, NAN) *
                    s.damage;
    return std::isfinite(a) && a > 0.0f ? a : 0.0f;
}

// --- The machine -------------------------------------------------------------------------------
struct Parry {
    uint32_t number = 0;  // new for each perfect arm parry (from 1)
    uint64_t owner = 0;   // the attacker
    int arm = -1;         // 0 the left forearm, 1 the right
    uint64_t atMs = 0;
    bool byMod = true;    // the mod met it; false: LB for the game's guard (the katana in a hand)
};

// The fastest forearm now, against Jin's root.
struct Swing {
    bool known = false;
    int arm = -1;
    float speed = 0.0f;  // cm/s
    float way[3] = {};   // its motion (cm/s), the world's Z up
};

// The parried attacker now.
struct Target {
    bool strikable = false;  // alive, a person on foot, no ally
    float toHim[2] = {};     // from Jin to him on the ground (cm)
};

enum class Why : uint8_t {
    Idle,       // nothing armed
    Waiting,    // armed, no swing fast enough yet
    TooSoon,    // within `after` of the parry
    Busy,       // Mushin, a standoff, a game move, slow motion, ...
    Gone,       // he is dead, down, gone or an ally
    TooFar,     // beyond `reach`
    NotInFront, // not within `cone` of Jin's facing
    WrongWay,   // the swing does not go toward him
    Kick,       // KICK (once per parry)
    Expired,    // the window ran out
};

inline const char* WhyName(Why w) {
    switch (w) {
        case Why::Idle: return "nothing armed";
        case Why::Waiting: return "waiting for a swing";
        case Why::TooSoon: return "too soon after the parry";
        case Why::Busy: return "busy (Mushin, a standoff, a game move, slow motion)";
        case Why::Gone: return "he is dead, down, gone or an ally";
        case Why::TooFar: return "he is beyond reach";
        case Why::NotInFront: return "he is not in front of Jin";
        case Why::WrongWay: return "the swing does not go toward him";
        case Why::Kick: return "KICK";
        case Why::Expired: return "the window ran out";
    }
    return "?";
}

inline float FlatLength(const float v[2]) { return std::sqrt(v[0] * v[0] + v[1] * v[1]); }

// Degrees between two flat ways, or NAN if either is too short to tell.
inline float FlatAngle(const float a[2], const float b[2]) {
    const float la = FlatLength(a), lb = FlatLength(b);
    if (!(la > 1.0e-3f) || !(lb > 1.0e-3f) || !std::isfinite(la + lb)) {
        return NAN;
    }
    float c = (a[0] * b[0] + a[1] * b[1]) / (la * lb);
    c = c > 1.0f ? 1.0f : (c < -1.0f ? -1.0f : c);
    return std::acos(c) * 57.29578f;
}

// A swing whose flat part is less than this share of it goes mostly up or down: Jin's facing
// alone decides.
inline constexpr float kFlatShare = 0.3f;

class Machine {
public:
    // A perfect arm parry. True if it armed (a new number, within the window, an attacker).
    bool Arm(const Parry& p, uint64_t nowMs, const Settings& s) {
        if (p.number == 0 || p.number == seen_ || p.owner == 0) {
            return false;
        }
        seen_ = p.number;
        if (nowMs < p.atMs || nowMs - p.atMs > s.windowMs) {
            return false;  // an old one (a load, the switch just turned on)
        }
        parry_ = p;
        armed_ = true;
        return true;
    }

    // One image. `forward`: Jin's facing on the ground.
    Why Step(uint64_t nowMs, const Swing& swing, const Target& t, const float forward[2], bool busy,
             const Settings& s) {
        if (!armed_) {
            return Why::Idle;
        }
        const uint64_t age = nowMs >= parry_.atMs ? nowMs - parry_.atMs : 0;
        if (age > s.windowMs) {
            armed_ = false;
            return Why::Expired;
        }
        if (busy) {
            return Why::Busy;
        }
        if (age < s.afterMs) {
            return Why::TooSoon;
        }
        if (!swing.known || !std::isfinite(swing.speed) || swing.speed < s.swing) {
            return Why::Waiting;
        }
        if (!t.strikable) {
            return Why::Gone;
        }
        const float apart = FlatLength(t.toHim);
        if (!(apart <= s.reach)) {
            return Why::TooFar;
        }
        const float facing = FlatAngle(forward, t.toHim);
        if (apart > 1.0f && !(facing <= s.cone)) {
            return Why::NotInFront;  // a facing not known is not in front
        }
        const float flat[2] = {swing.way[0], swing.way[1]};
        if (apart > 1.0f && FlatLength(flat) >= kFlatShare * swing.speed &&
            !(FlatAngle(flat, t.toHim) <= s.cone)) {
            return Why::WrongWay;
        }
        armed_ = false;  // once per parry
        return Why::Kick;
    }

    void Clear() { armed_ = false; }
    bool armed() const { return armed_; }
    const Parry& parry() const { return parry_; }

private:
    Parry parry_;
    uint32_t seen_ = 0;
    bool armed_ = false;
};

}  // namespace tsv::parrykick
