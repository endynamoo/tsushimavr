#include "game/SystemicDumpGame.h"
#include "core/PerfHook.h"  // perf/game-thread
#include "core/SwitchFiles.h"
#include "feature/Feature.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/GamePiecesGame.h"
#include "game/IntroHorde.h"
#include "game/Occupation.h"  // LoadWatch, Hold
#include "game/OccupationGame.h"
#include "game/SystemicDump.h"

namespace tsv::systemicdump {
namespace {

constexpr const char* kTag = "systemic dump";
constexpr int kMostLightLines = 600;
constexpr int kMostSpawnLines = 300;
constexpr int kMostPools = 256;
constexpr int kMostEntries = 256;     // a site kind's
constexpr int kMostProxies = 20000;
constexpr int kMostBuckets = 1 << 20;
constexpr int kMostLiveSystemics = 512;
constexpr int kMostRoads = 100000;
constexpr int kMostRoadPoints = 4096;  // a road's
constexpr int kMostSites = 100000;
constexpr int kMostObjects = 8192;    // a class's in the registry
constexpr int kMostListed = 200;      // lines of one kind nearText Jin
constexpr uint32_t kSettleMs = 5000;

// --- Guarded reads and calls (no C++ objects in these: SEH) -----------------------------------

bool Copy(uintptr_t from, void* to, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
T Get(uintptr_t from, T fallback = T{}) {
    T v{};
    return Copy(from, &v, sizeof(v)) ? v : fallback;
}

uintptr_t g_base = 0, g_imageEnd = 0;

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }
bool InImage(uintptr_t v) { return v >= g_base && v < g_imageEnd; }
bool HeapLike(uintptr_t v) {
    return v >= 0x10000 && v < 0x00007FFFFFFFFFFFull && !InImage(v) && (v & 7) == 0;
}
std::string Rva(uintptr_t v) {
    char b[24];
    if (InImage(v)) {
        std::snprintf(b, sizeof(b), "+0x%llX", static_cast<unsigned long long>(v - g_base));
    } else {
        std::snprintf(b, sizeof(b), "%llX", static_cast<unsigned long long>(v));
    }
    return b;
}

pieces::Found g_found[kPieceCount];
std::atomic<int> g_ready{-1};  // -1 not looked for, 0 missing, 1 every piece found

uintptr_t At(PieceId id) { return g_base + g_found[id].at; }
uintptr_t Global(PieceId id) { return g_base + g_found[id].data; }

bool CallPosition(uintptr_t fn, uintptr_t object, float out[4]) {
    using Fn = float*(__fastcall*)(uintptr_t, float*);
    __try {
        reinterpret_cast<Fn>(fn)(object, out);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Place(uintptr_t object, float out[3]) {
    float p[4] = {};
    if (!HeapLike(object) || !CallPosition(At(kPosition), object, p)) return false;
    if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
    out[0] = p[0];
    out[1] = p[1];
    out[2] = p[2];
    return true;
}

bool ReadPlace(uintptr_t at, float out[3]) {
    float p[3] = {};
    if (!Copy(at, p, sizeof(p))) return false;
    if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
    std::memcpy(out, p, sizeof(p));
    return true;
}

uintptr_t Jin() {
    const uintptr_t jin = Get<uintptr_t>(g_base + horde::kLocalHero);
    return HeapLike(jin) ? jin : 0;
}

uintptr_t Manager() {
    const uintptr_t m = Get<uintptr_t>(Global(kManagerStore));
    return HeapLike(m) ? m : 0;
}

uintptr_t GameObject() { return Global(kGameObject); }

bool TitleWorld() {
    return Get<uint64_t>(GameObject() + kWorldHash) == kTitleWorldHash;
}

// --- The settings and what the threads share --------------------------------------------------

std::mutex g_mutex;
Settings g_settings;                  // g_mutex
std::atomic<bool> g_on{false};
std::atomic<bool> g_safe{false};  // safe mode: never on
std::vector<std::string> g_lines;     // from the game's thread, for the log (g_mutex)

struct Dump {
    std::string why;
    uint64_t tick = 0;
    std::string text;
    std::vector<TaskRow> tasks;
    bool tasksRead = false;
};
std::vector<Dump> g_pending;  // g_mutex

void Say(const std::string& line) {
    std::lock_guard lock(g_mutex);
    if (g_lines.size() < 20000) g_lines.push_back(line);
}

void Line(std::string& out, _Printf_format_string_ const char* fmt, ...) {
    char b[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(b, sizeof(b), fmt, args);
    va_end(args);
    out += b;
    out += '\n';
}

// --- Reading the manager ------------------------------------------------------------------------

struct Proxy {
    uint64_t second = 0;
    int32_t kind = -1;
    uint32_t roads = 0;
    float value = 0.0f;
    uintptr_t object = 0;
};

std::unordered_map<uint64_t, Proxy> ReadProxies(uintptr_t mgr, int* walked, bool* cut) {
    std::unordered_map<uint64_t, Proxy> out;
    const uint32_t buckets = Get<uint32_t>(mgr + kMgrProxyBucketCount);
    const uintptr_t table = Get<uintptr_t>(mgr + kMgrProxyBuckets);
    *walked = 0;
    if (!buckets || buckets > kMostBuckets || !HeapLike(table)) return out;
    for (uint32_t b = 0; b < buckets; ++b) {
        uintptr_t node = Get<uintptr_t>(table + b * 8ull);
        int steps = 0;
        while (node) {
            if (!HeapLike(node) || ++steps > 4096 || *walked >= kMostProxies) {
                *cut = true;
                break;
            }
            Proxy p;
            const uint64_t id = Get<uint64_t>(node + kProxyId);
            p.second = Get<uint64_t>(node + kProxySecond);
            p.object = Get<uintptr_t>(node + kProxyObject);
            p.kind = Get<int32_t>(node + kProxyKind, -1);
            p.roads = Get<uint32_t>(node + kProxyRoads);
            p.value = Get<float>(node + kProxyFloat);
            out[id] = p;
            ++*walked;
            node = Get<uintptr_t>(node + kProxyNext);
        }
    }
    return out;
}

std::string EncounterText(const std::unordered_map<uint64_t, Proxy>& proxies, uint64_t id) {
    const auto it = proxies.find(id);
    if (it == proxies.end()) return "not configured";
    char b[160];
    std::snprintf(b, sizeof(b), "%s, roads %s", EncounterKindName(it->second.kind),
                  MaskNames(it->second.roads, 3, RoadKindName).c_str());
    return b;
}

void DumpManager(std::string& out, const float jin[3], bool haveJin, float radiusCm) {
    const uintptr_t mgr = Manager();
    if (!mgr) {
        Line(out, "manager: none (not made in this world yet)");
        return;
    }
    const int32_t clock = Get<int32_t>(Global(kChooser));
    const int32_t pawns = Get<int32_t>(Global(kPawnCount));
    const int32_t poolCount = Get<int32_t>(mgr + kMgrPoolCount);
    const uintptr_t pools = Get<uintptr_t>(mgr + kMgrPools);
    const int32_t liveCount = Get<int32_t>(mgr + kMgrLiveCount);
    float spot[3] = {};
    const bool spotRead = ReadPlace(mgr + kMgrSpotPlace, spot);
    Line(out,
         "manager %s (vtable %s): state %d, pool %d, last %d; suppress new at %d pawns, unspawn at "
         "%d, spacing %.0f, scram distance %.0f; pawns now %d; clock %d; %d pools, %d groups, %d "
         "live systemic objects; the chosen spot %s, its site %s (ids %08X %08X)",
         Rva(mgr).c_str(), Rva(Get<uintptr_t>(mgr)).c_str(), Get<int32_t>(mgr + kMgrState, -9),
         Get<int32_t>(mgr + kMgrPool, -9), Get<int32_t>(mgr + kMgrLastPool, -9),
         Get<int32_t>(mgr + kMgrSuppress), Get<int32_t>(mgr + kMgrUnspawn),
         Get<float>(mgr + kMgrSpacing), Get<float>(mgr + kMgrScramDistance), pawns, clock,
         poolCount, Get<int32_t>(mgr + kMgrGroupCount), liveCount,
         spotRead && haveJin ? RelativeText(From(jin, spot)).c_str() : "?",
         Rva(Get<uintptr_t>(mgr + kMgrSite)).c_str(), Get<uint32_t>(mgr + kMgrSiteIds),
         Get<uint32_t>(mgr + kMgrSiteIds + 4));

    int walked = 0;
    bool cut = false;
    const auto proxies = ReadProxies(mgr, &walked, &cut);

    if (poolCount < 0 || poolCount > kMostPools || (poolCount && !HeapLike(pools))) {
        Line(out, "pools: %d at %s: NOT read (out of range)", poolCount, Rva(pools).c_str());
    } else {
        for (int i = 0; i < poolCount; ++i) {
            const uintptr_t pool = pools + static_cast<uintptr_t>(i) * kPoolStride;
            float cool[4] = {};
            Copy(pool + kPoolCooldown, cool, sizeof(cool));
            const int32_t next = Get<int32_t>(pool + kPoolNextTime);
            const int32_t live = Get<int32_t>(pool + kPoolLiveCount);
            const int32_t slotCount = Get<int32_t>(pool + kPoolSlotCount);
            const uint8_t bools[2] = {Get<uint8_t>(pool + kPoolBools), Get<uint8_t>(pool + kPoolBools + 1)};
            Line(out,
                 "pool %d: name %s, %s, group %d, cap %d, live %d (slots %d), spacing %.0f, radius "
                 "%.0f, sites %s, encounters %s, bools %u %u, cooldown %.2f..%.2f s (%.2f %.2f), may "
                 "spawn again in %.1f s",
                 i, Hex64(Get<uint64_t>(pool + kPoolName)).c_str(),
                 SpawnKindName(Get<int32_t>(pool + kPoolKind, -1)), Get<int32_t>(pool + kPoolGroup),
                 Get<int32_t>(pool + kPoolCap), live, slotCount, Get<float>(pool + kPoolSpacing),
                 Get<float>(pool + kPoolRadius),
                 MaskNames(Get<uint32_t>(pool + kPoolSiteMask), kSiteKinds, SiteKindName).c_str(),
                 MaskNames(Get<uint32_t>(pool + kPoolEncounterMask), kEncounterKinds,
                           EncounterKindName)
                     .c_str(),
                 bools[0], bools[1], cool[0], cool[1], cool[2], cool[3],
                 (next - clock) / kClockPerSecond);
            for (int k = 0; k < kSiteKinds; ++k) {
                const uintptr_t site = pool + kPoolSites + static_cast<uintptr_t>(k) * kSiteSlotStride;
                const float weight = Get<float>(site + kSiteWeight);
                const int32_t entries = Get<int32_t>(site + kSiteEntryCount);
                if (weight == 0.0f && entries <= 0) continue;
                Line(out, "  site %s: weight %.2f, %d entries", SiteKindName(k), weight, entries);
                const uintptr_t list = Get<uintptr_t>(site + kSiteEntries);
                if (entries <= 0 || entries > kMostEntries || !HeapLike(list)) continue;
                for (int e = 0; e < entries; ++e) {
                    const uintptr_t entry = list + static_cast<uintptr_t>(e) * kEntryStride;
                    const uint64_t proxy = Get<uint64_t>(entry);
                    Line(out,
                         "    entry: proxy %s (%s), weight %.2f, %.2f, rules: time of day %d, task "
                         "%d, prefecture %d",
                         Hex64(proxy).c_str(), EncounterText(proxies, proxy).c_str(),
                         Get<float>(entry + 8), Get<float>(entry + 0xC),
                         Get<int16_t>(entry + 0x10), Get<int16_t>(entry + 0x12),
                         Get<int16_t>(entry + 0x14));
                }
            }
            const uintptr_t slots = Get<uintptr_t>(pool + kPoolSlots);
            const uintptr_t index = Get<uintptr_t>(pool + kPoolLive);
            if (live <= 0 || live > slotCount || slotCount > 4096 || !HeapLike(slots) ||
                !HeapLike(index)) {
                continue;
            }
            for (int l = 0; l < live; ++l) {
                const int32_t s = Get<int32_t>(index + l * 4ull, -1);
                if (s < 0 || s >= slotCount) continue;
                const uintptr_t slot = slots + static_cast<uintptr_t>(s) * kSlotStride;
                const uintptr_t instance = Get<uintptr_t>(slot + kSlotInstance);
                float at[3] = {};
                const bool read = ReadPlace(slot + kSlotPlace, at);
                Line(out, "  live slot %d: instance %s (vtable %s), spawned at clock %d, %s", s,
                     Rva(instance).c_str(),
                     Rva(HeapLike(instance) ? Get<uintptr_t>(instance) : 0).c_str(),
                     Get<int32_t>(slot + kSlotClock),
                     read && haveJin ? RelativeText(From(jin, at)).c_str() : "place ?");
            }
        }
    }

    Line(out, "proxies: %d configured%s", walked, cut ? " (the walk was CUT short)" : "");
    std::map<int32_t, int> byKind;
    for (const auto& [id, p] : proxies) ++byKind[p.kind];
    std::string kinds = "proxies by kind:";
    for (const auto& [k, n] : byKind) kinds += std::string(" ") + EncounterKindName(k) + " " + std::to_string(n) + ";";
    Line(out, "%s", kinds.c_str());
    for (const auto& [id, p] : proxies) {
        Line(out, "  proxy %s: %s, roads %s, second %s, %.2f, object %s", Hex64(id).c_str(),
             EncounterKindName(p.kind), MaskNames(p.roads, 3, RoadKindName).c_str(),
             Hex64(p.second).c_str(), p.value, Rva(p.object).c_str());
    }

    const uintptr_t liveList = Get<uintptr_t>(mgr + kMgrLive);
    if (liveCount > 0 && liveCount <= kMostLiveSystemics && HeapLike(liveList)) {
        for (int i = 0; i < liveCount; ++i) {
            const uintptr_t e = liveList + static_cast<uintptr_t>(i) * kMgrLiveStride;
            const uintptr_t object = Get<uintptr_t>(e);
            float at[3] = {};
            const bool read = Place(object, at);
            Line(out, "live systemic %d: object %s (vtable %s), state %d, %s", i, Rva(object).c_str(),
                 Rva(HeapLike(object) ? Get<uintptr_t>(object) : 0).c_str(), Get<int32_t>(e + 8),
                 read && haveJin ? RelativeText(From(jin, at)).c_str() : "place ?");
        }
    }
    (void)radiusCm;
}

// --- Roads and spawn sites ------------------------------------------------------------------------

void DumpRoads(std::string& out, const float jin[3], bool haveJin, float radiusCm) {
    const uintptr_t rn = Get<uintptr_t>(Global(kRoadStore));
    const uintptr_t data = HeapLike(rn) ? Get<uintptr_t>(rn + kRoadData) : 0;
    if (!HeapLike(data)) {
        Line(out, "roads: no road network (%s)", Rva(rn).c_str());
        return;
    }
    const int32_t count = Get<int32_t>(data + kRoadCount);
    const uintptr_t roads = Get<uintptr_t>(data + kRoads);
    if (count < 0 || count > kMostRoads || (count && !HeapLike(roads))) {
        Line(out, "roads: %d at %s: NOT read (out of range)", count, Rva(roads).c_str());
        return;
    }
    int byKind[4] = {};
    long long points = 0;
    float best = 1e30f, bestAt[3] = {};
    int bestRoad = -1, listed = 0;
    std::string nearText;
    for (int i = 0; i < count; ++i) {
        const uintptr_t road = roads + static_cast<uintptr_t>(i) * kRoadStride;
        const int32_t kind = Get<int32_t>(road + kRoadKind, -1);
        ++byKind[kind >= 0 && kind < 3 ? kind : 3];
        const int32_t n = Get<int32_t>(road + kRoadPointCount);
        points += n > 0 ? n : 0;
        if (!haveJin) continue;
        float lo[3] = {}, hi[3] = {};
        if (!ReadPlace(road + kRoadMin, lo) || !ReadPlace(road + kRoadMax, hi)) continue;
        // The box's distance from Jin on the ground.
        const float dx = jin[0] < lo[0] ? lo[0] - jin[0] : (jin[0] > hi[0] ? jin[0] - hi[0] : 0.0f);
        const float dy = jin[1] < lo[1] ? lo[1] - jin[1] : (jin[1] > hi[1] ? jin[1] - hi[1] : 0.0f);
        if (std::sqrt(dx * dx + dy * dy) > radiusCm) continue;
        const uintptr_t list = Get<uintptr_t>(road + kRoadPoints);
        if (n <= 0 || n > kMostRoadPoints || !HeapLike(list)) continue;
        float roadBest = 1e30f, roadAt[3] = {};
        for (int k = 0; k < n; ++k) {
            float at[3] = {};
            if (!ReadPlace(list + static_cast<uintptr_t>(k) * kPointStride, at)) continue;
            const float d = From(jin, at).distM;
            if (d < roadBest) {
                roadBest = d;
                std::memcpy(roadAt, at, sizeof(at));
            }
        }
        if (roadBest > 1e29f) continue;
        if (roadBest < best) {
            best = roadBest;
            std::memcpy(bestAt, roadAt, sizeof(roadAt));
            bestRoad = i;
        }
        if (listed++ < kMostListed) {
            char b[200];
            std::snprintf(b, sizeof(b), "  road %d: %s, %d points, nearest point %s\n", i,
                          RoadKindName(kind), n, RelativeText(From(jin, roadAt)).c_str());
            nearText += b;
        }
    }
    Line(out,
         "roads: %d (Primary %d, Secondary %d, Hidden %d, other %d), %lld points, %d graph nodes; "
         "%d within %.0f m of Jin%s",
         count, byKind[0], byKind[1], byKind[2], byKind[3], points, Get<int32_t>(data + kNodeCount),
         listed, radiusCm / 100.0f, listed > kMostListed ? " (the first listed)" : "");
    if (bestRoad >= 0) {
        Line(out, "roads: the nearest point is on road %d (%s): %s", bestRoad,
             RoadKindName(Get<int32_t>(roads + static_cast<uintptr_t>(bestRoad) * kRoadStride + kRoadKind, -1)),
             RelativeText(From(jin, bestAt)).c_str());
    }
    out += nearText;
}

void DumpSites(std::string& out, const float jin[3], bool haveJin, float radiusCm) {
    uintptr_t node = Get<uintptr_t>(Global(kSiteAppend));
    int total = 0, nearCount = 0;
    bool cut = false;
    int byKind[kSiteKinds] = {};
    std::string nearText;
    while (node) {
        if (!HeapLike(node) || total >= kMostSites) {
            cut = true;
            break;
        }
        ++total;
        const uintptr_t def = Get<uintptr_t>(node + kSiteNodeDef);
        const uint32_t kinds = HeapLike(def) ? Get<uint32_t>(def + kSiteDefKinds) : 0;
        for (int k = 0; k < kSiteKinds; ++k) {
            if (kinds & (1u << k)) ++byKind[k];
        }
        const uintptr_t prop = Get<uintptr_t>(node + kSiteNodeProp);
        float at[3] = {};
        if (haveJin && HeapLike(prop) && ReadPlace(prop + kPropPlace, at)) {
            const Relative r = From(jin, at);
            if (r.distM * 100.0f <= radiusCm && nearCount++ < kMostListed) {
                char b[400];
                std::snprintf(b, sizeof(b), "  site: %s, prop %s (vtable %s), %s\n",
                              MaskNames(kinds, kSiteKinds, SiteKindName).c_str(), Rva(prop).c_str(),
                              Rva(Get<uintptr_t>(prop)).c_str(), RelativeText(r).c_str());
                nearText += b;
            }
        }
        node = Get<uintptr_t>(node + kSiteNodeNext);
    }
    std::string hist;
    for (int k = 0; k < kSiteKinds; ++k) {
        if (byKind[k]) hist += std::string(" ") + SiteKindName(k) + " " + std::to_string(byKind[k]) + ";";
    }
    Line(out, "spawn sites: %d%s; by kind:%s; %d within %.0f m of Jin", total,
         cut ? " (the walk was CUT short)" : "", hist.empty() ? " none" : hist.c_str(), nearCount,
         radiusCm / 100.0f);
    out += nearText;
}

std::vector<uintptr_t> Objects(uint32_t classId, bool* cut) {
    std::vector<uintptr_t> out;
    uintptr_t p = Get<uintptr_t>(GameObject() + kRegistry + static_cast<uintptr_t>(classId) * 0x10);
    while (p) {
        if (!HeapLike(p) || static_cast<int>(out.size()) >= kMostObjects) {
            *cut = true;
            break;
        }
        out.push_back(p);
        p = Get<uintptr_t>(p + kRegistryNext);
    }
    return out;
}

void DumpRegistry(std::string& out, const float jin[3], bool haveJin, float radiusCm) {
    struct Class {
        uint32_t id;
        const char* name;
    };
    const Class classes[] = {{kSystemicSiteClass, "systemic sites (CSystemicSite)"},
                             {kRejectClass, "reject volumes"},
                             {kPrefectureClass, "prefecture volumes"},
                             {kRouteClasses[0], "systemic routes"},
                             {kRouteClasses[1], "road patrol routes"},
                             {kRouteClasses[2], "road routes"},
                             {kProxySiteClass, "systemic proxy sites"}};
    for (const Class& c : classes) {
        bool cut = false;
        const std::vector<uintptr_t> all = Objects(c.id, &cut);
        int nearCount = 0, active = 0;
        int byKind[kSiteKinds + 1] = {};
        std::string nearText;
        for (uintptr_t o : all) {
            if (Get<uint8_t>(o + kActiveByte) & 0x10) ++active;
            float at[3] = {};
            if (!haveJin || !Place(o, at)) continue;
            const Relative r = From(jin, at);
            if (r.distM * 100.0f > radiusCm) continue;
            ++nearCount;
            if (c.id == kSystemicSiteClass) {
                const int32_t k = Get<int32_t>(o + kSystemicSiteKind, -1);
                ++byKind[k >= 0 && k < kSiteKinds ? k : kSiteKinds];
            }
            if (nearCount > 40 || c.id == kSystemicSiteClass) continue;
            char b[300];
            if (c.id == kRejectClass) {
                std::snprintf(b, sizeof(b), "  reject volume %s: %s, active %d, against %s\n",
                              Rva(o).c_str(), RelativeText(r).c_str(),
                              (Get<uint8_t>(o + kActiveByte) & 0x10) ? 1 : 0,
                              MaskNames(Get<uint32_t>(o + kRejectMask), kEncounterKinds,
                                        EncounterKindName)
                                  .c_str());
            } else if (c.id == kPrefectureClass) {
                std::snprintf(b, sizeof(b), "  prefecture volume %s: %s, value +0x290 = %d (research: medium-low)\n",
                              Rva(o).c_str(), RelativeText(r).c_str(),
                              Get<int32_t>(o + kPrefectureValue, -1));
            } else {
                std::snprintf(b, sizeof(b), "  %s %s (vtable %s): %s\n", c.name, Rva(o).c_str(),
                              Rva(Get<uintptr_t>(o)).c_str(), RelativeText(r).c_str());
            }
            nearText += b;
        }
        std::string kinds;
        if (c.id == kSystemicSiteClass) {
            for (int k = 0; k <= kSiteKinds; ++k) {
                if (byKind[k]) kinds += std::string(" ") + (k < kSiteKinds ? SiteKindName(k) : "?") + " " + std::to_string(byKind[k]) + ";";
            }
        }
        Line(out, "class 0x%X %s: %zu (%d active)%s, %d within %.0f m of Jin%s%s", c.id, c.name,
             all.size(), active, cut ? " (the walk was CUT short)" : "", nearCount,
             radiusCm / 100.0f, kinds.empty() ? "" : "; their kinds:", kinds.c_str());
        out += nearText;
    }
}

// --- The task graph -----------------------------------------------------------------------------

bool ReadTasks(std::vector<TaskRow>* tasks, std::string& out) {
    uint32_t graphRva = 0;
    GraphGlobals g;
    g.tasks = g_found[kTaskWords].data;
    g.rows = g_found[kTaskRowState].data;
    g.nodes = g_found[kTaskNodes].data;
    g.states = g_found[kTaskRawState].data;
    g.wordCount = g_found[kTaskRowCount].data;
    g.slotCount = g_found[kTaskSlotCount].data;
    g.ready = g_found[kGraphReadyRead].data;
    if (!Consistent(g, &graphRva)) {
        Line(out, "tasks: NOT read: the task graph's globals do not agree (rows +0x%X, tasks +0x%X, "
             "nodes +0x%X, states +0x%X, counts +0x%X/+0x%X, readiness +0x%X)",
             g.rows, g.tasks, g.nodes, g.states, g.wordCount, g.slotCount, g.ready);
        return false;
    }
    const uintptr_t graph = g_base + graphRva;
    const int32_t ready = Get<int32_t>(graph + kGraphReady);
    const uint16_t words = Get<uint16_t>(graph + kGraphWordCount);
    const uint16_t slots = Get<uint16_t>(graph + kGraphSlotCount);
    const uintptr_t taskArray = Get<uintptr_t>(graph + kGraphTasks);
    const uintptr_t rows = Get<uintptr_t>(graph + kGraphRows);
    const uintptr_t nodes = Get<uintptr_t>(graph + kGraphNodes);
    const uintptr_t states = Get<uintptr_t>(graph + kGraphStates);
    if (ready < 2 || !HeapLike(taskArray) || !HeapLike(rows) || !HeapLike(nodes) || !HeapLike(states)) {
        Line(out, "tasks: NOT read: the task graph (+0x%X) is not up (readiness %d)", graphRva, ready);
        return false;
    }
    tasks->reserve(words);
    for (uint32_t w = 0; w < words; ++w) {
        const uintptr_t task = Get<uintptr_t>(taskArray + w * 8ull);
        if (!HeapLike(task)) continue;
        TaskRow t;
        t.word = static_cast<uint16_t>(w);
        t.id = Get<uint64_t>(task + kTaskId);
        t.index8 = Get<int16_t>(task + kTaskWord, -1);
        t.slot = Get<int16_t>(task + kTaskSlot, -1);
        const uintptr_t row = rows + static_cast<uintptr_t>(w) * kRowStride;
        uint32_t raw = 0;
        if (Copy(row + kRowState, &raw, sizeof(raw))) t.rowState = RowState(raw);
        t.running = Get<uintptr_t>(row + kRowOwner) != 0;
        if (t.slot >= 0 && t.slot < slots) {
            int32_t s = 0;
            if (Copy(states + static_cast<uintptr_t>(t.slot) * kStateStride + kStateField, &s, sizeof(s))) {
                t.graphState = s;
            }
            uintptr_t node = Get<uintptr_t>(nodes + static_cast<uintptr_t>(t.slot) * 8);
            if (HeapLike(node)) t.nodeType = Get<uint8_t>(node + kNodeType);
            // Up to its mission, as +0x6D0820 walks: the first node whose type byte is 0.
            for (int step = 0; step < kMostMissionSteps && HeapLike(node); ++step) {
                if (Get<uint8_t>(node + kNodeType, 1) == 0) {
                    t.mission = Get<uint64_t>(node);
                    break;
                }
                const int16_t parent = Get<int16_t>(node + kNodeParent, -1);
                if (parent < 0 || parent >= slots) break;
                node = Get<uintptr_t>(nodes + static_cast<uintptr_t>(parent) * 8);
            }
        }
        tasks->push_back(t);
    }
    std::map<int32_t, int> byGraph, byRow;
    int running = 0, ownWord = 0, missions = 0;
    for (const TaskRow& t : *tasks) {
        ++byGraph[t.graphState];
        ++byRow[t.rowState];
        if (t.running) ++running;
        if (t.index8 != static_cast<int16_t>(t.word)) ++ownWord;
        if (t.nodeType == 0) ++missions;
    }
    std::string a, b;
    for (const auto& [s, n] : byGraph) a += std::string(" ") + (s == -9 ? "unread" : TaskStateName(s)) + " " + std::to_string(n) + ";";
    for (const auto& [s, n] : byRow) b += std::string(" ") + (s == -9 ? "unread" : RowStateName(s)) + "(" + std::to_string(s) + ") " + std::to_string(n) + ";";
    Line(out,
         "tasks: %zu of %u words (graph +0x%X, %u slots), %d of them missions (node type 0); "
         "graph states:%s running rows:%s %d with a running owner; %d whose own word (+8) is not "
         "their word",
         tasks->size(), words, graphRva, slots, missions, a.c_str(), b.c_str(), running, ownWord);
    return true;
}

bool ZonesCode();
ProxyTally TallyProxies(uintptr_t mgr);

// --- One dump -------------------------------------------------------------------------------------

Dump Take(const Settings& s, const char* why, uint64_t now) {
    Dump d;
    d.why = why;
    d.tick = now;
    float jin[3] = {};
    const bool haveJin = Place(Jin(), jin);
    const float radiusCm = s.radiusM * 100.0f;
    const int32_t tod = Get<int32_t>(Global(kTimeOfDay), -1);
    Line(d.text, "Jin %s at (%.0f, %.0f, %.0f); time of day %s (%d); the nearText distance %.0f m",
         Rva(Jin()).c_str(), jin[0], jin[1], jin[2], TimeOfDayName(tod), tod, s.radiusM);
    DumpManager(d.text, jin, haveJin, radiusCm);
    DumpRoads(d.text, jin, haveJin, radiusCm);
    DumpSites(d.text, jin, haveJin, radiusCm);
    DumpRegistry(d.text, jin, haveJin, radiusCm);
    if (s.tasks) d.tasksRead = ReadTasks(&d.tasks, d.text);
    if (s.zones) {
        const uintptr_t mgr = Manager();
        Line(d.text, "zones: proxies by kind: %s",
             mgr && ZonesCode() ? TallyProxies(mgr).Text().c_str() : "not read");
    }
    return d;
}

// --- The game's thread --------------------------------------------------------------------------

occupation::LoadWatch g_watch;
occupation::Hold g_padHold;
bool g_keyWas = false;
uint64_t g_lastManual = 0, g_lastLight = 0;
int32_t g_lastState = -100, g_lastPool = -100;
std::atomic<int> g_lightLines{0}, g_spawnLines{0};

bool KeyPressed() {
    const bool down = (GetAsyncKeyState(VK_F10) & 0x8000) != 0 &&
                      (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool edge = down && !g_keyWas;
    g_keyWas = down;
    if (!edge) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

void Light(uint64_t now) {
    if (now - g_lastLight < 500) return;
    g_lastLight = now;
    const uintptr_t mgr = Manager();
    if (!mgr) return;
    const int32_t state = Get<int32_t>(mgr + kMgrState, -9);
    const int32_t pool = Get<int32_t>(mgr + kMgrPool, -9);
    if (state == g_lastState && pool == g_lastPool) return;
    g_lastState = state;
    g_lastPool = pool;
    if (g_lightLines.fetch_add(1, std::memory_order_relaxed) >= kMostLightLines) return;
    std::string kind = "-";
    const uintptr_t pools = Get<uintptr_t>(mgr + kMgrPools);
    const int32_t count = Get<int32_t>(mgr + kMgrPoolCount);
    if (pool >= 0 && pool < count && HeapLike(pools)) {
        const uintptr_t p = pools + static_cast<uintptr_t>(pool) * kPoolStride;
        char b[120];
        std::snprintf(b, sizeof(b), "%s, live %d of %d", SpawnKindName(Get<int32_t>(p + kPoolKind, -1)),
                      Get<int32_t>(p + kPoolLiveCount), Get<int32_t>(p + kPoolCap));
        kind = b;
    }
    char b[300];
    std::snprintf(b, sizeof(b), "systemic: state %d, pool %d (%s), pawns %d", state, pool,
                  kind.c_str(), Get<int32_t>(Global(kPawnCount)));
    Say(b);
}

// --- The spawn-zones probe (the word `zones`; SystemicDump.h, docs/SPAWN-ZONES.md) -------------

int g_zonesCode = -1;  // -1 not checked, 0 the proxy site's code is not this build's, 1 checked
SlotWatch g_slotWatch;
uint64_t g_lastZoneSee = 0, g_lastZoneLine = 0;
std::string g_goneText;  // the groups taken away since the last line
int g_goneCount = 0;

bool CodeIs(uint32_t rva, const char* pattern) {
    uint8_t bytes[64] = {};
    const size_t n = pieces::PatternSize(pattern);
    return n <= sizeof(bytes) && Copy(g_base + rva, bytes, n) && pieces::Matches(bytes, pattern);
}

bool ZonesCode() {
    if (g_zonesCode < 0) {
        const bool a = CodeIs(kProxyInstantiateRva, kProxyInstantiateCode);
        const bool b = CodeIs(kProxySingleRva, kProxySingleCode);
        g_zonesCode = a && b ? 1 : 0;
        Say(std::string("systemic zones: the proxy site's instantiate (+0x5A40A0) ") +
            (a ? "found" : "NOT found") + ", its one-at-a-time test (+0x5A3320) " +
            (b ? "found" : "NOT found") +
            (g_zonesCode ? ": the proxies' live instances are read" : ": no proxy is read"));
    }
    return g_zonesCode == 1;
}

ProxyTally TallyProxies(uintptr_t mgr) {
    ProxyTally t;
    int walked = 0;
    bool cut = false;
    for (const auto& [id, p] : ReadProxies(mgr, &walked, &cut)) {
        bool live = false, single = false;
        if (HeapLike(p.object)) {
            live = HeapLike(Get<uintptr_t>(p.object + kProxyObjInstance));
            const uintptr_t data = Get<uintptr_t>(p.object + kProxyObjData);
            single = HeapLike(data) && SingleInstance(Get<int8_t>(data + kProxyDataInstancing));
        }
        t.Add(p.kind, live, single);
    }
    return t;
}

void Zones(uint64_t now) {
    if (now - g_lastZoneSee < 1000) return;
    g_lastZoneSee = now;
    const uintptr_t mgr = Manager();
    float jin[3] = {};
    if (!mgr || !Place(Jin(), jin)) return;
    const uintptr_t pools = Get<uintptr_t>(mgr + kMgrPools);
    const int32_t count = Get<int32_t>(mgr + kMgrPoolCount);
    if (!HeapLike(pools) || count <= 0 || count > kMostPools) return;
    for (int32_t i = 0; i < count; ++i) {
        const uintptr_t pool = pools + static_cast<uintptr_t>(i) * kPoolStride;
        const uintptr_t slots = Get<uintptr_t>(pool + kPoolSlots);
        const int32_t n = Get<int32_t>(pool + kPoolSlotCount);
        if (!HeapLike(slots) || n <= 0 || n > 1024) continue;
        for (int32_t k = 0; k < n; ++k) {
            const uintptr_t slot = slots + static_cast<uintptr_t>(k) * kSlotStride;
            const uintptr_t instance = Get<uintptr_t>(slot + kSlotInstance);
            float at[3] = {};
            float m = -1.0f;
            if (HeapLike(instance) && ReadPlace(slot + kSlotPlace, at)) {
                m = std::hypot(at[0] - jin[0], at[1] - jin[1]) / 100.0f;
            }
            SlotWatch::Gone gone;
            if (g_slotWatch.See(i, k, HeapLike(instance) ? instance : 0, m, now, &gone) &&
                g_goneCount < 24) {
                char b[96];
                std::snprintf(b, sizeof(b), "%spool %d at %.0f m after %.0f s",
                              g_goneText.empty() ? "" : ", ", gone.pool, gone.lastM, gone.ageS);
                g_goneText += b;
                ++g_goneCount;
            }
        }
    }
    if (now - g_lastZoneLine < 10000) return;
    g_lastZoneLine = now;
    const std::string tally = ZonesCode() ? TallyProxies(mgr).Text() : std::string("not read");
    char b[160];
    std::snprintf(b, sizeof(b), "; groups gone in the last 10 s (%d): ", g_goneCount);
    Say("systemic zones: proxies by kind: " + tally + b + (g_goneText.empty() ? "none" : g_goneText));
    g_goneText.clear();
    g_goneCount = 0;
}

// The spawn's start (+0x9FA9F0): rcx the pool, rdx the 4x4 it is put at, r8 the proxy's object.
// Log only.
safetyhook::MidHook g_spawnHook;

void OnSpawn(safetyhook::Context& ctx) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    if (g_spawnLines.fetch_add(1, std::memory_order_relaxed) >= kMostSpawnLines) return;
    const uintptr_t pool = ctx.rcx;
    const uintptr_t mgr = Manager();
    const uintptr_t pools = mgr ? Get<uintptr_t>(mgr + kMgrPools) : 0;
    long long index = -1;
    if (pools && pool >= pools && (pool - pools) % kPoolStride == 0) {
        index = static_cast<long long>((pool - pools) / kPoolStride);
    }
    float at[3] = {}, jin[3] = {};
    const bool read = ReadPlace(ctx.rdx + 0x30, at);
    const bool haveJin = Place(Jin(), jin);
    char b[400];
    std::snprintf(b, sizeof(b),
                  "systemic: SPAWN by pool %lld (%s, cap %d, live %d), the proxy's object %s "
                  "(vtable %s), %s",
                  index, SpawnKindName(Get<int32_t>(pool + kPoolKind, -1)),
                  Get<int32_t>(pool + kPoolCap), Get<int32_t>(pool + kPoolLiveCount),
                  Rva(ctx.r8).c_str(), Rva(HeapLike(ctx.r8) ? Get<uintptr_t>(ctx.r8) : 0).c_str(),
                  read && haveJin ? RelativeText(From(jin, at)).c_str() : "place ?");
    Log("%s", b);
}

std::mutex g_findMutex;

bool FindCode() {
    std::lock_guard lock(g_findMutex);
    if (g_ready.load(std::memory_order_relaxed) >= 0) {
        return g_ready.load(std::memory_order_relaxed) == 1;
    }
    g_base = Base();
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_base + dos->e_lfanew);
    g_imageEnd = g_base + nt->OptionalHeader.SizeOfImage;
    const bool all = pieces::FindAll(kTag, kPieces, kPieceCount, g_found);
    g_ready.store(all ? 1 : 0, std::memory_order_relaxed);
    if (!all) Log("%s: OFF: a piece of the game's code is missing (another game build?)", kTag);
    return all;
}

std::string ReadText(const std::wstring& path, bool* present) {
    switches::Stream file(path, std::ios::binary);
    *present = static_cast<bool>(file);
    if (!file) return {};
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

int g_nextFile = 0;

bool Exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

void Write(const std::wstring& dir, const Dump& d) {
    if (g_nextFile == 0) {
        g_nextFile = 1;
        while (g_nextFile < 100000 &&
               Exists(dir + L"systemic_dump_" + std::to_wstring(g_nextFile) + L".log")) {
            ++g_nextFile;
        }
    }
    const int n = g_nextFile++;
    const std::wstring stem = std::to_wstring(n);
    std::ofstream log(dir + L"systemic_dump_" + stem + L".log", std::ios::binary | std::ios::trunc);
    if (log) {
        char b[200];
        std::snprintf(b, sizeof(b), "# TsushimaVR systemic dump %d (%s), tick %llu\n", n,
                      d.why.c_str(), static_cast<unsigned long long>(d.tick));
        log << b << d.text;
    }
    bool csvOk = true;
    if (d.tasksRead) {
        std::ofstream csv(dir + L"systemic_tasks_" + stem + L".csv", std::ios::binary | std::ios::trunc);
        csvOk = static_cast<bool>(csv);
        if (csv) {
            csv << kTaskCsvHeader;
            for (const TaskRow& t : d.tasks) csv << TaskCsv(t);
        }
    }
    // The summary lines in the mod's log.
    size_t from = 0;
    int lines = 0;
    while (from < d.text.size() && lines < 400) {
        size_t to = d.text.find('\n', from);
        if (to == std::string::npos) to = d.text.size();
        const std::string line = d.text.substr(from, to - from);
        if (!line.empty() && line[0] != ' ') {  // the top lines; the indented ones only in the file
            Log("%s %d: %s", kTag, n, line.c_str());
            ++lines;
        }
        from = to + 1;
    }
    Log("%s %d (%s) written: systemic_dump_%d.log%s in the game folder%s", kTag, n, d.why.c_str(), n,
        d.tasksRead ? " and systemic_tasks_N.csv" : "", log && csvOk ? "" : " (a file could NOT be written)");
}

}  // namespace

void Start(const std::wstring& dir, bool safeMode) {
    if (!switches::SwitchOn(dir, L"systemic_dump.txt")) return;
    if (safeMode) {
        g_safe.store(true, std::memory_order_relaxed);
        Log("%s: off (safe mode)", kTag);
        return;
    }
    if (!FindCode()) return;
    g_spawnHook = safetyhook::create_mid(reinterpret_cast<void*>(At(kSpawn)), TSV_PERF_MID(OnSpawn, "SystemicDumpGame: OnSpawn"));
    Log("%s: the spawn's log-only hook (+0x%X) %s", kTag, g_found[kSpawn].at,
        g_spawnHook ? "installed" : "FAILED (no spawn lines)");
}

void Remove() { g_spawnHook = {}; }

bool FindPieces() { return FindCode(); }

bool ReadRoads(std::vector<RoadRead>* out) {
    out->clear();
    if (g_ready.load(std::memory_order_relaxed) != 1 || TitleWorld()) return false;
    const uintptr_t rn = Get<uintptr_t>(Global(kRoadStore));
    const uintptr_t data = HeapLike(rn) ? Get<uintptr_t>(rn + kRoadData) : 0;
    if (!HeapLike(data)) return false;
    const int32_t count = Get<int32_t>(data + kRoadCount);
    const uintptr_t roads = Get<uintptr_t>(data + kRoads);
    if (count <= 0 || count > kMostRoads || !HeapLike(roads)) return false;
    for (int i = 0; i < count; ++i) {
        const uintptr_t road = roads + static_cast<uintptr_t>(i) * kRoadStride;
        const int32_t n = Get<int32_t>(road + kRoadPointCount);
        const uintptr_t list = Get<uintptr_t>(road + kRoadPoints);
        if (n <= 1 || n > kMostRoadPoints || !HeapLike(list)) continue;
        RoadRead r;
        r.kind = Get<int32_t>(road + kRoadKind, -1);
        r.points.reserve(static_cast<size_t>(n) * 3);
        for (int k = 0; k < n; ++k) {
            float at[3] = {};
            if (!ReadPlace(list + static_cast<uintptr_t>(k) * kPointStride, at)) continue;
            r.points.insert(r.points.end(), at, at + 3);
        }
        if (r.points.size() >= 6) out->push_back(std::move(r));
    }
    return !out->empty();
}

uintptr_t ManagerNow() {
    if (g_ready.load(std::memory_order_relaxed) != 1) return 0;
    return TitleWorld() ? 0 : Manager();
}

void NoteImage(bool gameplay, bool menu) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    if (g_ready.load(std::memory_order_relaxed) != 1) return;
    Settings s;
    {
        std::lock_guard lock(g_mutex);
        s = g_settings;
    }
    const uint64_t now = GetTickCount64();
    const bool ready = Manager() != 0 && !TitleWorld();
    const bool play = gameplay && !menu;
    static uint64_t dumpAt = 0;
    static const char* dumpWhy = "";
    if (g_watch.Update(now, Jin(), ready, play, kSettleMs)) {
        Say("systemic dump: load " + std::to_string(g_watch.loads) + ": the world has settled");
        dumpAt = now;
        dumpWhy = "load";
        g_slotWatch.Clear();  // a new world: its groups are new
    }
    const bool key = KeyPressed();
    const bool pad = g_padHold.Update(occupation::PadHeld(), now, 1000);
    if ((key || pad) && now - g_lastManual > 1500) {
        g_lastManual = now;
        dumpAt = now;
        dumpWhy = key ? "Ctrl+F10" : "L3+R3";
        Say(std::string("systemic dump: asked (") + dumpWhy + ")");
    }
    if (s.light && ready) Light(now);
    if (s.zones && ready) Zones(now);
    if (!dumpAt || now < dumpAt) return;
    if (!ready || !Jin()) {
        if (now - dumpAt > 30000) {
            Say("systemic dump: dropped: no systemic manager or no Jin for 30 s");
            dumpAt = 0;
        }
        return;
    }
    Dump d = Take(s, dumpWhy, now);
    dumpAt = 0;
    std::lock_guard lock(g_mutex);
    if (g_pending.size() < 4) g_pending.push_back(std::move(d));
}

void ReadSwitch(const std::wstring& dir) {
    bool present = false;
    const std::string text = ReadText(dir + L"systemic_dump.txt", &present);
    static std::string lastText = "?";
    static bool lastPresent = false;
    if (text != lastText || present != lastPresent) {
        int bad = 0;
        Settings s = Parse(text, present, &bad);
        if (g_safe.load(std::memory_order_relaxed)) s.on = false;
        if (s.on) FindCode();  // logs what it found, once
        const bool ok = g_ready.load(std::memory_order_relaxed) == 1;
        if (present || lastPresent) {
            Log("%s: systemic_dump.txt %s%s%s, nearText = %.0f m, %d words not understood%s", kTag,
                s.on ? "on: a dump once per load and on Ctrl+F10 or L3+R3 held 1 s" : "off",
                s.tasks ? ", with every task" : ", no tasks",
                s.light ? (s.zones ? ", the light log, the zones probe" : ", the light log")
                        : (s.zones ? ", the zones probe" : ""),
                s.radiusM, bad,
                s.on && !ok ? " (its code was NOT found: nothing is dumped)"
                            : (s.on && !g_spawnHook ? " (spawns are logged only when the file is "
                                                      "there at the game's start)"
                                                    : ""));
        }
        {
            std::lock_guard lock(g_mutex);
            g_settings = s;
        }
        g_on.store(s.on && ok, std::memory_order_relaxed);
        lastText = text;
        lastPresent = present;
    }
    std::vector<Dump> dumps;
    std::vector<std::string> lines;
    {
        std::lock_guard lock(g_mutex);
        dumps.swap(g_pending);
        lines.swap(g_lines);
    }
    for (const std::string& l : lines) Log("%s", l.c_str());
    for (const Dump& d : dumps) Write(dir, d);
}

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "systemicdump"; }
    std::wstring_view Switch() const override { return L"systemic_dump.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        systemicdump::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        systemicdump::NoteImage(c.gameplay, c.menu);
    }
    void Remove() override {
        systemicdump::Remove();
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::systemicdump
