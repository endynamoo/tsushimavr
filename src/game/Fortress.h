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
// down again: HELD. Jin away for a minute with the counter-attack under way: LOST (re-occupied,
// see "Re-occupation" below). With `probe` the counter-attack is only logged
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
//
// Re-occupation (for testing: the same camp fought over and over; the research in
// docs/FORTRESS.md, "Re-occupation"). A fortress is free when its Occupied-kind mission is
// Complete; it reads occupied again when that mission is back in play and its NotOccupied
// (Ambient) mission is not. These words CHANGE THE GAME'S TASK GRAPH, which the game saves:
//   reoccupy       once per load: every liberated camp (Farmstead, Roadblock, Warcamp whose
//                  liberation mission is a camp mission, MSNK 20..22) is put back: its
//                  liberation mission requested Available, then its Ambient mission
//                  Unavailable. Towns and castles have story or side-tale missions: never.
//                  Each change is written to fortress_changes.txt in the game folder.
//   always         (implies reoccupy) also re-occupy a camp again once it is freed: `again`
//                  seconds after, or as soon as Jin is `away` from it (after any counter-attack)
//   again <s>      (120; 10..3600)
//   away <m>       (200; 50..2000)
//   skip <id>...   never these Occupied-kind task ids (hex 0x... as the log writes them)
//   restore        once per load: put back what fortress_changes.txt records (reoccupy and
//                  always do nothing while it is there)
//   camps          read only: after each load and on Ctrl+F11, log the camp catalogue (every
//                  streamed-in encampment by its mission, Camps.h; docs/CAMPS-AND-FORTRESSES.md)
//                  and the camp Jin stands in
// A LOST fortress (counter-attack for real) is re-occupied the same way. With `probe` all of
// it is only logged ("would").

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "game/IkiGate.h"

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

// What an encounter's alarm and member list read as. NotStarted: alarm -1, what both constructors
// write (+0xA3C616, +0xA3C750) and what the encounter's first update turns into 0 (+0xA63301), so an
// encounter that is made but has never run [static]. It holds nobody and is not a wrong read: until
// 12-22 it was counted as one ("67 of 157 encounters do not read as expected", 67 in every bout).
enum class EncounterRead { Ok, NotStarted, Odd };
inline EncounterRead JudgeEncounter(int32_t alarm, int32_t count, bool listOk, int most) {
    if (alarm < -1 || alarm > 3 || count < 0 || count > most || (count > 0 && !listOk)) return EncounterRead::Odd;
    return alarm == -1 ? EncounterRead::NotStarted : EncounterRead::Ok;
}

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
    bool reoccupy = false;    // re-occupy liberated camps once per load
    bool always = false;      // and again after each liberation
    bool restore = false;     // put back fortress_changes.txt (wins over reoccupy)
    uint32_t againMs = 120000;
    float awayM = 200.0f;
    std::set<uint64_t> skip;  // Occupied-kind task ids never re-occupied
    bool camps = false;       // the read-only camp catalogue probe (Camps.h) after each load and on Ctrl+F11

    bool IsFort(int32_t kind) const { return kinds.empty() ? DefaultFortKind(kind) : kinds.count(kind) > 0; }
    // The counter-attack is sent for real (else its waves are only logged).
    bool Sends() const { return counter && !probe; }
    // Re-occupation for real: once per load (and, with always, after each liberation).
    bool Reoccupies() const { return reoccupy && !restore && !probe; }
    bool Repeats() const { return always && Reoccupies(); }
    // A LOST fortress is re-occupied (the counter-attack is for real and nothing is restoring).
    bool LostReoccupies() const { return Sends() && !restore; }
    bool Restores() const { return restore && !probe; }
};

inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// The file's text (present = the file is there); `bad` gets the words not understood.
inline Settings Parse(const std::string& text, bool present, int* bad = nullptr) {
    Settings s;
    s.on = present;
    bool sawProbe = false;
    int unknown = 0;
    bool sawWrite = false;  // reoccupy, always or restore: the file changes the game
    enum class Want { None, Radius, Camp, Hold, Delay, Gap, Waves, Size, Kinds, Again, Away, Skip } want = Want::None;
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
            if (want == Want::Skip) {
                // Task ids: hex (0x...) as the log writes them, or decimal.
                const bool hex = word.size() > 2 && word[0] == '0' && word[1] == 'x';
                char* end = nullptr;
                const unsigned long long id = std::strtoull(word.c_str() + (hex ? 2 : 0), &end, hex ? 16 : 10);
                const bool digits = word.size() > (hex ? 2u : 0u) && end && *end == '\0';
                if (digits) {
                    s.skip.insert(static_cast<uint64_t>(id));
                    continue;
                }
                want = Want::None;  // a word: the list ends, the word is read below
            }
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
                    case Want::Again: s.againMs = static_cast<uint32_t>(Clamp(v, 10.0f, 3600.0f) * 1000.0f + 0.5f); break;
                    case Want::Away: s.awayM = Clamp(v, 50.0f, 2000.0f); break;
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
            } else if (word == "reoccupy" || word == "re-occupy") {
                s.reoccupy = true;
                sawWrite = true;
            } else if (word == "always") {
                s.reoccupy = true;
                s.always = true;
                sawWrite = true;
            } else if (word == "restore") {
                s.restore = true;
                sawWrite = true;
            } else if (word == "again") {
                want = Want::Again;
            } else if (word == "away") {
                want = Want::Away;
            } else if (word == "skip") {
                want = Want::Skip;
            } else if (word == "camps") {
                s.camps = true;  // read only: does not change probe
            } else {
                ++unknown;
            }
        }
        if (want != Want::Kinds && want != Want::Skip) want = Want::None;
    }
    // Log only unless the file asks for something that changes the game (the counter-attack,
    // re-occupation or restore) and does not also say probe.
    s.probe = sawProbe || (!s.counter && !sawWrite);
    if (bad) *bad = unknown;
    return s;
}

inline std::string Describe(const Settings& s) {
    char b[640];
    std::snprintf(b, sizeof(b),
                  "%s%s%s%s: fortresses within %.0f m, garrison within %.0f m, hold within %.0f "
                  "m; counter-attack %d wave(s) of %d, the first %.0f s after the liberation, "
                  "then every %.0f s%s",
                  s.on ? "on" : "off", s.probe ? ", probe (log only)" : "",
                  s.Sends() ? ", COUNTER-ATTACKS for real" : (s.counter ? ", counter (logged only)" : ""),
                  s.freed ? ", freed (already-free fortresses count as just taken)" : "", s.radiusM,
                  s.campM, s.holdM, s.waves, s.size, s.delayMs / 1000.0, s.gapMs / 1000.0,
                  s.alarm ? ", raising the alarm" : ", no alarm");
    std::string out = b;
    if (s.restore) {
        out += s.Restores() ? "; RESTORE what fortress_changes.txt records (once per load; reoccupy is off)"
                            : "; restore (probe: logged only)";
    } else if (s.reoccupy) {
        out += s.Reoccupies() ? "; RE-OCCUPY liberated camps once per load"
                              : "; would re-occupy liberated camps once per load (probe)";
        if (s.always) {
            std::snprintf(b, sizeof(b), ", and again %.0f s after each liberation or once Jin is %.0f m away",
                          s.againMs / 1000.0, s.awayM);
            out += b;
        }
        if (!s.skip.empty()) out += ", " + std::to_string(s.skip.size()) + " task(s) skipped";
    }
    if (s.counter && !s.restore) {
        out += s.LostReoccupies() ? "; a LOST fortress is re-occupied" : "; a LOST fortress would be re-occupied";
    }
    if (s.camps) out += "; camps: the camp catalogue after each load and on Ctrl+F11 (read only)";
    return out;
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
    // A raid's counter-attack (raids.txt, Raids.h, docs/RAIDS.md): its own numbers, sent at once
    // (no delay), for real when `raidReal` whatever fortress.txt says; LOST is the raid's to
    // answer (no retake event from here).
    bool raid = false;
    bool raidReal = false;
    int raidWaves = 2, raidSize = 4;
    uint32_t raidGapMs = 30000;
    float raidHoldM = 150.0f;

    void Start(uint64_t now) {
        *this = Counter();
        active = true;
        since = now;
    }

    void StartRaid(uint64_t now, bool real, int waves, int size, uint32_t gapMs, float holdM) {
        Start(now);
        raid = true;
        raidReal = real;
        raidWaves = waves < 1 ? 1 : (waves > 5 ? 5 : waves);
        raidSize = size < 1 ? 1 : (size > 8 ? 8 : size);
        raidGapMs = gapMs < 5000 ? 5000 : gapMs;
        raidHoldM = holdM < 30.0f ? 30.0f : holdM;
    }
};

// The settings a counter-attack runs by: fortress.txt's, or a raid's own numbers.
inline Settings ForCounter(const Settings& s, const Counter& c) {
    if (!c.raid) return s;
    Settings r = s;
    r.counter = true;
    r.probe = !c.raidReal;
    r.alarm = true;
    r.waves = c.raidWaves;
    r.size = c.raidSize;
    r.delayMs = 0;
    r.gapMs = c.raidGapMs;
    r.holdM = c.raidHoldM;
    return r;
}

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

// --- Re-occupation ---------------------------------------------------------------------------
//
// From the owner's dumps (occupation_dump_1..40) and a read-only look at the running game on
// 2026-12-08 (docs/FORTRESS.md, "Re-occupation"):
//  - OCCUPIED_STATE (+0x962080) takes the location's "current" occupation mission, the one of
//    its NotOccupied (+0x1C0) and Occupied (+0x1C8) missions with the most active raw state
//    (Active 3 > Available 2 > Locked 1 > Complete 4 > Unavailable 0; a tie goes to the
//    Occupied one, +0x963760), and reads 1 (occupied) when that is the Occupied-kind mission and
//    it is not Complete, 0 (free) when it is Complete or is the NotOccupied one.
//  - A liberated camp reads: Occupied-kind mission Complete (4), NotOccupied mission (an
//    Ambient one, MSNK 23) Available or Active, or none (most roadblocks). An occupied one:
//    Occupied-kind mission not Complete, NotOccupied mission Unavailable or none.
//  - A task node's mission kind (MSNK) is the int at +0x40: Warcamp 20, Farmstead 21, Roadblock
//    22 for all 55 camps; the towns' and castles' occupation missions are Gold (the story),
//    GoldNoXp or Silver (side tales): never touched.
// So re-occupying a camp = request its Occupied-kind mission Available (1), then (once that
// took) its Ambient mission Unavailable (0), through the graph's own request (+0x6C2520) on its
// runtime task. Whether the game then brings the garrison back is what the first run shows.

inline constexpr int32_t kMsnkGold = 0, kMsnkSilver = 8, kMsnkWarcamp = 20, kMsnkFarmstead = 21,
                         kMsnkRoadblock = 22, kMsnkAmbient = 23;

// MSNK (reflection type 0x230): mission kinds, the names from the enum at +0x17C00B0.
inline const char* MissionKindName(int32_t k) {
    static const char* const kNames[] = {
        "Gold", "GoldIntro", "GoldNoXp", "GoldIshikawa", "GoldKenji", "GoldMasako", "GoldNorio",
        "GoldYuna", "Silver", "SilverIshikawa", "SilverKenji", "SilverMasako", "SilverNorio",
        "SilverTenzo", "SilverYuna", "SilverYuriko", "SilverHutBuilder", "Bronze", "Legends",
        "LegendaryItem", "Warcamp", "Farmstead", "Roadblock", "Ambient", "Collectible",
        "CollectibleGroup", "SystemicCompletable", "SystemicRepeatable", "Test", "Environment",
        "Duel", "Lighthouse", "Shrine", "Memory"};
    return k >= 0 && k < static_cast<int32_t>(sizeof(kNames) / sizeof(kNames[0])) ? kNames[k] : "?";
}

// The camp mission a location kind must carry to be re-occupied (-1: never, e.g. towns,
// castles and every activity).
inline int32_t CampMissionKind(int32_t kind) {
    switch (kind) {
        case kWarcamp: return kMsnkWarcamp;
        case kFarmstead: return kMsnkFarmstead;
        case kRoadblock: return kMsnkRoadblock;
        default: return -1;
    }
}

// What the state request takes (+0x6C2520's third argument).
inline constexpr int kReqUnavailable = 0, kReqAvailable = 1, kReqComplete = 2;

// The request that puts a task back in the raw state it had (Locked, Available and Active all
// come back as Available: the game starts or locks it itself).
inline int RequestFor(int32_t raw) {
    if (raw == 4) return kReqComplete;
    if (raw >= 1 && raw <= 3) return kReqAvailable;
    return kReqUnavailable;
}

// A raw state that a request has taken.
inline bool StateTook(int request, int32_t raw) {
    if (request == kReqComplete) return raw == 4;
    if (request == kReqAvailable) return raw >= 1 && raw <= 3;
    return raw == 0;
}

// One of a fortress's occupation missions, as the game side reads it.
struct TaskSlot {
    bool set = false;      // the location has it
    bool read = false;     // its node read
    uint64_t id = 0;       // the node's id (the dump's task id)
    int32_t msnk = -1;     // node+0x40
    int32_t state = -1;    // raw (0..4)
    bool graphOk = false;  // its runtime task was found and checked (what the request takes)
};

struct Candidate {
    uint64_t key = 0;       // its Occupied-kind task id
    int32_t kind = -1;      // HERODESTK
    int32_t occupied = -1;  // OCCUPIED_STATE (-9 unread)
    TaskSlot occ, notOcc;
    bool shared = false;       // another location registers the same Occupied-kind task
    bool sameAsOther = false;  // its Occupied-kind task is also its NotOccupied or replay one
    float pos[3] = {};
};

enum class ReWhy {
    Reoccupy,        // liberated: put back
    NotFort,         // not a fortress kind (fox dens, haiku, shrines...)
    StoryOrActivity, // its mission is not this kind's camp mission (towns, castles, activities)
    NoTask,          // no Occupied-kind mission
    Unreadable,      // a task or the map's state did not read
    Occupied,        // occupied already (its liberation not complete)
    NeverLiberated,  // free, but its liberation mission never ran (the story freed it)
    OddAmbient,      // its NotOccupied mission is in play and is not an Ambient one
    NoGraphTask,     // a runtime task not found or not as expected
    Shared,          // shared with another location, or with its own other slots
    Skipped,         // in `skip`
    Iki,             // an Iki camp: never (its rules start the Iki expansion; IkiGate.h)
    Count,
};

inline const char* ReWhyText(ReWhy w) {
    switch (w) {
        case ReWhy::Reoccupy: return "liberated: re-occupied";
        case ReWhy::NotFort: return "not a fortress kind";
        case ReWhy::StoryOrActivity: return "not a camp mission (story, side tale or activity): never";
        case ReWhy::NoTask: return "no Occupied-kind mission";
        case ReWhy::Unreadable: return "not read for sure: left";
        case ReWhy::Occupied: return "occupied already";
        case ReWhy::NeverLiberated: return "free without its liberation (the story's): left";
        case ReWhy::OddAmbient: return "its NotOccupied mission is not an Ambient one: left";
        case ReWhy::NoGraphTask: return "its graph task not found as expected: left";
        case ReWhy::Shared: return "shared with another location or slot: left";
        case ReWhy::Skipped: return "in 'skip'";
        case ReWhy::Iki: return "an Iki camp: never (its rules start the Iki expansion)";
        default: return "?";
    }
}

struct RePlan {
    ReWhy why = ReWhy::NoTask;
    bool occ = false;     // request its Occupied-kind mission Available
    bool notOcc = false;  // then its NotOccupied mission Unavailable
};

// Whether and how to re-occupy one fortress. Only camps (Farmstead, Roadblock, Warcamp) whose
// Occupied-kind mission is that kind's camp mission and Complete; anything not read for sure
// is left.
inline RePlan PlanReoccupy(const Candidate& c, const Settings& s) {
    const auto leave = [](ReWhy w) {
        RePlan p;
        p.why = w;
        return p;
    };
    RePlan p;
    if (!s.IsFort(c.kind)) return leave(ReWhy::NotFort);
    if (!c.occ.set) return leave(ReWhy::NoTask);
    if (!c.occ.read || c.occ.state < 0 || c.occ.state > 4) return leave(ReWhy::Unreadable);
    if (CampMissionKind(c.kind) < 0 || c.occ.msnk != CampMissionKind(c.kind)) {
        return leave(ReWhy::StoryOrActivity);
    }
    if (s.skip.count(c.key)) return leave(ReWhy::Skipped);
    if (ikigate::Camp(c.key) || ikigate::Camp(c.occ.id)) return leave(ReWhy::Iki);
    if (c.shared || c.sameAsOther) return leave(ReWhy::Shared);
    if (c.occ.state != 4) return leave(c.occupied == 0 ? ReWhy::NeverLiberated : ReWhy::Occupied);
    if (c.occupied != 0) return leave(ReWhy::Unreadable);  // Complete, yet not free on the map
    if (c.notOcc.set) {
        if (!c.notOcc.read || c.notOcc.state < 0 || c.notOcc.state > 4) return leave(ReWhy::Unreadable);
        if (c.notOcc.state == 2 || c.notOcc.state == 3) {
            if (c.notOcc.msnk != kMsnkAmbient) return leave(ReWhy::OddAmbient);
            p.notOcc = true;
        }
    }
    if (!c.occ.graphOk || (p.notOcc && !c.notOcc.graphOk)) {
        p.notOcc = false;
        return leave(ReWhy::NoGraphTask);
    }
    p.occ = true;
    p.why = ReWhy::Reoccupy;
    return p;
}

// `always`: a freed camp waits to be re-occupied.
enum class RetakeWhy { Timer = 0, Away = 1, Lost = 2 };

inline const char* RetakeWhyText(int w) {
    switch (w) {
        case 0: return "freed long enough";
        case 1: return "Jin rode away";
        case 2: return "LOST";
        default: return "?";
    }
}

struct Repeat {
    bool armed = false;
    uint64_t since = 0;  // freed at (or its counter-attack's end)
    int count = 0;       // retakes this session

    void Arm(uint64_t now) {
        armed = true;
        since = now;
    }
};

// True once a freed camp is due: `again` after it was freed, or Jin `away` from it. Never while
// its counter-attack runs: that loop decides first, and the wait starts at its end.
inline bool RepeatDue(Repeat& r, uint64_t now, float distM, bool counterActive, const Settings& s, RetakeWhy* why) {
    if (!r.armed) return false;
    if (counterActive) {
        r.since = now;
        return false;
    }
    if (distM >= s.awayM) {
        *why = RetakeWhy::Away;
    } else if (now - r.since >= s.againMs) {
        *why = RetakeWhy::Timer;
    } else {
        return false;
    }
    r.armed = false;
    ++r.count;
    return true;
}

// --- fortress_changes.txt: what was changed, to put it back ------------------------------------
//
// One line a change, appended by the mod in the game folder:
//   change occupied 0x<task> from <raw> to <request> fort 0x<key> kind <k> at <x> <y> <z>
//   change not_occupied 0x<task> from <raw> to <request> fort 0x<key> kind <k> at <x> <y> <z>
//   restored occupied 0x<task> to <request>
// `restore` requests each task back to the state its first change since its last restore
// found.

inline constexpr const char kChangesHeader[] =
    "# TsushimaVR fortress_changes.txt: what fortress.txt's reoccupy changed in the game's task\n"
    "# graph (and so in the save once the game saves). Put `restore` in fortress.txt to put it back.\n";

inline std::string ChangeLine(bool occupiedRole, uint64_t task, int32_t fromRaw, int request,
                              uint64_t fort, int32_t kind, const float pos[3]) {
    char b[256];
    std::snprintf(b, sizeof(b), "change %s 0x%016llX from %d to %d fort 0x%016llX kind %d at %.0f %.0f %.0f",
                  occupiedRole ? "occupied" : "not_occupied", static_cast<unsigned long long>(task),
                  fromRaw, request, static_cast<unsigned long long>(fort), kind, pos[0], pos[1], pos[2]);
    return b;
}

inline std::string RestoredLine(bool occupiedRole, uint64_t task, int request) {
    char b[128];
    std::snprintf(b, sizeof(b), "restored %s 0x%016llX to %d", occupiedRole ? "occupied" : "not_occupied",
                  static_cast<unsigned long long>(task), request);
    return b;
}

struct RestoreItem {
    bool occupiedRole = true;
    uint64_t task = 0;
    uint64_t fort = 0;
    int32_t fromRaw = -1;
    int request = kReqUnavailable;  // RequestFor(fromRaw)
};

// What `restore` puts back: per task, the first change since its last restore. The Occupied-kind
// missions first (their camps freed again), then the Ambient ones.
inline std::vector<RestoreItem> PlanRestore(const std::string& text, int* bad = nullptr) {
    std::map<std::pair<bool, uint64_t>, RestoreItem> open;
    std::vector<std::pair<bool, uint64_t>> order;
    int unknown = 0;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> w;
        for (size_t i = 0; i < line.size();) {
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
            size_t e = i;
            while (e < line.size() && line[e] != ' ' && line[e] != '\t') ++e;
            if (e > i) w.push_back(line.substr(i, e - i));
            i = e;
        }
        const auto hex = [](const std::string& word, uint64_t* out) {
            if (word.size() < 3 || word[0] != '0' || (word[1] != 'x' && word[1] != 'X')) return false;
            char* stop = nullptr;
            *out = std::strtoull(word.c_str() + 2, &stop, 16);
            return stop && *stop == '\0';
        };
        uint64_t task = 0, fort = 0;
        bool ok = false;
        if (w.size() >= 3 && hex(w[2], &task)) {
            const std::string& v = w[0];
            const std::string& r = w[1];
            const bool roleOk = r == "occupied" || r == "not_occupied";
            const std::pair<bool, uint64_t> k{r == "occupied", task};
            const int from = w.size() >= 5 && w[3] == "from" && w[4].size() == 1 ? w[4][0] - '0' : -1;
            if (roleOk && v == "change" && w.size() >= 9 && w[5] == "to" && w[7] == "fort" && hex(w[8], &fort) &&
                from >= 0 && from <= 4) {
                ok = true;
                if (!open.count(k)) {
                    RestoreItem item;
                    item.occupiedRole = k.first;
                    item.task = k.second;
                    item.fort = fort;
                    item.fromRaw = from;
                    item.request = RequestFor(from);
                    open[k] = item;
                    order.push_back(k);
                }
            } else if (roleOk && v == "restored") {
                ok = true;
                open.erase(k);
            }
        }
        if (!ok) ++unknown;
    }
    std::vector<RestoreItem> out;
    for (int pass = 0; pass < 2; ++pass) {
        for (const auto& k : order) {
            const auto it = open.find(k);
            if (it == open.end() || it->second.occupiedRole != (pass == 0)) continue;
            out.push_back(it->second);
            open.erase(it);
        }
    }
    if (bad) *bad = unknown;
    return out;
}

// --- The tracker ----------------------------------------------------------------------------

enum class EventKind { Seen, Gone, Liberated, Reoccupied, Alarm, Garrison, Step, Retake };

inline const char* EventName(EventKind k) {
    switch (k) {
        case EventKind::Seen: return "near";
        case EventKind::Gone: return "out of range";
        case EventKind::Liberated: return "LIBERATED";
        case EventKind::Reoccupied: return "RE-OCCUPIED";
        case EventKind::Alarm: return "alarm";
        case EventKind::Garrison: return "garrison";
        case EventKind::Step: return "counter-attack";
        case EventKind::Retake: return "retake";
        default: return "?";
    }
}

struct Event {
    EventKind kind = EventKind::Seen;
    uint64_t key = 0;
    int from = 0, to = 0;  // for a Retake: from is its RetakeWhy
    Step step = Step::None;
    int wave = 0;  // for a Wave step: its number (1..)
    bool raid = false;  // a Step of a raid's counter-attack
};

struct Record {
    View last;
    bool inRange = false;
    bool everInRange = false;
    bool freedChecked = false;  // `freed` looked at it once
    Counter counter;
    Repeat repeat;  // `always`: re-occupy it again once freed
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
                    if (Liberation(r.last, v)) {
                        out.push_back({EventKind::Liberated, v.key, r.last.occupied, v.occupied});
                        if (s.always && !s.restore) r.repeat.Arm(now);
                    }
                    if (Reoccupation(r.last, v)) {
                        out.push_back({EventKind::Reoccupied, v.key, 0, 1});
                        r.repeat.armed = false;
                    }
                }
            } else {
                if (Liberation(r.last, v)) {
                    out.push_back({EventKind::Liberated, v.key, r.last.occupied, v.occupied});
                    r.counter.Start(now);  // with probe its waves are only logged
                    if (s.always && !s.restore) r.repeat.Arm(now);
                }
                if (Reoccupation(r.last, v)) {
                    out.push_back({EventKind::Reoccupied, v.key, 0, 1});
                    r.counter = Counter();
                    r.repeat.armed = false;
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
            const bool raid = r.counter.raid;
            const Step step = NextStep(r.counter, now, dist, r.last.alive, ForCounter(s, r.counter));
            if (step != Step::None) {
                Event e{EventKind::Step, key, 0, 0, step, step == Step::Wave ? r.counter.sent : 0};
                e.raid = raid;
                out.push_back(e);
            }
            if (step == Step::Held && r.repeat.armed) r.repeat.since = now;  // the wait starts now
            // The loop's end: a LOST fortress goes back to the Mongols, the same way as a retake
            // (a raid's loss is the raid's to answer: Raids.h).
            if (step == Step::Lost && !raid && s.counter && !s.restore) {
                r.repeat.armed = false;
                out.push_back({EventKind::Retake, key, static_cast<int>(RetakeWhy::Lost), 0});
            }
        }
        // `always`: freed camps due to be re-occupied (after any counter-attack).
        for (auto& [key, r] : forts) {
            RetakeWhy why = RetakeWhy::Timer;
            const float dist = r.inRange ? r.last.distM : 1.0e9f;
            // Only a counter-attack for real holds it back (with probe its waves are only logged).
            if (RepeatDue(r.repeat, now, dist, r.counter.active && s.Sends(), s, &why)) {
                out.push_back({EventKind::Retake, key, static_cast<int>(why), 0});
            }
        }
        return out;
    }
};

}  // namespace tsv::fortress
