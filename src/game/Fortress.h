#pragma once

// The fortress loop's first slice (fortress.txt, docs/FORTRESS.md; the research and the design
// in build/housekeeping/captures/FORTRESS-SYSTEMS-2026-12-08.md): the pure part, no game code,
// checked on its own (fortress_selftest). The game side is FortressGame.cpp.
//
// A "fortress" is one of the game's occupied map locations (CHeroDestination) of a fortress
// kind: Town 0, Farmstead 3, Roadblock 4, Warcamp 5, Castle 25 (HERODESTK). Once a second the
// game side reads every one within `radius` of Jin, its occupation (OCCUPIED_STATE and its
// Occupied-kind mission's state), and the Mongols around it: the encounters (CEncounter 0xB2,
// CDefendEncounter 0xB3) whose rosters stand within `camp` of it, their alarm (+0x2D8) and how
// many of their members are still undefeated. The Tracker turns the readings into events
// (seen, gone, liberated, re-occupied, alarm, garrison), all logged.
//
// The counter-attack: a fortress liberated while Jin is there (or, with `freed`, one already
// free when Jin first comes near) is counter-attacked: after `delay`, while Jin stays within
// `hold`, `waves` waves of `size` Mongols are added to its own garrison's rosters (as the
// roster's own start makes members), and the alarm is raised. All waves sent and the garrison
// down again: HELD. Jin away for a minute with the counter-attack under way: LOST (logged only
// in this slice: the map is not changed). With `probe` the counter-attack is only logged
// ("would send"), and that is what an empty file does. The fortress's state is the mod's, in memory, for this session only.
//
// fortress.txt, words in any order (# starts a comment), case-blind:
//   off            as if there were no file
//   probe          log only (also what an empty file does): nothing is spawned or alarmed
//   counter        the counter-attack, for real (no effect with probe)
//   freed          fortresses already free count as just taken the first time Jin comes near
//   no_alarm       the waves do not raise the alarm
//   radius <m>     fortresses within this of Jin are read (300; 50..2000)
//   camp <m>       a roster this near a fortress is its garrison (80; 20..300)
//   hold <m>       Jin within this of a fortress holds it (150; 30..500)
//   delay <s>      from the liberation to the first wave (45; 0..600)
//   gap <s>        between waves (30; 5..600)
//   waves <n>      waves in a counter-attack (2; 1..5)
//   size <n>       Mongols in a wave (4; 1..8)
//   kinds <k>...   location kinds that are fortresses (0 3 4 5 25)

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace tsv::fortress {

// --- The game's names --------------------------------------------------------------------

// HERODESTK (reflection type 0x255): the 48 map-location kinds, data+0x90 of a location. The
// names, in order, from the enum's name table at +0x17C7070 (static; the counts in the owner's
// dumps match: 49 fox shrines, 19 haiku, 10 lighthouses, 9 warcamps with an occupied label).
inline const char* KindName(int32_t kind) {
    static const char* const kNames[48] = {
        "Town", "Temple", "MajorHub", "Farmstead", "Roadblock", "Warcamp", "Prefecture",
        "Shrine", "GiftShrine", "Storyteller", "Haiku", "FoxShrine", "Onsen", "BambooGame",
        "SwordKitShrine", "Swordsmith", "Tailor", "Bowyer", "GeneralStore", "Trapper",
        "BlackDye", "WhiteDye", "RedDye", "Ferryman", "RefugeeCamp", "Castle", "Landmark",
        "SashimonoMonk", "WindsockMonk", "SumiPainting", "Duel", "DuelReplay", "Lighthouse",
        "CosmeticExploration", "BokkenDuel", "ArcheryGame", "Memory", "FluteGameCat",
        "FluteGameDeer", "FluteGameMonkey", "WindCosmeticShrine", "HutBuilder", "Quaternary",
        "Mission", "SearchArea", "DefeatArea", "Collectible", "GoldPathEnd"};
    return kind >= 0 && kind < 48 ? kNames[kind] : "?";
}

inline constexpr int32_t kTown = 0, kFarmstead = 3, kRoadblock = 4, kWarcamp = 5, kCastle = 25;

inline bool DefaultFortKind(int32_t kind) {
    return kind == kTown || kind == kFarmstead || kind == kRoadblock || kind == kWarcamp ||
           kind == kCastle;
}

// An encounter's alarm (+0x2D8). IS_ALARMED (+0xBF76B0) is "at least 2"; the names are the
// enum that sits with the encounter states (+0x17C60C0: Inactive, Normal, Alarmed, Critical),
// read as 0..3 [static, medium].
inline const char* AlarmName(int32_t a) {
    switch (a) {
        case -1: return "none";
        case 0: return "inactive";
        case 1: return "normal";
        case 2: return "ALARMED";
        case 3: return "CRITICAL";
        default: return "?";
    }
}

inline bool Alarmed(int32_t a) { return a >= 2; }

// The raw task state (Occupation.h's TaskState).
inline const char* TaskStateName(int32_t s) {
    switch (s) {
        case 0: return "Unavailable";
        case 1: return "Locked";
        case 2: return "Available";
        case 3: return "Active";
        case 4: return "Complete";
        default: return "-";
    }
}

// --- fortress.txt ----------------------------------------------------------------------------

struct Settings {
    bool on = false;       // the file is there and not "off"
    bool probe = true;     // log only (counter is ignored)
    bool counter = false;  // the counter-attack, for real
    bool freed = false;    // already-free fortresses count as just taken when first near
    bool alarm = true;     // the waves raise the alarm
    float radiusM = 300.0f;
    float campM = 80.0f;
    float holdM = 150.0f;
    uint32_t delayMs = 45000;
    uint32_t gapMs = 30000;
    int waves = 2;
    int size = 4;
    std::set<int32_t> kinds;  // empty: the default fortress kinds

    bool IsFort(int32_t kind) const { return kinds.empty() ? DefaultFortKind(kind) : kinds.count(kind) > 0; }
    // The counter-attack is sent for real (else its waves are only logged).
    bool Sends() const { return counter && !probe; }
};

inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// The file's text (present = the file is there); `bad` gets the words not understood.
inline Settings Parse(const std::string& text, bool present, int* bad = nullptr) {
    Settings s;
    s.on = present;
    bool sawProbe = false;
    int unknown = 0;
    enum class Want { None, Radius, Camp, Hold, Delay, Gap, Waves, Size, Kinds } want = Want::None;
    size_t at = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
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
                switch (want) {
                    case Want::Radius: s.radiusM = Clamp(v, 50.0f, 2000.0f); break;
                    case Want::Camp: s.campM = Clamp(v, 20.0f, 300.0f); break;
                    case Want::Hold: s.holdM = Clamp(v, 30.0f, 500.0f); break;
                    case Want::Delay: s.delayMs = static_cast<uint32_t>(Clamp(v, 0.0f, 600.0f) * 1000.0f + 0.5f); break;
                    case Want::Gap: s.gapMs = static_cast<uint32_t>(Clamp(v, 5.0f, 600.0f) * 1000.0f + 0.5f); break;
                    case Want::Waves: s.waves = static_cast<int>(Clamp(v, 1.0f, 5.0f)); break;
                    case Want::Size: s.size = static_cast<int>(Clamp(v, 1.0f, 8.0f)); break;
                    case Want::Kinds:
                        if (v >= 0.0f && v < 48.0f) {
                            s.kinds.insert(static_cast<int32_t>(v));
                        } else {
                            ++unknown;
                        }
                        break;
                    default: break;
                }
                if (want != Want::Kinds) want = Want::None;
                continue;
            }
            want = Want::None;
            if (word == "off") {
                s.on = false;
            } else if (word == "probe") {
                sawProbe = true;
            } else if (word == "counter") {
                s.counter = true;
            } else if (word == "freed") {
                s.freed = true;
            } else if (word == "no_alarm") {
                s.alarm = false;
            } else if (word == "radius") {
                want = Want::Radius;
            } else if (word == "camp") {
                want = Want::Camp;
            } else if (word == "hold") {
                want = Want::Hold;
            } else if (word == "delay") {
                want = Want::Delay;
            } else if (word == "gap") {
                want = Want::Gap;
            } else if (word == "waves") {
                want = Want::Waves;
            } else if (word == "size") {
                want = Want::Size;
            } else if (word == "kinds" || word == "kind") {
                want = Want::Kinds;
            } else {
                ++unknown;
            }
        }
        if (want != Want::Kinds) want = Want::None;
    }
    // Log only unless the file asks for the counter-attack and does not also say probe.
    s.probe = sawProbe || !s.counter;
    if (bad) *bad = unknown;
    return s;
}

inline std::string Describe(const Settings& s) {
    char b[320];
    std::snprintf(b, sizeof(b),
                  "%s%s%s%s: fortresses within %.0f m, garrison within %.0f m, hold within %.0f "
                  "m; counter-attack %d wave(s) of %d, the first %.0f s after the liberation, "
                  "then every %.0f s%s",
                  s.on ? "on" : "off", s.probe ? ", probe (log only)" : "",
                  s.Sends() ? ", COUNTER-ATTACKS for real" : (s.counter ? ", counter (logged only)" : ""),
                  s.freed ? ", freed (already-free fortresses count as just taken)" : "", s.radiusM,
                  s.campM, s.holdM, s.waves, s.size, s.delayMs / 1000.0, s.gapMs / 1000.0,
                  s.alarm ? ", raising the alarm" : ", no alarm");
    return b;
}

// --- What the game side reads, a fortress at a time ----------------------------------------

struct View {
    uint64_t key = 0;     // its Occupied-kind task id (the dump's "loc:" key)
    int32_t kind = -1;    // HERODESTK
    int32_t occupied = -1;  // OCCUPIED_STATE: 1 occupied, 0 free, -1 none (-9 unread)
    int32_t state = -1;     // its Occupied-kind mission's raw state (0..4)
    float pos[3] = {};
    float distM = 0.0f;     // from Jin, flat
    int encounters = 0;     // encounters with a roster within `camp`
    int rosters = 0;        // hostile rosters within `camp`
    int alarm = -1;         // the highest alarm of those encounters (-1: none)
    int alive = 0;          // undefeated members of the hostile rosters
    int total = 0;          // members of the hostile rosters
};

// Taken: the game shows it free now, and showed it occupied before (or its mission finished).
inline bool Liberation(const View& was, const View& now) {
    if (was.occupied == 1 && now.occupied == 0) return true;
    return (was.state == 2 || was.state == 3) && now.state == 4;
}

inline bool Reoccupation(const View& was, const View& now) {
    return was.occupied == 0 && now.occupied == 1;
}

inline float FlatMeters(const float a[3], const float b[3]) {
    const float dx = a[0] - b[0], dy = a[1] - b[1];
    return std::sqrt(dx * dx + dy * dy) / 100.0f;
}

inline std::string Name(const View& v) {
    char b[96];
    std::snprintf(b, sizeof(b), "%s 0x%016llX", KindName(v.kind), static_cast<unsigned long long>(v.key));
    return b;
}

inline const char* OccupiedText(int32_t o) {
    return o == 1 ? "OCCUPIED" : (o == 0 ? "free" : (o == -1 ? "no occupation" : "unread"));
}

inline std::string Line(const View& v) {
    char b[320];
    std::snprintf(b, sizeof(b),
                  "%s at (%.0f, %.0f, %.0f), %.0f m: %s (mission %s); %d encounter(s), %d "
                  "hostile roster(s), %d of %d Mongols undefeated; alarm %s",
                  Name(v).c_str(), v.pos[0], v.pos[1], v.pos[2], v.distM, OccupiedText(v.occupied),
                  TaskStateName(v.state), v.encounters, v.rosters, v.alive, v.total,
                  AlarmName(v.alarm));
    return b;
}

// --- The counter-attack ----------------------------------------------------------------------

inline constexpr uint64_t kLostAfterMs = 60000;  // Jin away this long: the fortress is lost
inline constexpr uint64_t kHeldAfterMs = 10000;  // the last wave down this long: held

enum class Step {
    None,   // nothing to do
    Wave,   // send a wave now
    Held,   // the counter-attack is beaten: the fortress is held
    Lost,   // Jin left it under attack: lost
};

inline const char* StepName(Step s) {
    switch (s) {
        case Step::Wave: return "wave";
        case Step::Held: return "HELD";
        case Step::Lost: return "LOST";
        default: return "none";
    }
}

struct Counter {
    bool active = false;
    uint64_t since = 0;      // taken at
    int sent = 0;            // waves sent (or logged, with probe)
    uint64_t lastWave = 0;
    uint64_t awaySince = 0;  // Jin beyond `hold` since (0: near)
    bool held = false, lost = false;

    void Start(uint64_t now) {
        *this = Counter();
        active = true;
        since = now;
    }
};

// One step of a fortress's counter-attack. `alive`: its garrison's undefeated Mongols now.
// Exploring is never punished: Jin leaving before the first wave only pauses it.
inline Step NextStep(Counter& c, uint64_t now, float distM, int alive, const Settings& s) {
    if (!c.active) return Step::None;
    if (distM > s.holdM) {
        if (!c.awaySince) c.awaySince = now;
        if (c.sent > 0 && now - c.awaySince >= kLostAfterMs) {
            c.active = false;
            c.lost = true;
            return Step::Lost;
        }
        return Step::None;
    }
    c.awaySince = 0;
    if (c.sent < s.waves) {
        const uint64_t due = c.sent == 0 ? c.since + s.delayMs : c.lastWave + s.gapMs;
        if (now < due) return Step::None;
        ++c.sent;
        c.lastWave = now;
        return Step::Wave;
    }
    if (alive <= 0 && now - c.lastWave >= kHeldAfterMs) {
        c.active = false;
        c.held = true;
        return Step::Held;
    }
    return Step::None;
}

// --- The tracker ----------------------------------------------------------------------------

enum class EventKind { Seen, Gone, Liberated, Reoccupied, Alarm, Garrison, Step };

inline const char* EventName(EventKind k) {
    switch (k) {
        case EventKind::Seen: return "near";
        case EventKind::Gone: return "out of range";
        case EventKind::Liberated: return "LIBERATED";
        case EventKind::Reoccupied: return "RE-OCCUPIED";
        case EventKind::Alarm: return "alarm";
        case EventKind::Garrison: return "garrison";
        case EventKind::Step: return "counter-attack";
        default: return "?";
    }
}

struct Event {
    EventKind kind = EventKind::Seen;
    uint64_t key = 0;
    int from = 0, to = 0;
    Step step = Step::None;
    int wave = 0;  // for a Wave step: its number (1..)
};

struct Record {
    View last;
    bool inRange = false;
    bool everInRange = false;
    bool freedChecked = false;  // `freed` looked at it once
    Counter counter;
};

class Tracker {
public:
    std::map<uint64_t, Record> forts;

    void Reset() { forts.clear(); }

    // One reading: the fortresses within `radius` now. Events in a stable order (by key).
    std::vector<Event> Update(uint64_t now, const std::vector<View>& inRange, const Settings& s) {
        std::vector<Event> out;
        std::set<uint64_t> seen;
        for (const View& v : inRange) {
            seen.insert(v.key);
            Record& r = forts[v.key];
            if (!r.inRange) {
                out.push_back({EventKind::Seen, v.key, 0, 0});
                if (r.everInRange) {
                    if (Liberation(r.last, v)) out.push_back({EventKind::Liberated, v.key, r.last.occupied, v.occupied});
                    if (Reoccupation(r.last, v)) out.push_back({EventKind::Reoccupied, v.key, 0, 1});
                }
            } else {
                if (Liberation(r.last, v)) {
                    out.push_back({EventKind::Liberated, v.key, r.last.occupied, v.occupied});
                    r.counter.Start(now);  // with probe its waves are only logged
                }
                if (Reoccupation(r.last, v)) {
                    out.push_back({EventKind::Reoccupied, v.key, 0, 1});
                    r.counter = Counter();
                }
                if (r.last.alarm != v.alarm) out.push_back({EventKind::Alarm, v.key, r.last.alarm, v.alarm});
                if (r.last.alive != v.alive || r.last.total != v.total) {
                    out.push_back({EventKind::Garrison, v.key, r.last.alive, v.alive});
                }
            }
            if (s.freed && !r.freedChecked) {
                r.freedChecked = true;
                if (v.occupied == 0 && !r.counter.active && !r.counter.held && !r.counter.lost) {
                    r.counter.Start(now);
                }
            }
            r.inRange = true;
            r.everInRange = true;
            r.last = v;
        }
        for (auto& [key, r] : forts) {
            if (r.inRange && !seen.count(key)) {
                r.inRange = false;
                out.push_back({EventKind::Gone, key, 0, 0});
            }
        }
        // The counter-attacks, near or not (Jin far away is what loses one).
        for (auto& [key, r] : forts) {
            if (!r.counter.active) continue;
            const float dist = r.inRange ? r.last.distM : 1.0e9f;
            const Step step = NextStep(r.counter, now, dist, r.last.alive, s);
            if (step != Step::None) {
                Event e{EventKind::Step, key, 0, 0, step, step == Step::Wave ? r.counter.sent : 0};
                out.push_back(e);
            }
        }
        return out;
    }
};

}  // namespace tsv::fortress
