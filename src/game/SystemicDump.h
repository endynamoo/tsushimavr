#pragma once

// Big Crunch 0.2's dynamic events, the first probe (systemic_dump.txt, off with no file; read
// only; docs/DYNAMIC-EVENTS-RESEARCH.md on research/dynamic-events, section 6). The pure part:
// the file, the names, the layouts and the game's code it relies on; tested on its own
// (systemic_dump_selftest). The game side is SystemicDumpGame.cpp.
//
// Once per load (5 s after the world settles) and on Ctrl+F10 (or L3+R3 held 1 s), on the
// game's thread, it reads and writes to systemic_dump_N.log in the game folder:
//   - the systemic manager [+0x34EEDA0]: its state, the four properties, every pool (kind, cap,
//     live, cooldown, radius, site and encounter masks), every site kind with a weight and its
//     entries (proxy id, weight, rule indexes), every proxy configured (its SYSENCK kind and
//     road flags), the live slots (where each spawned encounter stands, from Jin);
//   - the live systemic objects (manager +0x248) and the pawn count against the thresholds;
//   - the road network [+0x35059C0]: roads by kind, the ones near Jin and the nearest point;
//   - the spawn-site list [+0x34EEDC8] near Jin with each site's SYSSITEK kinds;
//   - objects of the classes the director will use near Jin (systemic sites, reject volumes,
//     prefecture volumes, routes);
//   - every task of the task graph (graph +0x28 by word, count graph +0x50) with its two states:
//     the graph's state (graph +0x40, 0x90 a slot, +0x54: Unavailable..Complete) and the running
//     row's (graph +0x30, 0x30 a row, +0x20 low 4 bits signed: 1 active, 2 complete), its
//     mission (graph +0x38, walked up as +0x6D0820 does), in systemic_tasks_N.csv.
// While on, a light log: the manager's state changes (twice a second) and every spawn (a mid
// hook at +0x9FA9F0's start, installed at the mod's start when the file is there), with the
// place relative to Jin. Nothing is written to the game.
//
// The words (one or more a line, # starts a comment): off, no_tasks, no_light, radius <m>
// (the "near Jin" distance, 20..2000, 300 by default), zones (the spawn-zones probe below).
//
// The spawn-zones probe (the word `zones`; docs/SPAWN-ZONES.md): what a mod-made zone would have
// to spawn with. A systemic encounter is a proxy site (CSystemicProxySite, class 0xE1) put at a
// place and instantiated (+0x9FA9F0 -> +0x93B990 -> +0x5A3AB0); a proxy whose data says "one at a
// time" (data +0xB8 is 1, 2 or 3, vtable +0x1B0 = +0x5A3320) gives no second instance while its
// first lives (+0x138, vtable +0x1C0 = +0x5A40A0). Every second it notes each pool's live slots
// and how far each stands from Jin; every 10 s one line: the proxies free and live by encounter
// kind, and each group the game took away since (the distance it stood at when last seen: the
// game's unspawn distance), and in the dump each proxy's live instance. Read only.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "game/GamePieces.h"

namespace tsv::systemicdump {

// --- The file ---------------------------------------------------------------------------------

struct Settings {
    bool on = false;
    bool tasks = true;
    bool light = true;
    bool zones = false;
    float radiusM = 300.0f;
};

inline constexpr float kMinRadiusM = 20.0f, kMaxRadiusM = 2000.0f;

namespace detail {
inline bool Space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}
}  // namespace detail

// No file: off. A file: on, unless "off". `bad` counts the words not understood.
inline Settings Parse(const std::string& text, bool present, int* bad) {
    Settings s;
    s.on = present;
    int notUnderstood = 0;
    std::string word;
    bool wantRadius = false;
    size_t at = 0;
    auto take = [&](const std::string& raw) {
        const std::string w = detail::Lower(raw);
        if (wantRadius) {
            wantRadius = false;
            char* end = nullptr;
            const float v = std::strtof(w.c_str(), &end);
            if (end == w.c_str() + w.size() && v >= kMinRadiusM && v <= kMaxRadiusM) {
                s.radiusM = v;
            } else {
                ++notUnderstood;
            }
            return;
        }
        if (w == "off") s.on = false;
        else if (w == "on") s.on = present;
        else if (w == "no_tasks") s.tasks = false;
        else if (w == "no_light") s.light = false;
        else if (w == "zones") s.zones = true;
        else if (w == "radius") wantRadius = true;
        else ++notUnderstood;
    };
    while (at < text.size()) {
        const char c = text[at];
        if (c == '#') {
            while (at < text.size() && text[at] != '\n') ++at;
            continue;
        }
        if (detail::Space(c)) {
            ++at;
            continue;
        }
        size_t end = at;
        while (end < text.size() && !detail::Space(text[end]) && text[end] != '#') ++end;
        take(text.substr(at, end - at));
        at = end;
    }
    if (wantRadius) ++notUnderstood;  // "radius" with no number
    if (bad) *bad = notUnderstood;
    return s;
}

// --- The game's names (the reflection tables; DYNAMIC-EVENTS-RESEARCH.md "The enums") --------

inline const char* SpawnKindName(int k) {
    static const char* const n[] = {"RealityBubble", "OnRoad", "Resource"};
    return k >= 0 && k < 3 ? n[k] : "?";
}

inline constexpr int kSiteKinds = 32;
inline const char* SiteKindName(int k) {
    static const char* const n[kSiteKinds] = {
        "Road", "Forest", "Field", "Beach", "Pampas", "Campsite", "TertiaryCampground",
        "TertiaryCemetery", "TertiaryFishingStation", "TertiaryHermitHouse", "TertiaryOutpost",
        "TertiaryRefugeeCamp", "TertiaryRoadsideInn", "TertiaryWatchtower", "GuideFox",
        "InteractAmbush", "CrierRefugee", "CrierPriest", "GuardedCache", "MusicMoment",
        "AnimalDeer", "AnimalMonkey", "AnimalCat", "AnimalSnake", "Hallucination",
        "EagleTribeGathering", "HutBuilder", "ResourceStealthGrass", "ResourceBeach",
        "ResourceField", "ResourceForest", "ResourceMountainSlope"};
    return k >= 0 && k < kSiteKinds ? n[k] : "?";
}

inline constexpr int kEncounterKinds = 20;
inline const char* EncounterKindName(int k) {
    static const char* const n[kEncounterKinds] = {
        "Japanese", "JapaneseTertiary", "JapaneseDead", "MongolOnly", "MongolWithHostage",
        "MongolTertiary", "MongolDead", "BanditOnly", "BanditWithHostage", "BanditTertiary",
        "BanditDead", "RoninOnly", "RoninWithHostage", "RoninTertiary", "RoninDead", "Predator",
        "Prey", "GuideAnimal", "Hallucination", "HutBuilder"};
    return k >= 0 && k < kEncounterKinds ? n[k] : "?";
}

inline const char* RoadKindName(int k) {
    static const char* const n[] = {"Primary", "Secondary", "Hidden"};
    return k >= 0 && k < 3 ? n[k] : "?";
}

inline const char* TimeOfDayName(int k) {
    static const char* const n[] = {"Morning", "Day", "Sunset", "Night"};
    return k >= 0 && k < 4 ? n[k] : "?";
}

// The task graph's state ([graph+0x40] + slot*0x90 + 0x54; CRUNCH-OCCUPATION-RESEARCH.md).
inline const char* TaskStateName(int32_t s) {
    switch (s) {
        case 0: return "Unavailable";
        case 1: return "Locked";
        case 2: return "Available";
        case 3: return "Active";
        case 4: return "Complete";
        default: return "?";
    }
}

// The running row's state ([graph+0x30] + word*0x30 + 0x20, its low 4 bits signed, as the
// state getter +0x764890 reads it; 2 is "complete" to the game's checks, 1 "active").
inline int32_t RowState(uint32_t word) {
    return static_cast<int32_t>(word << 28) >> 28;
}
inline const char* RowStateName(int32_t s) {
    switch (s) {
        case 0: return "none";
        case 1: return "active";
        case 2: return "complete";
        default: return "other";
    }
}

// The bits of a mask, as names joined with '|' ("-" for none).
template <typename NameOf>
std::string MaskNames(uint32_t mask, int count, NameOf&& nameOf) {
    std::string out;
    for (int k = 0; k < 32; ++k) {
        if (!(mask & (1u << k))) continue;
        if (!out.empty()) out += '|';
        if (k < count) {
            out += nameOf(k);
        } else {
            out += "bit" + std::to_string(k);
        }
    }
    return out.empty() ? "-" : out;
}

// --- Where, from Jin (the game's units are cm, Z up) -----------------------------------------

struct Relative {
    float distM = 0.0f;     // on the ground
    float bearingDeg = 0.0f;  // 0 along +Y, 90 along +X
    float upM = 0.0f;
};

inline Relative From(const float jin[3], const float at[3]) {
    const float dx = at[0] - jin[0], dy = at[1] - jin[1], dz = at[2] - jin[2];
    Relative r;
    r.distM = std::sqrt(dx * dx + dy * dy) / 100.0f;
    float b = std::atan2(dx, dy) * 57.29578f;
    if (b < 0.0f) b += 360.0f;
    r.bearingDeg = b;
    r.upM = dz / 100.0f;
    return r;
}

inline std::string RelativeText(const Relative& r) {
    char b[80];
    std::snprintf(b, sizeof(b), "%.0f m at %.0f deg, %+.0f m up", r.distM, r.bearingDeg, r.upM);
    return b;
}

// --- The layouts [static, build v1053.9.1110.1020] ---------------------------------------------

// The manager (CSystemicManager, class 0x164).
inline constexpr uint32_t kMgrProxyBucketCount = 0x144, kMgrProxyBuckets = 0x150;
inline constexpr uint32_t kMgrPools = 0x198, kMgrPoolCount = 0x1A0;
inline constexpr uint32_t kMgrGroupCount = 0x1B8;
inline constexpr uint32_t kMgrSuppress = 0x1D0, kMgrUnspawn = 0x1D4;      // ints
inline constexpr uint32_t kMgrSpacing = 0x1D8, kMgrScramDistance = 0x1DC;  // floats
inline constexpr uint32_t kMgrSpotPlace = 0x210;  // the chosen spot's 4x4 (+0x1E0), its row 3
inline constexpr uint32_t kMgrSite = 0x220, kMgrSiteIds = 0x228;
inline constexpr uint32_t kMgrState = 0x230, kMgrPool = 0x234, kMgrLastPool = 0x238;
inline constexpr uint32_t kMgrLive = 0x248, kMgrLiveCount = 0x250, kMgrLiveStride = 0x28;
// A proxy's node in the hash: +0 id, +0x10 second id, +0x18 its object, +0x20 SYSENCK kind,
// +0x24 FROAD roads, +0x28 a float, +0x30 hash, +0x38 next.
inline constexpr uint32_t kProxyId = 0x0, kProxySecond = 0x10, kProxyObject = 0x18,
                          kProxyKind = 0x20, kProxyRoads = 0x24, kProxyFloat = 0x28,
                          kProxyNext = 0x38;
// A pool (0x10D0).
inline constexpr uint32_t kPoolStride = 0x10D0;
inline constexpr uint32_t kPoolName = 0x8, kPoolCooldown = 0x10, kPoolKind = 0x20,
                          kPoolGroup = 0x24, kPoolCap = 0x28, kPoolSpacing = 0x2C,
                          kPoolRadius = 0x30, kPoolSiteMask = 0x34, kPoolEncounterMask = 0x38,
                          kPoolBools = 0x3C, kPoolSites = 0x40, kSiteSlotStride = 0x80,
                          kPoolSlots = 0x1048, kPoolSlotCount = 0x1050, kPoolLive = 0x1060,
                          kPoolLiveCount = 0x1068, kPoolNextTime = 0x10C0;
// A site-kind slot: +0 weight, +8 entries (0x28 each), +0x10 their count.
inline constexpr uint32_t kSiteWeight = 0x0, kSiteEntries = 0x8, kSiteEntryCount = 0x10;
inline constexpr uint32_t kEntryStride = 0x28;
// A live slot (0x50): +8 the spawned instance, +0x20 its place, +0x34 the clock at the spawn.
inline constexpr uint32_t kSlotStride = 0x50, kSlotInstance = 0x8, kSlotPlace = 0x20,
                          kSlotClock = 0x34;
// The clock (+0x149EDF4) counts 1440 a second; a pool's cooldown is random(its range in
// seconds) * 1440 + 0.5 (+0x9FD4BC..+0x9FD511).
inline constexpr float kClockPerSecond = 1440.0f;
// The road network (CRoadNetwork, class 0x1C2): its data [rn+0x28], the roads [+0x50] (0x50
// each, count +0x58), the graph's nodes (+0x60, count +0x68; research only). A road: its box
// +0/+0x10, points [+0x28] (0x40 each, a vec4 place first), their count +0x24, ROADK +0x40.
inline constexpr uint32_t kRoadData = 0x28, kRoads = 0x50, kRoadCount = 0x58, kNodeCount = 0x68;
inline constexpr uint32_t kRoadStride = 0x50, kRoadMin = 0x0, kRoadMax = 0x10,
                          kRoadPointCount = 0x24, kRoadPoints = 0x28, kRoadKind = 0x40,
                          kPointStride = 0x40;
// A spawn site's node: +0 its prop (CSo, whose matrix row 3 at +0x180 is its place), +8 its
// definition (FSYSSITEK bits at +0x40), +0x28 next.
inline constexpr uint32_t kSiteNodeProp = 0x0, kSiteNodeDef = 0x8, kSiteNodeNext = 0x28,
                          kSiteDefKinds = 0x40, kPropPlace = 0x180;
// The object registry (the game object): class `id`'s first object at game + 0x194C8 + id*0x10,
// each object's next at +0x70; active is +0xE2 bit 4.
inline constexpr uint32_t kRegistry = 0x194C8, kRegistryNext = 0x70, kActiveByte = 0xE2;
inline constexpr uint32_t kSystemicSiteClass = 0xF9, kSystemicSiteKind = 0x130;
inline constexpr uint32_t kRejectClass = 0xBF, kRejectMask = 0x290;
inline constexpr uint32_t kPrefectureClass = 0xC0, kPrefectureValue = 0x290;
inline constexpr uint32_t kRouteClasses[] = {0xA7, 0xA8, 0xAB};
inline constexpr uint32_t kProxySiteClass = 0xE1;
// The task graph (graph = the rows' global - 0x30): [+0x28] tasks by word, [+0x30] rows by
// word (0x30 each, +0 the running owner, +0x20 the state), [+0x38] nodes by slot (+0 id, +8 a
// type byte, 0 for a mission, +0xC the parent slot), [+0x40] states by slot (0x90, +0x54),
// +0x50 the word count, +0x52 the slot count, +0x100 its readiness (2 when up). A task: +0 id,
// +8 its word, +0xA its slot.
inline constexpr uint32_t kGraphTasks = 0x28, kGraphRows = 0x30, kGraphNodes = 0x38,
                          kGraphStates = 0x40, kGraphWordCount = 0x50, kGraphSlotCount = 0x52,
                          kGraphReady = 0x100;
inline constexpr uint32_t kRowStride = 0x30, kRowOwner = 0x0, kRowState = 0x20;
inline constexpr uint32_t kStateStride = 0x90, kStateField = 0x54;
inline constexpr uint32_t kTaskId = 0x0, kTaskWord = 0x8, kTaskSlot = 0xA;
inline constexpr uint32_t kNodeType = 0x8, kNodeParent = 0xC;
inline constexpr int kMostMissionSteps = 64;
// Others.
inline constexpr uint64_t kTitleWorldHash = 0x0362F519A3D60AEAull;  // ghost_title
inline constexpr uint32_t kWorldHash = 0x1E9C8;                     // game + this

// --- The game's code, found at its place or by its pattern -------------------------------------
//
// The functions these pieces sit in: the pool constructor +0x9F2070, the pool chooser +0x9F87E0,
// the manager's state step +0x9FE990, the spawn +0x9FA9F0; the task graph is +0x33C9CF0.

enum PieceId : int {
    kManagerClass, kManagerStore, kPoolCtor, kPoolFirstCooldown, kChooser, kChooserStride,
    kStateStep, kSpawn, kProxyHash, kProxyValue, kProxyKindStore, kEntryStores, kEntryList,
    kSiteSlots, kLiveSlots, kLiveSlotFill, kLiveList, kRoadStore, kRoadWalk, kRoadPointsRead,
    kRoadKindRead, kSiteAppend, kSiteNode, kSiteKindsRead, kSiteMatrix, kTimeOfDay, kPawnCount,
    kRegistrySlot, kGameObject, kPosition, kIsTitleWorld, kGraphReadyRead, kTaskRowState,
    kTaskRowCount, kTaskWords, kTaskNodes, kTaskSlotCount, kTaskRawState, kPieceCount
};

using pieces::Piece;
inline constexpr Piece kPieces[kPieceCount] = {
    {"the manager's class id (0x164)", 0x815F00, "B8 64 01 00 00 C3 CC CC"},
    {"the manager's store", 0x9F9249,
     "E8 ?? ?? ?? ?? 45 33 E4 4C 89 2D ?? ?? ?? ?? 45 8B 85 B8 01 00 00", 8, 3, 7, 0x34EEDA0},
    {"the pool's constructor", 0x9F20FA,
     "89 5F 20 C7 47 24 FF FF FF FF 89 77 28 4C 89 7F 34 88 47 3D 44 89 BF 40 10 00 00 4C 89 BF "
     "48 10 00 00"},
    {"the pool's first cooldown", 0x9F216A, "C7 87 C0 10 00 00 C0 C7 FF FF 81 FE FF FF FF 7F"},
    {"the pool chooser (and the clock)", 0x9F87EF,
     "44 8B 89 A0 01 00 00 41 B8 01 00 00 00 41 FF C1 45 3B C8 7E ?? 8B 99 34 02 00 00 8B B9 A0 "
     "01 00 00 48 8B B1 98 01 00 00 8B 0D ?? ?? ?? ??",
     0x28, 2, 6, 0x149EDF4},
    {"the pools' stride", 0x9F882E,
     "4C 69 D0 D0 10 00 00 41 83 7C 32 20 01 77 ?? 41 3B 8C 32 C0 10 00 00"},
    {"the state step", 0x9FE9AF, "8B 91 30 02 00 00 4C 8B F1"},
    {"the spawn (+0x9FA9F0)", 0x9FA9F0,
     "40 53 55 56 57 41 57 48 81 EC A0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 90 00 "
     "00 00 0F 10 5A 30 48 8B E9"},
    {"the proxies' hash", 0x9F5149,
     "41 8B 8F 44 01 00 00 48 8B FB 48 C1 EF 20 33 FB 85 C9 74 ?? 33 D2 8B C7 F7 F1 49 8B 87 50 "
     "01 00 00 48 63 CA 48 8B 04 C8 48 85 C0 74 ?? 3B 78 30 75 ?? 48 3B 18 7C ?? 7E ?? 48 8B 40 "
     "38"},
    {"a proxy's roads and float", 0x9F51B9, "8B 45 50 F3 0F 10 45 58 41 8B 8F 44 01 00 00 89 45 EC"},
    {"a proxy's kind", 0x9F51E5, "44 89 65 E8 85 C9"},
    {"an entry's fields", 0x9F4210,
     "F3 0F 11 7C D1 08 0F 28 7C 24 20 F3 0F 11 74 D1 0C 0F 28 74 24 30 66 89 44 D1 14 48 89 3C "
     "D1 C7 44 D1 10 FF FF FF FF"},
    {"a site kind's entries", 0x9F413A, "44 8B 49 10 48 8D 59 08 0F 29 74 24 30"},
    {"the site kinds' slots", 0x9F5DB3,
     "09 B5 64 EF FF FF 8B DE 85 F6 74 ?? 90 8D 43 FF 8B D3 23 C3 8B C8 8B D8 33 CA E8 ?? ?? ?? "
     "?? 48 63 C8 48 C1 E1 07 F3 0F 11 B4 29 70 EF FF FF"},
    {"the live slots", 0x9F99CC,
     "48 8B 99 60 10 00 00 48 63 81 68 10 00 00 48 8D 3C 83 48 3B DF 0F 84 ?? ?? ?? ?? 66 0F 1F "
     "84 00 00 00 00 00 48 63 03 48 8D 34 80 48 C1 E6 04 48 03 B1 48 10 00 00"},
    {"a live slot's place and clock", 0x9F2B07, "0F 11 4E 20 44 89 66 30 8B 05 ?? ?? ?? ?? 89 46 34"},
    {"the live systemic list", 0x9FE749,
     "48 63 B9 50 02 00 00 48 8B E9 85 FF 0F 8E ?? ?? ?? ?? 48 89 58 08 48 81 C1 48 02 00 00"},
    {"the road network's store", 0xC04F8E,
     "48 89 1D ?? ?? ?? ?? 48 83 C4 20 5B C3 CC CC CC CC CC 48 83 EC 28 E8 ?? ?? ?? ?? 48 C7 05 "
     "?? ?? ?? ?? 00 00 00 00 48 83 C4 28 C3",
     0, 3, 7, 0x35059C0},
    {"the roads", 0xC04DB3, "48 8B 43 28 F3 45 0F 59 DB 48 8B 58 50 48 63 40 58 48 8D 3C 80 48 C1 E7 04"},
    {"a road's points", 0xC04E25, "48 8B 73 28 48 63 6B 24 48 C1 E5 06 48 03 EE"},
    {"a road's kind", 0xC04B20, "4D 8B 77 50 42 8B 4C 36 40 E8"},
    {"the spawn-site list", 0x9F95D0,
     "48 8B 05 ?? ?? ?? ?? 48 85 C0 75 09 48 89 0D ?? ?? ?? ?? EB 0F 48 89 48 28 48 8B 05 ?? ?? "
     "?? ?? 48 89 41 30",
     0xC, 3, 7, 0x34EEDC8},
    {"a spawn site's node", 0x9F3380, "48 89 11 48 8B 42 28 48 8B 90 C8 02 00 00"},
    {"a spawn site's kinds", 0x5FBED0, "48 8B 43 08 8B 48 40 85 4E 74"},
    {"a spawn site's matrix", 0x9FB290,
     "48 8B 01 41 0F 10 10 0F 28 05 ?? ?? ?? ?? 0F C6 C2 A0 0F C6 D0 24 0F 28 CA 0F 28 C2 0F C6 "
     "CA 55 0F 59 88 60 01 00 00"},
    {"the time of day", 0xBFD209, "98 48 83 C4 28 C3 CC 8B 05 ?? ?? ?? ?? C3 CC CC", 7, 2, 6,
     0x180AF30},
    // "Add to the world" (+0x6984B0), the one place that adds to the pawn count: inc [count].
    // Not the suppress check at +0x9FA639: more_enemies.txt's threshold hook rewrites the bytes
    // there before this is looked for, so the piece was never found with more_enemies on and
    // every reader of the manager (this dump, overrun's pools, fortress_react's cap) stayed off
    // (tsushimavr.log 2026-12-14 10:20:46, docs/SPAWN-ZONES.md). DebugTools' hook at +0x6984B0
    // moves only its first 9 bytes.
    {"the pawn count", 0x6984C1, "FF 05 ?? ?? ?? ?? 83 BB 88 3E 00 00 FF", 0, 2, 6, 0x33C9648},
    {"the registry's slot", 0x85F2A0, "48 63 C2 48 C1 E0 04 48 05 C8 94 01 00 48 03 C1 C3"},
    {"the game object", 0x962238, "8B D3 48 8D 0D ?? ?? ?? ?? 8B F3 E8", 2, 3, 7, 0x1ED1FD0},
    {"an object's place (+0x93C070)", 0x93C070,
     "4C 8B 41 38 48 8B C2 4D 85 C0 74 5F 80 B9 F4 00 00 00 00"},
    {"the title world's hash", 0x50FD50,
     "48 B8 EA 0A D6 A3 19 F5 62 03 48 39 81 C8 E9 01 00 0F 94 C0 C3"},
    {"the task graph's readiness", 0x6C255F, "83 3D ?? ?? ?? ?? 02 7C 4E", 0, 2, 7, 0x33C9DF0},
    {"a task's running state (+0x764890)", 0x764890,
     "48 8B 81 08 01 00 00 48 85 C0 74 1E 48 0F BF 40 08 48 8D 0C 40 48 8B 05 ?? ?? ?? ?? 48 03 "
     "C9 8B 44 C8 20 C1 E0 1C C1 F8 1C C3",
     0x15, 3, 7, 0x33C9D20},
    {"the task rows' count", 0x6BA448, "0F BF 35 ?? ?? ?? ?? 41 3B 77 1C", 0, 3, 7, 0x33C9D40},
    {"a task's mission (+0x6D0820): the tasks", 0x6D0820,
     "66 83 FA FF 74 46 48 8B 05 ?? ?? ?? ?? 48 0F BF CA 48 8B 14 C8 48 85 D2 74 32 48 0F BF 42 "
     "0A 66 83 F8 FF 74 27 48 8B 15 ?? ?? ?? ?? 48 8B 04 C2 48 85 C0 74 17 80 78 08 00 74 13 48 "
     "0F BF 48 0C",
     6, 3, 7, 0x33C9D18},
    {"a task's mission (+0x6D0820): the nodes", 0x6D0820,
     "66 83 FA FF 74 46 48 8B 05 ?? ?? ?? ?? 48 0F BF CA 48 8B 14 C8 48 85 D2 74 32 48 0F BF 42 "
     "0A 66 83 F8 FF 74 27 48 8B 15 ?? ?? ?? ?? 48 8B 04 C2 48 85 C0 74 17 80 78 08 00 74 13 48 "
     "0F BF 48 0C",
     0x25, 3, 7, 0x33C9D28},
    {"the task slots' count", 0x6BDB16, "0F B7 3D ?? ?? ?? ?? 45 33 DB 41 0F B7 DB 66 44 3B DF", 0, 3,
     7, 0x33C9D42},
    {"a task's graph state (+0x6CB490)", 0x6CB490,
     "48 0F BF 41 0A 48 8D 0C C0 48 8B 05 ?? ?? ?? ?? 48 03 C9 8B 44 C8 54 C3", 9, 3, 7, 0x33C9D30},
};

// The task graph's globals agree with each other (all from one graph).
struct GraphGlobals {
    uint32_t tasks = 0, rows = 0, nodes = 0, states = 0, wordCount = 0, slotCount = 0, ready = 0;
};
inline bool Consistent(const GraphGlobals& g, uint32_t* graph) {
    const uint32_t base = g.rows - kGraphRows;
    *graph = base;
    return g.rows && g.tasks == base + kGraphTasks && g.nodes == base + kGraphNodes &&
           g.states == base + kGraphStates && g.wordCount == base + kGraphWordCount &&
           g.slotCount == base + kGraphSlotCount && g.ready == base + kGraphReady;
}

// --- One task, as the dump has it ------------------------------------------------------------

struct TaskRow {
    uint16_t word = 0;
    uint64_t id = 0;
    int16_t index8 = -1;   // the task's own +8 (its word, if the layout holds)
    int16_t slot = -1;
    int32_t graphState = -9;  // -9: not read
    int32_t rowState = -9;
    bool running = false;     // its row has an owner
    int nodeType = -1;
    uint64_t mission = 0;     // the mission it belongs to (0: not found)
};

inline std::string Hex64(uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof(b), "0x%016llX", static_cast<unsigned long long>(v));
    return b;
}

inline constexpr const char* kTaskCsvHeader =
    "word,id,own_word,slot,node_type,mission,graph_state,graph_state_name,row_state,"
    "row_state_name,running\n";

inline std::string TaskCsv(const TaskRow& t) {
    char b[256];
    std::snprintf(b, sizeof(b), "%u,%s,%d,%d,%d,%s,%d,%s,%d,%s,%d\n", t.word, Hex64(t.id).c_str(),
                  t.index8, t.slot, t.nodeType, t.mission ? Hex64(t.mission).c_str() : "-",
                  t.graphState, t.graphState == -9 ? "-" : TaskStateName(t.graphState),
                  t.rowState, t.rowState == -9 ? "-" : RowStateName(t.rowState),
                  t.running ? 1 : 0);
    return b;
}

// --- The spawn-zones probe (the word `zones`) ---------------------------------------------------

// A proxy site's object: +0x28 its data, data +0xB8 its instancing kind (1, 2, 3: one instance at
// a time), +0x138 its live instance (0: none). The two functions that read them, checked first.
inline constexpr uint32_t kProxyObjData = 0x28, kProxyDataInstancing = 0xB8,
                          kProxyObjInstance = 0x138;
inline constexpr uint32_t kProxyInstantiateRva = 0x5A40A0, kProxySingleRva = 0x5A3320;
inline constexpr const char* kProxyInstantiateCode =
    "48 89 5C 24 08 57 48 83 EC 30 48 8B 01 48 8B FA 48 8B D9 FF 90 B0 01 00 00 84 C0 74 17 48 "
    "83 BB 38 01 00 00 00";
inline constexpr const char* kProxySingleCode =
    "48 8B 41 28 0F BE 88 B8 00 00 00 83 E9 01 74 0D 83 E9 01 74 08 83 F9 01 74 03 32 C0 C3";
inline bool SingleInstance(int8_t instancing) { return instancing >= 1 && instancing <= 3; }

// Proxies by encounter kind: how many there are, how many have a live instance, how many give
// one at a time.
struct ProxyTally {
    int total[kEncounterKinds + 1] = {};
    int live[kEncounterKinds + 1] = {};
    int single[kEncounterKinds + 1] = {};
    static int Index(int kind) { return kind >= 0 && kind < kEncounterKinds ? kind : kEncounterKinds; }
    void Add(int kind, bool isLive, bool isSingle) {
        const int i = Index(kind);
        ++total[i];
        live[i] += isLive ? 1 : 0;
        single[i] += isSingle ? 1 : 0;
    }
    // "MongolOnly 51 free of 53 (2 live, 53 one at a time); ..." for the kinds there are.
    std::string Text() const {
        std::string out;
        char b[160];
        for (int i = 0; i <= kEncounterKinds; ++i) {
            if (!total[i]) continue;
            std::snprintf(b, sizeof(b), "%s%s %d free of %d (%d live, %d one at a time)",
                          out.empty() ? "" : "; ", i < kEncounterKinds ? EncounterKindName(i) : "?",
                          total[i] - live[i], total[i], live[i], single[i]);
            out += b;
        }
        return out.empty() ? "none" : out;
    }
};

// Each pool's live slots, seen once a second: when a slot's instance goes (or changes), the
// group it held was taken away (or killed off) at the distance it was last seen at.
class SlotWatch {
public:
    static constexpr int kMost = 4096;
    struct Gone {
        int pool = -1, slot = -1;
        float lastM = -1.0f;
        float ageS = 0.0f;
    };
    // One slot now: its instance (0: free) and its distance from Jin (m). Returns true and fills
    // `gone` when the instance it held before is no longer there.
    bool See(int pool, int slot, uintptr_t instance, float distanceM, uint64_t nowMs, Gone* gone) {
        if (pool < 0 || slot < 0 || pool >= 256 || slot >= 1024) return false;
        Seen* s = Find(pool, slot);
        if (!s) {
            if (!instance || count_ >= kMost) return false;
            s = &seen_[count_++];
            *s = Seen{pool, slot, 0, 0.0f, 0};
        }
        bool went = false;
        if (s->instance && s->instance != instance) {
            if (gone) *gone = Gone{pool, slot, s->lastM, static_cast<float>(nowMs - s->sinceMs) / 1000.0f};
            went = true;
        }
        if (instance && instance != s->instance) s->sinceMs = nowMs;
        s->instance = instance;
        if (instance) s->lastM = distanceM;
        return went;
    }
    void Clear() { count_ = 0; }
    int Watched() const { return count_; }

private:
    struct Seen {
        int pool, slot;
        uintptr_t instance;
        float lastM;
        uint64_t sinceMs;
    };
    Seen* Find(int pool, int slot) {
        for (int i = 0; i < count_; ++i) {
            if (seen_[i].pool == pool && seen_[i].slot == slot) return &seen_[i];
        }
        return nullptr;
    }
    Seen seen_[kMost] = {};
    int count_ = 0;
};

}  // namespace tsv::systemicdump
