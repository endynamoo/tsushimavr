#pragma once

// Raids and retaking (Big Crunch 0.2c, raids.txt; the player's page docs/RAIDS.md, the design in
// docs/BIG-CRUNCH-0.2.md "Raids must not become a chore"): the pure part, no game or Windows
// code, checked on its own (raids_selftest). The game side is RaidsGame.cpp.
//
// A freed place (territory::Book, Freed) is raided now and then: rarely, at most one at a time,
// never while Jin is in a fight, and only a place within reach that Jin is not standing in.
// The raid is telegraphed: a warning period (a smoke column at the place, a message in the
// headset) before the attackers arrive. Then it is Jin's choice:
//   - he goes there: the attackers come (the fortress loop's counter-attack, FortressGame.cpp),
//     and beating every wave holds it (Freed, "raid beaten": the war table's reward hook);
//   - he does not: after `answer` the place is lost (Lost, "raid lost"), retaken off-screen with
//     no spawns far away, and the game side puts the camp back under Mongol control on the map.
// The book's moves: Freed -> Raided (warned) -> Freed (held, or fizzled) | Lost.
// A raid in progress is not saved: a book loaded with a place Raided goes back to Freed.
//
// Clocks are play time (ms of gameplay, not menus or loads), from the game side.
//
// raids.txt, words in any order (# starts a comment), case-blind:
//   off              as if there were no file
//   probe            log only: nothing is moved, spawned, signalled or retaken
//   every <min>      the mean time between raids (25; 3..240), each 0.6x..1.4x of it
//   start <min>      no raid in the first minutes of play after a load (8; 0..120)
//   first <min>      no raid on a place freed less than this ago (10; 0..240)
//   warn <s>         the warning before the attackers arrive (90; 10..600)
//   answer <s>       after the warning, how long the place waits for Jin before it falls
//                    (300; 30..1800)
//   near <m>         Jin this near the place: he is there, and the fight comes to him (150; 30..500)
//   away <m>         never a place nearer Jin than this (250; 50..2000)
//   reach <m>        never a place farther from Jin than this (1500; 200..8000)
//   waves <n>        attacker waves (2; 1..5)
//   size <n>         attackers in a wave (4; 1..8)
//   gap <s>          between waves (30; 5..600)
//   no_retake        a lost camp stays free on the map (the book still says lost)
//   allow_original_save  the retake may write the game's own save (else the mod's save only)
//   no_smoke         no smoke column
//   smoke_ammo <n>   the quick-fire ammo made for the column (19, the smoke bomb; 0..30)
//   smoke_range <m>  the column is made only while Jin is within this (800; 100..3000)
//   smoke_near <m>   and no nearer than this (120; 0..500): a far signal, never a bomb popping
//                    beside the onryō (2026-12-15); made again every 20 s, its bombs silent
//   no_alert         no message in the headset (the mod's ink banner; 12-18 the owner: raids are
//                    warned on it, so `no_alert` is no longer shipped)
//   random_pick      the raided place picked at random among the candidates, as before 12-18
//   threat <m>       the threat's reach: Mongol-held places this near a freed one feed raids on it
//                    (1500; 300..5000)
//   test             for trying it: start 0, first 0, every 3, warn 30, answer 90
//
// The pick (docs/MACRO-LOOP.md 2.2): by threat, not at random. A freed place's threat is the number
// of Mongol-held places (occupied, being cleared, retaken) within `threat` m, times its worth (1 +
// its restore stage: a thriving village is a richer target), plus the heat the onryō left there in
// the last 30 min. The highest threat is raided (ties at random); a place with none (its
// surroundings cleared) is left alone.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "game/Territory.h"

namespace tsv::raids {

// --- raids.txt -------------------------------------------------------------------------------

struct Settings {
    bool on = false;
    bool probe = false;
    uint32_t everyMs = 25u * 60000u;
    uint32_t startMs = 8u * 60000u;
    uint32_t firstMs = 10u * 60000u;
    uint32_t warnMs = 90000;
    uint32_t answerMs = 300000;
    float nearM = 150.0f;
    float awayM = 250.0f;
    float reachM = 1500.0f;
    int waves = 2;
    int size = 4;
    uint32_t gapMs = 30000;
    bool retake = true;
    bool allowOriginalSave = false;
    bool smoke = true;
    int smokeAmmo = 19;
    float smokeRangeM = 800.0f;
    float smokeNearM = 120.0f;
    bool alert = true;
    bool test = false;
    bool randomPick = false;
    float threatM = 1500.0f;

    bool Real() const { return on && !probe; }
};

inline float Clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

inline Settings Parse(const std::string& text, bool present, int* bad = nullptr) {
    Settings s;
    s.on = present;
    int unknown = 0;
    enum class Want { None, Every, Start, First, Warn, Answer, Near, Away, Reach, Waves, Size, Gap, Ammo, Range, SmokeNear, Threat } want =
        Want::None;
    size_t at = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    bool test = false;
    // Numbers the file gave (they win over `test`).
    bool gotEvery = false, gotStart = false, gotFirst = false, gotWarn = false, gotAnswer = false;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        for (char& c : line) {
            if (c == ',' || c == ';' || c == '\t' || c == '\r' || c == '=') c = ' ';
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        size_t w = 0;
        while (w < line.size()) {
            while (w < line.size() && line[w] == ' ') ++w;
            size_t e = w;
            while (e < line.size() && line[e] != ' ') ++e;
            if (e == w) break;
            const std::string word = line.substr(w, e - w);
            w = e;
            char* stop = nullptr;
            const double number = std::strtod(word.c_str(), &stop);
            const bool isNumber = stop && *stop == '\0' && !word.empty() &&
                                  ((word[0] >= '0' && word[0] <= '9') || word[0] == '.');
            if (isNumber && want != Want::None) {
                const float v = static_cast<float>(number);
                const auto ms = [](float sec) { return static_cast<uint32_t>(sec * 1000.0f + 0.5f); };
                switch (want) {
                    case Want::Every: s.everyMs = ms(Clampf(v, 3.0f, 240.0f) * 60.0f); gotEvery = true; break;
                    case Want::Start: s.startMs = ms(Clampf(v, 0.0f, 120.0f) * 60.0f); gotStart = true; break;
                    case Want::First: s.firstMs = ms(Clampf(v, 0.0f, 240.0f) * 60.0f); gotFirst = true; break;
                    case Want::Warn: s.warnMs = ms(Clampf(v, 10.0f, 600.0f)); gotWarn = true; break;
                    case Want::Answer: s.answerMs = ms(Clampf(v, 30.0f, 1800.0f)); gotAnswer = true; break;
                    case Want::Near: s.nearM = Clampf(v, 30.0f, 500.0f); break;
                    case Want::Away: s.awayM = Clampf(v, 50.0f, 2000.0f); break;
                    case Want::Reach: s.reachM = Clampf(v, 200.0f, 8000.0f); break;
                    case Want::Waves: s.waves = static_cast<int>(Clampf(v, 1.0f, 5.0f)); break;
                    case Want::Size: s.size = static_cast<int>(Clampf(v, 1.0f, 8.0f)); break;
                    case Want::Gap: s.gapMs = ms(Clampf(v, 5.0f, 600.0f)); break;
                    case Want::Ammo: s.smokeAmmo = static_cast<int>(Clampf(v, 0.0f, 30.0f)); break;
                    case Want::Range: s.smokeRangeM = Clampf(v, 100.0f, 3000.0f); break;
                    case Want::SmokeNear: s.smokeNearM = Clampf(v, 0.0f, 500.0f); break;
                    case Want::Threat: s.threatM = Clampf(v, 300.0f, 5000.0f); break;
                    default: break;
                }
                want = Want::None;
                continue;
            }
            want = Want::None;
            if (word == "off") s.on = false;
            else if (word == "on") {}
            else if (word == "probe") s.probe = true;
            else if (word == "every") want = Want::Every;
            else if (word == "start") want = Want::Start;
            else if (word == "first") want = Want::First;
            else if (word == "warn") want = Want::Warn;
            else if (word == "answer") want = Want::Answer;
            else if (word == "near") want = Want::Near;
            else if (word == "away") want = Want::Away;
            else if (word == "reach") want = Want::Reach;
            else if (word == "waves") want = Want::Waves;
            else if (word == "size") want = Want::Size;
            else if (word == "gap") want = Want::Gap;
            else if (word == "no_retake") s.retake = false;
            else if (word == "allow_original_save") s.allowOriginalSave = true;
            else if (word == "no_smoke") s.smoke = false;
            else if (word == "smoke_ammo") want = Want::Ammo;
            else if (word == "smoke_range") want = Want::Range;
            else if (word == "smoke_near") want = Want::SmokeNear;
            else if (word == "no_alert") s.alert = false;
            else if (word == "test") test = true;
            else if (word == "random_pick") s.randomPick = true;
            else if (word == "threat") want = Want::Threat;
            else ++unknown;
        }
    }
    if (test) {
        s.test = true;
        if (!gotStart) s.startMs = 0;
        if (!gotFirst) s.firstMs = 0;
        if (!gotEvery) s.everyMs = 3u * 60000u;
        if (!gotWarn) s.warnMs = 30000;
        if (!gotAnswer) s.answerMs = 90000;
    }
    if (s.awayM >= s.reachM) s.awayM = s.reachM * 0.5f;
    if (bad) *bad = unknown;
    return s;
}

// The smoke column's band: a far signal, between `smoke_near` and `smoke_range` m from Jin.
inline bool SignalBand(const Settings& s, float distM) {
    return distM >= s.smokeNearM && distM <= s.smokeRangeM;
}

inline std::string Describe(const Settings& s) {
    char b[760];
    char pick[96] = "picked at random (random_pick)";
    if (!s.randomPick) std::snprintf(pick, sizeof(pick), "picked by threat (Mongol places within %.0f m)", s.threatM);
    std::snprintf(b, sizeof(b),
                  "%s%s%s: a raid every ~%.0f min of play (none in the first %.0f min, none on a place "
                  "freed under %.0f min ago), on a freed place %.0f..%.0f m from Jin, %s; %.0f s warning, "
                  "then %.0f s for Jin to come within %.0f m; %d wave(s) of %d, %.0f s apart; lost camps "
                  "%s; smoke %s (%.0f..%.0f m); the ink banner warning %s",
                  s.on ? "on" : "off", s.probe ? ", probe (log only)" : "", s.test ? ", TEST timings" : "",
                  s.everyMs / 60000.0, s.startMs / 60000.0, s.firstMs / 60000.0, s.awayM, s.reachM, pick,
                  s.warnMs / 1000.0, s.answerMs / 1000.0, s.nearM, s.waves, s.size, s.gapMs / 1000.0,
                  !s.retake ? "stay free on the map" : (s.allowOriginalSave ? "retaken (any save)" : "retaken (mod save only)"),
                  s.smoke ? "on" : "off", s.smokeNearM, s.smokeRangeM, s.alert ? "on" : "off");
    return b;
}

// --- Geometry ---------------------------------------------------------------------------------

// Flat metres between two game places (cm), as the fortress loop measures.
inline float FlatM(const float a[3], const float b[3]) {
    const float dx = a[0] - b[0], dy = a[1] - b[1];
    return std::sqrt(dx * dx + dy * dy) / 100.0f;
}

// The compass word from Jin to a place (the game's +x east, +y north; a guess until seen).
inline const char* Bearing(const float from[3], const float to[3]) {
    static const char* const kNames[8] = {"east", "north-east", "north", "north-west",
                                          "west", "south-west", "south", "south-east"};
    const float a = std::atan2(to[1] - from[1], to[0] - from[0]);  // -pi..pi, 0 east
    int i = static_cast<int>(std::floor(a / (3.14159265f / 4.0f) + 0.5f));
    i = ((i % 8) + 8) % 8;
    return kNames[i];
}

// --- The threat (MACRO-LOOP.md 2.2) -----------------------------------------------------------

inline constexpr uint64_t kHeatKeepMs = 30u * 60000u;  // the heat left at a place counts this long

struct Threat {
    int held = 0;      // Mongol-held places within reach
    int worth = 1;     // 1 + its restore stage
    float heat = 0.0f; // the heat left there, fading over kHeatKeepMs
    float total = 0.0f;
};

inline bool MongolHeld(territory::State s) {
    return s == territory::State::Occupied || s == territory::State::Clearing || s == territory::State::Lost;
}

// `tickMs`: the mod's clock the book's lastVisitMs is on (0: no heat counted).
inline Threat ThreatOf(const territory::Place& p, const std::vector<territory::Place>& all, float rangeM,
                       uint64_t tickMs) {
    Threat t;
    const float at[3] = {p.x, p.y, p.z};
    for (const territory::Place& q : all) {
        if (q.id == p.id || !MongolHeld(q.state)) continue;
        const float qa[3] = {q.x, q.y, q.z};
        if (FlatM(at, qa) <= rangeM) ++t.held;
    }
    t.worth = 1 + (p.restore < 0 ? 0 : (p.restore > 3 ? 3 : p.restore));
    if (tickMs && p.lastVisitMs && p.heatMilli > 0 && tickMs >= p.lastVisitMs && tickMs - p.lastVisitMs < kHeatKeepMs) {
        const float fade = 1.0f - static_cast<float>(tickMs - p.lastVisitMs) / static_cast<float>(kHeatKeepMs);
        t.heat = static_cast<float>(p.heatMilli) / 1000.0f * fade;
    }
    t.total = static_cast<float>(t.held * t.worth) + t.heat;
    return t;
}

// "threat 6 (3 Mongol place(s) within 1.5 km, worth 2, heat 0)": the log's words.
inline std::string ThreatText(const Threat& t, float rangeM) {
    char b[160];
    std::snprintf(b, sizeof(b), "threat %.0f (%d Mongol place(s) within %.1f km, worth %d, heat %.0f)", t.total, t.held,
                  rangeM / 1000.0f, t.worth, t.heat);
    return b;
}

// The candidate to raid: the highest threat above 0 (ties: `random` picks among them), -1 none.
inline int PickByThreat(const std::vector<float>& threats, uint32_t random) {
    float best = 0.0f;
    for (float t : threats) best = t > best ? t : best;
    if (!(best > 0.0f)) return -1;
    std::vector<int> top;
    for (size_t i = 0; i < threats.size(); ++i) {
        if (threats[i] >= best - 1.0e-3f) top.push_back(static_cast<int>(i));
    }
    return top[random % top.size()];
}

// The ink banner's warning (player-facing): "Raid on Farmstead, 926 m north-east: defend it within 6 min".
inline std::string WarnText(const std::string& shortName, float distM, const char* bearing, uint32_t minutes) {
    char d[32];
    if (distM >= 1000.0f) {
        std::snprintf(d, sizeof(d), "%.1f km", distM / 1000.0f);
    } else {
        std::snprintf(d, sizeof(d), "%.0f m", distM < 0.0f ? 0.0f : distM);
    }
    return "Raid on " + shortName + ", " + d + " " + (bearing ? bearing : "away") + ": defend it within " +
           std::to_string(minutes ? minutes : 1) + " min";
}

// --- The director -----------------------------------------------------------------------------

enum class Phase { Idle, Warning, Waiting, Fight };

inline const char* PhaseName(Phase p) {
    switch (p) {
        case Phase::Idle: return "idle";
        case Phase::Warning: return "warning";
        case Phase::Waiting: return "waiting for Jin";
        case Phase::Fight: return "fight";
    }
    return "?";
}

enum class Act {
    Warned,   // a raid picked: the place is Raided; signal it
    Signal,   // make the smoke column again (Jin within smoke_range)
    Arrived,  // the attackers arrive with Jin there: start the fight (FortressGame StartRaid)
    Held,     // every wave beaten: Freed, "raid beaten" (the reward hook)
    Fizzled,  // the fight could not be made or never ended: Freed, no reward
    Lost,     // nobody came, or Jin left it under attack: Lost; retake the camp on the map
    Reset,    // a raid in progress dropped (a load): Freed again
};

inline const char* ActName(Act a) {
    switch (a) {
        case Act::Warned: return "raid warned";
        case Act::Signal: return "signal";
        case Act::Arrived: return "attackers arrived";
        case Act::Held: return "held";
        case Act::Fizzled: return "fizzled";
        case Act::Lost: return "lost";
        case Act::Reset: return "reset";
    }
    return "?";
}

struct Action {
    Act act = Act::Warned;
    uint64_t id = 0;
    std::string name;
    territory::Kind kind = territory::Kind::Other;
    float pos[3] = {};
    float distM = 0.0f;
    std::string why;
};

struct Input {
    uint64_t playMs = 0;   // play time now
    bool jinKnown = false;
    float jin[3] = {};     // cm
    bool inFight = false;  // Jin is fighting (the game's flag or a recent foe)
    uint32_t random = 0;   // any number (the pick and the next interval)
    uint64_t tickMs = 0;   // the mod's clock (the book's lastVisitMs): the heat's age; 0 none
};

// What the fight (FortressGame's raid counter-attack) said.
enum class News { Wave, Held, Lost, NoPlace };

struct Director {
    Phase phase = Phase::Idle;
    uint64_t id = 0;            // the raided place
    std::string name;
    territory::Kind kind = territory::Kind::Other;
    float pos[3] = {};
    uint64_t since = 0;         // the phase began (play ms)
    uint64_t deadline = 0;      // Waiting: falls at this
    uint64_t nextAt = 0;        // Idle: the next pick at
    uint64_t nextSignal = 0;
    uint64_t fightSince = 0;
    int made = 0;               // attackers made in this raid's waves
    int wavesHeard = 0;
    bool started = false;       // Reset ran (the schedule is set)
    int raids = 0, held = 0, lost = 0;
    int leftAlone = 0;          // the last look's candidates with no threat (left alone)
    std::string pickWhy;        // the last pick's threat, for the log
    std::map<uint64_t, uint64_t> freedSeen;  // place -> play ms it was first seen Freed

    static constexpr uint64_t kRetryMs = 60000;      // no candidate: look again in a minute
    static constexpr uint64_t kFightRetryMs = 30000; // Jin fighting: look again in 30 s
    static constexpr uint64_t kSignalEveryMs = 20000; // the smoke column made again (was 8 s: too often)
    static constexpr uint64_t kFightMostMs = 12u * 60000u;  // a fight not heard to end
    static constexpr uint64_t kFightGraceMs = 30000; // the deadline waits while Jin fights elsewhere

    // The time to the next raid: `every` x 0.6..1.4.
    static uint64_t Interval(const Settings& s, uint32_t random) {
        const double f = 0.6 + 0.8 * static_cast<double>(random % 1001u) / 1000.0;
        return static_cast<uint64_t>(s.everyMs * f);
    }

    // After a load (or the first tick): no raid running; the next one `start` from now.
    // A place the book has Raided (a raid saved mid-way) goes back to Freed.
    std::vector<Action> Reset(territory::Book& book, uint64_t playMs, const Settings& s) {
        std::vector<Action> out;
        phase = Phase::Idle;
        id = 0;
        made = wavesHeard = 0;
        freedSeen.clear();
        nextAt = playMs + s.startMs;
        started = true;
        for (const territory::Place& p : book.Snapshot()) {
            if (p.state != territory::State::Raided) continue;
            if (s.Real()) book.Move(p.id, territory::State::Freed, "raid reset (a load)", playMs);
            Action a;
            a.act = Act::Reset;
            a.id = p.id;
            a.name = p.name;
            a.kind = p.kind;
            a.pos[0] = p.x; a.pos[1] = p.y; a.pos[2] = p.z;
            a.distM = -1.0f;
            a.why = "a raid in progress is not saved: freed again";
            out.push_back(a);
        }
        return out;
    }

    Action Make(Act act, const Input& in, const std::string& why) const {
        Action a;
        a.act = act;
        a.id = id;
        a.name = name;
        a.kind = kind;
        a.pos[0] = pos[0]; a.pos[1] = pos[1]; a.pos[2] = pos[2];
        a.distM = in.jinKnown ? FlatM(in.jin, pos) : -1.0f;
        a.why = why;
        return a;
    }

    void End(const Input& in, const Settings& s) {
        phase = Phase::Idle;
        id = 0;
        nextAt = in.playMs + Interval(s, in.random);
    }

    // The fight's news (the game side forwards FortressGame's raid steps).
    std::vector<Action> Hear(territory::Book& book, News n, int madeNow, const Input& in, const Settings& s) {
        std::vector<Action> out;
        if (phase != Phase::Fight) return out;
        const bool real = s.Real();
        switch (n) {
            case News::Wave:
                ++wavesHeard;
                if (madeNow > 0) made += madeNow;
                break;
            case News::Held:
                if (made > 0 || !real) {
                    if (real) book.Move(id, territory::State::Freed, "raid beaten", in.playMs);
                    ++held;
                    out.push_back(Make(Act::Held, in, "every wave beaten (" + std::to_string(made) + " attackers)"));
                } else {
                    book.Move(id, territory::State::Freed, "raid fizzled", in.playMs);
                    out.push_back(Make(Act::Fizzled, in, "no attacker could be made (no Mongol group near to draw from)"));
                }
                End(in, s);
                break;
            case News::Lost:
                if (real) book.Move(id, territory::State::Lost, "raid lost", in.playMs);
                ++lost;
                out.push_back(Make(Act::Lost, in, "Jin left it under attack"));
                End(in, s);
                break;
            case News::NoPlace:
                if (real) book.Move(id, territory::State::Freed, "raid fizzled", in.playMs);
                out.push_back(Make(Act::Fizzled, in, "no fortress the fight can use at this place"));
                End(in, s);
                break;
        }
        return out;
    }

    std::vector<Action> Tick(territory::Book& book, const Input& in, const Settings& s) {
        std::vector<Action> out;
        if (!started) {
            out = Reset(book, in.playMs, s);
        }
        const bool real = s.Real();
        const uint64_t now = in.playMs;
        // The places freed, and when each was first seen so.
        const std::vector<territory::Place> places = book.Snapshot();
        for (const territory::Place& p : places) {
            if (p.state == territory::State::Freed) {
                freedSeen.emplace(p.id, now);
            } else if (p.state != territory::State::Raided) {
                freedSeen.erase(p.id);
            }
        }
        // A place Raided with no raid of ours on it (a book loaded after the load's Reset, or a
        // raid dropped): freed again.
        for (const territory::Place& p : places) {
            if (!real || p.state != territory::State::Raided || (phase != Phase::Idle && p.id == id)) continue;
            book.Move(p.id, territory::State::Freed, "raid reset (a load)", now);
            Action a;
            a.act = Act::Reset;
            a.id = p.id;
            a.name = p.name;
            a.kind = p.kind;
            a.pos[0] = p.x; a.pos[1] = p.y; a.pos[2] = p.z;
            a.distM = -1.0f;
            a.why = "a raid in progress is not saved: freed again";
            out.push_back(a);
        }
        const float dist = in.jinKnown ? FlatM(in.jin, pos) : 1.0e9f;
        switch (phase) {
            case Phase::Idle: {
                if (now < nextAt) break;
                if (!in.jinKnown) break;
                if (in.inFight) {
                    nextAt = now + kFightRetryMs;
                    break;
                }
                std::vector<const territory::Place*> cands;
                for (const territory::Place& p : places) {
                    if (p.state != territory::State::Freed) continue;
                    const auto it = freedSeen.find(p.id);
                    if (it == freedSeen.end() || now - it->second < s.firstMs) continue;
                    const float at[3] = {p.x, p.y, p.z};
                    const float m = FlatM(in.jin, at);
                    if (m < s.awayM || m > s.reachM) continue;
                    cands.push_back(&p);
                }
                if (cands.empty()) {
                    nextAt = now + kRetryMs;
                    break;
                }
                int pick = -1;
                leftAlone = 0;
                pickWhy.clear();
                if (s.randomPick) {
                    pick = static_cast<int>(in.random % cands.size());
                    pickWhy = "picked at random (random_pick)";
                } else {
                    std::vector<float> threats;
                    std::vector<Threat> parts;
                    for (const territory::Place* c : cands) {
                        parts.push_back(ThreatOf(*c, places, s.threatM, in.tickMs));
                        threats.push_back(parts.back().total);
                        leftAlone += parts.back().total > 0.0f ? 0 : 1;
                    }
                    pick = PickByThreat(threats, in.random);
                    if (pick >= 0) pickWhy = ThreatText(parts[static_cast<size_t>(pick)], s.threatM);
                }
                if (pick < 0) {
                    // Every candidate's surroundings are cleared: nothing to raid from.
                    nextAt = now + kRetryMs;
                    break;
                }
                const territory::Place& p = *cands[static_cast<size_t>(pick)];
                id = p.id;
                name = p.name.empty() ? "place " + std::to_string(p.id) : p.name;
                kind = p.kind;
                pos[0] = p.x; pos[1] = p.y; pos[2] = p.z;
                if (real && !book.Move(id, territory::State::Raided, "raid warned", now)) {
                    // Refused (moved meanwhile): look again later.
                    id = 0;
                    nextAt = now + kRetryMs;
                    break;
                }
                phase = Phase::Warning;
                since = now;
                made = wavesHeard = 0;
                nextSignal = now;
                ++raids;
                out.push_back(Make(Act::Warned, in, "the attackers arrive in " + std::to_string(s.warnMs / 1000) + " s; " + pickWhy));
                if (s.smoke && SignalBand(s, FlatM(in.jin, pos))) {
                    nextSignal = now + kSignalEveryMs;
                    out.push_back(Make(Act::Signal, in, "smoke column"));
                }
                break;
            }
            case Phase::Warning:
            case Phase::Waiting: {
                if (s.smoke && now >= nextSignal && in.jinKnown && SignalBand(s, dist)) {
                    nextSignal = now + kSignalEveryMs;
                    out.push_back(Make(Act::Signal, in, "smoke column"));
                }
                if (phase == Phase::Warning) {
                    if (now - since < s.warnMs) break;
                    phase = Phase::Waiting;
                    since = now;
                    deadline = now + s.answerMs;
                }
                if (in.jinKnown && dist <= s.nearM) {
                    phase = Phase::Fight;
                    fightSince = now;
                    out.push_back(Make(Act::Arrived, in, "Jin is there"));
                    break;
                }
                if (now >= deadline) {
                    // Exploring is never punished harder than it must be: not while Jin is in a
                    // fight of his own somewhere else.
                    if (in.inFight) {
                        deadline = now + kFightGraceMs;
                        break;
                    }
                    if (real) book.Move(id, territory::State::Lost, "raid lost", now);
                    ++lost;
                    out.push_back(Make(Act::Lost, in, "nobody came: retaken off-screen"));
                    End(in, s);
                }
                break;
            }
            case Phase::Fight: {
                if (now - fightSince < kFightMostMs) break;
                if (in.jinKnown && dist <= s.nearM && made > 0) {
                    if (real) book.Move(id, territory::State::Freed, "raid beaten", now);
                    ++held;
                    out.push_back(Make(Act::Held, in, "Jin still holds it after 12 min (the fight's end not heard)"));
                } else {
                    if (real) book.Move(id, territory::State::Freed, "raid fizzled", now);
                    out.push_back(Make(Act::Fizzled, in, "the fight's end not heard in 12 min"));
                }
                End(in, s);
                break;
            }
        }
        return out;
    }
};

// The log line: "raids: <place> raid warned / attackers arrived / held / lost (why)".
inline std::string Line(const Action& a, bool probe) {
    char b[384];
    std::snprintf(b, sizeof(b), "raids: %s (0x%016llX) %s (%s)%s%s", a.name.c_str(),
                  static_cast<unsigned long long>(a.id), ActName(a.act), a.why.c_str(),
                  a.distM >= 0.0f ? (", " + std::to_string(static_cast<int>(a.distM)) + " m from Jin").c_str() : "",
                  probe ? " [probe: log only]" : "");
    return b;
}

}  // namespace tsv::raids
