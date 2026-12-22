#pragma once

// Fortress reactions (fortress_react.txt; the design in docs/FORTRESS-REACT-RESEARCH.md "Friday's
// first version"): won -> restored, lost -> fortified. The pure part, no game or Windows code
// (fortress_react_selftest). The game side is FortressReactGame.cpp.
//
// The give and take (the owner, 2026-12-14): "once we win, maybe we can restore it and have
// villagers show up, and then that's when shops and things show up ... if a fortress fails, it
// should get fortified ... more enemies when they win".
//
//   - A failed attempt raises a place's fortify level by one (0..3, the territory book's
//     Place::fort): the onryō rode off before it fell, or died in it (a death costs exactly
//     what a failed attempt costs, nothing more), a raid on it was lost, or a counter-attack.
//   - The ladder, on approach to an occupied place with a level (once per visit):
//       1 Alerted:    +grow[1] members in its own rosters; a smoke column at its centre.
//       2 Fortified:  +grow[2] (oni[2] of them Oni); not alarmed on approach (it can be crept);
//                     the Mongol ambient of a town on; the MongolTertiary pools' cap raised
//                     while the onryō is within `pool` m.
//       3 Stronghold: +grow[3] (oni[3] Oni); alarmed ON SIGHT: once one of its fighters has known
//                     of the onryō for a second (SightAlarm below), never by distance or a load;
//                     once three quarters of the garrison is down, one
//                     counter wave of `wave` and the alarm critical; and the battlefield dead:
//                     `dead` bodies (the game's JapaneseDead groups, five a group) called round
//                     it by the spawn zones (SpawnZones.h BattlefieldSpots), out of view, while it
//                     stays level 3. Nothing of them is saved.
//     A town's garrison (overrun.txt towns) grows by two a level, and by an Oni from level 2.
//   - Freeing a place sets its level to 0 and the restore runs (Place::restore):
//       1 cleared out: a camp's liberation mission Complete (the map, label, fast travel flip);
//                      a town's `_occupied` ambient Unavailable.
//       2 people:      after `people` s with no fight near and its centre out of view: a camp's
//                      Ambient mission Available; a town's `_cleared` Available.
//       3 shops:       a town's `_shops` Available, at the next load or after `shops` min.
//     A town fortified again (level >= 1) runs it backwards: `_occupied` on, the rest off.
//
// fortress_react.txt, words in any order (# starts a comment), case-blind:
//   off                 as if there were no file
//   probe               log what would happen: nothing requested, spawned or raised
//   no_restore          freed places are not restored
//   no_fortify          failed attempts raise no level (and the ladder does nothing)
//   no_death            a death does not fail an attempt (only riding off does)
//   no_cleared          towns skip the people step (`_cleared` may start a story scene)
//   people <s>          the wait before the people come back (60; 5..1800)
//   shops <min>         the wait before the shops open (10; 1..240), or `shops load`: the next
//                       load only
//   grow <n1> <n2> <n3> members added by level (2 4 6; 0..8 each)
//   oni <n2> <n3>       of them Oni at levels 2 and 3 (1 2; 0..4)
//   wave <n>            level 3's counter wave (4; 0..8)
//   dead <n>            level 3's battlefield dead: bodies round the place (10; 0..25; five a group,
//                       at most five groups: the game's JapaneseDead proxies); 0 none
//   no_dead             no battlefield dead (the same as `dead 0`)
//   range <m>           the ladder applies once the onryō is this near (300: a camp's whole area; 50..1000)
//   alarm <m>           level 2's alarm distance (60; 10..300)
//   smoke <m>           the far signal smoke column while the onryō is this near (800; 100..3000);
//                       `smoke_far <m>` the same
//   smoke_near <m>      and no nearer than this (120; 0..500): a signal is for seeing from afar,
//                       never a bomb popping beside the onryō
//   smoke_every <s>     made again this often while in that band (25; 10..120)
//   no_smoke            no signal smoke column
//   pool <m>            level 2's pool cap raised this near (500; 0 never; ..3000)
//   pool_add <n>        by this much (2; 0..8)
//   max <level>         the highest level (3; 0..3)
//   no_relief           freeing a place does not soften its region (docs/MACRO-LOOP.md 2.2: by
//                       default every other Mongol-held place of its region with a level drops one)
//   death_every <min>   at most one fortify from the onryō's deaths per place per this many minutes
//                       of play (60; 0..600; 0 no ceiling): a place died at every few minutes
//                       would otherwise climb to a stronghold in one session
//   old_alarm           level 2 is alarmed on sight too, the onryō within `alarm` m (MACRO-LOOP.md
//                       8: by default only a stronghold is)
//   towns <names>       the towns restored: komatsu, azamo (both)
//   allow_original_save the restore may write the game's own save (else the mod's save only)
//   dev                 the testing words below and the war table's two test rows; without it
//                       they are ignored (logged once), so they never run in normal play
//   test_level <place> <n>  testing: the place's level set to n (0..3) now; its visit starts
//                       again, so the ladder applies at once if the onryō is within `range`
//   test_won <place>    testing: the place won now (the book frees it: level 0, the restore
//                       starts); `free <place>` is the same
//   fortify <place>     testing: one failed attempt on a place now
//   <place>: komatsu, azamo, a 0x id (the book's), or `nearest` (the book's place nearest the
//   onryō when the word runs)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

#include "game/AlarmHold.h"
#include "game/Territory.h"

namespace tsv::fortressreact {

using territory::Kind;
using territory::Place;
using territory::State;

inline constexpr int kLevels = 4;

inline const char* LevelName(int level) {
    switch (level) {
        case 0: return "occupied";
        case 1: return "alerted";
        case 2: return "fortified";
        case 3: return "stronghold";
        default: return "?";
    }
}

inline const char* RestoreName(int stage) {
    switch (stage) {
        case 0: return "not restored";
        case 1: return "cleared out";
        case 2: return "people back";
        case 3: return "shops open";
        default: return "?";
    }
}

// --- The towns (FORTRESS-REACT-RESEARCH.md 2.2: task ids, names are the game's) -------------------

struct Town {
    const char* name;
    uint64_t liberation;  // its Occupied-kind mission: the territory book's id of the town
    uint64_t occupied;    // m_am_<town>_occupied: the Mongols' ambient
    uint64_t cleared;     // m_am_<town>_cleared: its people
    uint64_t shops;       // m_am_<town>_shops: its merchants
};

// Komatsu first (the headset test tries it on its own), then Azamo.
inline constexpr Town kTowns[] = {
    {"komatsu", 0x5B56FAB0C49A342Cull, 0x6C668A138B615568ull, 0x7D4567ED65DC69C0ull, 0x35EAE6C3FAD6A7BDull},
    {"azamo", 0x9988E08C5C2AC3FCull, 0x2F5AF36E3B3DE22Cull, 0xD7EA0B30325FDD34ull, 0x091B1373A15E2251ull},
};
inline constexpr int kTownCount = static_cast<int>(sizeof(kTowns) / sizeof(kTowns[0]));

// The town whose book id is `id`, or -1.
inline int TownOf(uint64_t id) {
    for (int i = 0; i < kTownCount; ++i) {
        if (kTowns[i].liberation == id) return i;
    }
    return -1;
}

inline int TownByName(const std::string& name) {
    for (int i = 0; i < kTownCount; ++i) {
        if (name == kTowns[i].name) return i;
    }
    return -1;
}

// --- fortress_react.txt --------------------------------------------------------------------------

inline constexpr int kNextLevel = -2;  // Test::level: one up, past 3 back to 0 (the war table's row)

struct Test {
    bool fortify = false;  // one failed attempt (else free, or a level with level >= 0)
    int level = -1;        // test_level: the level set outright (0..3), or kNextLevel
    bool nearest = false;  // the place nearest the onryō when it runs (id 0)
    uint64_t id = 0;
    std::string word;      // as written, for the log
};

struct Settings {
    bool on = false;
    bool probe = false;
    bool restore = true;
    bool fortify = true;
    bool death = true;
    bool cleared = true;
    bool allowOriginalSave = false;
    bool dev = false;  // the testing words and the war table's test rows run
    float peopleS = 60.0f;
    float shopsMin = 10.0f;
    bool shopsLoadOnly = false;
    int grow[kLevels] = {0, 2, 4, 6};
    int oni[kLevels] = {0, 0, 1, 2};
    int wave = 4;
    int dead = 10;         // level 3's battlefield dead (bodies)
    bool deadOn = true;    // no_dead clears it
    float rangeM = 300.0f;
    float alarmM = 60.0f;
    float smokeM = 800.0f;      // the signal's far edge
    float smokeNearM = 120.0f;  // and its near edge
    float smokeEveryS = 25.0f;
    bool smokeOn = true;        // no_smoke clears it
    float poolM = 500.0f;
    int poolAdd = 2;
    int maxLevel = 3;
    bool relief = true;        // pressure relief on a fall (no_relief)
    int deathEveryMin = 60;    // the death-fortify ceiling, minutes of play (0: none)
    bool oldAlarm = false;     // level 2 alarmed at `alarm` m (old_alarm)
    uint32_t towns = (1u << kTownCount) - 1;  // bit per kTowns entry
    std::vector<Test> tests;

    bool Real() const { return on && !probe; }
    // The bodies the spawn zones call round a stronghold (0: none, also when off or probe).
    int DeadBodies() const { return Real() && deadOn ? dead : 0; }
    bool TownOn(int town) const { return town >= 0 && town < kTownCount && (towns & (1u << town)) != 0; }
};

inline std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    return s;
}

// A place word for the testing words: a town's name, a 0x id, or `nearest` (*id 0, *nearest).
inline bool PlaceWord(const std::string& w, uint64_t* id, bool* nearest = nullptr) {
    if (nearest) *nearest = false;
    if (w == "nearest" && nearest) {
        *id = 0;
        *nearest = true;
        return true;
    }
    const int t = TownByName(w);
    if (t >= 0) {
        *id = kTowns[t].liberation;
        return true;
    }
    if (w.size() < 3 || w[0] != '0' || w[1] != 'x') return false;
    char* end = nullptr;
    const unsigned long long v = std::strtoull(w.c_str() + 2, &end, 16);
    if (!end || *end != '\0' || v == 0) return false;
    *id = v;
    return true;
}

inline Settings Parse(const std::string& text, bool present, int* bad = nullptr) {
    Settings s;
    s.on = present;
    int unknown = 0;
    std::vector<std::string> words;
    {
        std::istringstream lines(text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? text.substr(3) : text);
        std::string line;
        while (std::getline(lines, line)) {
            const size_t hash = line.find('#');
            if (hash != std::string::npos) line.resize(hash);
            std::istringstream ws(line);
            std::string w;
            while (ws >> w) words.push_back(Lower(w));
        }
    }
    const auto number = [&](size_t i, double* out) {
        if (i >= words.size()) return false;
        char* end = nullptr;
        const double v = std::strtod(words[i].c_str(), &end);
        if (!end || *end != '\0' || !std::isfinite(v)) return false;
        *out = v;
        return true;
    };
    bool townsGiven = false;
    for (size_t i = 0; i < words.size(); ++i) {
        const std::string& w = words[i];
        double v = 0;
        const auto take = [&](float* to, double lo, double hi) {
            if (number(i + 1, &v)) {
                *to = static_cast<float>(std::clamp(v, lo, hi));
                ++i;
            } else {
                ++unknown;
            }
        };
        const auto takeInt = [&](int* to, int lo, int hi) {
            if (number(i + 1, &v)) {
                *to = static_cast<int>(std::clamp(std::lround(v), static_cast<long>(lo), static_cast<long>(hi)));
                ++i;
                return true;
            }
            ++unknown;
            return false;
        };
        if (w == "off") {
            s.on = false;
        } else if (w == "on") {
        } else if (w == "probe") {
            s.probe = true;
        } else if (w == "no_restore") {
            s.restore = false;
        } else if (w == "no_fortify") {
            s.fortify = false;
        } else if (w == "no_death") {
            s.death = false;
        } else if (w == "no_cleared") {
            s.cleared = false;
        } else if (w == "dev") {
            s.dev = true;
        } else if (w == "allow_original_save") {
            s.allowOriginalSave = true;
        } else if (w == "people") {
            take(&s.peopleS, 5, 1800);
        } else if (w == "shops") {
            if (i + 1 < words.size() && words[i + 1] == "load") {
                s.shopsLoadOnly = true;
                ++i;
            } else {
                take(&s.shopsMin, 1, 240);
            }
        } else if (w == "grow") {
            for (int l = 1; l < kLevels; ++l) {
                if (!takeInt(&s.grow[l], 0, 8)) break;
            }
        } else if (w == "oni") {
            for (int l = 2; l < kLevels; ++l) {
                if (!takeInt(&s.oni[l], 0, 4)) break;
            }
        } else if (w == "wave") {
            takeInt(&s.wave, 0, 8);
        } else if (w == "dead") {
            takeInt(&s.dead, 0, 25);
        } else if (w == "no_dead") {
            s.deadOn = false;
        } else if (w == "range") {
            take(&s.rangeM, 50, 1000);
        } else if (w == "alarm") {
            take(&s.alarmM, 10, 300);
        } else if (w == "smoke" || w == "smoke_far") {
            take(&s.smokeM, 100, 3000);
        } else if (w == "smoke_near") {
            take(&s.smokeNearM, 0, 500);
        } else if (w == "smoke_every") {
            take(&s.smokeEveryS, 10, 120);
        } else if (w == "no_smoke") {
            s.smokeOn = false;
        } else if (w == "pool") {
            take(&s.poolM, 0, 3000);
        } else if (w == "pool_add") {
            takeInt(&s.poolAdd, 0, 8);
        } else if (w == "max") {
            takeInt(&s.maxLevel, 0, 3);
        } else if (w == "no_relief") {
            s.relief = false;
        } else if (w == "death_every") {
            takeInt(&s.deathEveryMin, 0, 600);
        } else if (w == "old_alarm") {
            s.oldAlarm = true;
        } else if (w == "towns") {
            if (!townsGiven) s.towns = 0;
            townsGiven = true;
            while (i + 1 < words.size() && TownByName(words[i + 1]) >= 0) {
                s.towns |= 1u << TownByName(words[i + 1]);
                ++i;
            }
        } else if (w == "free" || w == "test_won" || w == "fortify" || w == "test_level") {
            Test t;
            t.fortify = w == "fortify";
            const bool level = w == "test_level";
            double n = -1;
            if (i + 1 < words.size() && PlaceWord(words[i + 1], &t.id, &t.nearest) &&
                (!level || (number(i + 2, &n) && n >= 0 && n <= 3))) {
                t.word = w + " " + words[i + 1];
                if (level) {
                    t.level = static_cast<int>(std::lround(n));
                    t.word += " " + std::to_string(t.level);
                    ++i;
                }
                s.tests.push_back(t);
                ++i;
            } else {
                ++unknown;
                if (i + 1 < words.size()) ++i;  // its place word goes with it
                if (level && i + 1 < words.size() && number(i + 1, &n)) ++i;  // and its level
            }
        } else {
            ++unknown;
        }
    }
    for (int l = 1; l < kLevels; ++l) s.oni[l] = std::min(s.oni[l], s.grow[l]);
    if (bad) *bad = unknown;
    return s;
}

inline std::string Describe(const Settings& s) {
    if (!s.on) return "off";
    char b[900];
    char smoke[96] = "no signal smoke (no_smoke)";
    if (s.smokeOn) {
        std::snprintf(smoke, sizeof(smoke), "signal smoke %.0f..%.0f m every %.0f s", s.smokeNearM, s.smokeM,
                      s.smokeEveryS);
    }
    std::string towns;
    for (int i = 0; i < kTownCount; ++i) {
        if (s.TownOn(i)) towns += std::string(towns.empty() ? "" : ", ") + kTowns[i].name;
    }
    char extra[200];
    std::snprintf(extra, sizeof(extra), "; a fall %s; deaths fortify %s; level 2 %s",
                  s.relief ? "softens its region by one level" : "softens nothing (no_relief)",
                  s.deathEveryMin > 0 ? ("once per place per " + std::to_string(s.deathEveryMin) + " min of play").c_str()
                                      : "every time (death_every 0)",
                  s.oldAlarm ? "alarmed on sight within its alarm distance (old_alarm)"
                             : "is not alarmed on approach (a stronghold is, on sight)");
    std::snprintf(b, sizeof(b),
                  "on%s: restore %s (people after %.0f s, shops %s; towns: %s%s); fortify %s (max %d; grow %d/%d/%d, "
                  "Oni %d/%d, wave %d, battlefield dead %d; range %.0f m, alarm %.0f m, %s, pools +%d within %.0f m); a death "
                  "%s%s%s%s",
                  s.probe ? " (probe: logged only)" : "", s.restore ? "on" : "off (no_restore)", s.peopleS,
                  s.shopsLoadOnly ? "at the next load" : ("at the next load or after " +
                                                           std::to_string(static_cast<int>(s.shopsMin)) + " min").c_str(),
                  towns.empty() ? "none" : towns.c_str(), s.cleared ? "" : ", no_cleared",
                  s.fortify ? "on" : "off (no_fortify)", s.maxLevel, s.grow[1], s.grow[2], s.grow[3], s.oni[2],
                  s.oni[3], s.wave, s.deadOn ? s.dead : 0, s.rangeM, s.alarmM, smoke, s.poolAdd, s.poolM,
                  s.death ? "fails an attempt" : "fails nothing (no_death)",
                  s.allowOriginalSave ? "; the game's own save allowed" : "",
                  s.dev ? "; dev: the testing words and the war table's test rows run" : "", extra);
    return b;
}

inline bool MongolHeld(State s) { return s == State::Occupied || s == State::Clearing || s == State::Lost; }

// --- Failed attempts ---------------------------------------------------------------------------

// The territory book's move is a failed attempt: an attempt abandoned (Clearing -> Occupied:
// rode off, or died in it) or a place lost (a raid lost).
inline bool FailedAttempt(State from, State to) {
    return (from == State::Clearing && to == State::Occupied) || to == State::Lost;
}

enum class DeathAct : uint8_t { None, Abandon, Fortify };

// A death of the onryō, per place. Being cleared and within `leaveM`: the attempt fails (the
// book's move, which fortifies). Occupied (or lost), within `clearM` and its alarm up (2+; the
// held one, AlarmHold.h: a level read for a moment is not an alarm) or
// Mongols up near the onryō (`fight`; the owner: "a death counts as a failed attempt"): an
// attempt that never began clearing, failed once per `againMs` at most.
inline DeathAct DeathVerdict(State s, float distM, float clearM, float leaveM, int alarm, bool fight,
                             uint64_t lastFortMs, uint64_t nowMs, uint64_t againMs) {
    if (s == State::Clearing) return distM <= leaveM ? DeathAct::Abandon : DeathAct::None;
    if (s != State::Occupied && s != State::Lost) return DeathAct::None;
    if (distM > clearM || (alarm < 2 && !fight)) return DeathAct::None;
    if (lastFortMs && nowMs >= lastFortMs && nowMs - lastFortMs < againMs) return DeathAct::None;
    return DeathAct::Fortify;
}

// The death ceiling (MACRO-LOOP.md 2.2): one fortify from the onryō's deaths per place per
// `everyMs` of play. `lastPlayMs` 0: never fortified by a death; `everyMs` 0: no ceiling.
inline bool DeathFortifyAllowed(uint64_t lastPlayMs, uint64_t nowPlayMs, uint64_t everyMs) {
    if (!lastPlayMs || !everyMs) return true;
    return nowPlayMs < lastPlayMs || nowPlayMs - lastPlayMs >= everyMs;
}

// The book's reason when the onryō died in a place being cleared (TerritoryGame.h AbandonAtDeath):
// the fortify that follows is a death's, under the ceiling.
inline constexpr const char* kDeathWhy = "Jin died in it";

// --- Pressure relief and Unbroken (MACRO-LOOP.md 2.2, 1.2) -----------------------------------------

struct Relief {
    uint64_t id = 0;
    int from = 0, to = 0;
};

// Freeing `freedId` softens its region: every other Mongol-held place of the same village region
// (camps, fortresses and the village) with a level drops one (never below 0). A place in no
// region (-1) softens nothing.
inline std::vector<Relief> PressureRelief(const std::vector<Place>& places, uint64_t freedId) {
    std::vector<Relief> out;
    int region = -1;
    for (const Place& p : places) {
        if (p.id == freedId) region = p.region;
    }
    if (region < 0) return out;
    for (const Place& p : places) {
        if (p.id == freedId || p.region != region || !MongolHeld(p.state) || p.fort <= 0) continue;
        out.push_back(Relief{p.id, p.fort, p.fort - 1});
    }
    return out;
}

// Unbroken's reward: the nearest Mongol-held place with a level within `maxM` (flat) of the fallen
// one drops one level. 0: none.
inline uint64_t UnbrokenTarget(const std::vector<Place>& places, uint64_t freedId, float maxM, float* distM = nullptr) {
    const Place* fell = nullptr;
    for (const Place& p : places) {
        if (p.id == freedId) fell = &p;
    }
    if (!fell) return 0;
    uint64_t best = 0;
    double bestD2 = static_cast<double>(maxM) * maxM * 10000.0;
    for (const Place& p : places) {
        if (p.id == freedId || !MongolHeld(p.state) || p.fort <= 0) continue;
        const double dx = static_cast<double>(p.x) - fell->x, dy = static_cast<double>(p.y) - fell->y;
        const double d2 = dx * dx + dy * dy;
        if (d2 <= bestD2) {
            bestD2 = d2;
            best = p.id;
        }
    }
    if (distM) *distM = best ? static_cast<float>(std::sqrt(bestD2) / 100.0) : 0.0f;
    return best;
}

// --- The ladder ----------------------------------------------------------------------------------

// A town's garrison by its level (overrun.txt `size` and `oni` at level 0): 6/2, 8/2, 10/3, 12/4.
inline int TownSize(int level, int baseSize) {
    return baseSize + 2 * std::clamp(level, 0, kLevels - 1);
}
inline int TownOni(int level, int baseOni) {
    return baseOni + std::max(0, std::clamp(level, 0, kLevels - 1) - 1);
}

// "A stronghold: alarmed on sight" (docs/FORTRESS-REACT-RESEARCH.md, the ladder's table). Until
// 12-22 the alarm was written once as the onryō came within `range` (300 m), also when a save loaded
// there: distance, not sight; and the game undid it at once, as nobody there knew of the onryō.
//
// The rule now: SIGHT is one of the place's own living fighters whose awareness of the onryō is full
// (the game's own state 3, FortressGame.h HeldAlarm `aware`), by the game's own senses, so never
// through a wall or because a save loaded near. It has to last kSightMs: a guard cut down in the
// moment he looks round raises nothing. Creeping stays possible, and the alarm costs nobody Unseen who
// was not seen.
//
// Then the alarm is Alarmed, as the game keeps it while somebody there knows. Fallen back while one
// still does, it is written again: at most once a second, kAgainMost times, and for kSightHoldMs.
// With nobody left who knows, it is the game's to put down: never fought. A new alarm only after
// nobody there has known of the onryō for kSightLostMs (Spent), or on a new visit.
inline constexpr uint64_t kSightMs = 1000;
inline constexpr uint64_t kSightLostMs = 5000;
inline constexpr uint64_t kSightHoldMs = 20000;  // as long as the war horn's
inline constexpr uint64_t kSightEveryMs = 1000;
inline constexpr int kAgainMost = 5;

enum class SightAct : uint8_t {
    None,
    Glimpse,  // known for less than kSightMs, and no longer: no alarm
    Raise,    // alarmed on sight: raise it
    Again,    // it fell back while somebody knows: raise it again
    Calm,     // the hold is over: nobody has known of the onryō for kSightLostMs
    TimeOut,  // the hold is over: kSightHoldMs passed (somebody still knows: the game keeps it)
    GiveUp,   // the hold is over: the game put it back kAgainMost times though somebody knows
};

class SightAlarm {
public:
    // One look, on the play clock. `watch`: this place is alarmed on sight and the onryō is there;
    // `aware`: its fighters who know of the onryō now; `alarm`: as read now (-1 none).
    SightAct Look(bool watch, int aware, int alarm, uint64_t nowMs) {
        if (!nowMs) nowMs = 1;
        if (aware > 0) {
            if (!knownSinceMs_) knownSinceMs_ = nowMs;
            lastKnownMs_ = nowMs;
        } else {
            knownSinceMs_ = 0;
        }
        const bool lost = aware <= 0 && nowMs - lastKnownMs_ >= kSightLostMs;
        switch (phase_) {
            case Phase::Quiet:
                if (watch && aware > 0) phase_ = Phase::Seen;
                return SightAct::None;
            case Phase::Seen:
                if (aware <= 0 || !watch) {
                    phase_ = Phase::Quiet;
                    return watch ? SightAct::Glimpse : SightAct::None;
                }
                if (nowMs - knownSinceMs_ < kSightMs) return SightAct::None;
                phase_ = Phase::Holding;
                hold_.Start(nowMs);
                again_ = 0;
                return SightAct::Raise;
            case Phase::Holding:
                if (lost) {
                    phase_ = Phase::Quiet;
                    hold_.Stop();
                    return SightAct::Calm;
                }
                if (hold_.End(nowMs)) {
                    phase_ = Phase::Spent;
                    return SightAct::TimeOut;
                }
                if (aware <= 0 || alarm >= alarmhold::kAlarmed || !hold_.Due(nowMs)) return SightAct::None;
                if (again_ >= kAgainMost) {
                    phase_ = Phase::Spent;
                    hold_.Stop();
                    return SightAct::GiveUp;
                }
                ++again_;
                return SightAct::Again;
            case Phase::Spent:
                if (lost) phase_ = Phase::Quiet;
                return SightAct::None;
        }
        return SightAct::None;
    }
    // The place fell, the onryō left or died, a menu, a cutscene or a load: nothing is written any
    // more. True when a hold was under way (for its line).
    bool Stop() {
        const bool was = phase_ == Phase::Holding;
        phase_ = was || phase_ == Phase::Spent ? Phase::Spent : Phase::Quiet;
        hold_.Stop();
        return was;
    }
    bool Holding() const { return phase_ == Phase::Holding; }
    int Again() const { return again_; }                                 // times written again
    uint64_t HeldMs(uint64_t nowMs) const { return hold_.For(nowMs); }    // since it was raised

private:
    enum class Phase : uint8_t { Quiet, Seen, Holding, Spent };
    Phase phase_ = Phase::Quiet;
    uint64_t knownSinceMs_ = 0, lastKnownMs_ = 0;
    alarmhold::WriteHold hold_{kSightEveryMs, kSightHoldMs};
    int again_ = 0;
};

// One visit of the onryō to a fortified place: what to do this look.
struct Visit {
    bool in = false;          // within `range`
    bool grown = false;       // its members were added this visit
    SightAlarm sight;         // alarmed on sight (a stronghold; level 2 with old_alarm)
    bool waveSent = false;    // level 3's wave sent this visit
    int maxAlive = 0;         // the most of its garrison seen standing this visit
    uint64_t nextSmokeMs = 0;
};

enum class VisitEdge : uint8_t { None, Arrived, Left };

// In at `rangeM`, out past `rangeM` + 50 m (so the line is not crossed back and forth). Leaving
// ends the visit: the next arrival adds members again.
inline VisitEdge UpdateVisit(Visit& v, float distM, float rangeM) {
    if (!v.in && distM <= rangeM) {
        v = Visit{};
        v.in = true;
        return VisitEdge::Arrived;
    }
    if (v.in && distM > rangeM + 50.0f) {
        v.in = false;
        return VisitEdge::Left;
    }
    return VisitEdge::None;
}

// Members to add on arrival (`level` 1..3), and how many of them Oni.
inline int GrowFor(const Settings& s, int level, int* oni) {
    const int l = std::clamp(level, 0, kLevels - 1);
    if (oni) *oni = l >= 2 ? s.oni[l] : 0;
    return s.grow[l];
}

// Level 2 is alarmed on sight only with old_alarm (MACRO-LOOP.md 8: a dug-in place stays creepable).
inline bool Level2Alarms(const Settings& s) { return s.oldAlarm; }

// A place of this level, the onryō `distM` away and in its visit, is alarmed on sight.
inline bool AlarmsOnSight(const Settings& s, int level, float distM) {
    return level >= 3 || (level == 2 && Level2Alarms(s) && distM <= s.alarmM);
}

// Level 3's counter wave: once a visit, when three quarters of the most seen are down (and at
// least four were seen).
inline bool WaveDue(const Visit& v, int level, int aliveNow, int wave) {
    return level >= 3 && wave > 0 && !v.waveSent && v.maxAlive >= 4 && aliveNow * 4 <= v.maxAlive;
}

// The signal smoke column (2026-12-15): level 1+, the onryō between `smoke_near` and `smoke` m
// away (a signal is for seeing from afar: never made beside the onryō, and near it the clock waits),
// every `smoke_every` s.
inline bool SmokeInBand(const Settings& s, float distM) {
    return s.smokeOn && distM >= s.smokeNearM && distM <= s.smokeM;
}
inline bool SmokeDue(Visit& v, const Settings& s, int level, float distM, uint64_t nowMs) {
    if (level < 1 || !SmokeInBand(s, distM) || nowMs < v.nextSmokeMs) return false;
    v.nextSmokeMs = nowMs + static_cast<uint64_t>(s.smokeEveryS * 1000.0f);
    return true;
}

// A MongolTertiary pool's raised cap: its own plus `add`, at most its slots (never past the
// room its constructor made). -1: leave it (no room, or a cap that did not read as one).
inline int32_t RaisedCap(int32_t cap, int32_t slots, int add) {
    if (cap < 0 || cap > 1000 || slots <= 0 || slots > 4096 || add <= 0) return -1;
    const int32_t want = std::min<int32_t>(cap + add, slots);
    return want > cap ? want : -1;
}

// --- The restore -------------------------------------------------------------------------------

enum class RStep : uint8_t { None, ClearOut, People, Shops, Reverse };

inline const char* RStepName(RStep s) {
    switch (s) {
        case RStep::None: return "none";
        case RStep::ClearOut: return "cleared out";
        case RStep::People: return "people";
        case RStep::Shops: return "shops";
        case RStep::Reverse: return "fortified again (backwards)";
    }
    return "?";
}

struct RestoreIn {
    State state = State::Occupied;
    int fort = 0;
    int stage = 0;               // Place::restore
    bool town = false;           // in the town table (and `towns`)
    bool hasPeople = true;       // a camp with an Ambient mission; a town (unless no_cleared)
    bool hasShops = false;       // a town
    uint64_t sinceStageMs = 0;   // play time since the stage was reached (this session)
    bool newLoadSinceStage = false;
    bool fight = false;          // Mongols up near the onryō
    bool centreSeen = true;      // the place's centre in view (or the view not known)
};

// The next step of one place, or None.
inline RStep NextRestore(const RestoreIn& in, const Settings& s) {
    if (in.town && in.fort >= 1 && in.stage > 0 && MongolHeld(in.state)) return RStep::Reverse;
    if (in.state != State::Freed && in.state != State::Raided) return RStep::None;
    if (in.state == State::Raided) return RStep::None;  // a raid under way: wait
    switch (in.stage) {
        case 0: return RStep::ClearOut;
        case 1:
            if (!in.hasPeople) return in.hasShops ? RStep::Shops : RStep::None;
            if (in.fight || in.centreSeen) return RStep::None;
            return in.sinceStageMs >= static_cast<uint64_t>(s.peopleS * 1000.0f) ? RStep::People : RStep::None;
        case 2:
            if (!in.hasShops) return RStep::None;
            if (in.newLoadSinceStage) return RStep::Shops;
            if (s.shopsLoadOnly) return RStep::None;
            return in.sinceStageMs >= static_cast<uint64_t>(s.shopsMin * 60000.0f) ? RStep::Shops : RStep::None;
        default: return RStep::None;
    }
}

// The town requests of a step, in order: (task id, request 0 unavailable / 1 available).
struct TownAsk {
    uint64_t task = 0;
    int request = 0;
    const char* what = "";
};

inline std::vector<TownAsk> TownAsks(const Town& t, RStep step) {
    switch (step) {
        case RStep::ClearOut: return {{t.occupied, 0, "_occupied"}};
        case RStep::People: return {{t.cleared, 1, "_cleared"}};
        case RStep::Shops: return {{t.shops, 1, "_shops"}};
        case RStep::Reverse: return {{t.occupied, 1, "_occupied"}, {t.cleared, 0, "_cleared"}, {t.shops, 0, "_shops"}};
        default: return {};
    }
}

// The stage a step reaches (Reverse: back to 0).
inline int StageAfter(RStep step, int stage) {
    switch (step) {
        case RStep::ClearOut: return 1;
        case RStep::People: return 2;
        case RStep::Shops: return 3;
        case RStep::Reverse: return 0;
        default: return stage;
    }
}

// --- Testing -----------------------------------------------------------------------------------

// The book's place nearest (x, y) (world cm), or -1; `*distM` its flat distance in metres.
inline int NearestPlace(const std::vector<Place>& places, float x, float y, float* distM = nullptr) {
    int best = -1;
    double bestD2 = 0;
    for (size_t i = 0; i < places.size(); ++i) {
        const double dx = static_cast<double>(places[i].x) - x, dy = static_cast<double>(places[i].y) - y;
        const double d2 = dx * dx + dy * dy;
        if (best < 0 || d2 < bestD2) {
            best = static_cast<int>(i);
            bestD2 = d2;
        }
    }
    if (distM) *distM = best < 0 ? 0.0f : static_cast<float>(std::sqrt(bestD2) / 100.0);
    return best;
}

// The in-headset banner when a place's level changes: "<name>: fortified (level 2): +4
// Mongols, an Oni" (player-facing, short). Level 0: "<name>: back to the Mongols' own".
inline std::string LevelBanner(const std::string& name, int level, const Settings& s) {
    const int l = std::clamp(level, 0, kLevels - 1);
    if (l == 0) return name + ": the Mongols' own garrison";
    int oni = 0;
    const int grow = GrowFor(s, l, &oni);
    std::string text = name + ": " + LevelName(l) + " (level " + std::to_string(l) + "): +" + std::to_string(grow) +
                       " Mongols";
    if (oni == 1) text += ", an Oni";
    if (oni > 1) text += ", " + std::to_string(oni) + " Oni";
    if (l >= 3 && s.wave > 0) text += ", a counter wave";
    if (l >= 3 && s.deadOn && s.dead > 0) text += ", the fallen around it";
    return text;
}

// A banner's place name: the book's name without its 0x id ("camp Farmstead 0x84D3..." ->
// "Farmstead"), or a town's.
inline std::string ShortName(const std::string& bookName) {
    std::string n = bookName;
    const size_t hex = n.find(" 0x");
    if (hex != std::string::npos) n.resize(hex);
    for (const char* lead : {"camp ", "village ", "fortress ", "town "}) {
        if (n.rfind(lead, 0) == 0 && n.size() > std::strlen(lead)) n = n.substr(std::strlen(lead));
    }
    if (!n.empty() && n[0] >= 'a' && n[0] <= 'z') n[0] = static_cast<char>(n[0] - 'a' + 'A');
    return n;
}

// The war table's "level" test row: the next level up, past 3 back to 0.
inline int NextTestLevel(int fort) { return fort >= kLevels - 1 ? 0 : std::max(0, fort) + 1; }

// --- The war table -----------------------------------------------------------------------------

struct Tally {
    int alerted = 0, fortified = 0, strongholds = 0;  // Mongol-held places by level
    int cleared = 0, people = 0, shops = 0;           // freed places by stage
};

inline Tally Count(const std::vector<Place>& places) {
    Tally t;
    for (const Place& p : places) {
        if (MongolHeld(p.state)) {
            t.alerted += p.fort == 1;
            t.fortified += p.fort == 2;
            t.strongholds += p.fort >= 3;
        } else if (p.state == State::Freed || p.state == State::Raided) {
            t.cleared += p.restore == 1;
            t.people += p.restore == 2;
            t.shops += p.restore >= 3;
        }
    }
    return t;
}

// One short line for the war table's map view (about 48 characters).
inline std::string TallyLine(const Tally& t) {
    char b[96];
    std::snprintf(b, sizeof(b), "Dug in %d/%d/%d  Restored %d, %d shops", t.alerted, t.fortified, t.strongholds,
                  t.people + t.shops, t.shops);
    return b;
}

// A place's short mark on the war table: "L2" for a level, "people" / "shops" for a stage.
inline std::string Mark(const Place& p) {
    if (MongolHeld(p.state)) return p.fort > 0 ? std::string(" L") + std::to_string(p.fort) + " " + LevelName(p.fort) : "";
    if (p.restore >= 3) return " +shops";
    if (p.restore == 2) return " +people";
    return "";
}

}  // namespace tsv::fortressreact
