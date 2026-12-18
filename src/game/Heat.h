#pragma once

// Heat: one number (0 to 100) for "how much they notice" at a place being fought over
// (docs/MACRO-LOOP.md 3.1, WP3). The owner, 2026-12-18: "if we bring followers so does the enemy,
// the more noise you make the more they notice. This can allow for stealthy play and clearing out
// a fortress by yourself which is still hard but do able."
//
// Its inputs are signals the mod already has, read by the game side (ReinforceGame.cpp):
//   - an onlooker's meter for the samurai passing half / full (SneakNotice.cpp: "noticing (half)",
//     "SPOTTED");
//   - the place's alarm going up to Alarmed (2) / Critical (3) (FortressGame.h AlarmNear);
//   - an open kill: a death near the place while some enemy there is aware of the samurai
//     (Rescue.h's rule: a quiet kill nobody is aware of adds nothing);
//   - the war horn (or the challenge's call: both force the game's spotting);
//   - the gait inside the place (Sneak.h GaitOf: a run, a sprint);
//   - the party (followers, WP6: 0 until then): per second while the place is alarmed, and once
//     at the first alarm; followers on Hide add nothing.
// It cools while no meter is filling and the alarm is Normal or lower.
// Gear perks scale the inputs down (WP2 rolls them): Muffled all of them, Rally the party's.
//
// Pure: no game or Windows code, no allocation (heat_selftest).

#include <cmath>
#include <cstdint>

namespace tsv::heat {

inline constexpr float kMost = 100.0f;

// What each input adds ([guess] numbers, docs/MACRO-LOOP.md 3.1; reinforce.txt `heat <name> <v>`).
struct Weights {
    float half = 3.0f;               // a meter passes half
    float spotted = 12.0f;           // a meter fills (SPOTTED)
    float alarmed = 15.0f;           // the alarm reaches Alarmed (2)
    float critical = 30.0f;          // the alarm reaches Critical (3)
    float openKill = 4.0f;           // a kill others can see
    float horn = 40.0f;              // the war horn (or the challenge's call)
    float runPerS = 0.5f;            // running inside the place
    float sprintPerS = 1.0f;         // sprinting inside the place
    float strawPerS = 1.0f;          // per straw-man while the place is alarmed
    float legendPerS = 2.0f;         // per Legend while the place is alarmed
    float perFollowerAtAlarm = 5.0f; // per follower, once, as the alarm reaches Alarmed
    float coolPerS = 2.0f;           // cooling (no meter filling, the alarm Normal or lower)
};

// The gait inside the place (the game side maps Sneak.h's Gait to this).
enum class Gait : uint8_t { Quiet, Run, Sprint };

struct Party {
    int straw = 0;    // straw-men fighting (not on Hide)
    int legends = 0;  // Legends fighting (not on Hide)
};

// Gear perks (WP2 rolls them; 0 to 0.9 each): Muffled scales every input down, Rally the party's.
struct Perks {
    float muffled = 0.0f;
    float rally = 0.0f;
};

// One step's inputs (the game side samples four times a second).
struct Inputs {
    float dtS = 0.0f;
    int halves = 0;          // meters passing half since the last step
    int spotted = 0;         // meters filling since the last step
    int alarmFrom = -1;      // the alarm's change this step (-1 none, or not read)
    int alarmTo = -1;
    int alarm = -1;          // the alarm now (-1 not read: counts as Normal or lower)
    int openKills = 0;
    int horns = 0;
    Gait gait = Gait::Quiet;
    bool inside = false;     // the samurai is inside the place (the gait counts only there)
    Party party;
    bool filling = false;    // some meter for the samurai is filling now
};

// Why heat moved this step (bits), for the log line.
enum Why : uint32_t {
    kHalf = 1u << 0,
    kSpotted = 1u << 1,
    kAlarmed = 1u << 2,
    kCritical = 1u << 3,
    kOpenKill = 1u << 4,
    kHorn = 1u << 5,
    kGait = 1u << 6,
    kParty = 1u << 7,
    kPartyAtAlarm = 1u << 8,
    kCooling = 1u << 9,
};
// The event inputs (one log line each when they move heat); the rest are continuous.
inline constexpr uint32_t kEvents = kHalf | kSpotted | kAlarmed | kCritical | kOpenKill | kHorn | kPartyAtAlarm;

struct Result {
    float before = 0.0f;
    float after = 0.0f;
    float added = 0.0f;   // the inputs' share (after the perks), before cooling and the clamp
    float cooled = 0.0f;  // taken by cooling
    uint32_t why = 0;
    bool Event() const { return (why & kEvents) != 0; }
};

inline float Clamp(float v, float lo, float hi) {
    if (!std::isfinite(v)) return lo;
    return v < lo ? lo : (v > hi ? hi : v);
}

inline float PerkScale(float perk) { return 1.0f - Clamp(perk, 0.0f, 0.9f); }

// A straw-man weighs 1, a Legend 2 (docs/MACRO-LOOP.md 3.2 "party weight").
inline int PartyWeight(const Party& p) {
    return (p.straw > 0 ? p.straw : 0) + 2 * (p.legends > 0 ? p.legends : 0);
}

// One step. `heat` the value before (0 to 100).
inline Result Step(float heat, const Inputs& in, const Weights& w, const Perks& perks = Perks()) {
    Result r;
    r.before = Clamp(heat, 0.0f, kMost);
    const float dt = Clamp(in.dtS, 0.0f, 5.0f);
    const float muffled = PerkScale(perks.muffled);
    const float rally = PerkScale(perks.rally);
    float add = 0.0f;
    if (in.halves > 0) {
        add += w.half * static_cast<float>(in.halves);
        r.why |= kHalf;
    }
    if (in.spotted > 0) {
        add += w.spotted * static_cast<float>(in.spotted);
        r.why |= kSpotted;
    }
    const bool rose = in.alarmTo >= 0 && in.alarmTo > in.alarmFrom;
    if (rose && in.alarmTo >= 2 && in.alarmFrom < 2) {
        add += w.alarmed;
        r.why |= kAlarmed;
        const int followers = (in.party.straw > 0 ? in.party.straw : 0) + (in.party.legends > 0 ? in.party.legends : 0);
        if (followers > 0) {
            add += w.perFollowerAtAlarm * static_cast<float>(followers) * rally;
            r.why |= kPartyAtAlarm;
        }
    }
    if (rose && in.alarmTo >= 3 && in.alarmFrom < 3) {
        add += w.critical;
        r.why |= kCritical;
    }
    if (in.openKills > 0) {
        add += w.openKill * static_cast<float>(in.openKills);
        r.why |= kOpenKill;
    }
    if (in.horns > 0) {
        add += w.horn * static_cast<float>(in.horns);
        r.why |= kHorn;
    }
    if (in.inside && in.gait != Gait::Quiet && dt > 0.0f) {
        add += (in.gait == Gait::Sprint ? w.sprintPerS : w.runPerS) * dt;
        r.why |= kGait;
    }
    if (in.alarm >= 2 && dt > 0.0f && (in.party.straw > 0 || in.party.legends > 0)) {
        add += (w.strawPerS * static_cast<float>(in.party.straw > 0 ? in.party.straw : 0) +
                w.legendPerS * static_cast<float>(in.party.legends > 0 ? in.party.legends : 0)) *
               dt * rally;
        r.why |= kParty;
    }
    add *= muffled;
    r.added = add;
    float v = r.before + add;
    if (!in.filling && in.alarm <= 1 && dt > 0.0f && w.coolPerS > 0.0f) {
        const float cool = w.coolPerS * dt;
        r.cooled = cool < v ? cool : v;
        v -= r.cooled;
        if (r.cooled > 0.0f) r.why |= kCooling;
    }
    r.after = Clamp(v, 0.0f, kMost);
    return r;
}

// The log's words for the reasons, into `out` (", "-joined); returns `out`.
inline const char* WhyText(uint32_t why, char* out, int size) {
    if (!out || size <= 0) return "";
    out[0] = 0;
    int used = 0;
    const auto put = [&](const char* s) {
        for (int i = 0; s[i] && used < size - 1; ++i) out[used++] = s[i];
        out[used] = 0;
    };
    const struct {
        uint32_t bit;
        const char* text;
    } kWords[] = {
        {kSpotted, "SPOTTED"},      {kHalf, "a meter past half"},     {kAlarmed, "the alarm up"},
        {kCritical, "CRITICAL"},    {kOpenKill, "an open kill"},      {kHorn, "the horn"},
        {kPartyAtAlarm, "the party at the alarm"}, {kParty, "the party"}, {kGait, "the gait"},
        {kCooling, "cooling"},
    };
    bool first = true;
    for (const auto& k : kWords) {
        if (!(why & k.bit)) continue;
        if (!first) put(", ");
        put(k.text);
        first = false;
    }
    return out;
}

// Weights by name (reinforce.txt `heat <name> <value>`): false for an unknown name.
inline bool SetWeight(Weights* w, const char* name, float v) {
    if (!w || !name || !std::isfinite(v) || v < 0.0f || v > 100.0f) return false;
    const struct {
        const char* name;
        float Weights::*field;
    } kNames[] = {
        {"half", &Weights::half},
        {"spotted", &Weights::spotted},
        {"alarmed", &Weights::alarmed},
        {"critical", &Weights::critical},
        {"open_kill", &Weights::openKill},
        {"horn", &Weights::horn},
        {"run", &Weights::runPerS},
        {"sprint", &Weights::sprintPerS},
        {"straw", &Weights::strawPerS},
        {"legend", &Weights::legendPerS},
        {"follower_at_alarm", &Weights::perFollowerAtAlarm},
        {"cool", &Weights::coolPerS},
    };
    for (const auto& k : kNames) {
        const char* a = k.name;
        const char* b = name;
        while (*a && *a == *b) ++a, ++b;
        if (!*a && !*b) {
            w->*k.field = v;
            return true;
        }
    }
    return false;
}

}  // namespace tsv::heat
