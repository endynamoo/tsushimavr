#include "game/SpawnZonesGame.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/Equipment.h"
#include "game/EquipmentGame.h"
#include "game/GamePieces.h"
#include "game/GamePiecesGame.h"
#include "game/Liberation.h"
#include "game/ModSave.h"
#include "game/ModSaveGame.h"
#include "game/Occupation.h"
#include "game/OccupationGame.h"
#include "game/OniGroupsGame.h"
#include "game/OverrunGame.h"
#include "game/SpawnZones.h"
#include "game/SystemicDump.h"
#include "game/SystemicDumpGame.h"
#include "game/Territory.h"
#include "game/TerritoryGame.h"

namespace tsv::spawnzones {
namespace {

namespace sd = systemicdump;
namespace lib = liberation;

constexpr const char* kTag = "zones";
constexpr const wchar_t* kSwitch = L"zones.txt";
constexpr const wchar_t* kFolder = L"TsushimaVR Zones";
constexpr const wchar_t* kCurrent = L"current";  // <folder>\current.txt (a stem: see TerritoryGame.cpp)
constexpr uint64_t kTickMs = 250;
constexpr uint64_t kProxiesMs = 2000;   // the free-proxy index and the book's places
constexpr uint64_t kSummaryMs = 10000;
constexpr uint64_t kSettleMs = 5000;    // a world stands this long before its auto zones are made
constexpr uint64_t kMadeWithinMs = 3000;  // a spawned zone's proxy has an instance by then
constexpr uint64_t kOniWantMs = 300000;  // an oni zone's roster may start this long after its spawn
constexpr uint64_t kQuietMs = 2000;
constexpr int kMostBuckets = 1 << 20, kMostProxies = 20000, kMostPools = 256;

// --- The game's code [static, v1053.9.1110.1020; docs/SPAWN-ZONES.md 1.2] ------------------------
//
// State 6 of the manager's state step (+0x9FCDE0), rdi the manager, rbx the pool:
//   +0x9FD649 mov r8d,[rdi+0x22C]; lea rax,[rsp+0x70] (the draw's status: +4 its refusal);
//             mov [rsp+0x30],rax; lea r14,[rdi+0x1E0] (THE SPOT, a 4x4) ...
//   +0x9FD691 call +0x9FAC70 (draw + validate the spot; rax the proxy site object or 0)
//   +0x9FD696 mov rsi,rax; test rax,rax; je; mov rdx,[rax+0x28]; mov rcx,rdi;
//             mov rdx,[rdx+0x18] (its data's hash: its id); call +0x9FA9A0 (its config) ...
constexpr pieces::Piece kPieces[] = {
    {"state 6: the spot (+0x9FD649)", 0x9FD649,
     "44 8B 87 2C 02 00 00 48 8D 44 24 70 48 89 44 24 30 4C 8D B7 E0 01 00 00 48 89 74 24 28"},
    {"state 6: the proxy (+0x9FD691)", 0x9FD691,
     "E8 ?? ?? ?? ?? 48 8B F0 48 85 C0 74 ?? 48 8B 50 28 48 8B CF 48 8B 52 18 E8 ?? ?? ?? ?? 48 85 C0 74 ?? "
     "44 8B 87 28 02 00 00 49 8B D6"},
    // A proxy site's instantiate (+0x5A40A0) and its one-at-a-time test (+0x5A3320): +0x138 its live
    // instance, data +0xB8 1..3 one at a time (SystemicDump.h's zones probe).
    {"a proxy's instantiate (+0x5A40A0)", sd::kProxyInstantiateRva, sd::kProxyInstantiateCode},
    {"a proxy's one-at-a-time test (+0x5A3320)", sd::kProxySingleRva, sd::kProxySingleCode},
};
constexpr int kPieceCount = static_cast<int>(sizeof(kPieces) / sizeof(kPieces[0]));
constexpr uint32_t kSpotHookFromPiece = 0, kProxyHookFromPiece = 5;  // the call is 5 bytes
constexpr uint32_t kMgrSpot = 0x1E0;
constexpr uint32_t kMgrGroups = 0x1B0, kGroupStride = 0x28, kGroupSpacing = 0x20;
constexpr uint32_t kStatusOnStack = 0x74;  // [rsp+0x70] + 4 at +0x9FD696

pieces::Found g_found[kPieceCount];
uintptr_t g_base = 0, g_imageEnd = 0;
SafetyHookMid g_spotHook, g_proxyHook;
std::atomic<bool> g_hooked{false};

// --- Guarded reads and writes ---------------------------------------------------------------------

bool Copy(uintptr_t from, void* to, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Put(uintptr_t to, const void* from, size_t bytes) {
    if (to < 0x10000) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(to), from, bytes);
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

bool InImage(uintptr_t v) { return v >= g_base && v < g_imageEnd; }
bool HeapLike(uintptr_t v) { return v >= 0x10000 && v < 0x00007FFFFFFFFFFFull && !InImage(v) && (v & 7) == 0; }

// --- Shared with the hooks (g_mu) -----------------------------------------------------------------

struct ProxyRef {
    uintptr_t object = 0;
    int encounter = -1;
};

struct Pending {
    int zone = -1;          // the Director's index, of generation `gen`
    uint32_t gen = 0;
    int encounter = -1;
    Kind kind = Kind::Patrol;
    bool fallback = false;  // any pool of people may take it
    float matrix[16] = {};
    float spacingCm = 4000.0f;
};

struct Inflight {
    bool active = false;
    int zone = -1;
    uint32_t gen = 0;
    int encounter = -1;
    int pool = -1;
    uintptr_t poolSpacingAt = 0, groupSpacingAt = 0;
    float poolSpacing = 0.0f, groupSpacing = 0.0f, ours = 0.0f;
};

enum class ResultKind : uint8_t { Spawned, Refused, NoProxy };
struct Result {
    ResultKind what = ResultKind::Spawned;
    int zone = -1;
    uint32_t gen = 0;
    int pool = -1;
    uintptr_t proxy = 0;
    int code = 0;
};

std::mutex g_mu;
Pending g_pending;
Inflight g_inflight;
std::vector<ProxyRef> g_proxies;  // one-at-a-time proxies whose id finds their config
std::vector<Result> g_results;
size_t g_nextPick = 0;
std::atomic<bool> g_on{false}, g_deadProxies{false};
std::atomic<int> g_deadSwaps{0}, g_notTaken{0};
std::atomic<int> g_bfBodies{0};  // fortress_react.txt `dead` (0: none, or fortress_react off/probe)

// A free proxy of `encounter` (no live instance now), or 0. Under g_mu.
uintptr_t PickFree(int encounter) {
    const size_t n = g_proxies.size();
    for (size_t k = 0; k < n; ++k) {
        const ProxyRef& p = g_proxies[(g_nextPick + k) % n];
        if (p.encounter != encounter) continue;
        if (Get<uintptr_t>(p.object + sd::kProxyObjInstance, 1) != 0) continue;
        g_nextPick = (g_nextPick + k + 1) % n;
        return p.object;
    }
    return 0;
}

bool HasFree(int encounter) {
    for (const ProxyRef& p : g_proxies) {
        if (p.encounter == encounter && Get<uintptr_t>(p.object + sd::kProxyObjInstance, 1) == 0) return true;
    }
    return false;
}

void Lower(uintptr_t at, float want, float* was) {
    *was = Get<float>(at, -1.0f);
    if (*was > want) Put(at, &want, sizeof(want));
}

void PutBack(uintptr_t at, float was, float ours) {
    if (!at || was < 0.0f || was <= ours) return;
    if (Get<float>(at, -1.0f) == ours) Put(at, &was, sizeof(was));
}

// +0x9FD649: the pool is chosen (rbx), the spot about to be drawn and checked. A zone waits: its
// 4x4 goes into the manager's spot, the pool's and its group's spacing down to the zone's.
void OnSpot(SafetyHookContext& ctx) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    const uintptr_t mgr = static_cast<uintptr_t>(ctx.rdi);
    const uintptr_t pool = static_cast<uintptr_t>(ctx.rbx);
    std::lock_guard lock(g_mu);
    g_inflight.active = false;
    const Pending p = g_pending;
    if (p.zone < 0) return;
    const int32_t index = Get<int32_t>(mgr + sd::kMgrPool, -1);
    const uintptr_t pools = Get<uintptr_t>(mgr + sd::kMgrPools);
    if (index < 0 || index >= kMostPools || !HeapLike(pools) || pool != pools + static_cast<uintptr_t>(index) * sd::kPoolStride) {
        return;
    }
    if (!PoolTakes(p.kind, Get<uint32_t>(pool + sd::kPoolEncounterMask), p.fallback)) {
        g_notTaken.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (!HasFree(p.encounter)) {
        g_results.push_back({ResultKind::NoProxy, p.zone, p.gen, index, 0, 0});
        g_pending.zone = -1;  // the tick decides what next
        return;
    }
    if (!Put(mgr + kMgrSpot, p.matrix, sizeof(p.matrix))) return;
    Inflight f;
    f.active = true;
    f.zone = p.zone;
    f.gen = p.gen;
    f.encounter = p.encounter;
    f.pool = index;
    f.ours = p.spacingCm;
    f.poolSpacingAt = pool + sd::kPoolSpacing;
    Lower(f.poolSpacingAt, p.spacingCm, &f.poolSpacing);
    const int32_t group = Get<int32_t>(pool + sd::kPoolGroup, -1);
    const int32_t groups = Get<int32_t>(mgr + sd::kMgrGroupCount, 0);
    const uintptr_t table = Get<uintptr_t>(mgr + kMgrGroups);
    if (group >= 0 && group < groups && groups < 256 && HeapLike(table)) {
        f.groupSpacingAt = table + static_cast<uintptr_t>(group) * kGroupStride + kGroupSpacing;
        Lower(f.groupSpacingAt, p.spacingCm, &f.groupSpacing);
    }
    g_inflight = f;
}

// +0x9FD696: rax the proxy the draw gave (0: refused, the status at [rsp+0x74]).
void OnProxy(SafetyHookContext& ctx) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    std::lock_guard lock(g_mu);
    const uintptr_t drawn = static_cast<uintptr_t>(ctx.rax);
    if (g_inflight.active) {
        const Inflight f = g_inflight;
        g_inflight.active = false;
        PutBack(f.poolSpacingAt, f.poolSpacing, f.ours);
        PutBack(f.groupSpacingAt, f.groupSpacing, f.ours);
        if (!drawn) {
            const int code = Get<int32_t>(static_cast<uintptr_t>(ctx.rsp) + kStatusOnStack, 0);
            if (g_results.size() < 64) g_results.push_back({ResultKind::Refused, f.zone, f.gen, f.pool, 0, code});
            return;
        }
        const uintptr_t mine = PickFree(f.encounter);
        if (!mine) {
            ctx.rax = 0;  // nothing of the zone's kind at the zone's place: no spawn this time
            g_results.push_back({ResultKind::NoProxy, f.zone, f.gen, f.pool, 0, 0});
            g_pending.zone = -1;
            return;
        }
        ctx.rax = mine;
        g_results.push_back({ResultKind::Spawned, f.zone, f.gen, f.pool, mine, 0});
        g_pending.zone = -1;  // one spawn a wake
        return;
    }
    // dead_proxies: the dead pool drew a proxy whose one group is already out; another of the five.
    if (!drawn || !g_deadProxies.load(std::memory_order_relaxed)) return;
    if (!DeadOnlyPool(Get<uint32_t>(static_cast<uintptr_t>(ctx.rbx) + sd::kPoolEncounterMask))) return;
    if (Get<uintptr_t>(drawn + sd::kProxyObjInstance, 0) == 0) return;
    if (const uintptr_t other = PickFree(kJapaneseDead)) {
        ctx.rax = other;
        g_deadSwaps.fetch_add(1, std::memory_order_relaxed);
    }
}

// --- Finding the code and the hooks ---------------------------------------------------------------

bool Install(uintptr_t base, const std::wstring& dir) {
    if (!switches::SwitchOn(dir, kSwitch)) {
        Log("%s: zones.txt is not there at the start: no hooks (the zones need the file at the game's start)", kTag);
        return false;
    }
    g_base = base;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_base + dos->e_lfanew);
    g_imageEnd = g_base + nt->OptionalHeader.SizeOfImage;
    if (!pieces::FindAll(kTag, kPieces, kPieceCount, g_found)) {
        Log("%s: OFF: a piece of the game's code is missing (another game build?): no zone is made", kTag);
        return false;
    }
    g_spotHook = safetyhook::create_mid(reinterpret_cast<void*>(g_base + g_found[0].at + kSpotHookFromPiece), &OnSpot);
    g_proxyHook = safetyhook::create_mid(reinterpret_cast<void*>(g_base + g_found[1].at + kProxyHookFromPiece), &OnProxy);
    const bool ok = g_spotHook && g_proxyHook;
    if (!ok) {
        g_spotHook = {};
        g_proxyHook = {};
    }
    g_hooked.store(ok, std::memory_order_release);
    Log("%s: state 6's hooks (the spot +0x%X, the proxy +0x%X) %s", kTag, g_found[0].at + kSpotHookFromPiece,
        g_found[1].at + kProxyHookFromPiece, ok ? "in" : "FAILED: no zone is made");
    return ok;
}

// --- The settings (control thread -> game thread) ---------------------------------------------------

std::mutex g_setMu;
Settings g_settings;
uint32_t g_settingsVersion = 0;  // g_setMu

struct MarkAsk {
    float at[3] = {};
    float facingDeg = 0.0f;
    uint64_t atMs = 0;
};
std::vector<MarkAsk> g_marks;        // g_setMu: the game thread's, for the control thread to write
std::atomic<bool> g_markAsked{false};  // the war table's row

// The zone book's text (game thread -> control thread) and a loaded book (control -> game).
std::string g_bookText;              // g_setMu
uint32_t g_bookTextVersion = 0;      // g_setMu
bool g_bookLoaded = false;           // g_setMu: entries waiting for the game thread
double g_bookPlay = 0.0;
std::vector<BookEntry> g_bookEntries;
std::atomic<uint32_t> g_loadSeq{0};  // the game thread: a new world

// --- The game thread ------------------------------------------------------------------------------

Director g_director;
uint32_t g_gen = 1;
Settings g_now;
uint32_t g_nowVersion = ~0u;
std::vector<Zone> g_hand, g_auto, g_placeZones;
std::vector<PlaceIn> g_places;
std::vector<bool> g_dormant;
bool g_autoMade = false;
uint64_t g_worldAt = 0, g_nextAutoTry = 0, g_nextTick = 0, g_nextProxies = 0, g_nextSummary = 0, g_lastImage = 0;
uintptr_t g_jinWas = 0, g_mgrWas = 0;
double g_playS = 0.0;
bool g_keyWas = false;
std::vector<uintptr_t> g_madeInstance;  // per zone: the instance its proxy got (0: none yet)
std::string g_placeKey;                 // the book's places that make zones, as last used
std::vector<DeadOwner> g_deadOwners;    // the strongholds with battlefield dead, as last used
int g_bfBodiesWas = -1;
AutoStats g_autoStats;

std::string Hex(uintptr_t v) {
    char b[24];
    std::snprintf(b, sizeof(b), "0x%llX", static_cast<unsigned long long>(v));
    return b;
}

void SayAll(std::vector<std::string>& lines) {
    for (const std::string& l : lines) Log("%s", l.c_str());
    lines.clear();
}

// The proxies (SystemicDump.h's hash) that zones may use: one at a time, their id finding their config.
void ReadProxies(uintptr_t mgr) {
    std::vector<ProxyRef> out;
    const uint32_t buckets = Get<uint32_t>(mgr + sd::kMgrProxyBucketCount);
    const uintptr_t table = Get<uintptr_t>(mgr + sd::kMgrProxyBuckets);
    if (buckets && buckets <= static_cast<uint32_t>(kMostBuckets) && HeapLike(table)) {
        int walked = 0;
        for (uint32_t b = 0; b < buckets && walked < kMostProxies; ++b) {
            uintptr_t node = Get<uintptr_t>(table + b * 8ull);
            for (int steps = 0; node && HeapLike(node) && steps < 4096 && walked < kMostProxies; ++steps, ++walked) {
                const uint64_t id = Get<uint64_t>(node + sd::kProxyId);
                const uintptr_t object = Get<uintptr_t>(node + sd::kProxyObject);
                const int32_t kind = Get<int32_t>(node + sd::kProxyKind, -1);
                const uintptr_t data = HeapLike(object) ? Get<uintptr_t>(object + sd::kProxyObjData) : 0;
                if (HeapLike(object) && InImage(Get<uintptr_t>(object)) && HeapLike(data) &&
                    Get<uint64_t>(data + 0x18) == id && sd::SingleInstance(Get<int8_t>(data + sd::kProxyDataInstancing))) {
                    out.push_back({object, kind});
                }
                node = Get<uintptr_t>(node + sd::kProxyNext);
            }
        }
    }
    std::lock_guard lock(g_mu);
    g_proxies.swap(out);
    if (g_nextPick >= g_proxies.size()) g_nextPick = 0;
}

int CountProxies(int encounter, int* freeNow) {
    std::lock_guard lock(g_mu);
    int n = 0, f = 0;
    for (const ProxyRef& p : g_proxies) {
        if (p.encounter != encounter) continue;
        ++n;
        f += Get<uintptr_t>(p.object + sd::kProxyObjInstance, 1) == 0 ? 1 : 0;
    }
    *freeNow = f;
    return n;
}

// The book's places (territory.txt's book, liberation.txt) as zones need them.
std::vector<PlaceIn> BookPlaces() {
    std::vector<PlaceIn> out;
    for (const territory::Place& p : territory::Global().Snapshot()) {
        PlaceIn in;
        in.id = p.id;
        in.at[0] = p.x;
        in.at[1] = p.y;
        in.at[2] = p.z;
        in.state = static_cast<int>(p.state);
        in.fort = p.fort;
        out.push_back(in);
    }
    return out;
}

std::string PlaceKey(const std::vector<Zone>& zones) {
    std::string key;
    for (const Zone& z : zones) key += z.name + KindName(z.kind) + ";";
    return key;
}

void Rebuild(const char* why) {
    std::vector<Zone> all = g_hand;
    if (g_now.autoZones) all.insert(all.end(), g_auto.begin(), g_auto.end());
    all.insert(all.end(), g_placeZones.begin(), g_placeZones.end());
    const std::vector<Zone> before = g_director.zones();
    const std::vector<uintptr_t> seenBefore = g_madeInstance;
    g_director.SetZones(std::move(all));
    g_madeInstance.assign(g_director.zones().size(), 0);
    for (size_t j = 0; j < before.size() && j < seenBefore.size(); ++j) {  // a live group's instance kept by name
        const int i = g_director.Find(before[j].name);
        if (i >= 0) g_madeInstance[static_cast<size_t>(i)] = seenBefore[j];
    }
    ++g_gen;
    {
        std::lock_guard lock(g_mu);
        g_pending.zone = -1;
        g_inflight.active = false;
        g_results.clear();
    }
    Log("%s: %zu zones (%zu marked, %zu auto%s, %zu from the book's places): %s", kTag, g_director.zones().size(),
        g_hand.size(), g_now.autoZones ? g_auto.size() : 0, g_now.autoZones ? "" : ": auto off", g_placeZones.size(),
        why);
}

// One line per stronghold that gained or lost its battlefield dead (a batch of spots).
// `liveBefore`: each stronghold's groups up before the zones were made again.
void SayDeadBatches(const std::vector<std::pair<uint64_t, int>>& liveBefore) {
    std::vector<DeadOwner> now = DeadOwners(g_placeZones);
    for (const DeadOwner& o : now) {
        const bool had = std::any_of(g_deadOwners.begin(), g_deadOwners.end(), [&](const DeadOwner& w) { return w.id == o.id; });
        if (had) continue;
        const PlaceIn* p = nullptr;
        for (const PlaceIn& q : g_places) {
            if (q.id == o.id) p = &q;
        }
        Log("battlefield dead: 0x%llX is a stronghold (level 3): %d group(s) of the dead (about %d bodies) at %d spot(s) "
            "%.0f..%.0f m round (%.0f %.0f %.0f) m; each wakes 15..%.0f m from the onryō and out of view, on the game's "
            "path mesh only",
            static_cast<unsigned long long>(o.id), o.groups, o.groups * kDeadPerGroup, o.spots, kBfRingInM, kBfRingOutM,
            p ? p->at[0] / 100.0f : 0.0f, p ? p->at[1] / 100.0f : 0.0f, p ? p->at[2] / 100.0f : 0.0f, g_now.farM);
    }
    for (const DeadOwner& w : g_deadOwners) {
        const bool still = std::any_of(now.begin(), now.end(), [&](const DeadOwner& o) { return o.id == w.id; });
        if (still) continue;
        int live = 0;
        for (const auto& [id, n] : liveBefore) {
            if (id == w.id) live = n;
        }
        Log("battlefield dead: 0x%llX is no longer a stronghold (freed, a level below 3, or `dead` changed): its %d "
            "spot(s) dropped, no more of its dead are called; %d group(s) already out stay until the game takes them "
            "away (the onryō far)",
            static_cast<unsigned long long>(w.id), w.spots, live);
    }
    g_deadOwners = std::move(now);
}

void MakeAuto() {
    std::vector<occupation::Location> locs;
    int bad = 0;
    if (!occupation::ReadLocations(&locs, &bad)) return;
    std::vector<sd::RoadRead> roads;
    const bool roadsRead = sd::ReadRoads(&roads);
    std::vector<Anchor> anchors;
    for (const occupation::Location& l : locs) {
        if (!l.dataRead || !l.posRead) continue;
        Anchor a;
        a.kind = l.kind;
        std::memcpy(a.at, l.pos, sizeof(a.at));
        anchors.push_back(a);
    }
    std::vector<Road> rs;
    for (sd::RoadRead& r : roads) rs.push_back({r.kind, std::move(r.points)});
    g_auto = AutoZones(anchors, rs, g_hand, &g_autoStats);
    g_autoMade = true;
    char b[300];
    std::snprintf(b, sizeof(b),
                  "%s: auto zones: %d made (patrol %d, hostage %d, outpost %d, dead %d) from %d of %zu map locations and "
                  "%d primary roads%s; %d dropped too near another zone",
                  kTag, g_autoStats.made, g_autoStats.byKind[0], g_autoStats.byKind[1], g_autoStats.byKind[2],
                  g_autoStats.byKind[4], g_autoStats.anchors, locs.size(), g_autoStats.roads,
                  roadsRead ? "" : " (the road network was NOT read)", g_autoStats.tooNear);
    Log("%s", b);
}

// The zone's 4x4 for the manager's spot: its facing about Z, its place in row 3.
void MatrixOf(const Zone& z, float m[16]) {
    const float a = z.facingDeg * 0.017453293f;
    const float c = std::cos(a), s = std::sin(a);
    const float rows[16] = {c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, z.at[0], z.at[1], z.at[2], 1};
    std::memcpy(m, rows, sizeof(rows));
}

void Publish(uint64_t now) {
    const int w = g_director.Waiting();
    std::lock_guard lock(g_mu);
    if (w < 0) {
        g_pending.zone = -1;
        return;
    }
    const Zone& z = g_director.zones()[static_cast<size_t>(w)];
    Pending p;
    p.zone = w;
    p.gen = g_gen;
    p.kind = z.kind;
    p.encounter = EncounterOf(z.kind);
    p.fallback = g_director.WaitedPast(w, now, kFallbackMs);
    p.spacingCm = SpacingOf(z, g_now) * 100.0f;
    MatrixOf(z, p.matrix);
    g_pending = p;
}

void TakeResults(uint64_t now, std::vector<std::string>& lines) {
    std::vector<Result> rs;
    {
        std::lock_guard lock(g_mu);
        rs.swap(g_results);
    }
    for (const Result& r : rs) {
        if (r.gen != g_gen) continue;
        switch (r.what) {
            case ResultKind::Spawned: {
                const Zone& z = g_director.zones()[static_cast<size_t>(r.zone)];
                g_director.Spawned(r.zone, r.pool, r.proxy, Hex(r.proxy).c_str(), now, &lines);
                if (static_cast<size_t>(r.zone) < g_madeInstance.size()) g_madeInstance[static_cast<size_t>(r.zone)] = 0;
                if (z.kind == Kind::Oni) {
                    onigroups::ZoneWants(z.at, kOniWantMs);
                    lines.push_back("zones: " + z.name + ": oni: its first roster to start is made an Oni group (oni.txt)");
                }
                break;
            }
            case ResultKind::Refused: g_director.Refused(r.zone, r.code, now, &lines); break;
            case ResultKind::NoProxy: g_director.NoProxy(r.zone, now, &lines); break;
        }
    }
}

// The live zones' groups: an instance seen, then gone.
void WatchLive(const float jin[3], bool haveJin, uint64_t now, std::vector<std::string>& lines) {
    for (size_t i = 0; i < g_director.runs().size(); ++i) {
        const Run& r = g_director.runs()[i];
        if (r.phase != Phase::Live || !r.proxy) continue;
        const uintptr_t inst = Get<uintptr_t>(r.proxy + sd::kProxyObjInstance, 0);
        uintptr_t& seen = g_madeInstance[i];
        const float d = haveJin ? std::hypot(g_director.zones()[i].at[0] - jin[0], g_director.zones()[i].at[1] - jin[1]) / 100.0f
                                : -1.0f;
        if (!seen) {
            if (HeapLike(inst)) {
                seen = inst;
            } else if (now - r.sinceMs > kMadeWithinMs) {
                g_director.NotMade(static_cast<int>(i), now, &lines);
            }
            continue;
        }
        if (inst != seen) {
            seen = 0;
            g_director.Gone(static_cast<int>(i), d, now, g_playS, &lines);
        }
    }
}

void Summary(uint64_t now) {
    Counts c = g_director.Tally();
    c.deadSwaps = g_deadSwaps.load(std::memory_order_relaxed);
    size_t autos = 0, places = 0;
    for (const Zone& z : g_director.zones()) {
        autos += z.source == Source::Auto;
        places += z.source == Source::Freed || z.source == Source::Fort;
    }
    Log("%s", SummaryLine(g_director.zones().size(), autos, places, c, g_now.live, g_now.on).c_str());
    int deadFree = 0, onlyFree = 0;
    const int dead = CountProxies(kJapaneseDead, &deadFree);
    const int only = CountProxies(3, &onlyFree);
    Log("%s: proxies: JapaneseDead %d free of %d, MongolOnly %d free of %d; pools that could not take the waiting zone: %d",
        kTag, deadFree, dead, onlyFree, only, g_notTaken.exchange(0, std::memory_order_relaxed));
    for (const DeadOwner& o : g_deadOwners) {
        Log("battlefield dead: 0x%llX: %d of %d group(s) up, %d waiting or up; JapaneseDead proxies free %d of %d",
            static_cast<unsigned long long>(o.id), g_director.OwnerLive(o.id), o.groups, g_director.OwnerBusy(o.id),
            deadFree, dead);
    }
    (void)now;
}

void Mark(uintptr_t jinObj) {
    float at[3] = {};
    if (!occupation::PlaceOf(jinObj, at)) {
        Log("%s: mark: the onryō's place did not read: no zone marked", kTag);
        return;
    }
    float eye[3] = {}, yaw = 0.0f;
    const bool view = overrun::LastView(eye, &yaw);
    MarkAsk m;
    std::memcpy(m.at, at, sizeof(at));
    m.facingDeg = view ? std::fmod(yaw * 57.29578f + 360.0f, 360.0f) : 0.0f;
    m.atMs = GetTickCount64();
    std::lock_guard lock(g_setMu);
    if (g_marks.size() < 8) g_marks.push_back(m);
}

void NoteImage(const feature::ImageCtx& c) {
    if (!g_hooked.load(std::memory_order_acquire)) return;
    const uint64_t now = c.nowMs ? c.nowMs : GetTickCount64();
    // Ctrl+F7 (every image: a short press is not missed) and the war table's row.
    const bool down = (GetAsyncKeyState(VK_F7) & 0x8000) != 0 && (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool key = down && !g_keyWas;
    g_keyWas = down;
    const bool asked = g_markAsked.exchange(false, std::memory_order_relaxed);
    const uintptr_t jinObj = c.jin ? c.jin : occupation::JinNow();
    if ((key || asked) && jinObj) Mark(jinObj);
    // The play clock: images of play only.
    const bool play = c.gameplay && !c.menu;
    if (play && g_lastImage && now > g_lastImage && now - g_lastImage < 1000) g_playS += (now - g_lastImage) / 1000.0;
    g_lastImage = now;
    if (now < g_nextTick) return;
    g_nextTick = now + kTickMs;
    std::vector<std::string> lines;
    {
        std::lock_guard lock(g_setMu);
        if (g_settingsVersion != g_nowVersion) {
            g_nowVersion = g_settingsVersion;
            g_now = g_settings;
            g_hand = g_now.zones;
            g_on.store(g_now.on, std::memory_order_relaxed);
            g_deadProxies.store(g_now.on && g_now.deadProxies, std::memory_order_relaxed);
            g_autoMade = false;  // made again, kept clear of the marks as they are now
            g_nextAutoTry = 0;
            Rebuild("zones.txt read");
        }
        if (g_bookLoaded) {
            g_bookLoaded = false;
            g_playS = g_bookPlay;
            for (const BookEntry& e : g_bookEntries) g_director.Restore(e.name, e.timesCleared, e.restUntilS);
            Log("%s: the zone book: %zu zone record(s), play clock %.0f s", kTag, g_bookEntries.size(), g_playS);
        }
    }
    const uintptr_t mgr = sd::ManagerNow();
    // A new world: the game's groups are new; the auto zones are made again once it stands.
    if ((jinObj && jinObj != g_jinWas) || (mgr && mgr != g_mgrWas)) {
        g_jinWas = jinObj;
        g_mgrWas = mgr;
        g_worldAt = now;
        g_director.NewWorld(&lines);
        g_loadSeq.fetch_add(1, std::memory_order_release);
        g_nextProxies = 0;
    }
    if (!g_autoMade && g_now.on && g_now.autoZones && mgr && jinObj && now - g_worldAt >= kSettleMs &&
        now >= g_nextAutoTry) {
        g_nextAutoTry = now + kSettleMs;  // the map locations may not read yet: again in 5 s
        MakeAuto();
        if (g_autoMade) Rebuild("the auto zones made");
    }
    if (mgr && now >= g_nextProxies) {
        g_nextProxies = now + kProxiesMs;
        ReadProxies(mgr);
        g_places = BookPlaces();
        const int bodies = g_bfBodies.load(std::memory_order_relaxed);
        if (bodies != g_bfBodiesWas) {
            g_bfBodiesWas = bodies;
            Log("battlefield dead: %d bod%s wanted round each stronghold (fortress_react.txt `dead`): %d group(s) of "
                "the game's dead, %d spot(s) %.0f..%.0f m from its centre%s",
                bodies, bodies == 1 ? "y" : "ies", DeadGroupsFor(bodies), BattlefieldSpotCount(DeadGroupsFor(bodies)),
                kBfRingInM, kBfRingOutM, bodies > 0 ? "" : " (none: `dead 0`, `no_dead`, or fortress_react.txt off or probe)");
        }
        const std::vector<Zone> pz = PlaceZones(g_places, DeadGroupsFor(bodies));
        const std::string key = PlaceKey(pz);
        if (key != g_placeKey) {
            g_placeKey = key;
            g_placeZones = pz;
            std::vector<std::pair<uint64_t, int>> liveBefore;
            for (const DeadOwner& o : g_deadOwners) liveBefore.push_back({o.id, g_director.OwnerLive(o.id)});
            Rebuild("the book's places changed");
            SayDeadBatches(liveBefore);
        }
        g_dormant.assign(g_director.zones().size(), false);
        for (size_t i = 0; i < g_director.zones().size(); ++i) g_dormant[i] = Dormant(g_director.zones()[i], g_places);
    }
    float jin[3] = {};
    const bool haveJin = play && mgr && jinObj && occupation::PlaceOf(jinObj, jin);
    float eye[3] = {}, yaw = 0.0f;
    const bool view = overrun::LastView(eye, &yaw);
    TakeResults(now, lines);
    WatchLive(jin, haveJin, now, lines);
    if (g_dormant.size() != g_director.zones().size()) g_dormant.assign(g_director.zones().size(), false);
    g_director.Tick(g_now, g_dormant, haveJin, jin, view, eye, yaw, now, g_playS, &lines);
    Publish(now);
    SayAll(lines);
    // The book's text for the control thread, when it changed.
    {
        const std::string text = SaveBook(g_playS, g_director);
        std::lock_guard lock(g_setMu);
        // The play clock alone moves it every tick: only the records' changes count.
        const size_t cut = text.find('\n', text.find('\n') + 1);
        const std::string old = g_bookText;
        const size_t oldCut = old.find('\n', old.find('\n') + 1);
        if (old.empty() || cut == std::string::npos || oldCut == std::string::npos ||
            text.substr(cut) != old.substr(oldCut)) {
            ++g_bookTextVersion;
        }
        g_bookText = text;
    }
    if (now >= g_nextSummary) {
        g_nextSummary = now + kSummaryMs;
        if (g_now.on) Summary(now);
    }
}

// --- The control thread ---------------------------------------------------------------------------

std::wstring Wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(n > 0 ? static_cast<size_t>(n) : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

// Beside the player's saves, as the territory book (TerritoryGame.cpp Folder).
std::wstring Folder(const std::wstring& dir) {
    std::wstring player = modsave::PlayerFolder();
    if (player.empty() || dir.empty()) return {};
    if (modsave::ActiveWhere() == modsave::Where::Mod) return modsave::WithSlash(player) + kFolder + L"\\";
    while (!player.empty() && (player.back() == L'\\' || player.back() == L'/')) player.pop_back();
    const size_t cut = player.find_last_of(L"\\/");
    const std::wstring id = cut == std::wstring::npos ? player : player.substr(cut + 1);
    if (id.empty()) return {};
    return modsave::WithSlash(dir) + modsave::kFolderName + L"\\" + id + L"\\" + kFolder + L"\\";
}

uint32_t g_handledLoad = 0, g_readsAtLoad = 0, g_handledWrites = 0, g_writtenVersion = 0;
bool g_firstLoad = true;
lib::Debounce g_debounce;

void Files(const std::wstring& dir) {
    const std::wstring folder = Folder(dir);
    const uint32_t load = g_loadSeq.load(std::memory_order_acquire);
    const equipment::SlotFeed feed = equipment::SlotFeedNow();
    if (load != g_handledLoad) {
        g_handledLoad = load;
        const bool readSince = feed.reads != g_readsAtLoad;
        g_readsAtLoad = feed.reads;
        const lib::Source src = lib::ChooseSource(feed.hooked, readSince, g_firstLoad);
        g_firstLoad = false;
        std::wstring file;
        if (!folder.empty() && src == lib::Source::SlotFile) {
            const std::string stem = lib::SlotStem(feed.lastRead);
            if (!stem.empty()) file = folder + Wide(stem) + L".txt";
        } else if (!folder.empty() && src == lib::Source::Current) {
            file = folder + kCurrent + L".txt";
        }
        std::string text;
        double play = 0.0;
        std::vector<BookEntry> entries;
        int bad = 0;
        if (!file.empty() && equipment::ReadText(std::filesystem::path(file), &text) && LoadBook(text, &play, &entries, &bad)) {
            std::lock_guard lock(g_setMu);
            g_bookLoaded = true;
            g_bookPlay = play;
            g_bookEntries = entries;
            Log("%s: load %u: the zone book read (%s): %zu record(s)%s", kTag, load, lib::SourceText(src), entries.size(),
                bad ? ", some lines not understood" : "");
        } else if (src != lib::Source::Keep) {
            std::lock_guard lock(g_setMu);
            g_bookLoaded = true;
            g_bookPlay = 0.0;
            g_bookEntries.clear();
            Log("%s: load %u: a fresh zone book (%s%s)", kTag, load, lib::SourceText(src),
                file.empty() ? (folder.empty() ? ", the save folder not known yet" : "") : ", no file yet");
        }
        g_handledWrites = feed.writes;
    }
    if (folder.empty()) return;
    std::string text;
    uint32_t version = 0;
    {
        std::lock_guard lock(g_setMu);
        text = g_bookText;
        version = g_bookTextVersion;
    }
    if (text.empty()) return;
    if (feed.writes != g_handledWrites) {  // the game wrote a slot: the book beside it
        g_handledWrites = feed.writes;
        const std::string stem = lib::SlotStem(feed.lastWritten);
        std::string err;
        if (!stem.empty() && !equipment::WriteAtomic(std::filesystem::path(folder + Wide(stem) + L".txt"), text, &err)) {
            Log("%s: the zone book could NOT be written beside %s: %s", kTag, feed.lastWritten.c_str(), err.c_str());
        }
    }
    const uint64_t now = GetTickCount64();
    if (version != g_writtenVersion) {
        g_writtenVersion = version;
        g_debounce.Mark(now);
    }
    if (g_debounce.Due(now, kQuietMs)) {
        g_debounce.Done();
        std::string err;
        if (!equipment::WriteAtomic(std::filesystem::path(folder + kCurrent + L".txt"), text, &err)) {
            Log("%s: the zone book could NOT be written (current): %s", kTag, err.c_str());
        }
    }
}

std::string g_lastText = "?";
bool g_lastPresent = false;
std::string g_lastMarkName;
Kind g_lastMarkKind = Kind::Patrol;
uint64_t g_lastMarkMs = 0;

void WriteMarks(const std::wstring& dir) {
    std::vector<MarkAsk> marks;
    {
        std::lock_guard lock(g_setMu);
        marks.swap(g_marks);
    }
    for (const MarkAsk& m : marks) {
        bool there = false;
        std::string text = switches::ReadFile(dir + kSwitch, &there);
        if (!there) text = kShippedText;
        std::string line;
        if (!g_lastMarkName.empty() && m.atMs - g_lastMarkMs < kCycleMs && text.find("zone " + g_lastMarkName + " ") != std::string::npos) {
            g_lastMarkKind = NextMarkKind(g_lastMarkKind);
            text = WithKind(text, g_lastMarkName, g_lastMarkKind);
            line = "zones: " + g_lastMarkName + " is now " + KindName(g_lastMarkKind) + " (a second press within 3 s)";
        } else {
            g_lastMarkName = NextMarkName(text);
            g_lastMarkKind = Kind::Patrol;
            if (!text.empty() && text.back() != '\n') text += '\n';
            text += ZoneLine(g_lastMarkName, m.at, 30.0f, Kind::Patrol, 1, 20, m.facingDeg);
            char b[240];
            std::snprintf(b, sizeof(b), "zones: marked %s at (%.1f %.1f %.1f) m, patrol, 30 m, facing %.0f deg (zones.txt%s)",
                          g_lastMarkName.c_str(), m.at[0] / 100.0f, m.at[1] / 100.0f, m.at[2] / 100.0f, m.facingDeg,
                          there ? "" : ", made with the shipped text");
            line = b;
        }
        g_lastMarkMs = m.atMs;
        std::ofstream out(dir + kSwitch, std::ios::binary | std::ios::trunc);
        out << text;
        Log("%s%s", line.c_str(), out ? "" : " -- zones.txt could NOT be written");
    }
}

void ReadSwitch(const std::wstring& dir) {
    WriteMarks(dir);
    bool on = false;
    const std::string text = switches::SwitchText(dir, kSwitch, &on);
    if (text != g_lastText || on != g_lastPresent) {
        int bad = 0;
        std::string badText;
        Settings s = Parse(text, on, &bad, &badText);
        const bool hooked = g_hooked.load(std::memory_order_acquire);
        if (on || g_lastPresent) {
            Log("%s: zones.txt %s: %zu marked zone group(s), auto %s, live %d, wake ring %.0f..%.0f m, spacing %.0f m, "
                "dead_proxies %s; %d line(s) not understood%s%s%s",
                kTag, s.on ? "read" : "off", s.zones.size(), s.autoZones ? "on" : "off", s.live, s.nearM, s.farM,
                s.spacingM, s.deadProxies ? "on" : "off", bad, bad ? " (first: " : "", bad ? (badText + ")").c_str() : "",
                s.on && !hooked ? " (its hooks are NOT in: the file must be there at the game's start)" : "");
        }
        std::lock_guard lock(g_setMu);
        g_settings = std::move(s);
        ++g_settingsVersion;
        g_lastText = text;
        g_lastPresent = on;
    }
    if (g_hooked.load(std::memory_order_acquire)) Files(dir);
}

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "spawnzones"; }
    std::wstring_view Switch() const override { return kSwitch; }
    bool Install(const feature::InstallCtx& c) override {
        spawnzones::Install(c.base, c.dir);
        return true;
    }
    void Remove() override {
        g_on.store(false, std::memory_order_relaxed);
        g_hooked.store(false, std::memory_order_release);
        g_spotHook = {};
        g_proxyHook = {};
    }
    void ReadSwitch(const feature::SwitchView& v) override { spawnzones::ReadSwitch(v.Dir()); }
    void OnImage(const feature::ImageCtx& c) override { NoteImage(c); }
};
TableRowFeature g_tableRow;

}  // namespace

void AskMark() { g_markAsked.store(true, std::memory_order_relaxed); }

void SetBattlefieldDead(int bodies) {
    g_bfBodies.store(std::clamp(bodies, 0, kDeadMostBodies), std::memory_order_relaxed);
}

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::spawnzones
