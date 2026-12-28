#pragma once

// Overrun (overrun.txt, 2026-12-09): the rough fortress system for the beta. The owner:
// "Implement a rough fortress system: make every single location enemy territory; take all the
// friendly NPCs out, and the shops; everything is overrun." The plan is docs/STORY-STAMP.md
// ("Every location enemy-held", "Friendly NPCs out"); the research under it is
// docs/CRUNCH-OCCUPATION-RESEARCH.md and docs/FORTRESS.md.
//
// The pure part, no game or Windows code (overrun_selftest); the game side is OverrunGame.cpp.
// Four parts, each its own word:
//
//   camps          every camp (Farmstead, Roadblock, Warcamp: the 55 whose liberation mission is
//                  that kind's own camp mission) occupied: a fresh one (its liberation Unavailable
//                  or Locked) is requested Available, as crunch_occupy.txt does; a freed one
//                  (Complete) is put back as fortress.txt reoccupy does (liberation Available,
//                  then its Ambient mission Unavailable), once per save. THIS CHANGES THE GAME'S
//                  TASK GRAPH, WHICH THE GAME SAVES: only while the mod's own save is in use
//                  (modsave::ActiveWhere, feat/mod-save), or with `allow_original_save`. Every
//                  change is appended to fortress_changes.txt, so fortress.txt `restore` puts it
//                  back. Towns and castles (story and side-tale missions) are never touched.
//   towns          towns, the major hubs and castles get a hostile garrison when Jin comes within
//                  `range`: Mongols and Oni made through the spawn system (caller overrun) in a
//                  hostile roster of the game's near the place (the only safe way the mod knows
//                  to start members; OniGroups.h). Nothing is written to the save. A standing
//                  garrison is refilled as its members die (`refill`, below): one member at a
//                  time, while Jin is between `refill_near` and `range` of the place and neither
//                  the place nor its host's spot is in his view, at most `refill_cap` a garrison.
//   map            (with towns; OFF unless named, not yet tested in a headset) the map shows the
//                  garrisoned towns and castles occupied, for drawing only: the marker refresh
//                  (+0x963930) is told 1 where it reads OCCUPIED_STATE for the marker's occupied
//                  flags and label. OCCUPIED_STATE itself (+0x962080), which the story's scripts,
//                  the danger icon and fast travel read, is not hooked: they see the game's own
//                  value. The research is docs/OVERRUN-MAP.md.
//   no_friendlies  both of the next two:
//   pools          the game's systemic pools whose encounters are all friendly (Japanese,
//                  JapaneseTertiary, HutBuilder; RoninX with `ronin`) get cap 0, so
//                  they start no new encounter. Nothing alive is touched; a mixed pool (friendly
//                  and Mongol) is left. The caps are put back when the word goes. On ground the
//                  onryō has taken back they get a small cap instead, for travellers on the roads
//                  (LiberationPeople.h RoadAt; liberation.txt `roads`). The dead
//                  (JapaneseDead, MongolDead, BanditDead, RoninDead) are never friendly or other:
//                  a pool of the dead is left (battlefield.txt opens it up, BattlefieldDead.h).
//   peds           a roster's start is refused a member whose kind was seen to make a villager
//                  (PedMale or PedFemale: the archetype's civilian flag 0x20000), at the roster's
//                  own MaySpawn answer: the game's own "the spawn manager said no" path, so no
//                  member is made and none is ever freed (bout 241). The kinds learned are kept in
//                  overrun_state.txt, so the next launch refuses them from the start. Not refused:
//                  the people of a place the onryō holds, and the bodies of the roadside dead
//                  (LiberationPeople.h).
//
// Story and side-tale missions (their people) are kept unavailable by the story stamp
// (docs/STORY-STAMP.md), not here: OverrunGame.h's FriendliesOut() is its hook.
//
// overrun.txt, words in any order (# starts a comment), case-blind:
//   off                    as if there were no file
//   camps towns no_friendlies pools peds
//                          the parts; if the file names any, only those run (an empty file runs
//                          them all)
//   map                    towns: the map's town and castle markers drawn occupied (off by default)
//   dry                    log only: nothing is requested, spawned, capped or refused
//   allow_original_save    camps may write the game's own save (no mod save in use)
//   redo                   camps: freed camps are put back again on this save (once per launch)
//   ronin                  pools: Ronin encounters count as friendly too
//   range <m>              towns: Jin this near a place calls its garrison (200; 50..1000)
//   host <m>               towns: a host roster this near the place (300; 50..1000)
//   size <n>               towns: members in a garrison (6; 1..12)
//   oni <n>                towns: of them, Oni (2; 0..size)
//   again <s>              towns: a place garrisoned again after Jin left it this long (600; 60..7200)
//   kinds <k>...           towns: the location kinds garrisoned (0 2 25: Town, MajorHub, Castle)
//   refill <s>             towns: one fallen member put back this often at most (20; 5..600)
//   refill_near <m>        towns: not while Jin is nearer the place than this (60; 0..1000)
//   refill_cap <n>         towns: members put back in one garrison at most (12; 0..100)
//   no_refill              towns: fallen members stay fallen

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "game/AnimalKind.h"
#include "game/Fortress.h"

namespace tsv::overrun {

inline constexpr const char* kTag = "overrun";

// --- overrun.txt -----------------------------------------------------------------------------

struct Settings {
    bool on = false;
    bool dry = false;
    bool camps = true, towns = true, pools = true, peds = true;
    bool allowOriginalSave = false;
    bool redo = false;
    bool ronin = false;
    float rangeM = 200.0f;
    float hostM = 300.0f;
    int size = 6;
    int oni = 2;
    uint32_t againMs = 600000;
    std::set<int32_t> kinds;  // empty: kTown, kMajorHub, kCastle
    bool refill = true;
    uint32_t refillMs = 20000;
    float refillNearM = 60.0f;
    int refillCap = 12;
    bool map = false;

    bool Camps() const { return on && camps; }
    bool Towns() const { return on && towns; }
    bool Pools() const { return on && pools; }
    bool Peds() const { return on && peds; }
    bool Refill() const { return Towns() && refill && refillCap > 0; }
    bool Map() const { return Towns() && map; }
    bool GarrisonKind(int32_t kind) const {
        if (!kinds.empty()) return kinds.count(kind) > 0;
        return kind == fortress::kTown || kind == kMajorHub || kind == fortress::kCastle;
    }
    static constexpr int32_t kMajorHub = 2;
};

namespace detail {
inline std::string Lower(std::string w) {
    for (char& c : w) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    return w;
}
inline bool Number(const std::string& w, double* out) {
    if (w.empty() || !((w[0] >= '0' && w[0] <= '9') || w[0] == '.')) return false;
    char* end = nullptr;
    const double v = std::strtod(w.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(v)) return false;
    *out = v;
    return true;
}
inline double Clamp(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
}  // namespace detail

inline Settings Parse(const std::string& text, bool present, int* bad = nullptr) {
    Settings s;
    s.on = present;
    int unknown = 0;
    bool named = false;
    bool camps = false, towns = false, pools = false, peds = false;
    std::string pending;  // a word that takes a number
    bool inKinds = false;
    size_t at = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        for (char& c : line) {
            if (c == ',' || c == ';' || c == '\t' || c == '\r') c = ' ';
        }
        size_t w = 0;
        while (w < line.size()) {
            while (w < line.size() && line[w] == ' ') ++w;
            size_t e = w;
            while (e < line.size() && line[e] != ' ') ++e;
            if (e == w) break;
            const std::string word = detail::Lower(line.substr(w, e - w));
            w = e;
            double v = 0.0;
            bool counted = false;  // a missing number, counted once with its word
            if (!pending.empty()) {
                const std::string key = pending;
                pending.clear();
                if (!detail::Number(word, &v)) {
                    ++unknown;  // the word is still read below
                    counted = true;
                } else {
                    if (key == "range") s.rangeM = static_cast<float>(detail::Clamp(v, 50, 1000));
                    if (key == "host") s.hostM = static_cast<float>(detail::Clamp(v, 50, 1000));
                    if (key == "size") s.size = static_cast<int>(detail::Clamp(v, 1, 12));
                    if (key == "oni") s.oni = static_cast<int>(detail::Clamp(v, 0, 12));
                    if (key == "again") s.againMs = static_cast<uint32_t>(detail::Clamp(v, 60, 7200) * 1000.0);
                    if (key == "refill") s.refillMs = static_cast<uint32_t>(detail::Clamp(v, 5, 600) * 1000.0);
                    if (key == "refill_near") s.refillNearM = static_cast<float>(detail::Clamp(v, 0, 1000));
                    if (key == "refill_cap") s.refillCap = static_cast<int>(detail::Clamp(v, 0, 100));
                    continue;
                }
            }
            if (inKinds && detail::Number(word, &v) && v >= 0 && v < 48 && v == std::floor(v)) {
                s.kinds.insert(static_cast<int32_t>(v));
                continue;
            }
            inKinds = false;
            if (word == "off") {
                s.on = false;
            } else if (word == "dry") {
                s.dry = true;
            } else if (word == "camps") {
                named = camps = true;
            } else if (word == "towns") {
                named = towns = true;
            } else if (word == "no_friendlies") {
                named = pools = peds = true;
            } else if (word == "pools") {
                named = pools = true;
            } else if (word == "peds") {
                named = peds = true;
            } else if (word == "allow_original_save") {
                s.allowOriginalSave = true;
            } else if (word == "redo") {
                s.redo = true;
            } else if (word == "ronin") {
                s.ronin = true;
            } else if (word == "map") {
                s.map = true;
            } else if (word == "no_refill") {
                s.refill = false;
            } else if (word == "range" || word == "host" || word == "size" || word == "oni" ||
                       word == "again" || word == "refill" || word == "refill_near" || word == "refill_cap") {
                pending = word;
            } else if (word == "kinds" || word == "kind") {
                inKinds = true;
            } else if (!counted) {
                ++unknown;
            }
        }
    }
    if (!pending.empty()) ++unknown;
    if (named) {
        s.camps = camps;
        s.towns = towns;
        s.pools = pools;
        s.peds = peds;
    }
    if (s.oni > s.size) s.oni = s.size;
    if (bad) *bad = unknown;
    return s;
}

inline std::string Describe(const Settings& s) {
    if (!s.on) return "off";
    char b[512];
    std::snprintf(b, sizeof(b),
                  "on%s: camps %s%s; towns %s (garrison of %d, %d Oni, within %.0f m, host within "
                  "%.0f m, again after %.0f s away); pools %s%s; peds %s",
                  s.dry ? ", DRY (log only)" : "", s.camps ? "ON" : "off",
                  s.camps ? (s.allowOriginalSave ? " (the game's own save ALLOWED)" : " (the mod's save only)") : "",
                  s.towns ? "ON" : "off", s.size, s.oni, s.rangeM, s.hostM, s.againMs / 1000.0,
                  s.pools ? "ON" : "off", s.pools && s.ronin ? " (Ronin too)" : "", s.peds ? "ON" : "off");
    std::string out = b;
    if (s.towns) {
        char r[160];
        if (s.Refill()) {
            std::snprintf(r, sizeof(r), "; refill ON (one every %.0f s, Jin %.0f to %.0f m away and not looking, %d a garrison)",
                          s.refillMs / 1000.0, s.refillNearM, s.rangeM, s.refillCap);
        } else {
            std::snprintf(r, sizeof(r), "; refill off");
        }
        out += r;
        out += s.map ? "; map ON (town and castle markers drawn occupied, display only)" : "; map off";
    }
    if (s.redo) out += "; redo: freed camps put back again on this save";
    if (!s.kinds.empty()) {
        out += "; kinds";
        for (int32_t k : s.kinds) out += " " + std::to_string(k);
    }
    return out;
}

// --- Save safety -------------------------------------------------------------------------------
//
// camps writes the game's task graph, which the game saves. Only into the mod's own save
// (feat/mod-save's <game>\TsushimaVR Save), or the game's own with `allow_original_save`.

struct Gate {
    bool write = false;
    const char* why = "";
};

// `modSaveBuilt`: this build has the mod-save redirect; `modSaveActive`: the game's saves are
// in the mod's folder this launch.
inline Gate SaveGate(bool modSaveBuilt, bool modSaveActive, bool allowOriginal) {
    if (modSaveBuilt && modSaveActive) return {true, "the mod's own save is in use"};
    if (allowOriginal) {
        return {true, modSaveBuilt ? "the game's own save, allowed (allow_original_save)"
                                   : "no mod save in this build; the game's own save allowed (allow_original_save)"};
    }
    return {false, modSaveBuilt ? "the game's own save is in use (save.txt original): add allow_original_save to write it"
                                : "this build has no mod save (feat/mod-save): add allow_original_save to write the game's own save"};
}

// --- camps ---------------------------------------------------------------------------------------

enum class CampWhy {
    Fresh,           // liberation Unavailable or Locked: requested Available
    Retake,          // freed: put back (liberation Available, then its Ambient Unavailable)
    InPlay,          // occupied already (liberation Available or Active)
    RetakeDone,      // freed, and this save's put-back already ran (no `redo`)
    NotCamp,         // not a Farmstead, Roadblock or Warcamp
    StoryOrActivity, // its liberation is not that kind's camp mission: never
    NoTask,
    Unreadable,
    Shared,
    NeverLiberated,  // free without its liberation (the story's): left
    OddAmbient,
    NoGraphTask,
    Iki,             // an Iki camp: never (its rules start the Iki expansion; IkiGate.h)
    Count,
};

inline const char* CampWhyText(CampWhy w) {
    switch (w) {
        case CampWhy::Fresh: return "fresh: requested Available";
        case CampWhy::Retake: return "freed: put back";
        case CampWhy::InPlay: return "occupied already";
        case CampWhy::RetakeDone: return "freed, put back on this save before: left";
        case CampWhy::NotCamp: return "not a camp";
        case CampWhy::StoryOrActivity: return "not a camp mission (story, side tale): never";
        case CampWhy::NoTask: return "no Occupied-kind mission";
        case CampWhy::Unreadable: return "not read for sure: left";
        case CampWhy::Shared: return "shared with another location or slot: left";
        case CampWhy::NeverLiberated: return "free without its liberation (the story's): left";
        case CampWhy::OddAmbient: return "its NotOccupied mission is not an Ambient one: left";
        case CampWhy::NoGraphTask: return "its graph task not found as expected: left";
        case CampWhy::Iki: return "an Iki camp: never (its rules start the Iki expansion)";
        default: return "?";
    }
}

struct CampPlan {
    CampWhy why = CampWhy::NoTask;
    bool occ = false;     // request the liberation Available
    bool notOcc = false;  // then (a retake) its Ambient mission Unavailable
};

inline bool IsCampKind(int32_t kind) { return fortress::CampMissionKind(kind) >= 0; }

// One location (fortress::Candidate, as FortressGame reads it). `retake`: freed camps may be put
// back now (this save's first time, or `redo`).
inline CampPlan PlanCamp(const fortress::Candidate& c, bool retake) {
    CampPlan p;
    const auto leave = [](CampWhy w) {
        CampPlan q;
        q.why = w;
        return q;
    };
    if (!IsCampKind(c.kind)) return leave(CampWhy::NotCamp);
    if (!c.occ.set) return leave(CampWhy::NoTask);
    // Bout 256: Iki's roadblocks asked Available started the Iki story through its rules.
    if (ikigate::Camp(c.key) || ikigate::Camp(c.occ.id)) return leave(CampWhy::Iki);
    if (!c.occ.read || c.occ.state < 0 || c.occ.state > 4) return leave(CampWhy::Unreadable);
    if (c.occ.msnk != fortress::CampMissionKind(c.kind)) return leave(CampWhy::StoryOrActivity);
    if (c.shared || c.sameAsOther) return leave(CampWhy::Shared);
    if (c.occ.state == 2 || c.occ.state == 3) return leave(CampWhy::InPlay);
    if (c.occ.state == 0 || c.occ.state == 1) {
        if (!c.occ.graphOk) return leave(CampWhy::NoGraphTask);
        p.why = CampWhy::Fresh;
        p.occ = true;
        return p;
    }
    // Complete: fortress.txt reoccupy's own rules.
    if (!retake) return leave(CampWhy::RetakeDone);
    fortress::Settings fs;  // the default fortress kinds, nothing skipped
    const fortress::RePlan r = fortress::PlanReoccupy(c, fs);
    switch (r.why) {
        case fortress::ReWhy::Reoccupy:
            p.why = CampWhy::Retake;
            p.occ = r.occ;
            p.notOcc = r.notOcc;
            return p;
        case fortress::ReWhy::NeverLiberated: return leave(CampWhy::NeverLiberated);
        case fortress::ReWhy::OddAmbient: return leave(CampWhy::OddAmbient);
        case fortress::ReWhy::NoGraphTask: return leave(CampWhy::NoGraphTask);
        case fortress::ReWhy::Shared: return leave(CampWhy::Shared);
        case fortress::ReWhy::StoryOrActivity: return leave(CampWhy::StoryOrActivity);
        case fortress::ReWhy::Iki: return leave(CampWhy::Iki);
        default: return leave(CampWhy::Unreadable);
    }
}

// --- overrun_state.txt: what this mod remembers between launches --------------------------------
//
//   retaken <save>    the freed camps of this save were put back (once per save)
//   ped 0x<kind>      a roster kind that made a villager (refused from the start)

inline constexpr int kMostPedKinds = 256;

struct State {
    std::set<std::string> retaken;
    std::set<uint64_t> peds;
};

inline std::string SaveKey(const std::string& where) {
    std::string out;
    for (char c : where) out += (c == '\n' || c == '\r' || c == ' ' || c == '\t') ? '_' : c;
    return out.empty() ? std::string("-") : out;
}

inline State ParseState(const std::string& text) {
    State s;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.rfind("retaken ", 0) == 0 && line.size() > 8) {
            s.retaken.insert(line.substr(8));
        } else if (line.rfind("ped 0x", 0) == 0) {
            char* e = nullptr;
            const unsigned long long k = std::strtoull(line.c_str() + 6, &e, 16);
            if (e && *e == '\0' && k && s.peds.size() < kMostPedKinds) s.peds.insert(k);
        }
    }
    return s;
}

inline std::string StateText(const State& s) {
    std::string out = "# TsushimaVR overrun_state.txt (overrun.txt): saves whose freed camps were put back, and the\n"
                      "# roster kinds that made villagers. Delete it to forget them.\n";
    for (const std::string& r : s.retaken) out += "retaken " + r + "\n";
    for (uint64_t k : s.peds) {
        char b[40];
        std::snprintf(b, sizeof(b), "ped 0x%016llX\n", static_cast<unsigned long long>(k));
        out += b;
    }
    return out;
}

// --- pools ---------------------------------------------------------------------------------------
//
// The encounter kinds (SystemicDump.h EncounterKindName): 0 Japanese, 1 JapaneseTertiary,
// 2 JapaneseDead, 3..6 Mongol, 7..10 Bandit, 11..14 Ronin, 15 Predator, 16 Prey, 17 GuideAnimal,
// 18 Hallucination, 19 HutBuilder.

// The dead encounters (2 JapaneseDead, 6 MongolDead, 10 BanditDead, 14 RoninDead): corpses, not
// people. Skipped by the friendly list (2026-12-09, battlefield dead: the overrun world wants
// more of them, not none), and not counted as "other" either.
inline constexpr uint32_t kDeadKinds = (1u << 2) | (1u << 6) | (1u << 10) | (1u << 14);

inline uint32_t FriendlyMask(bool ronin) {
    uint32_t m = (1u << 0) | (1u << 1) | (1u << 19);
    if (ronin) m |= (1u << 11) | (1u << 12) | (1u << 13);
    return m & ~kDeadKinds;
}

enum class PoolWhy { Friendly, Hostile, Mixed, NoEncounters, Capped, BadCap, Dead, Count };

inline const char* PoolWhyText(PoolWhy w) {
    switch (w) {
        case PoolWhy::Friendly: return "friendly: cap set to 0";
        case PoolWhy::Hostile: return "no friendly encounter: left";
        case PoolWhy::Mixed: return "friendly and other encounters: left";
        case PoolWhy::NoEncounters: return "no encounter kinds: left";
        case PoolWhy::Capped: return "friendly, cap 0 already";
        case PoolWhy::BadCap: return "its cap did not read as one: left";
        case PoolWhy::Dead: return "the dead (battlefield.txt's): left";
        default: return "?";
    }
}

inline PoolWhy JudgePool(uint32_t encounterMask, int32_t cap, bool ronin) {
    if (cap < 0 || cap > 1000) return PoolWhy::BadCap;
    if (!encounterMask) return PoolWhy::NoEncounters;
    encounterMask &= ~kDeadKinds;  // the dead are neither friendly nor other
    if (!encounterMask) return PoolWhy::Dead;
    const uint32_t friendly = FriendlyMask(ronin);
    if (!(encounterMask & friendly)) return PoolWhy::Hostile;
    if (encounterMask & ~friendly) return PoolWhy::Mixed;
    return cap == 0 ? PoolWhy::Capped : PoolWhy::Friendly;
}

// --- peds ----------------------------------------------------------------------------------------

inline constexpr uint32_t kCivilianFlag = 0x20000;  // PedMale and PedFemale only (AnimalKind.h)

inline bool CivilianArchetype(int32_t archetype) {
    return animal::Known(archetype) && (animal::Flags(archetype) & kCivilianFlag) != 0;
}

// A roster's start asks whether to make a member of `kind`; the game's own answer `may`.
inline bool RefuseKind(bool pedsOn, bool dry, bool may, bool learnedCivilian) {
    return pedsOn && !dry && may && learnedCivilian;
}

// --- towns: the garrisons --------------------------------------------------------------------------

inline float FlatM(const float a[3], const float b[3]) {
    const float dx = a[0] - b[0], dy = a[1] - b[1];
    return std::sqrt(dx * dx + dy * dy) / 100.0f;
}

// A garrisoned place's state (the mod's, in memory, for this load).
struct Garrison {
    uint64_t key = 0;
    uint64_t territory = 0;  // the territory book's id (TerritoryGame.h IdOf), 0 none
    int32_t kind = -1;
    float at[3] = {};
    bool active = false;     // a garrison is being made or stands
    bool done = false;       // made; waits for Jin to leave
    uint64_t leftMs = 0;     // Jin left it at (0: not left since)
    uint32_t group = 0;      // the spawn system's group tag
    uintptr_t roster = 0;    // its host
    uintptr_t donor = 0;     // the host member whose entry is copied
    int wanted = 0, made = 0, failures = 0;
    int oni = 0;             // its Oni (overrun.txt `oni`, more at a fortified town)
    uint64_t lastMakeMs = 0;
    uintptr_t dest = 0;      // the location (CHeroDestination), for the map
    float hostAt[3] = {};    // where the host's members appear
    int refills = 0;         // fallen members put back (this garrison)
    int refillFailures = 0;
    uint64_t refillAtMs = 0; // the last put back, or when the garrison stood
    bool hostGone = false;   // the host roster ended: nothing more is put back
};

enum class GStep { Idle, Start, Fill, Left, Rearm };

// One look at a place with Jin `distM` from it.
inline GStep NextGarrison(Garrison& g, float distM, uint64_t now, const Settings& s) {
    const bool inRange = distM <= s.rangeM;  // (not `near`: a macro of windows.h)
    const bool away = distM > s.rangeM + 50.0f;
    if (g.done || g.active) {
        if (away) {
            if (!g.leftMs) {
                g.leftMs = now ? now : 1;
                return GStep::Left;
            }
            if (now - g.leftMs >= s.againMs) {
                g.done = g.active = false;
                g.leftMs = 0;
                g.roster = g.donor = 0;
                g.made = g.failures = 0;
                g.refills = g.refillFailures = 0;
                g.refillAtMs = 0;
                g.hostGone = false;
                return GStep::Rearm;
            }
        } else {
            g.leftMs = 0;
        }
        if (g.active && inRange) return GStep::Fill;
        return GStep::Idle;
    }
    return inRange ? GStep::Start : GStep::Idle;
}

inline constexpr int kGarrisonFailures = 3;
inline constexpr uint64_t kGarrisonGapMs = 750;

// Whether the garrison is to be made more of now.
inline bool FillDue(const Garrison& g, uint64_t now) {
    return g.active && g.made < g.wanted && g.failures < kGarrisonFailures &&
           now - g.lastMakeMs >= kGarrisonGapMs;
}

// The i-th member (0-based) of a garrison of `size` with `oni` Oni: the Oni come in among the
// Mongols, evenly (the last of each share).
inline bool OniMember(int i, int size, int oni) {
    if (oni <= 0 || size <= 0) return false;
    if (oni >= size) return true;
    // members i where floor((i+1)*oni/size) > floor(i*oni/size)
    return ((i + 1) * oni) / size > (i * oni) / size;
}

// --- towns: refilling a standing garrison ------------------------------------------------------------
//
// A garrison stands (made in full) and members die. One is put back at a time when all of these
// hold: Jin is between `refill_near` and `range` of the place (near enough that it matters, not
// in the middle of it), neither the place nor its host's spot is within 60 degrees of where his
// head looks (they appear unseen), `refill` seconds passed since the last one (or since the
// garrison stood), and the garrison has had fewer than `refill_cap` put back. `standing` counts
// the members alive or still to appear (the spawn system forgets the dead).

inline constexpr float kViewHalfRad = 1.05f;   // 60 degrees each side (IntroHorde.h kViewHalf)
inline constexpr uint64_t kViewStaleMs = 3000; // a view older than this is not trusted
inline constexpr int kRefillFailures = 3;

// Whether `spot` (world cm, Z up) is in the view of an eye at `eye` looking at `yaw` (radians,
// 0 is +X).
inline bool InView(const float spot[3], const float eye[3], float yaw) {
    const float dx = spot[0] - eye[0], dy = spot[1] - eye[1];
    if (!std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(yaw)) return true;  // not known: seen
    if (dx * dx + dy * dy < 1.0f) return true;
    float off = std::atan2(dy, dx) - yaw;
    while (off > 3.14159265f) off -= 6.2831853f;
    while (off < -3.14159265f) off += 6.2831853f;
    return std::fabs(off) <= kViewHalfRad;
}

enum class RefillWhy { Due, Off, NotStanding, Full, TooNear, TooFar, InView, NoView, Wait, Capped, HostGone, Count };

inline const char* RefillWhyText(RefillWhy w) {
    switch (w) {
        case RefillWhy::Due: return "one is put back";
        case RefillWhy::Off: return "refill off";
        case RefillWhy::NotStanding: return "the garrison is not standing";
        case RefillWhy::Full: return "full";
        case RefillWhy::TooNear: return "Jin too near";
        case RefillWhy::TooFar: return "Jin too far";
        case RefillWhy::InView: return "in Jin's view";
        case RefillWhy::NoView: return "where Jin looks is not known";
        case RefillWhy::Wait: return "the wait between two";
        case RefillWhy::Capped: return "as many put back as allowed";
        case RefillWhy::HostGone: return "its host roster ended";
        default: return "?";
    }
}

// `viewKnown`: the eye and yaw are fresh; `seen`: the place or its host's spot is in view.
inline RefillWhy RefillCheck(const Garrison& g, int standing, float distM, bool viewKnown, bool seen,
                             uint64_t now, const Settings& s) {
    if (!s.Refill()) return RefillWhy::Off;
    if (!g.done || !g.active || !g.roster) return RefillWhy::NotStanding;
    if (g.hostGone) return RefillWhy::HostGone;
    if (standing >= g.wanted) return RefillWhy::Full;
    if (g.refills >= s.refillCap || g.refillFailures >= kRefillFailures) return RefillWhy::Capped;
    if (distM < s.refillNearM) return RefillWhy::TooNear;
    if (distM > s.rangeM) return RefillWhy::TooFar;
    if (!viewKnown) return RefillWhy::NoView;
    if (seen) return RefillWhy::InView;
    if (now - g.refillAtMs < s.refillMs) return RefillWhy::Wait;
    return RefillWhy::Due;
}

// The member put back is an Oni while fewer Oni stand than the garrison's share.
inline bool RefillOni(int standingOni, int oni) { return standingOni < oni; }

struct Host {
    uintptr_t roster = 0;
    uintptr_t donor = 0;
    float at[3] = {};
    bool hosting = false;  // another garrison's host already
};

// The host nearest the place, within `hostM`, not already another's; -1 for none.
inline int ChooseHost(const Host* hosts, int n, const float place[3], float hostM) {
    int best = -1;
    float bestM = 0.0f;
    for (int i = 0; i < n; ++i) {
        if (!hosts[i].roster || !hosts[i].donor || hosts[i].hosting) continue;
        const float d = FlatM(hosts[i].at, place);
        if (d > hostM) continue;
        if (best < 0 || d < bestM) {
            best = i;
            bestM = d;
        }
    }
    return best;
}

// --- The log's summary (every 10 s, when something happened) ---------------------------------------

struct Tally {
    int campsFresh = 0, campsRetaken = 0, campsLeft = 0, campsRefused = 0;
    int poolsZeroed = 0, poolsMixed = 0, poolsRestored = 0;
    uint64_t pedsRefused = 0;
    uint64_t pedsLet = 0;
    int pedKinds = 0;
    int garrisonsStarted = 0, garrisonsNoHost = 0;
    int mongolsMade = 0, oniMade = 0, membersRefused = 0;
    int refilled = 0;
    int mapMarkers = 0;
    uint64_t mapOverrides = 0;
};

inline bool Same(const Tally& a, const Tally& b) {
    return a.campsFresh == b.campsFresh && a.campsRetaken == b.campsRetaken && a.campsLeft == b.campsLeft &&
           a.campsRefused == b.campsRefused && a.poolsZeroed == b.poolsZeroed && a.poolsMixed == b.poolsMixed &&
           a.poolsRestored == b.poolsRestored && a.pedsRefused == b.pedsRefused && a.pedsLet == b.pedsLet &&
           a.pedKinds == b.pedKinds &&
           a.garrisonsStarted == b.garrisonsStarted && a.garrisonsNoHost == b.garrisonsNoHost &&
           a.mongolsMade == b.mongolsMade && a.oniMade == b.oniMade && a.membersRefused == b.membersRefused &&
           a.refilled == b.refilled && a.mapMarkers == b.mapMarkers && a.mapOverrides == b.mapOverrides;
}

inline std::string SummaryLine(const Tally& t) {
    char b[640];
    std::snprintf(b, sizeof(b),
                  "%s: camps %d fresh requested, %d freed put back, %d left, %d refused (save); "
                  "pools %d friendly capped, %d mixed left, %d restored; peds %llu refused, %llu let in to freed "
                  "places (%d kinds); "
                  "garrisons %d started, %d with no host; %d Mongols and %d Oni made, %d refused, %d put back; "
                  "map %d markers, %llu refreshes drawn occupied",
                  kTag, t.campsFresh, t.campsRetaken, t.campsLeft, t.campsRefused, t.poolsZeroed,
                  t.poolsMixed, t.poolsRestored, static_cast<unsigned long long>(t.pedsRefused),
                  static_cast<unsigned long long>(t.pedsLet),
                  t.pedKinds, t.garrisonsStarted, t.garrisonsNoHost, t.mongolsMade, t.oniMade,
                  t.membersRefused, t.refilled, t.mapMarkers, static_cast<unsigned long long>(t.mapOverrides));
    return b;
}

}  // namespace tsv::overrun
