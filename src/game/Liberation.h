#pragma once

// Liberation (Big Crunch 0.2b, "clear and free"; docs/LIBERATION.md): the pure rules. The game
// side is TerritoryGame.cpp, which also owns the territory book (Territory.h Global()), fills it
// from the game's map locations and keeps it in the mod's save folder.
//
// The loop:
//   1. Every territory starts occupied (the book's default; overrun.txt `camps` and fortress.txt
//      `reoccupy` put the game's own camps back, and now leave the ones the book holds freed).
//   2. Occupied -> Clearing when Jin is near (`clear` m) and its fight begins: a kill among the
//      Mongols standing in it, or the game's liberation mission turning Active.
//      Clearing -> Freed when the game completes its liberation mission (the game's own
//      liberation), or when every Mongol seen standing in it is down for 3 s. Clearing ->
//      Occupied when Jin rides off (`leave` m) before it falls.
//   3. A village (Town, MajorHub) whose region holds camps or fortresses is freed when none of
//      them is occupied any more; a village with none is cleared like a camp.
//   4. A freed place gets its people back: the game's own, let start again (LiberationPeople.h,
//      which overrun.txt `peds` and `pools` ask); `villagers` only logs what a spawn of our own
//      would add.
//
// No game or Windows code here (liberation_selftest).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "game/Territory.h"

namespace tsv::liberation {

using territory::Kind;
using territory::Place;
using territory::State;

// --- The game's location kinds (HERODESTK, data+0x90; Fortress.h KindName) ------------------

inline constexpr int32_t kTown = 0, kMajorHub = 2, kFarmstead = 3, kRoadblock = 4, kWarcamp = 5,
                         kCastle = 25;

// The kinds the book holds, and what each is to the war. False: not a territory.
inline bool KindOf(int32_t kind, Kind* out) {
    Kind k;
    switch (kind) {
        case kFarmstead:
        case kRoadblock:
        case kWarcamp: k = Kind::Camp; break;
        case kTown:
        case kMajorHub: k = Kind::Village; break;
        case kCastle: k = Kind::Fortress; break;
        default: return false;
    }
    if (out) *out = k;
    return true;
}

inline const char* KindText(Kind k) {
    switch (k) {
        case Kind::Camp: return "camp";
        case Kind::Village: return "village";
        case Kind::Fortress: return "fortress";
        default: return "place";
    }
}

// Held by Jin's side: the parts that would put the game's camps back, or garrison a town,
// leave these alone. Raided is still Jin's until the raid is lost (0.2c).
inline bool HeldByJin(State s) { return s == State::Freed || s == State::Raided; }
// Still the Mongols': counts against its region's village.
inline bool MongolHeld(State s) { return s == State::Occupied || s == State::Clearing || s == State::Lost; }

// --- liberation.txt ----------------------------------------------------------------------------

struct Settings {
    bool on = false;
    bool repopulate = true;   // freed villages: the game's villagers may start again near them
    bool villagers = false;   // log what a villager spawn of our own would add (not built)
    float clearM = 120.0f;    // Jin this near a place: its fight can begin
    float leaveM = 400.0f;    // Jin this far from a place being cleared: it goes back to occupied
    float campM = 80.0f;      // Mongols this near a place stand in it
    float regionM = 1500.0f;  // a camp belongs to the nearest village this near
    float townM = 250.0f;     // the ground of a freed place: people of no known place may stand there
    // LiberationPeople.h: how many of a freed place's own people come back, by its phase (a village
    // that is Thriving, and a camp that is Restored, have them all), and the friendly travellers on
    // the roads round it: within `roads` m of it, at most `road_groups` groups for each of the
    // game's friendly pools (never more than the game's own count).
    int peopleFreed = 50;
    int peopleRestored = 75;
    float roadsM = 400.0f;
    int roadGroups = 1;
    // docs/MACRO-LOOP.md 2.2: a place's garrison counted by its mission (the rosters whose task
    // word +0xD8 resolves to the place's liberation mission: CAMPS-AND-FORTRESSES.md "minimal
    // change" 1), not by every Mongol within reach. `by_distance` puts the old count back.
    bool byDistance = false;
    // MACRO-LOOP.md 1.2: the play-style verdicts on a fall (Unseen, Swift, Unbroken, Warband), their
    // banner and Unbroken's softening of a neighbour. `no_rewards`: none.
    bool rewards = true;
    float swiftS = 90.0f;     // Swift: the fall this soon after the first alarm (the relief clock's stand-in)
};

inline std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    return s;
}

// Words, any order (# starts a comment), case-blind: off, no_repopulate, villagers,
// clear <m>, leave <m>, camp <m>, region <m>, town <m>, by_distance, no_rewards, swift <s>,
// people_freed <%>, people_restored <%>, roads <m>, road_groups <n>, no_roads. An empty file is on
// with the defaults.
inline Settings Parse(const std::string& text, bool present, int* bad = nullptr) {
    Settings s;
    s.on = present;
    int unknown = 0;
    std::istringstream lines(text);
    std::string line;
    float* want = nullptr;
    float lo = 0, hi = 0;
    float freed = static_cast<float>(s.peopleFreed), restored = static_cast<float>(s.peopleRestored);
    float groups = static_cast<float>(s.roadGroups);
    while (std::getline(lines, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream words(line);
        std::string w;
        while (words >> w) {
            w = Lower(w);
            if (want) {
                char* end = nullptr;
                const double v = std::strtod(w.c_str(), &end);
                if (end && *end == '\0' && std::isfinite(v)) {
                    *want = static_cast<float>(std::clamp(v, static_cast<double>(lo), static_cast<double>(hi)));
                    want = nullptr;
                    continue;
                }
                ++unknown;  // a number was wanted: the word is read on its own below
                want = nullptr;
            }
            if (w == "off") {
                s.on = false;
            } else if (w == "on") {
                // the default
            } else if (w == "no_repopulate") {
                s.repopulate = false;
            } else if (w == "villagers") {
                s.villagers = true;
            } else if (w == "clear") {
                want = &s.clearM, lo = 20, hi = 1000;
            } else if (w == "leave") {
                want = &s.leaveM, lo = 50, hi = 3000;
            } else if (w == "camp") {
                want = &s.campM, lo = 10, hi = 500;
            } else if (w == "region") {
                want = &s.regionM, lo = 100, hi = 20000;
            } else if (w == "town") {
                want = &s.townM, lo = 20, hi = 2000;
            } else if (w == "by_distance") {
                s.byDistance = true;
            } else if (w == "no_rewards") {
                s.rewards = false;
            } else if (w == "swift") {
                want = &s.swiftS, lo = 20, hi = 600;
            } else if (w == "people_freed") {
                want = &freed, lo = 0, hi = 100;
            } else if (w == "people_restored") {
                want = &restored, lo = 0, hi = 100;
            } else if (w == "roads") {
                want = &s.roadsM, lo = 0, hi = 3000;
            } else if (w == "road_groups") {
                want = &groups, lo = 0, hi = 4;
            } else if (w == "no_roads") {
                s.roadsM = 0.0f;
            } else {
                ++unknown;
            }
        }
    }
    if (want) ++unknown;
    if (s.leaveM < s.clearM) s.leaveM = s.clearM;
    s.peopleFreed = static_cast<int>(freed + 0.5f);
    s.peopleRestored = std::max(s.peopleFreed, static_cast<int>(restored + 0.5f));  // never fewer than before
    s.roadGroups = static_cast<int>(groups + 0.5f);
    if (bad) *bad = unknown;
    return s;
}

inline std::string Describe(const Settings& s) {
    if (!s.on) return "off";
    char b[640];
    char people[200] = "stay empty (no_repopulate)";
    if (s.repopulate) {
        const int n = std::snprintf(people, sizeof(people), "get their own people back (%d%% when Freed, %d%% when "
                                    "Restored, then all)", s.peopleFreed, s.peopleRestored);
        if (s.roadsM > 0.0f && s.roadGroups > 0) {
            std::snprintf(people + n, sizeof(people) - static_cast<size_t>(n),
                          " and friendly travellers within %.0f m (%d group(s) a pool)", s.roadsM, s.roadGroups);
        } else {
            std::snprintf(people + n, sizeof(people) - static_cast<size_t>(n), ", no friendly travellers");
        }
    }
    char rewards[96] = "no play-style verdicts (no_rewards)";
    if (s.rewards) std::snprintf(rewards, sizeof(rewards), "play-style verdicts on a fall (Swift within %.0f s)", s.swiftS);
    std::snprintf(b, sizeof(b),
                  "on: clear %.0f m, leave %.0f m, camp %.0f m, region %.0f m; freed places %s, their "
                  "ground %.0f m%s; the garrison counted %s; %s",
                  s.clearM, s.leaveM, s.campM, s.regionM, people, s.townM,
                  s.villagers ? "; villagers: our own spawn logged only" : "",
                  s.byDistance ? "by distance (by_distance)" : "by mission (by distance where none is seen)", rewards);
    return b;
}

// --- The places --------------------------------------------------------------------------------

inline float FlatMeters(float ax, float ay, float bx, float by) {
    const float dx = ax - bx, dy = ay - by;
    return std::sqrt(dx * dx + dy * dy) / 100.0f;  // the game's units are cm
}

inline std::string NameOf(Kind k, int32_t gameKind, uint64_t id, const char* kindName) {
    char b[96];
    std::snprintf(b, sizeof(b), "%s %s 0x%llX", KindText(k), kindName ? kindName : "?",
                  static_cast<unsigned long long>(id));
    (void)gameKind;
    return b;
}

// Regions (the engine links no camp to a village: CRUNCH-OCCUPATION-RESEARCH.md 2, so the rule
// is ours): every village is a region of its own, numbered by its id's order (stable across
// loads); a camp or fortress belongs to the nearest village within `regionM`, else to none (-1).
inline void AssignRegions(std::vector<Place>* places, float regionM) {
    std::vector<size_t> villages;
    for (size_t i = 0; i < places->size(); ++i) {
        if ((*places)[i].kind == Kind::Village) villages.push_back(i);
    }
    std::sort(villages.begin(), villages.end(),
              [&](size_t a, size_t b) { return (*places)[a].id < (*places)[b].id; });
    for (size_t r = 0; r < villages.size(); ++r) (*places)[villages[r]].region = static_cast<int>(r);
    for (Place& p : *places) {
        if (p.kind == Kind::Village) continue;
        int best = -1;
        float bestM = regionM;
        for (size_t r = 0; r < villages.size(); ++r) {
            const Place& v = (*places)[villages[r]];
            const float m = FlatMeters(p.x, p.y, v.x, v.y);
            if (m <= bestM) {
                bestM = m;
                best = static_cast<int>(r);
            }
        }
        p.region = best;
    }
}

// How many camps and fortresses each region holds (region -> count).
inline std::map<int, int> RegionCamps(const std::vector<Place>& places) {
    std::map<int, int> n;
    for (const Place& p : places) {
        if (p.kind != Kind::Village && p.region >= 0) ++n[p.region];
    }
    return n;
}

// --- Clearing a place ----------------------------------------------------------------------------

// What the game side read of a place this tick.
struct Obs {
    float distM = 1.0e9f;   // from Jin, flat
    int mission = -1;       // its liberation (Occupied-kind) mission's raw state 0..4, -1 none
    int occupied = -9;      // OCCUPIED_STATE: 1, 0, -1 none, -9 unread
    int alive = -1;         // hostile fighters standing in it now, -1 not counted
};

// What the rules keep of a place between ticks (one load).
struct Watch {
    bool seen = false;       // a first reading was taken (its states are a baseline, not events)
    int mission = -1;
    int occupied = -9;
    int maxAlive = 0;        // the most Mongols seen standing in it while Jin was near
    uint64_t emptySince = 0; // when they were all down (0: not)
};

enum class Act : uint8_t { None, Clear, Free, Abandon };

struct Step {
    Act act = Act::None;
    const char* why = "";
};

inline constexpr int kMissionActive = 3, kMissionComplete = 4;
inline constexpr uint64_t kEmptyForMs = 3000;

// One place, one tick. `regionRule`: a village whose region holds camps (freed by the region,
// not by its own garrison). Updates `w`.
inline Step Decide(State s, bool regionRule, const Obs& o, Watch& w, const Settings& st, uint64_t now) {
    const bool inReach = o.distM <= st.clearM;
    const bool about = o.distM <= st.leaveM;
    // The game's own liberation: its mission completed, or the map turned it free, seen happen
    // (not a load's baseline) while Jin was about.
    const bool liberated =
        w.seen && about &&
        ((w.mission >= 0 && w.mission != kMissionComplete && o.mission == kMissionComplete) ||
         (w.occupied == 1 && o.occupied == 0));
    const bool activeNow = w.seen && o.mission == kMissionActive && w.mission != kMissionActive;
    int lastMax = w.maxAlive;
    if (o.alive >= 0 && inReach) w.maxAlive = std::max(w.maxAlive, o.alive);
    const bool kill = inReach && o.alive >= 0 && lastMax > 0 && o.alive < lastMax;
    w.seen = true;
    w.mission = o.mission;
    w.occupied = o.occupied;

    Step out;
    switch (s) {
        case State::Occupied:
        case State::Lost:
            if (liberated) {
                out = {Act::Free, "the game's liberation"};
            } else if (inReach && (kill || activeNow || (o.mission == kMissionActive && w.maxAlive > 0))) {
                out = {Act::Clear, kill ? "a Mongol fell in it" : "its liberation mission is active"};
                w.emptySince = 0;
            }
            break;
        case State::Clearing:
            if (liberated) {
                out = {Act::Free, "the game's liberation"};
                break;
            }
            if (!about) {
                out = {Act::Abandon, "Jin rode off before it fell"};
                w.maxAlive = 0;
                w.emptySince = 0;
                break;
            }
            if (!regionRule && o.alive == 0 && w.maxAlive > 0 && inReach) {
                if (!w.emptySince) w.emptySince = now ? now : 1;
                if (now - w.emptySince >= kEmptyForMs) out = {Act::Free, "its garrison is dead"};
            } else if (o.alive > 0) {
                w.emptySince = 0;
            }
            break;
        default:
            break;
    }
    return out;
}

// The villages the region rule frees now: occupied (or being cleared, or lost), with at least
// one camp or fortress in their region and none of them still the Mongols'. With `counts`, how
// many camps each freed one had.
inline std::vector<uint64_t> VillagesToFree(const std::vector<Place>& places, std::map<uint64_t, int>* counts = nullptr) {
    std::map<int, int> total, held;
    for (const Place& p : places) {
        if (p.kind == Kind::Village || p.region < 0) continue;
        ++total[p.region];
        if (MongolHeld(p.state)) ++held[p.region];
    }
    std::vector<uint64_t> out;
    for (const Place& p : places) {
        if (p.kind != Kind::Village || !MongolHeld(p.state) || p.region < 0) continue;
        const auto t = total.find(p.region);
        if (t == total.end() || t->second == 0 || held[p.region] > 0) continue;
        out.push_back(p.id);
        if (counts) (*counts)[p.id] = t->second;
    }
    return out;
}

// --- The garrison: by mission, else by distance (MACRO-LOOP.md 2.2) ---------------------------------
//
// The game side reads, once a tick, every roster with a hostile fighter standing and resolves its
// task word to its mission (FortressGame.h GarrisonsByMission). A place's garrison is the rosters of
// its own liberation mission (the book's id). The reading can be incomplete (more rosters than it
// keeps, or the code not this build's): then a mission's absence says nothing.
enum class Count : uint8_t {
    ByMission,    // its mission's rosters stand: they are the garrison
    MissionDead,  // none of them stands now, and they were seen this load: the garrison is down
    ByDistance,   // its mission was never seen with a roster (unstreamed, a town's): the old count
    Unknown,      // the reading is incomplete and its mission is not in it: not counted this tick
};

inline const char* CountName(Count c) {
    switch (c) {
        case Count::ByMission: return "by mission";
        case Count::MissionDead: return "by mission (all down)";
        case Count::ByDistance: return "by distance";
        case Count::Unknown: return "not counted (the reading is incomplete)";
    }
    return "?";
}

// `missionRosters`: the place's mission's rosters with a fighter standing in this reading;
// `seenByMission`: some were seen earlier this load.
inline Count CountBy(bool byDistanceWord, bool readingReady, bool readingComplete, int missionRosters,
                     bool seenByMission) {
    if (byDistanceWord || !readingReady) return Count::ByDistance;
    if (missionRosters > 0) return Count::ByMission;
    if (!readingComplete) return seenByMission ? Count::Unknown : Count::ByDistance;
    return seenByMission ? Count::MissionDead : Count::ByDistance;
}

// --- Play-style verdicts on a fall (MACRO-LOOP.md 1.2) ------------------------------------------------
//
// One attempt on a place: a stint begins at each Occupied -> Clearing; the deaths at the place are
// kept from its first stint of the session until it falls. On the fall:
//   Unseen   nobody raised the alarm (the place's encounters never reached Alarmed) and nobody
//            SPOTTED the onryō (the relief director's report, WP3, when it is in);
//   Swift    they knew (Alarmed) and it fell before any relief arrived and within `swift` s of the
//            first alarm (the stand-in for the relief clock until WP3's director reports arrivals);
//   Unbroken no death of the onryō at it this session;
//   Warband  followers came (WP6) and none was lost.
struct Attempt {
    bool open = false;          // a stint is under way (or ended in the fall)
    uint64_t startMs = 0;       // this stint's start
    int maxAlarm = -1;          // the highest alarm of its encounters read this stint (-1 never read)
    uint64_t alarmedMs = 0;     // the first Alarmed (2+) this stint
    bool spotted = false;       // SPOTTED this stint (WP3)
    bool reliefArrived = false; // relief arrived this stint (WP3)
    int deaths = 0;             // the onryō's deaths at it this session
    int party = 0;              // followers in the party at its start (WP6)
    int followersLost = 0;      // followers lost at it (WP6)
};

inline void BeginStint(Attempt& a, uint64_t nowMs) {
    a.open = true;
    a.startMs = nowMs ? nowMs : 1;
    a.maxAlarm = -1;
    a.alarmedMs = 0;
    a.spotted = false;
    a.reliefArrived = false;
}

inline void NoteAlarm(Attempt& a, int alarm, uint64_t nowMs) {
    if (!a.open || alarm < 0 || alarm > 3) return;
    if (alarm > a.maxAlarm) a.maxAlarm = alarm;
    if (alarm >= 2 && !a.alarmedMs) a.alarmedMs = nowMs ? nowMs : 1;
}

struct Verdict {
    bool judged = false;  // the fall had a stint to judge (a fight seen)
    bool unseen = false, swift = false, unbroken = false, warband = false;
    int Count() const { return unseen + swift + unbroken + warband; }
};

inline Verdict Judge(const Attempt& a, uint64_t fellMs, float swiftS) {
    Verdict v;
    if (!a.open) return v;
    v.judged = true;
    v.unseen = !a.spotted && a.maxAlarm >= 0 && a.maxAlarm < 2;
    v.swift = a.alarmedMs && !a.reliefArrived && fellMs >= a.alarmedMs &&
              fellMs - a.alarmedMs <= static_cast<uint64_t>(swiftS * 1000.0f);
    v.unbroken = a.deaths == 0;
    v.warband = a.party > 0 && a.followersLost == 0;
    return v;
}

// "Unseen, Unbroken" (empty: none earned).
inline std::string VerdictText(const Verdict& v) {
    std::string t;
    const auto add = [&](bool on, const char* w) {
        if (on) t += (t.empty() ? "" : ", ") + std::string(w);
    };
    add(v.unseen, "Unseen");
    add(v.swift, "Swift");
    add(v.unbroken, "Unbroken");
    add(v.warband, "Warband");
    return t;
}

// The ink banner of a fall: "Farmstead freed: Unseen, Unbroken" (player-facing, short).
inline std::string FallBanner(const std::string& shortName, const Verdict& v) {
    const std::string t = VerdictText(v);
    return shortName + " freed" + (t.empty() ? std::string() : ": " + t);
}

// What a fall leaves for the rest of the loop (the loot and supplies of Unseen and Swift: WP2 and
// WP4; Warband's veterancy: WP6). Unbroken's neighbour is softened here (FortressReact.h
// UnbrokenTarget).
struct Fall {
    uint64_t id = 0;
    std::string name;
    Kind kind = Kind::Other;
    int fortBefore = 0;   // its fortify level when it fell (it goes to 0)
    Verdict verdict;
    uint64_t atMs = 0;
};

// --- The book's file ------------------------------------------------------------------------------

// Every known place back to occupied (Book::Load of this text): a save with no book of its own.
inline std::string ResetText(const std::vector<Place>& places) {
    std::ostringstream o;
    o << "territory 1\n";
    for (const Place& p : places) o << p.id << " occupied 0 0 0\n";
    return o.str();
}

// A game slot's name (auto.sav, manual_0001.sav) as the stem of the book's file beside it:
// letters, digits, '_' and '-' only; empty when nothing is left.
inline std::string SlotStem(const std::string& slot) {
    std::string s = slot;
    if (s.size() > 4 && Lower(s.substr(s.size() - 4)) == ".sav") s.resize(s.size() - 4);
    std::string out;
    for (char c : s) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                        c == '-';
        out.push_back(ok ? c : '_');
    }
    if (out.size() > 64) out.resize(64);
    return out;
}

// Where a load's book comes from.
enum class Source : uint8_t {
    Keep,      // the book in memory (fast travel, a death without a slot read)
    SlotFile,  // the file beside the slot the game just read
    Current,   // the last book written (no slot feed: equipment's save hooks are not in)
    Fresh,     // every place occupied (a new game: no slot read before the first load)
};

inline const char* SourceText(Source s) {
    switch (s) {
        case Source::Keep: return "kept in memory";
        case Source::SlotFile: return "the read slot's book";
        case Source::Current: return "the last book written";
        case Source::Fresh: return "a fresh book (every place occupied)";
    }
    return "?";
}

// `titleBefore`: the load before this one was the title world. The title reads the last save's slot
// for itself, and "Continue" reads one again, but a new game reads none (bout 254: one read, for the
// title, then the new game): its book is a fresh one, not the last save's. Without this a new game
// kept the places the last save had freed.
inline Source ChooseSource(bool feedHooked, bool slotReadSinceLastLoad, bool firstLoad, bool titleBefore = false) {
    if (feedHooked && slotReadSinceLastLoad) return Source::SlotFile;
    if (feedHooked && titleBefore) return Source::Fresh;
    if (!feedHooked) return firstLoad ? Source::Current : Source::Keep;
    return firstLoad ? Source::Fresh : Source::Keep;
}

// Writes wait until the book has been quiet this long (a fight frees several places at once).
struct Debounce {
    uint64_t dirtyAt = 0;
    bool dirty = false;
    void Mark(uint64_t now) {
        dirty = true;
        dirtyAt = now;
    }
    bool Due(uint64_t now, uint64_t quietMs) const { return dirty && now - dirtyAt >= quietMs; }
    void Done() { dirty = false; }
};

// One log line per key at most every `gapMs`.
class RateLimit {
public:
    bool Allow(uint64_t key, uint64_t now, uint64_t gapMs) {
        auto it = last_.find(key);
        if (it != last_.end() && now - it->second < gapMs) return false;
        last_[key] = now;
        return true;
    }

private:
    std::map<uint64_t, uint64_t> last_;
};

// A count of the book's places by state, for the log.
inline std::string Tally(const std::vector<Place>& places) {
    int n[5] = {};
    for (const Place& p : places) ++n[static_cast<int>(p.state)];
    char b[160];
    std::snprintf(b, sizeof(b), "%d occupied, %d clearing, %d freed, %d raided, %d lost", n[0], n[1], n[2], n[3],
                  n[4]);
    return b;
}

}  // namespace tsv::liberation
