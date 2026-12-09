#include "game/OverrunGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "common/Log.h"
#include "game/Fortress.h"
#include "game/MoreEnemies.h"
#include "game/Occupation.h"
#include "game/OccupationGame.h"
#include "game/OniGroups.h"
#include "game/Overrun.h"
#include "game/SpawnSystem.h"
#include "game/SystemicDump.h"
#include "game/SystemicDumpGame.h"

// The mod's own save (feat/mod-save): camps writes the game's save only into it, unless
// overrun.txt says allow_original_save. Until that branch is merged this build has none.
#if __has_include("game/ModSaveGame.h")
#include "game/ModSaveGame.h"
#define TSV_OVERRUN_MODSAVE 1
#else
#define TSV_OVERRUN_MODSAVE 0
#endif

namespace tsv::overrun {
namespace {

constexpr uint64_t kSettleMs = 8000;      // play after a load before the camps run
constexpr uint64_t kPoolsMs = 2000;       // the pools looked at
constexpr uint64_t kPedsMs = 5000;        // the villager kinds learned
constexpr uint64_t kTownsMs = 1000;       // the garrisons
constexpr uint64_t kSummaryMs = 10000;    // the log's summary
constexpr uint64_t kNoHostSayMs = 60000;  // "no host" said once a minute a place
constexpr int kMostHosts = 32;
constexpr int kMostPools = 512;

// --- Guarded memory ------------------------------------------------------------------------------

bool Copy(uintptr_t from, void* to, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Put(uintptr_t at, int32_t value) {
    if (at < 0x10000) return false;
    __try {
        *reinterpret_cast<volatile int32_t*>(at) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
T Get(uintptr_t at, T fallback = T{}) {
    T v{};
    return Copy(at, &v, sizeof(v)) ? v : fallback;
}

std::string Hex(uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof(b), "0x%016llX", static_cast<unsigned long long>(v));
    return b;
}

// --- What the threads share ----------------------------------------------------------------------

std::atomic<bool> g_on{false};
std::atomic<bool> g_pedsLive{false};    // peds on and not dry: the hook refuses
std::atomic<uint32_t> g_generation{0};  // overrun.txt changed
std::mutex g_mutex;
Settings g_settings;                     // under g_mutex
std::vector<std::string> g_lines;        // the game thread's, for the log (under g_mutex)
std::vector<std::string> g_record;       // for fortress_changes.txt (under g_mutex)
State g_state;                           // overrun_state.txt (under g_mutex)
bool g_stateDirty = false;               // (under g_mutex)
bool g_stateRead = false;                // (under g_mutex)
Tally g_tally;                           // (under g_mutex)

// The villager kinds, read by the hook without a lock: written once each, then counted.
std::atomic<uint64_t> g_pedKinds[kMostPedKinds] = {};
std::atomic<int> g_pedCount{0};
std::atomic<uint64_t> g_pedsRefused{0};
std::mutex g_pedWrite;

void Say(const std::string& line) {
    std::lock_guard lock(g_mutex);
    if (g_lines.size() < 4000) g_lines.push_back(line);
}

void Record(const std::string& line) {
    std::lock_guard lock(g_mutex);
    if (g_record.size() < 4000) g_record.push_back(line);
}

template <typename F>
void Count(F f) {
    std::lock_guard lock(g_mutex);
    f(g_tally);
}

bool HasPedKind(uint64_t kind) {
    const int n = g_pedCount.load(std::memory_order_acquire);
    for (int i = 0; i < n; ++i) {
        if (g_pedKinds[i].load(std::memory_order_relaxed) == kind) return true;
    }
    return false;
}

// True when it is new.
bool AddPedKind(uint64_t kind) {
    if (!kind) return false;
    std::lock_guard lock(g_pedWrite);
    if (HasPedKind(kind)) return false;
    const int n = g_pedCount.load(std::memory_order_relaxed);
    if (n >= kMostPedKinds) return false;
    g_pedKinds[n].store(kind, std::memory_order_relaxed);
    g_pedCount.store(n + 1, std::memory_order_release);
    return true;
}

// --- The game thread's ----------------------------------------------------------------------------

Settings g_now;  // the game thread's copy
uint32_t g_seenGeneration = ~0u;
occupation::LoadWatch g_watch;
uint64_t g_lastPools = 0, g_lastPeds = 0, g_lastTowns = 0;
bool g_redoneThisLaunch = false;

std::string Narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(n > 0 ? static_cast<size_t>(n) : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

// Which save the camps would write, and whether they may.
Gate SaveNow(std::string* key) {
#if TSV_OVERRUN_MODSAVE
    const bool active = modsave::ActiveWhere() == modsave::Where::Mod;
    if (key) *key = SaveKey(active ? "mod:" + Narrow(modsave::PlayerFolder()) : std::string("original"));
    return SaveGate(true, active, g_now.allowOriginalSave);
#else
    if (key) *key = "original";
    return SaveGate(false, false, g_now.allowOriginalSave);
#endif
}

// --- camps ------------------------------------------------------------------------------------------

struct CampJob {
    fortress::Candidate c;
    int16_t occSlot = -1;
    int32_t occFrom = -1;
    bool retake = false;
    bool wantNotOcc = false;
    uintptr_t notOccTask = 0;
    int16_t notOccSlot = -1;
    int32_t notOccFrom = -1;
    bool occTook = false;
};

enum class CampPhase { Idle, CheckOcc, CheckNotOcc };
CampPhase g_campPhase = CampPhase::Idle;
uint64_t g_campAt = 0;
std::vector<CampJob> g_campJobs;

std::string PlaceName(const fortress::Candidate& c) {
    char b[160];
    std::snprintf(b, sizeof(b), "%s %s at (%.0f, %.0f, %.0f)", fortress::KindName(c.kind), Hex(c.key).c_str(),
                  c.pos[0], c.pos[1], c.pos[2]);
    return b;
}

// Every location with an Occupied-kind mission, as fortress.txt reads them (FortressGame.cpp).
struct Read {
    fortress::Candidate c;
    occupation::Task occ, notOcc;
};

bool ReadCamps(const std::vector<occupation::Location>& locations, std::vector<Read>* out) {
    const std::map<uint64_t, int> shared = occupation::SharedCounts(locations);
    const bool canRequest = occupation::CanRequest();
    for (const occupation::Location& l : locations) {
        const occupation::Task& t = l.task[occupation::kOccupied];
        if (l.classId != 0x116 || !t.set) continue;
        Read r;
        r.occ = t;
        r.notOcc = l.task[occupation::kNotOccupied];
        fortress::Candidate& c = r.c;
        c.key = t.read ? t.id : 0;
        c.kind = l.dataRead ? l.kind : -1;
        c.occupied = l.occupiedRead ? l.occupied : -9;
        const auto fill = [canRequest](const occupation::Task& from, fortress::TaskSlot* to) {
            to->set = from.set;
            to->read = from.set && from.read && from.headRead;
            to->id = from.id;
            to->msnk = occupation::NodeMissionKind(from);
            to->state = from.state;
            to->graphOk = canRequest && to->read && occupation::GraphTask(from) != 0;
        };
        fill(t, &c.occ);
        fill(r.notOcc, &c.notOcc);
        const occupation::Task& replay = l.task[occupation::kReplay];
        c.sameAsOther = t.read && ((r.notOcc.set && r.notOcc.read && r.notOcc.id == t.id) ||
                                   (replay.set && replay.read && replay.id == t.id));
        const auto n = shared.find(t.id);
        c.shared = t.read && n != shared.end() && n->second > 1;
        std::memcpy(c.pos, l.pos, sizeof(c.pos));
        if (!IsCampKind(c.kind)) continue;
        out->push_back(r);
    }
    return true;
}

void RunCamps(const std::vector<occupation::Location>& locations, uint64_t now) {
    std::string key;
    const Gate gate = SaveNow(&key);
    bool retakeDone = false;
    {
        std::lock_guard lock(g_mutex);
        retakeDone = g_state.retaken.count(key) > 0;
    }
    const bool redo = g_now.redo && !g_redoneThisLaunch;
    const bool retake = !retakeDone || redo;
    const bool real = gate.write && !g_now.dry;
    if (real && !occupation::CanRequest()) {
        Say("overrun: camps: NOT done: the state request's code was not found as expected (another game build?)");
        return;
    }
    std::vector<Read> camps;
    ReadCamps(locations, &camps);
    int count[static_cast<int>(CampWhy::Count)] = {};
    std::vector<CampJob> jobs;
    int fresh = 0, retaken = 0;
    for (const Read& r : camps) {
        const CampPlan plan = PlanCamp(r.c, retake);
        ++count[static_cast<int>(plan.why)];
        if (plan.why != CampWhy::Fresh && plan.why != CampWhy::Retake) {
            if (plan.why != CampWhy::InPlay && plan.why != CampWhy::RetakeDone) {
                Say("overrun:   camp left: " + PlaceName(r.c) + ": " + CampWhyText(plan.why));
            }
            continue;
        }
        const char* what = plan.why == CampWhy::Fresh ? "fresh" : "freed";
        if (!real) {
            Say(std::string("overrun:   camp ") + (gate.write ? "would be" : "NOT") + " occupied (" + what +
                "): " + PlaceName(r.c) + (plan.notOcc ? ", then its Ambient mission Unavailable" : ""));
            continue;
        }
        const uintptr_t occTask = occupation::GraphTask(r.occ);
        CampJob j;
        j.c = r.c;
        j.occSlot = r.occ.slot;
        j.occFrom = r.c.occ.state;
        j.retake = plan.why == CampWhy::Retake;
        j.wantNotOcc = plan.notOcc;
        j.notOccTask = plan.notOcc ? occupation::GraphTask(r.notOcc) : 0;
        j.notOccSlot = r.notOcc.slot;
        j.notOccFrom = r.c.notOcc.state;
        if (!occTask || (plan.notOcc && !j.notOccTask)) {
            Say("overrun:   camp left: " + PlaceName(r.c) + ": " + CampWhyText(CampWhy::NoGraphTask));
            continue;
        }
        const bool queued = occupation::RequestState(occTask, fortress::kReqAvailable);
        Record(fortress::ChangeLine(true, r.c.occ.id, r.c.occ.state, fortress::kReqAvailable, r.c.key, r.c.kind,
                                    r.c.pos));
        Say(std::string("overrun:   camp occupied (") + what + "): " + PlaceName(r.c) + ": liberation " +
            fortress::TaskStateName(r.c.occ.state) + " -> Available" +
            (queued ? "" : " (NOT queued: the graph is not ready or an exception)"));
        if (!queued) continue;
        (j.retake ? retaken : fresh) += 1;
        jobs.push_back(j);
    }
    std::string line = std::string("overrun: camps (") + (real ? "for real" : (gate.write ? "dry" : "REFUSED")) +
                       ", save " + key + ": " + gate.why + "): " + std::to_string(camps.size()) + " camp(s) read;";
    for (int w = 0; w < static_cast<int>(CampWhy::Count); ++w) {
        if (count[w]) line += " " + std::to_string(count[w]) + " " + CampWhyText(static_cast<CampWhy>(w)) + ";";
    }
    Say(line);
    const int would = count[static_cast<int>(CampWhy::Fresh)] + count[static_cast<int>(CampWhy::Retake)];
    Count([&](Tally& t) {
        t.campsFresh += fresh;
        t.campsRetaken += retaken;
        t.campsLeft += static_cast<int>(camps.size()) - would;
        if (!gate.write) t.campsRefused += would;
    });
    if (!real) return;
    // This save's freed camps are put back once (the record is written whatever was freed).
    if (retake) {
        if (redo) g_redoneThisLaunch = true;
        std::lock_guard lock(g_mutex);
        if (g_state.retaken.insert(key).second) g_stateDirty = true;
    }
    if (jobs.empty()) return;
    const bool ran = occupation::RunRequests();
    Say(std::string("overrun: camps: the graph's queue ") + (ran ? "ran" : "FAILED to run") + "; checked in 2 s");
    g_campJobs = std::move(jobs);
    g_campPhase = CampPhase::CheckOcc;
    g_campAt = now + 2000;
}

void CampPhaseStep(uint64_t now) {
    if (g_campPhase == CampPhase::Idle || now < g_campAt) return;
    if (g_campPhase == CampPhase::CheckOcc) {
        int took = 0, not_ = 0, lowered = 0;
        for (CampJob& j : g_campJobs) {
            const int32_t raw = occupation::StateNow(j.occSlot);
            j.occTook = fortress::StateTook(fortress::kReqAvailable, raw);
            if (!j.occTook) {
                ++not_;
                Say("overrun:   camp " + PlaceName(j.c) + ": its liberation is still " + fortress::TaskStateName(raw) +
                    " (the game refused it)");
                continue;
            }
            ++took;
            if (j.wantNotOcc && occupation::RequestState(j.notOccTask, fortress::kReqUnavailable)) {
                Record(fortress::ChangeLine(false, j.c.notOcc.id, j.notOccFrom, fortress::kReqUnavailable, j.c.key,
                                            j.c.kind, j.c.pos));
                ++lowered;
            }
        }
        Say("overrun: camps: " + std::to_string(took) + " liberation(s) took, " + std::to_string(not_) +
            " did not; " + std::to_string(lowered) + " Ambient mission(s) requested Unavailable");
        if (lowered) {
            occupation::RunRequests();
            g_campPhase = CampPhase::CheckNotOcc;
            g_campAt = now + 2000;
            return;
        }
    } else if (g_campPhase == CampPhase::CheckNotOcc) {
        int took = 0, not_ = 0;
        for (const CampJob& j : g_campJobs) {
            if (!j.occTook || !j.wantNotOcc) continue;
            const int32_t raw = occupation::StateNow(j.notOccSlot);
            if (fortress::StateTook(fortress::kReqUnavailable, raw)) {
                ++took;
            } else {
                ++not_;
            }
        }
        Say("overrun: camps: freed camps' Ambient missions: " + std::to_string(took) + " took, " +
            std::to_string(not_) + " did not");
    }
    g_campJobs.clear();
    g_campPhase = CampPhase::Idle;
}

// --- pools -----------------------------------------------------------------------------------------

struct Capped {
    uintptr_t manager = 0;
    int index = -1;
    uint64_t name = 0;
    int32_t original = 0;
};
std::vector<Capped> g_capped;

uintptr_t PoolAt(uintptr_t mgr, int i) {
    return Get<uintptr_t>(mgr + systemicdump::kMgrPools) + static_cast<uintptr_t>(i) * systemicdump::kPoolStride;
}

// Put the caps back (pools off, or overrun off): only a pool still at 0, of the same manager.
void RestorePools(const char* why) {
    if (g_capped.empty()) return;
    const uintptr_t mgr = systemicdump::ManagerNow();
    int back = 0, gone = 0;
    for (const Capped& c : g_capped) {
        const uintptr_t pool = mgr == c.manager ? PoolAt(mgr, c.index) : 0;
        if (pool && Get<uint64_t>(pool + systemicdump::kPoolName) == c.name &&
            Get<int32_t>(pool + systemicdump::kPoolCap, -1) == 0 && Put(pool + systemicdump::kPoolCap, c.original)) {
            ++back;
        } else {
            ++gone;
        }
    }
    Say(std::string("overrun: pools: ") + std::to_string(back) + " friendly pool cap(s) put back (" + why + ")" +
        (gone ? ", " + std::to_string(gone) + " not (another world or changed)" : std::string()));
    Count([&](Tally& t) { t.poolsRestored += back; });
    g_capped.clear();
}

void LookAtPools() {
    const uintptr_t mgr = systemicdump::ManagerNow();
    if (!mgr) return;
    if (!g_capped.empty() && g_capped.front().manager != mgr) g_capped.clear();  // a new world's manager
    const int32_t n = Get<int32_t>(mgr + systemicdump::kMgrPoolCount, -1);
    if (n < 0 || n > kMostPools) return;
    int zeroed = 0, mixed = 0;
    for (int i = 0; i < n; ++i) {
        const uintptr_t pool = PoolAt(mgr, i);
        const uint32_t mask = Get<uint32_t>(pool + systemicdump::kPoolEncounterMask);
        const int32_t cap = Get<int32_t>(pool + systemicdump::kPoolCap, -1);
        const PoolWhy why = JudgePool(mask, cap, g_now.ronin);
        bool known = false;
        for (const Capped& c : g_capped) known = known || (c.manager == mgr && c.index == i);
        if (why == PoolWhy::Mixed && !known) {
            bool said = false;
            static std::set<std::pair<uintptr_t, int>> mixedSaid;
            said = !mixedSaid.insert({mgr, i}).second;
            if (!said) {
                ++mixed;
                Say("overrun:   pool " + std::to_string(i) + " (" +
                    systemicdump::MaskNames(mask, systemicdump::kEncounterKinds, systemicdump::EncounterKindName) +
                    "): " + PoolWhyText(why));
            }
        }
        if (why != PoolWhy::Friendly) continue;
        const std::string what = "overrun:   pool " + std::to_string(i) + " (" +
                                 systemicdump::MaskNames(mask, systemicdump::kEncounterKinds,
                                                         systemicdump::EncounterKindName) +
                                 ", cap " + std::to_string(cap) + ")";
        if (g_now.dry) {
            static std::set<std::pair<uintptr_t, int>> drySaid;
            if (drySaid.insert({mgr, i}).second) Say(what + ": would be capped to 0 (dry)");
            continue;
        }
        if (!Put(pool + systemicdump::kPoolCap, 0)) continue;
        if (!known) {
            g_capped.push_back({mgr, i, Get<uint64_t>(pool + systemicdump::kPoolName), cap});
            Say(what + ": " + PoolWhyText(why));
            ++zeroed;
        }
    }
    if (zeroed || mixed) {
        Count([&](Tally& t) {
            t.poolsZeroed += zeroed;
            t.poolsMixed += mixed;
        });
    }
}

// --- peds ------------------------------------------------------------------------------------------

void LearnPeds() {
    static enemies::RosterKind kinds[512];  // large: not on the game's stack
    const int n = enemies::RosterKinds(kinds, 512);
    int added = 0;
    for (int i = 0; i < n; ++i) {
        if (!CivilianArchetype(kinds[i].archetype)) continue;
        if (!AddPedKind(kinds[i].kind)) continue;
        ++added;
        Say("overrun: peds: a villager's kind learned: " + Hex(kinds[i].kind) + " (" +
            animal::kTable[kinds[i].archetype].name + "); its roster starts refuse it from now on" +
            (g_now.dry ? " (dry: not refused)" : ""));
        std::lock_guard lock(g_mutex);
        if (g_state.peds.size() < kMostPedKinds && g_state.peds.insert(kinds[i].kind).second) g_stateDirty = true;
    }
    (void)added;
}

// --- towns: the garrisons ------------------------------------------------------------------------

std::vector<Garrison> g_places;
std::map<uint64_t, uint64_t> g_noHostSaid;  // place -> when said
std::map<uint64_t, uint64_t> g_lastTry;     // place -> last host search
uint32_t g_nextGroup = 1;
uint64_t g_oniKinds[onigroups::kDefaultKindCount] = {};
uint32_t g_oniRefused = 0;  // kinds the spawn manager said no to (this load)
int g_nextOni = 0;

void TakePlaces(const std::vector<occupation::Location>& locations) {
    g_places.clear();
    g_noHostSaid.clear();
    g_lastTry.clear();
    g_oniRefused = 0;
    std::map<int32_t, int> byKind;
    for (const occupation::Location& l : locations) {
        if (l.classId != 0x116 || !l.dataRead || !l.posRead || !g_now.GarrisonKind(l.kind)) continue;
        Garrison g;
        g.key = l.label != ~0ull ? l.label : static_cast<uint64_t>(l.ptr);
        g.kind = l.kind;
        std::memcpy(g.at, l.pos, sizeof(g.at));
        g_places.push_back(g);
        ++byKind[l.kind];
    }
    std::string line = "overrun: towns: " + std::to_string(g_places.size()) + " place(s) to garrison (";
    bool first = true;
    for (const auto& [kind, n] : byKind) {
        line += std::string(first ? "" : ", ") + std::to_string(n) + " " + fortress::KindName(kind);
        first = false;
    }
    line += "); garrison only (the map's OCCUPIED_STATE hook is not built)";
    Say(line);
}

std::string GName(const Garrison& g) {
    char b[160];
    std::snprintf(b, sizeof(b), "%s %s at (%.0f, %.0f, %.0f)", fortress::KindName(g.kind), Hex(g.key).c_str(), g.at[0],
                  g.at[1], g.at[2]);
    return b;
}

bool Hosting(uintptr_t roster, const Garrison* self) {
    for (const Garrison& g : g_places) {
        if (&g != self && g.active && g.roster == roster && spawnsys::IsRoster(roster)) return true;
    }
    return false;
}

void StartGarrison(Garrison& g, uint64_t now) {
    auto& last = g_lastTry[g.key];
    if (last && now - last < 10000) return;
    last = now;
    static enemies::HostileRoster found[kMostHosts];
    static Host hosts[kMostHosts];
    const int n = enemies::HostileRostersNear(g.at, g_now.hostM * 100.0f, found, kMostHosts);
    for (int i = 0; i < n; ++i) {
        hosts[i] = Host{};
        hosts[i].roster = found[i].roster;
        hosts[i].donor = found[i].member;
        std::memcpy(hosts[i].at, found[i].at, sizeof(hosts[i].at));
        hosts[i].hosting = Hosting(found[i].roster, &g);
    }
    const int best = ChooseHost(hosts, n, g.at, g_now.hostM);
    if (best < 0) {
        auto& said = g_noHostSaid[g.key];
        if (!said || now - said >= kNoHostSayMs) {
            said = now;
            Say("overrun: towns: " + GName(g) + ": no hostile roster of the game's within " +
                std::to_string(static_cast<int>(g_now.hostM)) + " m to host its garrison (" + std::to_string(n) +
                " found, all hosting): waiting");
            Count([](Tally& t) { ++t.garrisonsNoHost; });
        }
        return;
    }
    if (g_now.dry) {
        auto& said = g_noHostSaid[g.key];
        if (!said || now - said >= kNoHostSayMs) {
            said = now;
            Say("overrun: towns: " + GName(g) + ": would garrison " + std::to_string(g_now.size) + " (" +
                std::to_string(g_now.oni) + " Oni) in roster " + Hex(hosts[best].roster) + " (dry)");
        }
        return;
    }
    g.active = true;
    g.done = false;
    g.leftMs = 0;
    g.roster = hosts[best].roster;
    g.donor = hosts[best].donor;
    g.wanted = g_now.size;
    g.made = g.failures = 0;
    g.lastMakeMs = 0;
    g.group = g_nextGroup++;
    if (!g_nextGroup) g_nextGroup = 1;
    Count([](Tally& t) { ++t.garrisonsStarted; });
    Say("overrun: towns: " + GName(g) + ": garrison " + std::to_string(g.group) + " starts: " +
        std::to_string(g.wanted) + " (" + std::to_string(g_now.oni) + " Oni) in roster " + Hex(g.roster) + ", " +
        std::to_string(static_cast<int>(FlatM(hosts[best].at, g.at))) + " m from the place");
}

void FillGarrison(Garrison& g, uint64_t now) {
    if (!FillDue(g, now)) return;
    g.lastMakeMs = now;
    if (!spawnsys::IsRoster(g.roster)) {
        Say("overrun: towns: garrison " + std::to_string(g.group) + ": its host roster ended (" +
            std::to_string(g.made) + " made); a new host is looked for");
        g.active = false;
        g.roster = g.donor = 0;
        return;
    }
    const uintptr_t entry = spawnsys::EntryOf(g.roster, g.donor);
    if (!entry) {
        g.failures = kGarrisonFailures;
        Say("overrun: towns: garrison " + std::to_string(g.group) + ": its host's entry is gone (" +
            std::to_string(g.made) + " made)");
        return;
    }
    spawnsys::Request r;
    r.caller = spawnsys::Caller::Overrun;
    r.roster = g.roster;
    r.entry = entry;
    r.group = g.group;
    r.faction = spawnsys::Faction::Mongol;
    if (OniMember(g.made, g.wanted, g_now.oni)) {
        for (int k = 0; k < onigroups::kDefaultKindCount; ++k) {
            const int which = (g_nextOni + k) % onigroups::kDefaultKindCount;
            if (g_oniRefused & (1u << which)) continue;
            r.kind = g_oniKinds[which];
            r.faction = spawnsys::Faction::Oni;
            g_nextOni = which + 1;
            break;
        }
    }
    const char* why = "";
    spawnsys::Refusal no = spawnsys::Refusal::None;
    const uintptr_t member = spawnsys::Spawn(r, &why, &no);
    if (member) {
        ++g.made;
        Count([&](Tally& t) { (r.faction == spawnsys::Faction::Oni ? t.oniMade : t.mongolsMade) += 1; });
        if (g.made >= g.wanted) {
            g.done = true;
            Say("overrun: towns: garrison " + std::to_string(g.group) + " made: " + std::to_string(g.made) + " at " +
                GName(g));
        }
        return;
    }
    if (no == spawnsys::Refusal::MayNot && r.faction == spawnsys::Faction::Oni) {
        for (int k = 0; k < onigroups::kDefaultKindCount; ++k) {
            if (g_oniKinds[k] == r.kind) g_oniRefused |= 1u << k;
        }
        Say(std::string("overrun: towns: an Oni kind refused by the spawn manager (") + why +
            "): the garrison makes Mongols in its place");
        if (g_oniRefused == (1u << onigroups::kDefaultKindCount) - 1) g_now.oni = 0;
        return;
    }
    if (spawnsys::Limit(no)) return;  // a wait: the next look tries again
    ++g.failures;
    Count([](Tally& t) { ++t.membersRefused; });
    Say("overrun: towns: garrison " + std::to_string(g.group) + ": not made: " + why);
}

void LookAtTowns(uint64_t now) {
    if (g_places.empty() || !spawnsys::Ready()) return;
    const uintptr_t jin = occupation::JinNow();
    float at[3] = {};
    if (!jin || !occupation::PlaceOf(jin, at)) return;
    // Not in the story's big battles (intro_horde.txt's): those are the horde's.
    const bool battle = enemies::HordeBigBattle();
    for (Garrison& g : g_places) {
        const GStep step = NextGarrison(g, FlatM(at, g.at), now, g_now);
        if (step == GStep::Rearm) {
            Say("overrun: towns: " + GName(g) + ": Jin was away long enough: garrisoned again when he comes back");
        } else if (step == GStep::Start && !battle) {
            StartGarrison(g, now);
        } else if (step == GStep::Fill && !battle) {
            FillGarrison(g, now);
        }
    }
}

// --- The load ----------------------------------------------------------------------------------------

bool g_loadDue = false;
uint64_t g_loadSince = 0;

void OnLoad(uint64_t now) {
    std::vector<occupation::Location> locations;
    int bad = 0;
    if (!occupation::ReadLocations(&locations, &bad)) {
        if (now - g_loadSince > 30000) {
            Say("overrun: the map locations did not read for 30 s after the load: camps and towns wait for the next load");
            g_loadDue = false;
        }
        return;
    }
    g_loadDue = false;
    if (occupation::LayoutLooksWrong(static_cast<int>(locations.size()) - bad, bad)) {
        Say("overrun: NOT done: " + std::to_string(bad) + " of " + std::to_string(locations.size()) +
            " map locations do not read as this build's: the layout is not trusted");
        return;
    }
    Say("overrun: load " + std::to_string(g_watch.loads) + ": " + std::to_string(locations.size()) +
        " map locations read");
    if (g_now.Towns()) TakePlaces(locations);
    if (g_now.Camps() && g_campPhase == CampPhase::Idle) RunCamps(locations, now);
}

}  // namespace

// --- The entry points ---------------------------------------------------------------------------------

bool RefuseStart(uint64_t kind) {
    if (!g_pedsLive.load(std::memory_order_relaxed)) return false;
    if (!RefuseKind(true, false, true, HasPedKind(kind))) return false;
    g_pedsRefused.fetch_add(1, std::memory_order_relaxed);
    return true;
}

bool FriendliesOut() {
    if (!g_on.load(std::memory_order_relaxed)) return false;
    std::lock_guard lock(g_mutex);
    return g_settings.Pools() || g_settings.Peds();
}

void NoteImage(bool gameplay, bool menu) {
    const uint32_t generation = g_generation.load(std::memory_order_acquire);
    if (generation != g_seenGeneration) {
        g_seenGeneration = generation;
        const Settings was = g_now;
        {
            std::lock_guard lock(g_mutex);
            g_now = g_settings;
        }
        if (!g_now.Pools() || g_now.dry) RestorePools(g_now.on ? "pools off or dry" : "overrun.txt off");
        if (!g_now.Towns() && was.Towns()) g_places.clear();
        if (g_now.on && !was.on) g_watch = occupation::LoadWatch{};  // runs at once in a settled world
        for (int i = 0; i < onigroups::kDefaultKindCount; ++i) {
            g_oniKinds[i] = legends::NameHash(onigroups::kDefaultKinds[i]);
        }
    }
    if (!g_now.on) return;
    const uint64_t now = GetTickCount64();
    const uintptr_t jin = occupation::JinNow();
    if (g_watch.Update(now, jin, jin != 0, gameplay && !menu, static_cast<uint32_t>(kSettleMs))) {
        g_loadDue = true;
        g_loadSince = now;
        g_places.clear();
        g_campJobs.clear();
        g_campPhase = CampPhase::Idle;
    }
    if (g_loadDue) OnLoad(now);
    CampPhaseStep(now);
    const bool play = gameplay && !menu && jin;
    if (g_now.Pools() && play && now - g_lastPools >= kPoolsMs) {
        g_lastPools = now;
        LookAtPools();
    }
    if (g_now.Peds() && play && now - g_lastPeds >= kPedsMs) {
        g_lastPeds = now;
        LearnPeds();
    }
    if (g_now.Towns() && play && now - g_lastTowns >= kTownsMs) {
        g_lastTowns = now;
        LookAtTowns(now);
    }
}

namespace {

std::string ReadText(const std::wstring& path, bool* present) {
    std::ifstream file(path, std::ios::binary);
    *present = static_cast<bool>(file);
    if (!file) return {};
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

uint64_t g_lastSummary = 0;
Tally g_lastSaid;
bool g_piecesAsked = false;

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    bool present = false;
    const std::string text = ReadText(dir + L"overrun.txt", &present);
    static std::string lastText = "?";
    static bool lastPresent = false;
    if (text != lastText || present != lastPresent) {
        int bad = 0;
        const Settings s = Parse(text, present, &bad);
        if (present || lastPresent) {
            Log("overrun: overrun.txt %s%s", Describe(s).c_str(),
                bad ? " (some words not understood: ignored)" : "");
        }
        {
            std::lock_guard lock(g_mutex);
            g_settings = s;
        }
        g_on.store(s.on, std::memory_order_relaxed);
        g_pedsLive.store(s.Peds() && !s.dry, std::memory_order_relaxed);
        g_generation.fetch_add(1, std::memory_order_release);
        lastText = text;
        lastPresent = present;
    }
    // The state, once: the saves already overrun and the villager kinds learned before.
    bool readState = false;
    {
        std::lock_guard lock(g_mutex);
        readState = !g_stateRead && g_settings.on;
        if (readState) g_stateRead = true;
    }
    if (readState) {
        bool there = false;
        const State st = ParseState(ReadText(dir + L"overrun_state.txt", &there));
        for (uint64_t k : st.peds) AddPedKind(k);
        std::lock_guard lock(g_mutex);
        for (const std::string& r : st.retaken) g_state.retaken.insert(r);
        for (uint64_t k : st.peds) g_state.peds.insert(k);
        if (there) {
            Log("overrun: overrun_state.txt: %zu save(s) already overrun, %zu villager kind(s) refused from the start",
                g_state.retaken.size(), g_state.peds.size());
        }
    }
    // The systemic pools' code, found here (the control thread) before the game thread needs it.
    if (!g_piecesAsked && g_on.load(std::memory_order_relaxed)) {
        bool pools = false;
        {
            std::lock_guard lock(g_mutex);
            pools = g_settings.Pools();
        }
        if (pools) {
            g_piecesAsked = true;
            const bool found = systemicdump::FindPieces();
            Log("overrun: pools: the systemic manager's code %s", found ? "found" : "NOT found: no pool is capped");
        }
    }
    std::vector<std::string> lines, record;
    std::string stateText;
    Tally tally;
    {
        std::lock_guard lock(g_mutex);
        lines.swap(g_lines);
        record.swap(g_record);
        if (g_stateDirty) {
            stateText = StateText(g_state);
            g_stateDirty = false;
        }
        g_tally.pedsRefused = g_pedsRefused.load(std::memory_order_relaxed);
        g_tally.pedKinds = g_pedCount.load(std::memory_order_relaxed);
        tally = g_tally;
    }
    for (const std::string& l : lines) Log("%s", l.c_str());
    if (!record.empty()) {
        // fortress.txt `restore` puts these back (Fortress.h PlanRestore).
        const std::wstring path = dir + L"fortress_changes.txt";
        const bool fresh = GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES;
        std::ofstream file(path, std::ios::binary | std::ios::app);
        if (file && fresh) file << fortress::kChangesHeader;
        for (const std::string& r : record) {
            if (file) file << r << "\n";
        }
        Log("overrun: %zu change(s) %s fortress_changes.txt (fortress.txt restore puts them back)", record.size(),
            file ? "recorded in" : "could NOT be recorded in");
    }
    if (!stateText.empty()) {
        std::ofstream file(dir + L"overrun_state.txt", std::ios::binary | std::ios::trunc);
        if (file) file << stateText;
        if (!file) Log("overrun: overrun_state.txt could NOT be written");
    }
    const uint64_t now = GetTickCount64();
    if (g_on.load(std::memory_order_relaxed) && now - g_lastSummary >= kSummaryMs) {
        g_lastSummary = now;
        if (!Same(tally, g_lastSaid)) {
            g_lastSaid = tally;
            const spawnsys::Filter ours = spawnsys::ByCaller(spawnsys::Caller::Overrun);
            Log("%s; garrison members alive %d of %d", SummaryLine(tally).c_str(), spawnsys::AliveCount(ours),
                spawnsys::Count(ours));
        }
    }
}

}  // namespace tsv::overrun
