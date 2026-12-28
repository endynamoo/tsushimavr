#include "game/OverrunGame.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <safetyhook.hpp>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/Fortress.h"
#include "game/FortressReactGame.h"
#include "game/GhostClones.h"
#include "game/IntroHorde.h"
#include "game/LiberationPeople.h"
#include "game/MoreEnemies.h"
#include "game/Occupation.h"
#include "game/OccupationGame.h"
#include "game/OniGroups.h"
#include "game/Overrun.h"
#include "game/SpawnSystem.h"
#include "game/TaskGraphGateGame.h"
#include "game/SystemicDump.h"
#include "game/SystemicDumpGame.h"
#include "game/TerritoryGame.h"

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

namespace ppl = liberation::people;

constexpr uint64_t kSettleMs = 8000;      // play after a load before the camps run
constexpr uint64_t kPoolsMs = 2000;       // the pools looked at
constexpr uint64_t kPedsMs = 5000;        // the villager kinds learned
constexpr uint64_t kTownsMs = 1000;       // the garrisons
constexpr uint64_t kPeopleMs = 1000;      // the places the player comes to, for the log
constexpr uint64_t kPeopleLoadMs = 15000; // this long into a load: who was asked for, in one line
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

// Where the player looks (NoteView, the game's thread each camera update): for the refill's
// "not in his view".
std::atomic<float> g_eyeX{0.0f}, g_eyeY{0.0f}, g_eyeZ{0.0f}, g_yaw{0.0f};
std::atomic<uint64_t> g_viewAt{0};

// The map (overrun.txt `map`): the locations whose marker refresh is told "occupied". Written on
// the game thread (count to 0, the pointers, then the count); read by the hooks on any thread.
constexpr int kMostMapDests = 128;
std::atomic<uintptr_t> g_mapDests[kMostMapDests] = {};
std::atomic<int> g_mapCount{0};
std::atomic<uint64_t> g_mapOverrides{0};

std::atomic<bool> g_on{false};
std::atomic<bool> g_letFriendlies{false};  // the follower probe runs: no friendly is taken out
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
std::atomic<uint64_t> g_pedsLet{0};
std::mutex g_pedWrite;

// The spirit start (story.txt stamp) is armed or runs: as if no place had ever been freed.
std::atomic<bool> g_storyHeld{false};
// Who was asked for since the last load, by whose people they are (LiberationPeople.h). The roster
// starts write it on whatever thread the game runs them.
std::mutex g_peopleMutex;
ppl::People g_people;                        // g_peopleMutex
std::set<uintptr_t> g_letRosters;            // g_peopleMutex: those let come, for the count of who stands
uint32_t g_peopleReads = 0;                  // g_peopleMutex: the ground the counts are of (its load)
ppl::Groups g_groups;                        // g_peopleMutex: the friendly groups the game put on the road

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

// --- A villager asked for (any thread) ---------------------------------------------------------------

constexpr uintptr_t kRosterOwner = 0xD8;          // the word of the task that owns it (CAMPS-AND-FORTRESSES.md)
constexpr uintptr_t kDataHash = 0x18;             // its data's own hash: the same each time it is made
constexpr uintptr_t kTaskArray = 0x33C9D18, kNodeArray = 0x33C9D28;
constexpr uintptr_t kTaskSlot = 0xA, kNodeParent = 0xC, kNodeType = 0x8;
// +0x6CD560, a word's mission: the walk below is this code's (its two arrays are the ones above).
constexpr uintptr_t kMissionOfFn = 0x6CD560;
constexpr uint8_t kMissionOfCode[] = {0x4C, 0x8B, 0xC9, 0x66, 0x83, 0xFA, 0xFF, 0x74, 0x40, 0x48, 0x8B,
                                      0x05, 0xA8, 0xC7, 0xCF, 0x02, 0x48, 0x0F, 0xBF, 0xD2, 0x4C, 0x8B,
                                      0x04, 0xD0, 0x4D, 0x85, 0xC0, 0x74, 0x2C, 0x49, 0x0F, 0xBF};

bool MissionCodeOk() {
    static const bool ok = [] {
        uint8_t now[sizeof(kMissionOfCode)] = {};
        const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        const bool same = Copy(base + kMissionOfFn, now, sizeof(now)) && std::memcmp(now, kMissionOfCode, sizeof(now)) == 0;
        Say(same ? "overrun: people: whose a villager is can be read (the roster's owner word and its mission)"
                 : "overrun: people: whose a villager is can NOT be read: the owner word's code is not this build's; "
                   "they go by where they stand");
        return same;
    }();
    return ok;
}

// The mission that owns a roster (0: not known), as +0x6CD560 walks from its owner word: the task's
// slot, then the nodes up to the first that is a mission. Reads only.
uint64_t MissionOfRoster(uintptr_t roster) {
    if (!MissionCodeOk()) return 0;
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const uint16_t word = Get<uint16_t>(roster + kRosterOwner, 0xFFFF);
    const uintptr_t tasks = Get<uintptr_t>(base + kTaskArray), nodes = Get<uintptr_t>(base + kNodeArray);
    if (word >= 0x8000 || !tasks || !nodes) return 0;
    const uintptr_t task = Get<uintptr_t>(tasks + static_cast<uintptr_t>(word) * 8);
    int16_t slot = task ? Get<int16_t>(task + kTaskSlot, -1) : static_cast<int16_t>(-1);
    for (int step = 0; slot >= 0 && step < 64; ++step) {
        const uintptr_t node = Get<uintptr_t>(nodes + static_cast<uintptr_t>(slot) * 8);
        if (!node) return 0;
        if (Get<uint8_t>(node + kNodeType, 1) == 0) return Get<uint64_t>(node);
        slot = Get<int16_t>(node + kNodeParent, -1);
    }
    return 0;
}

// The kind of the roaming encounter a mission is (a systemic proxy's id is its mission's: CAMPS-AND-
// FORTRESSES.md), -1 for none: the manager's own table of its proxies, walked as +0x9FDC20 does.
int EncounterOf(uint64_t mission) {
    const uintptr_t mgr = mission ? systemicdump::ManagerNow() : 0;
    const uint32_t buckets = mgr ? Get<uint32_t>(mgr + systemicdump::kMgrProxyBucketCount) : 0;
    const uintptr_t table = mgr ? Get<uintptr_t>(mgr + systemicdump::kMgrProxyBuckets) : 0;
    if (!buckets || buckets > 65536 || !table) return -1;
    const uint32_t hash = static_cast<uint32_t>(mission >> 32) ^ static_cast<uint32_t>(mission);
    uintptr_t node = Get<uintptr_t>(table + static_cast<uintptr_t>(hash % buckets) * 8);
    for (int i = 0; node && i < 256; ++i) {
        if (Get<uint64_t>(node + systemicdump::kProxyId) == mission) {
            const int kind = Get<int32_t>(node + systemicdump::kProxyKind, -1);
            return kind >= 0 && kind < systemicdump::kEncounterKinds ? kind : -1;
        }
        node = Get<uintptr_t>(node + systemicdump::kProxyNext);
    }
    return -1;
}

// A save was read since the last ask: its world's people are counted from here. Under g_peopleMutex.
void PeopleOfLoad(uint32_t load) {
    if (load == g_peopleReads) return;
    g_peopleReads = load;
    g_people.Clear();
    g_letRosters.clear();
    g_groups.Clear();
}

// A roster starts (its first member is asked for, whatever its kind): one of a friendly group's is
// followed, for the log.
void FollowGroup(uintptr_t roster) {
    const uint64_t mission = MissionOfRoster(roster);
    const int kind = EncounterOf(mission);
    if (!ppl::FollowedEncounter(kind)) return;
    float at[3] = {};
    const bool placed = occupation::PlaceOf(roster, at) && territory::Book::RealSpot(at[0], at[1]);
    const uint32_t load = territory::SlotReads();
    std::lock_guard lock(g_peopleMutex);
    PeopleOfLoad(load);
    g_groups.Started(mission, kind, roster, placed, at[0], at[1], GetTickCount64());
}

// May this villager come? By whose it is, else by the ground it stands on (LiberationPeople.h Judge).
bool LetPerson(uintptr_t roster, int index) {
    const std::shared_ptr<const ppl::Ground> ground = territory::PeopleGround();
    ppl::PedAsk a;
    const uintptr_t data = Get<uintptr_t>(roster + horde::kRosterData);
    a.mission = MissionOfRoster(roster);
    a.index = index;
    float at[3] = {};
    a.placed = occupation::PlaceOf(roster, at) && territory::Book::RealSpot(at[0], at[1]);
    a.x = at[0], a.y = at[1];
    // The roster's data names it for good (the object is made anew each time), with its mission and
    // where it stands (to the metre), as one set of data may be placed more than once.
    const uint64_t hash = data ? Get<uint64_t>(data + kDataHash) : 0;
    const uint64_t spot = a.placed ? static_cast<uint64_t>(static_cast<int64_t>(std::floor(at[0] / 100.0f))) * 2654435761ull ^
                                         static_cast<uint64_t>(static_cast<int64_t>(std::floor(at[1] / 100.0f)))
                                   : 0;
    a.roster = hash ? hash ^ ((a.mission ^ spot) * 0x9E3779B97F4A7C15ull) : static_cast<uint64_t>(roster);
    a.inFreedVillage = territory::JinInFreedTown();
    a.story = g_storyHeld.load(std::memory_order_relaxed);
    a.probe = g_letFriendlies.load(std::memory_order_relaxed);
    a.encounter = EncounterOf(a.mission);
    if (const auto it = ground->life.find(a.mission); a.mission && it != ground->life.end()) {
        const ppl::Spot& t = ground->spots[static_cast<size_t>(it->second.spot)];
        a.liberated = t.phase == territory::Phase::Contested && t.slot >= 0 &&
                      occupation::StateNow(static_cast<int16_t>(t.slot)) == liberation::kMissionComplete;
    }
    const liberation::Settings s = territory::Current();
    const uint32_t load = territory::SlotReads();
    std::lock_guard lock(g_peopleMutex);
    PeopleOfLoad(load);
    const bool let = ppl::Lets(g_people.Ask(*ground, a, s).why);
    if (let && g_letRosters.size() < 1024) g_letRosters.insert(roster);
    return let;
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
        // 0.2b: a camp the territory book holds freed stays free (liberation.txt).
        if (territory::KeepsFreed(r.c.key)) {
            Say("overrun:   camp left: " + PlaceName(r.c) + ": freed in the territory book (liberation.txt)");
            continue;
        }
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
        const bool queued = taskgate::RequestState(taskgate::Writer::Overrun, occTask, fortress::kReqAvailable);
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
    const bool ran = taskgate::RunRequests(taskgate::Writer::Overrun);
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
            if (j.wantNotOcc &&
                taskgate::RequestState(taskgate::Writer::Overrun, j.notOccTask, fortress::kReqUnavailable)) {
                Record(fortress::ChangeLine(false, j.c.notOcc.id, j.notOccFrom, fortress::kReqUnavailable, j.c.key,
                                            j.c.kind, j.c.pos));
                ++lowered;
            }
        }
        Say("overrun: camps: " + std::to_string(took) + " liberation(s) took, " + std::to_string(not_) +
            " did not; " + std::to_string(lowered) + " Ambient mission(s) requested Unavailable");
        if (lowered) {
            taskgate::RunRequests(taskgate::Writer::Overrun);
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
    int32_t put = 0;  // the cap the mod gave it: 0, or the roads'
};
std::vector<Capped> g_capped;
bool g_roadsOpen = false;
bool g_roadSaid = false;

uintptr_t PoolAt(uintptr_t mgr, int i) {
    return Get<uintptr_t>(mgr + systemicdump::kMgrPools) + static_cast<uintptr_t>(i) * systemicdump::kPoolStride;
}

// Put the caps back (pools off, or overrun off): only a pool still at the mod's, of the same manager.
void RestorePools(const char* why) {
    if (g_capped.empty()) return;
    const uintptr_t mgr = systemicdump::ManagerNow();
    int back = 0, gone = 0;
    for (const Capped& c : g_capped) {
        const uintptr_t pool = mgr == c.manager ? PoolAt(mgr, c.index) : 0;
        if (pool && Get<uint64_t>(pool + systemicdump::kPoolName) == c.name &&
            Get<int32_t>(pool + systemicdump::kPoolCap, -1) == c.put && Put(pool + systemicdump::kPoolCap, c.original)) {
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

// The friendly travellers: their pools have a small cap while the player is on ground the onryō holds
// with no enemy place near, 0 elsewhere (LiberationPeople.h RoadAt). A group already out stays until the
// game takes it away.
void LookAtRoads(const float at[3], bool story) {
    const std::shared_ptr<const ppl::Ground> ground = territory::PeopleGround();
    const ppl::Look l = ppl::LookAt(*ground, at[0], at[1]);
    const ppl::RoadWhy why = ppl::RoadAt(*ground, l, territory::Current(), story, g_roadsOpen);
    const bool open = why == ppl::RoadWhy::Open;
    if (open == g_roadsOpen && g_roadSaid) return;
    g_roadsOpen = open;
    g_roadSaid = true;
    std::string where = "no place known near";
    if (l.nearest >= 0) {
        const ppl::Spot& t = ground->spots[static_cast<size_t>(l.nearest)];
        char b[240];
        std::snprintf(b, sizeof(b), "%s (%s) %.0f m away, the nearest enemy place %s%.0f m", t.name.c_str(),
                      territory::PhaseName(t.phase), l.distM, l.heldM > 100000.0f ? "over " : "",
                      l.heldM > 100000.0f ? 100000.0f : l.heldM);
        where = b;
    }
    Say(std::string("overrun: roads: ") + (open ? "OPEN to friendly travellers" : "closed to friendly travellers") +
        (open ? "" : std::string(" (") + ppl::RoadWhyText(why) + ")") + ": " + where);
}

void LookAtPools() {
    const liberation::Settings lib = territory::Current();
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
        if (why != PoolWhy::Friendly && !(why == PoolWhy::Capped && known)) continue;
        // Its own cap before the mod's: what the roads give is never more than that.
        Capped* mine = nullptr;
        for (Capped& c : g_capped) {
            if (c.manager == mgr && c.index == i) mine = &c;
        }
        const int32_t want = ppl::RoadCap(mine ? mine->original : cap, g_roadsOpen, lib);
        if (mine && cap == want) continue;
        const std::string what = "overrun:   pool " + std::to_string(i) + " (" +
                                 systemicdump::MaskNames(mask, systemicdump::kEncounterKinds,
                                                         systemicdump::EncounterKindName) +
                                 ", cap " + std::to_string(cap) + ")";
        if (g_now.dry) {
            static std::set<std::pair<uintptr_t, int>> drySaid;
            if (drySaid.insert({mgr, i}).second) Say(what + ": would be capped to 0 (dry)");
            continue;
        }
        if (!Put(pool + systemicdump::kPoolCap, want)) continue;
        if (!known) {
            g_capped.push_back({mgr, i, Get<uint64_t>(pool + systemicdump::kPoolName), cap, want});
            Say(what + (want ? ": friendly, the roads are open: cap set to " + std::to_string(want)
                             : std::string(": ") + PoolWhyText(why)));
            ++zeroed;
        } else {
            mine->put = want;
            Say(what + ": " + (want ? "the roads are open: cap " : "the roads are closed: cap ") + std::to_string(want) +
                " (its own " + std::to_string(mine->original) + ")");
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
            animal::kTable[kinds[i].archetype].name + "); refused from now on, but for the people of a freed place" +
            (g_now.dry ? " (dry: not refused)" : ""));
        std::lock_guard lock(g_mutex);
        if (g_state.peds.size() < kMostPedKinds && g_state.peds.insert(kinds[i].kind).second) g_stateDirty = true;
    }
    (void)added;
}

// --- people: the log of who came -----------------------------------------------------------------

ppl::Visits g_visits;
uint64_t g_lastPeople = 0;
uint64_t g_peopleLoadAt = 0;  // when this load's one line is due (0: said)

// The villagers standing within `cm` of a place, of the rosters let come. Reads only.
int StandingAt(const std::set<uintptr_t>& rosters, float x, float y, float cm, float jinX, float jinY, float* nearestM) {
    int n = 0;
    *nearestM = -1.0f;
    for (uintptr_t r : rosters) {
        if (!spawnsys::IsRoster(r)) continue;
        const uintptr_t list = Get<uintptr_t>(r + horde::kMembers);
        const int32_t members = Get<int32_t>(r + horde::kMemberCount);
        for (int i = 0; list && i < members && i < 64; ++i) {
            const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8);
            const uintptr_t who = member ? Get<uintptr_t>(member + horde::kMemberPerson) : 0;
            float at[3] = {};
            if (!who || !CivilianArchetype(Get<int32_t>(who + horde::kArchetype, -1)) ||
                Get<int32_t>(who + horde::kLife, -1) != 0 || !Copy(who + horde::kPlace, at, sizeof(at))) {
                continue;
            }
            const float dx = at[0] - x, dy = at[1] - y;
            if (!(dx * dx + dy * dy <= cm * cm)) continue;
            ++n;
            const float m = liberation::FlatMeters(at[0], at[1], jinX, jinY);
            if (*nearestM < 0.0f || m < *nearestM) *nearestM = m;
        }
    }
    return n;
}

// The friendly groups the game put on the road: a line when their people stand, when none do after a few
// seconds, and when the group goes. With the first one alive, how the game and the mod's side test see
// it: the two may differ (the side test is a team byte). Under g_peopleMutex.
void LookAtGroups(const float jin[3], uint64_t now) {
    std::vector<ppl::Groups::Group>& all = g_groups.All();
    for (size_t k = 0; k < all.size();) {
        ppl::Groups::Group& g = all[k];
        ppl::GroupSeen seen;
        uintptr_t one = 0;
        for (uintptr_t r : g.rosters) {
            if (!spawnsys::IsRoster(r) || MissionOfRoster(r) != g.mission) continue;
            ++seen.rosters;
            const uintptr_t list = Get<uintptr_t>(r + horde::kMembers);
            const int32_t members = Get<int32_t>(r + horde::kMemberCount);
            for (int i = 0; list && i < members && i < 64; ++i) {
                const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8);
                const uintptr_t who = member ? Get<uintptr_t>(member + horde::kMemberPerson) : 0;
                seen.members += member ? 1 : 0;
                float at[3] = {};
                if (!who || !Copy(who + horde::kPlace, at, sizeof(at))) continue;
                ++seen.persons;
                if (Get<int32_t>(who + horde::kLife, -1) != 0) continue;
                ++seen.alive;
                const float m = liberation::FlatMeters(at[0], at[1], jin[0], jin[1]);
                if (seen.nearestM < 0.0f || m < seen.nearestM) seen.nearestM = m, one = who;
            }
        }
        bool done = false;
        std::string line = g_groups.Step(g, seen, systemicdump::EncounterKindName(g.kind), jin[0], jin[1], now, &done);
        if (!line.empty()) {
            if (one) {
                const ghostclones::SideRead s = ghostclones::ReadSide(one, occupation::JinNow());
                char b[160];
                std::snprintf(b, sizeof(b), "; that one: archetype %d, team %d, the game says %s to you, the side test %s",
                              s.archetype, s.team, s.towards == 1 ? "ALLIED" : s.towards == 2 ? "HOSTILE" : s.towards == 0 ? "no side" : "(not read)",
                              s.enemySide ? "the enemies' side" : "not the enemies' side");
                line += b;
            }
            Say("overrun: friendly group: " + line);
        }
        if (done) {
            all.erase(all.begin() + static_cast<std::ptrdiff_t>(k));
        } else {
            ++k;
        }
    }
}

void SayVisit(const std::string& line, float nearestM) {
    std::string out = "overrun: people: " + line;
    if (nearestM >= 0.0f) out += ", the nearest " + std::to_string(static_cast<int>(nearestM)) + " m from you";
    Say(out);
}

void LookAtPeople(const float jin[3], uint64_t now) {
    const std::shared_ptr<const ppl::Ground> ground = territory::PeopleGround();
    const liberation::Settings s = territory::Current();
    const uint32_t load = territory::SlotReads();
    // Held for the look: the roster starts wait for it at most this once a second, a few microseconds.
    std::lock_guard lock(g_peopleMutex);
    PeopleOfLoad(load);
    LookAtGroups(jin, now);
    if (g_peopleLoadAt && now >= g_peopleLoadAt) {
        g_peopleLoadAt = 0;
        const ppl::Count c = g_people.All();
        const std::string let = g_people.Reasons(true), no = g_people.Reasons(false);
        Say("overrun: people: this load: " + std::to_string(c.All()) + " villager(s) asked for by the game: " +
            std::to_string(c.let) + " let in" + (let.empty() ? "" : " (" + let + ")") + ", " +
            std::to_string(c.heldBack) + " " + ppl::WhyText(ppl::Why::HeldBack) + ", " + std::to_string(c.refused) +
            " refused" + (no.empty() ? "" : " (" + no + ")") +
            (ground->ready ? "" : std::string("; the ground is not known: ") + ground->why));
        for (const ppl::People::Stray& t : g_people.Strays(*ground, s.townM, 6)) {
            char b[260];
            std::snprintf(b, sizeof(b), "overrun: people:   mission 0x%016llX, of no known place: %d villager(s) by %s (%.0f m)",
                          static_cast<unsigned long long>(t.mission), t.people,
                          ground->spots[static_cast<size_t>(t.spot)].name.c_str(), t.distM);
            Say(b);
        }
    }
    if (!ground->ready) return;
    for (const ppl::Spot& t : ground->spots) {
        if (!t.placed) continue;
        const float m = liberation::FlatMeters(jin[0], jin[1], t.x, t.y);
        const bool about = m <= s.townM + ppl::kSlackM;
        const ppl::Count c = about ? g_people.Of(t.id) : ppl::Count{};
        // Every village, every place of the onryō's, and a held camp only if somebody was asked for.
        if (about && t.kind != territory::Kind::Village && !ppl::Yours(t.phase) && !c.All()) continue;
        const ppl::Visits::Say say = g_visits.Step(t.id, m, s.townM, c, t.phase, now);
        if (say == ppl::Visits::Say::No) continue;
        float nearest = -1.0f;
        const int standing = StandingAt(g_letRosters, t.x, t.y, s.townM * 100.0f, jin[0], jin[1], &nearest);
        SayVisit((say == ppl::Visits::Say::Came ? "you came to " : "") + ppl::VisitLine(t, m, g_people, s, standing),
                 nearest);
    }
}

// --- towns: the garrisons ------------------------------------------------------------------------

std::vector<Garrison> g_places;
std::map<uint64_t, uint64_t> g_noHostSaid;  // place -> when said
std::map<uint64_t, uint64_t> g_lastTry;     // place -> last host search
uint32_t g_nextGroup = 1;
uint64_t g_oniKinds[onigroups::kDefaultKindCount] = {};
uint32_t g_oniRefused = 0;  // kinds the spawn manager said no to (this load)
int g_nextOni = 0;

// --- map: the town and castle markers drawn occupied (display only) -----------------------------------
//
// docs/OVERRUN-MAP.md. The marker refresh +0x963930(dest) reads OCCUPIED_STATE (+0x962080) three
// times; two of the answers only pick the marker's look: at +0x963A34 (the marker's occupied flag,
// +0x23C bit 2, where the kind shows occupation, and LABEL_OCCUPIED +0x168 for the label) and at
// +0x963CC5 (+0x240 bit 8, the occupied mark the game gives towns and camps). Right after each
// call (rbx is the location) the hook makes the answer 1 for a garrisoned place. OCCUPIED_STATE
// itself is never hooked: the scripts' property, the danger icon (+0x961560) and fast travel
// (+0x9624F0) call it directly and see the game's value. The marker's flags go only to the map's
// and the HUD's pins (+0x96CC40, +0x96D1C0).

constexpr uintptr_t kRefreshFn = 0x963930;
constexpr uint8_t kRefreshStart[] = {0x48, 0x8B, 0xC4, 0x53, 0x48, 0x83, 0xEC, 0x40,
                                     0x48, 0x83, 0xB9, 0x28, 0x02, 0x00, 0x00, 0x00};
// +0x963A31: mov rcx, rbx; call OCCUPIED_STATE; (+0x963A39, hooked) cmp byte [rsi+r12*4+0x34EA21C], 0;
// mov edi, eax; je.
constexpr uintptr_t kLookAt = 0x963A31;
constexpr uintptr_t kLookHook = 0x963A39;
constexpr uint8_t kLookCode[] = {0x48, 0x8B, 0xCB, 0xE8, 0x47, 0xE6, 0xFF, 0xFF, 0x42, 0x80, 0xBC,
                                 0xA6, 0x1C, 0xA2, 0x4E, 0x03, 0x00, 0x8B, 0xF8, 0x74, 0x2E};
// +0x963CC2: mov rcx, rbx; call OCCUPIED_STATE; (+0x963CCA, hooked) mov rcx, [rbx+0x228];
// test eax, eax; jle; mov edx, 8.
constexpr uintptr_t kMarkAt = 0x963CC2;
constexpr uintptr_t kMarkHook = 0x963CCA;
constexpr uint8_t kMarkCode[] = {0x48, 0x8B, 0xCB, 0xE8, 0xB6, 0xE3, 0xFF, 0xFF, 0x48, 0x8B, 0x8B, 0x28,
                                 0x02, 0x00, 0x00, 0x85, 0xC0, 0x7E, 0x13, 0xBA, 0x08, 0x00, 0x00, 0x00};

SafetyHookMid g_lookHook, g_markHook;
enum class MapHooks { Untried, Ready, Failed };
MapHooks g_mapHooks = MapHooks::Untried;
std::vector<uintptr_t> g_mapShown;  // the game thread's: the locations drawn occupied now

uintptr_t ImageBase() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

bool CodeIs(uintptr_t rva, const uint8_t* bytes, size_t size) {
    uint8_t now[32] = {};
    return size <= sizeof(now) && Copy(ImageBase() + rva, now, size) && std::memcmp(now, bytes, size) == 0;
}

bool MapListed(uintptr_t dest) {
    const int n = g_mapCount.load(std::memory_order_acquire);
    for (int i = 0; i < n; ++i) {
        if (g_mapDests[i].load(std::memory_order_relaxed) == dest) return true;
    }
    return false;
}

// Either hook: OCCUPIED_STATE's answer is in eax, the location in rbx.
void OnMapRead(SafetyHookContext& ctx) {
    if (!ctx.rbx || static_cast<int32_t>(ctx.rax) == 1 || !MapListed(ctx.rbx)) return;
    ctx.rax = (ctx.rax & ~uintptr_t{0xFFFFFFFF}) | 1u;
    g_mapOverrides.fetch_add(1, std::memory_order_relaxed);
}

bool MapHooksReady() {
    if (g_mapHooks != MapHooks::Untried) return g_mapHooks == MapHooks::Ready;
    g_mapHooks = MapHooks::Failed;
    if (!CodeIs(kRefreshFn, kRefreshStart, sizeof(kRefreshStart)) || !CodeIs(kLookAt, kLookCode, sizeof(kLookCode)) ||
        !CodeIs(kMarkAt, kMarkCode, sizeof(kMarkCode))) {
        Say("overrun: map: the marker refresh's code is not this build's: the map is left as the game's");
        return false;
    }
    g_lookHook = safetyhook::create_mid(reinterpret_cast<void*>(ImageBase() + kLookHook), TSV_PERF_MID(OnMapRead, "OverrunGame: OnMapRead"));
    g_markHook = safetyhook::create_mid(reinterpret_cast<void*>(ImageBase() + kMarkHook), TSV_PERF_MID(OnMapRead, "OverrunGame: OnMapRead"));
    if (!g_lookHook || !g_markHook) {
        g_lookHook = {};
        g_markHook = {};
        Say("overrun: map: the marker refresh hooks could NOT be made: the map is left as the game's");
        return false;
    }
    g_mapHooks = MapHooks::Ready;
    Say("overrun: map: the marker refresh hooked (+0x963A39, +0x963CCA); OCCUPIED_STATE itself is not");
    return true;
}

// The game's own marker refresh of one location, now (its marker reads the hook's answer).
bool RefreshMarker(uintptr_t dest) {
    using Fn = void(__fastcall*)(uintptr_t);
    const Fn fn = reinterpret_cast<Fn>(ImageBase() + kRefreshFn);
    __try {
        fn(dest);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The list emptied; with `refresh`, the markers drawn by the game's value again (only while the
// locations are this load's).
void MapClear(bool refresh) {
    g_mapCount.store(0, std::memory_order_release);
    if (refresh && !g_mapShown.empty()) {
        int done = 0;
        for (uintptr_t d : g_mapShown) done += RefreshMarker(d) ? 1 : 0;
        Say("overrun: map: " + std::to_string(done) + " marker(s) drawn by the game's own state again");
    }
    g_mapShown.clear();
    Count([](Tally& t) { t.mapMarkers = 0; });
}

void MapTake();  // after g_places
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
        g.territory = territory::IdOf(l);
        g.kind = l.kind;
        g.dest = l.ptr;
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
    line += g_now.Map() ? "); the map draws them occupied (display only)" : "); the map is left as the game's (map off)";
    Say(line);
    MapTake();
}

// The garrisoned places' markers drawn occupied (overrun.txt `map`, not dry).
void MapTake() {
    MapClear(false);
    if (!g_now.Map() || g_now.dry || g_places.empty()) {
        if (g_now.Map() && g_now.dry) Say("overrun: map: would draw " + std::to_string(g_places.size()) + " marker(s) occupied (dry)");
        return;
    }
    if (!MapHooksReady()) return;
    int n = 0;
    for (const Garrison& g : g_places) {
        if (!g.dest || n >= kMostMapDests) continue;
        // A town the territory book holds freed is drawn by the game's own state (fortress_react.txt's
        // town restore; at the next load after it was freed).
        if (territory::KeepsFreed(g.territory)) continue;
        g_mapDests[n++].store(g.dest, std::memory_order_relaxed);
        g_mapShown.push_back(g.dest);
    }
    g_mapCount.store(n, std::memory_order_release);
    int done = 0;
    for (uintptr_t d : g_mapShown) done += RefreshMarker(d) ? 1 : 0;
    Count([&](Tally& t) { t.mapMarkers = n; });
    Say("overrun: map: " + std::to_string(n) + " town and castle marker(s) drawn occupied (" + std::to_string(done) +
        " refreshed now); the story's scripts and fast travel still read the game's own state");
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
    // fortress_react.txt: a fortified town's garrison is larger (its level's size and Oni).
    int oni = g_now.oni;
    const int size = fortressreact::TownGarrison(g.territory, g_now.size, g_now.oni, &oni);
    if (g_now.dry) {
        auto& said = g_noHostSaid[g.key];
        if (!said || now - said >= kNoHostSayMs) {
            said = now;
            Say("overrun: towns: " + GName(g) + ": would garrison " + std::to_string(size) + " (" +
                std::to_string(oni) + " Oni) in roster " + Hex(hosts[best].roster) + " (dry)");
        }
        return;
    }
    g.active = true;
    g.done = false;
    g.leftMs = 0;
    g.roster = hosts[best].roster;
    g.donor = hosts[best].donor;
    g.wanted = size;
    g.oni = g_now.oni ? oni : 0;
    g.made = g.failures = 0;
    g.lastMakeMs = 0;
    std::memcpy(g.hostAt, hosts[best].at, sizeof(g.hostAt));
    g.refills = g.refillFailures = 0;
    g.refillAtMs = 0;
    g.hostGone = false;
    g.group = g_nextGroup++;
    if (!g_nextGroup) g_nextGroup = 1;
    Count([](Tally& t) { ++t.garrisonsStarted; });
    Say("overrun: towns: " + GName(g) + ": garrison " + std::to_string(g.group) + " starts: " +
        std::to_string(g.wanted) + " (" + std::to_string(g.oni) + " Oni) in roster " + Hex(g.roster) + ", " +
        std::to_string(static_cast<int>(FlatM(hosts[best].at, g.at))) + " m from the place");
}

enum class Made { Yes, Wait, No };

// One member of garrison `g` (an Oni when `wantOni` and an Oni kind is still allowed) in its host
// roster. `*oni`: it was an Oni; `*why`: the refusal.
Made MakeOne(Garrison& g, bool wantOni, bool* oni, const char** why) {
    *oni = false;
    *why = "";
    const uintptr_t entry = spawnsys::EntryOf(g.roster, g.donor);
    if (!entry) {
        *why = "its host's entry is gone";
        return Made::No;
    }
    spawnsys::Request r;
    r.caller = spawnsys::Caller::Overrun;
    r.roster = g.roster;
    r.entry = entry;
    r.group = g.group;
    r.faction = spawnsys::Faction::Mongol;
    if (wantOni) {
        for (int k = 0; k < onigroups::kDefaultKindCount; ++k) {
            const int which = (g_nextOni + k) % onigroups::kDefaultKindCount;
            if (g_oniRefused & (1u << which)) continue;
            r.kind = g_oniKinds[which];
            r.faction = spawnsys::Faction::Oni;
            g_nextOni = which + 1;
            break;
        }
    }
    spawnsys::Refusal no = spawnsys::Refusal::None;
    const uintptr_t member = spawnsys::Spawn(r, why, &no);
    if (member) {
        *oni = r.faction == spawnsys::Faction::Oni;
        Count([&](Tally& t) { (*oni ? t.oniMade : t.mongolsMade) += 1; });
        return Made::Yes;
    }
    if ((no == spawnsys::Refusal::MayNot || no == spawnsys::Refusal::ForeignKind) &&
        r.faction == spawnsys::Faction::Oni) {
        for (int k = 0; k < onigroups::kDefaultKindCount; ++k) {
            if (g_oniKinds[k] == r.kind) g_oniRefused |= 1u << k;
        }
        Say(std::string("overrun: towns: an Oni kind refused by the spawn manager (") + *why +
            "): the garrison makes Mongols in its place");
        if (g_oniRefused == (1u << onigroups::kDefaultKindCount) - 1) g_now.oni = 0;
        return Made::Wait;
    }
    if (spawnsys::Limit(no)) return Made::Wait;  // a wait: the next look tries again
    Count([](Tally& t) { ++t.membersRefused; });
    return Made::No;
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
    bool oni = false;
    const char* why = "";
    const Made m = MakeOne(g, OniMember(g.made, g.wanted, g_now.oni ? g.oni : 0), &oni, &why);
    if (m == Made::Yes) {
        ++g.made;
        if (g.made >= g.wanted) {
            g.done = true;
            g.refillAtMs = now;  // the first put back waits `refill` from here
            Say("overrun: towns: garrison " + std::to_string(g.group) + " made: " + std::to_string(g.made) + " at " +
                GName(g));
        }
        return;
    }
    if (m == Made::Wait) return;
    if (std::strcmp(why, "its host's entry is gone") == 0) {
        g.failures = kGarrisonFailures;
    } else {
        ++g.failures;
    }
    Say("overrun: towns: garrison " + std::to_string(g.group) + ": not made: " + why);
}

// --- towns: refilling ----------------------------------------------------------------------------

std::map<uint32_t, RefillWhy> g_refillSaid;  // garrison -> the last reason said (a fallen member waits)

bool ViewNow(uint64_t now, float eye[3], float* yaw) {
    const uint64_t at = g_viewAt.load(std::memory_order_relaxed);
    if (!at || now < at || now - at > kViewStaleMs) return false;
    eye[0] = g_eyeX.load(std::memory_order_relaxed);
    eye[1] = g_eyeY.load(std::memory_order_relaxed);
    eye[2] = g_eyeZ.load(std::memory_order_relaxed);
    *yaw = g_yaw.load(std::memory_order_relaxed);
    return true;
}

void RefillGarrison(Garrison& g, float distM, uint64_t now) {
    if (!g.done || !g.active || g_now.dry) return;
    const spawnsys::Filter all = spawnsys::ByGroup(spawnsys::Caller::Overrun, g.group);
    const int standing = spawnsys::Count(all);
    if (standing >= g.wanted) {
        g_refillSaid.erase(g.group);
        return;
    }
    float eye[3] = {};
    float yaw = 0.0f;
    const bool viewKnown = ViewNow(now, eye, &yaw);
    const bool seen = viewKnown && (InView(g.at, eye, yaw) || InView(g.hostAt, eye, yaw));
    if (!g.hostGone && !spawnsys::IsRoster(g.roster)) {
        g.hostGone = true;
        Say("overrun: towns: garrison " + std::to_string(g.group) + ": its host roster ended: no more put back (" +
            std::to_string(standing) + " of " + std::to_string(g.wanted) + " stand)");
    }
    const RefillWhy why = RefillCheck(g, standing, distM, viewKnown, seen, now, g_now);
    if (why != RefillWhy::Due) {
        // Said once a reason, for the reasons that end the refill or say why it waits.
        auto it = g_refillSaid.find(g.group);
        if ((it == g_refillSaid.end() || it->second != why) &&
            (why == RefillWhy::Capped || why == RefillWhy::TooNear || why == RefillWhy::InView)) {
            g_refillSaid[g.group] = why;
            Say("overrun: towns: garrison " + std::to_string(g.group) + ": " + std::to_string(standing) + " of " +
                std::to_string(g.wanted) + " stand; none put back: " + RefillWhyText(why));
        }
        return;
    }
    g_refillSaid.erase(g.group);
    const spawnsys::Filter oniF{static_cast<int>(spawnsys::Caller::Overrun), static_cast<int>(spawnsys::Faction::Oni),
                                g.group};
    const int standingOni = spawnsys::Count(oniF);
    bool oni = false;
    const char* whyNot = "";
    const Made m = MakeOne(g, RefillOni(standingOni, g_now.oni ? g.oni : 0), &oni, &whyNot);
    if (m == Made::Wait) return;
    g.refillAtMs = now;  // a refusal waits the same before the next try
    if (m == Made::No) {
        ++g.refillFailures;
        if (std::strcmp(whyNot, "its host's entry is gone") == 0) g.refillFailures = kRefillFailures;
        Say("overrun: towns: garrison " + std::to_string(g.group) + ": a fallen member not put back: " + whyNot);
        return;
    }
    ++g.refills;
    Count([](Tally& t) { ++t.refilled; });
    char b[200];
    std::snprintf(b, sizeof(b), ": one %s put back (%d of %d stood; %d of %d put back), Jin %.0f m away, unseen",
                  oni ? "Oni" : "Mongol", standing, g.wanted, g.refills, g_now.refillCap, distM);
    Say("overrun: towns: garrison " + std::to_string(g.group) + b);
}

}  // namespace

bool LastView(float eye[3], float* yaw) { return ViewNow(GetTickCount64(), eye, yaw); }

namespace {

void LookAtTowns(uint64_t now) {
    if (g_places.empty() || !spawnsys::Ready()) return;
    const uintptr_t jin = occupation::JinNow();
    float at[3] = {};
    if (!jin || !occupation::PlaceOf(jin, at)) return;
    // Not in the story's big battles (intro_horde.txt's): those are the horde's.
    const bool battle = enemies::HordeBigBattle();
    for (Garrison& g : g_places) {
        // 0.2b: a village the territory book holds freed gets no new garrison (liberation.txt).
        if (territory::KeepsFreed(g.territory)) continue;
        const GStep step = NextGarrison(g, FlatM(at, g.at), now, g_now);
        if (step == GStep::Rearm) {
            Say("overrun: towns: " + GName(g) + ": Jin was away long enough: garrisoned again when he comes back");
        } else if (step == GStep::Start && !battle) {
            StartGarrison(g, now);
        } else if (step == GStep::Fill && !battle) {
            FillGarrison(g, now);
        }
        if (g.done && !battle && g_now.Refill()) RefillGarrison(g, FlatM(at, g.at), now);
    }
}

// --- The load ----------------------------------------------------------------------------------------

bool g_loadDue = false;
bool g_saidHeld = false;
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

void LetFriendlies(bool let) {
    if (g_letFriendlies.exchange(let, std::memory_order_relaxed) == let) return;
    Say(let ? "overrun: the follower probe runs: friendly pools and villagers are let through for it"
            : "overrun: the follower probe is over: friendly pools and villagers as overrun.txt says again");
}

bool RefuseStart(uint64_t kind, uintptr_t roster, int index) {
    if (!g_pedsLive.load(std::memory_order_relaxed)) return false;
    if (index == 0) FollowGroup(roster);
    if (!RefuseKind(true, false, true, HasPedKind(kind))) return false;
    // The people of the places taken back come (liberation.txt), and the roadside dead; while the
    // follower probe runs, everybody. Nobody else.
    if (LetPerson(roster, index)) {
        g_pedsLet.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    g_pedsRefused.fetch_add(1, std::memory_order_relaxed);
    return true;
}

void NoteView(const float eye[3], float yaw) {
    if (!eye || !std::isfinite(eye[0]) || !std::isfinite(eye[1]) || !std::isfinite(yaw)) return;
    g_eyeX.store(eye[0], std::memory_order_relaxed);
    g_eyeY.store(eye[1], std::memory_order_relaxed);
    g_eyeZ.store(eye[2], std::memory_order_relaxed);
    g_yaw.store(yaw, std::memory_order_relaxed);
    g_viewAt.store(GetTickCount64(), std::memory_order_relaxed);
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
        if (!g_now.Towns() && was.Towns()) {
            MapClear(true);
            g_places.clear();
        } else if (g_now.Map() != was.Map() || g_now.dry != was.dry) {
            if (g_now.Map() && !g_now.dry) {
                MapTake();
            } else {
                MapClear(true);
            }
        }
        if (g_now.on && !was.on) g_watch = occupation::LoadWatch{};  // runs at once in a settled world
        for (int i = 0; i < onigroups::kDefaultKindCount; ++i) {
            g_oniKinds[i] = legends::NameHash(onigroups::kDefaultKinds[i]);
        }
    }
    if (!g_now.on) {
        if (!g_mapShown.empty()) MapClear(true);
        return;
    }
    const uint64_t now = GetTickCount64();
    const uintptr_t jin = occupation::JinNow();
    if (g_watch.Update(now, jin, jin != 0, gameplay && !menu, static_cast<uint32_t>(kSettleMs))) {
        g_loadDue = true;
        g_loadSince = now;
        g_visits.Clear();
        g_roadSaid = false;
        g_peopleLoadAt = now + kPeopleLoadMs;
        MapClear(false);  // a new load: the old locations are not refreshed
        g_places.clear();
        g_campJobs.clear();
        g_campPhase = CampPhase::Idle;
    }
    // Another part holds the task graph's gate (the story stamp, through the spirit start:
    // TaskGraphGateGame.h): the camps' requests wait (their queue run let the missions' rules
    // complete the whole prologue mid-ride, bout 253). The load stays due: the camps run once
    // it is over.
    const bool held = !taskgate::Allows(taskgate::Writer::Overrun);
    g_storyHeld.store(held, std::memory_order_relaxed);
    if (g_loadDue && held && !g_saidHeld) {
        g_saidHeld = true;
        Say("overrun: the camps wait: the spirit start (story.txt stamp) is armed or running");
    }
    if (!held) g_saidHeld = false;
    if (g_loadDue && !held) OnLoad(now);
    CampPhaseStep(now);
    const bool play = gameplay && !menu && jin;
    if (g_now.Pools() && play && now - g_lastPools >= kPoolsMs) {
        g_lastPools = now;
        if (g_letFriendlies.load(std::memory_order_relaxed)) {
            RestorePools("the follower probe runs");
        } else {
            float at[3] = {};
            if (occupation::PlaceOf(jin, at)) LookAtRoads(at, held || enemies::HordeBigBattle());
            LookAtPools();
        }
    }
    if (g_now.Peds() && play && now - g_lastPeople >= kPeopleMs) {
        g_lastPeople = now;
        float at[3] = {};
        if (occupation::PlaceOf(jin, at)) LookAtPeople(at, now);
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
        g_tally.pedsLet = g_pedsLet.load(std::memory_order_relaxed);
        g_tally.pedKinds = g_pedCount.load(std::memory_order_relaxed);
        g_tally.mapOverrides = g_mapOverrides.load(std::memory_order_relaxed);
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

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "overrun"; }
    std::wstring_view Switch() const override { return L"overrun.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        overrun::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        overrun::NoteImage(c.gameplay, c.menu);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::overrun
