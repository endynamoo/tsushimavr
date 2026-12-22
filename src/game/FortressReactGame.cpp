#include "game/FortressReactGame.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/ChallengeOverhaul.h"
#include "game/CutsceneSkipGame.h"
#include "game/Fortress.h"
#include "game/FortressGame.h"
#include "game/IkiGate.h"
#include "game/LegendsLooks.h"
#include "game/Liberation.h"
#include "game/ModSaveGame.h"
#include "game/MoreEnemies.h"
#include "game/Occupation.h"
#include "game/OccupationGame.h"
#include "game/OniGroups.h"
#include "game/Overrun.h"
#include "game/OverrunGame.h"
#include "game/SaveBackup.h"
#include "game/SmokeAtPoint.h"
#include "game/SmokeAtPointGame.h"
#include "game/SpawnZonesGame.h"
#include "game/SpawnSystem.h"
#include "game/SpiritGame.h"
#include "game/StoryProbeGame.h"
#include "game/StoryStamp.h"
#include "game/SystemicDump.h"
#include "game/SystemicDumpGame.h"
#include "game/TaskGraphGateGame.h"
#include "game/TerritoryGame.h"
#include "game/QuestsGame.h"
#include "xr/DebugPanelLayer.h"

namespace tsv::fortressreact {
namespace {

namespace lib = liberation;
namespace tt = territory;

constexpr const wchar_t* kSwitch = L"fortress_react.txt";
constexpr const char* kTag = "fortress_react";
constexpr uint64_t kTickMs = 1000;           // the ladder and the restore look this often
constexpr uint64_t kCheckMs = 2000;          // a request's state read back after
constexpr uint64_t kSceneWatchMs = 30000;    // a scene starting this soon after `_cleared` is logged
// The death ceiling (Settings::deathEveryMin, docs/MACRO-LOOP.md 2.2) is on the play clock below.
constexpr uint64_t kStatusMs = 10000;        // the summary while anything is under way
constexpr float kFightM = 60.0f;             // Mongols up this near the onryō: a fight
constexpr float kDonorM = 300.0f;            // no roster standing in the place: the nearest this near
constexpr int kMostHosts = 32;
constexpr int kMakePerLook = 4;              // members asked of the spawn system per look
constexpr uint32_t kPoolSlotRoom = 0x105C;   // a pool's slots (BattlefieldDeadGame.cpp, MoreEnemies.cpp)
constexpr uint32_t kTertiaryBit = 1u << 5;   // MongolTertiary (SystemicDump.h EncounterKindName)
constexpr float kBannerYawDeg = 20.0f;     // the item banner's strip (ResolveHud.h)
constexpr float kBannerPitchDeg = -26.0f;
constexpr uint64_t kBannerMs = 5000;
constexpr uint32_t kMongolBits = (1u << 3) | (1u << 4) | (1u << 5) | (1u << 6);  // MongolOnly..MongolDead

// --- Shared between the threads ------------------------------------------------------------------

std::atomic<bool> g_on{false};
std::atomic<bool> g_fortifyOn{false};
std::atomic<uint32_t> g_generation{0};
std::atomic<int> g_backup{0};  // 0 not asked, 1 asked, 2 done, -1 failed
std::mutex g_mutex;            // everything below
Settings g_settings;
std::vector<std::string> g_lines;
std::vector<std::string> g_record;  // for fortress_changes.txt

struct Moved {
    uint64_t id = 0;
    State from = State::Occupied, to = State::Occupied;
    std::string why;
    bool counter = false;  // fortress.txt's counter-attack LOST (no book move)
};
std::vector<Moved> g_moved;
std::vector<Test> g_asked;  // the war table's test rows (AskTest)
std::atomic<bool> g_dev{false};

void Say(const std::string& line) {
    std::lock_guard lock(g_mutex);
    if (g_lines.size() < 2000) g_lines.push_back(line);
}

void Sayf(const char* fmt, ...) {
    char b[512];
    va_list a;
    va_start(a, fmt);
    std::vsnprintf(b, sizeof(b), fmt, a);
    va_end(a);
    Say(b);
}

void Record(const std::string& line) {
    std::lock_guard lock(g_mutex);
    if (g_record.size() < 2000) g_record.push_back(line);
}

std::string Hex(uint64_t v) { return occupation::Hex64(v); }

std::string NameOf(uint64_t id) {
    Place p;
    if (tt::Global().Get(id, &p) && !p.name.empty()) {
        const int town = TownOf(id);
        return town >= 0 ? std::string(kTowns[town].name) + " (" + p.name + ")" : p.name;
    }
    const int town = TownOf(id);
    return town >= 0 ? std::string(kTowns[town].name) : "place " + Hex(id);
}

void ListenBook() {
    static std::once_flag once;
    std::call_once(once, [] {
        tt::Global().Listen([](const tt::Change& c) {
            if (!g_on.load(std::memory_order_relaxed)) return;
            std::lock_guard lock(g_mutex);
            if (g_moved.size() < 256) g_moved.push_back(Moved{c.id, c.from, c.to, c.why, false});
        });
    });
}

// --- The game's thread -------------------------------------------------------------------------------

Settings g_now;
uint32_t g_seenGeneration = ~0u;
uintptr_t g_jin = 0;
uint32_t g_load = 0;
uint64_t g_nextTick = 0;
uint64_t g_nextStatus = 0;
bool g_testsDone = false;

struct Grow {
    int left = 0, oni = 0, made = 0, oniMade = 0;
    bool saidWait = false;
    bool test = false;  // a dev test's level: made in view too (the tester wants to see them)
};
std::set<uint64_t> g_testVisit;  // places whose next arrival is a dev test's (made in view)
std::map<uint64_t, Visit> g_visits;
std::map<uint64_t, Grow> g_grows;
std::map<uint64_t, uint64_t> g_stageAt;    // place -> when it reached its stage (this session)
std::map<uint64_t, uint32_t> g_stageLoad;  // place -> the load it reached it in
std::map<uint64_t, uint64_t> g_deathFortAt;  // place -> the play clock of its last death-fortify (kept over loads)
uint64_t g_playMs = 0;                        // play time (gameplay, no menu), at most 0.25 s an image
uint64_t g_playTick = 0;

// The alarms held on sight (FortressReact.h SightAlarm) stop: a menu, a cutscene, a death, a load.
// Whoever still knows of the onryō keeps the game's own alarm up without them.
void StopSights(const char* why) {
    for (auto& [id, v] : g_visits) {
        const uint64_t ms = v.sight.HeldMs(g_playMs);
        if (v.sight.Stop()) {
            Sayf("%s: %s: its alarm is no longer held (%s) after %.0f s; raised again %d time(s)", kTag, NameOf(id).c_str(),
                 why, ms / 1000.0, v.sight.Again());
        }
    }
}

uint64_t DeathEveryMs() { return static_cast<uint64_t>(g_now.deathEveryMin) * 60000ull; }

// A death's fortify of `id` under the ceiling: true (and the clock kept) when it may happen now.
bool DeathFortifyNow(uint64_t id, const std::string& name) {
    const auto last = g_deathFortAt.find(id);
    const uint64_t at = last == g_deathFortAt.end() ? 0 : last->second;
    if (!DeathFortifyAllowed(at, g_playMs, DeathEveryMs())) {
        Sayf("%s: %s: a death's fortify skipped: one per %d min of play per place (the last %.0f min of play ago)", kTag,
             name.c_str(), g_now.deathEveryMin, (g_playMs - at) / 60000.0);
        return false;
    }
    g_deathFortAt[id] = g_playMs ? g_playMs : 1;
    return true;
}
std::set<uint64_t> g_restoreSaid;          // "nothing of the game's to restore" said (this load)
std::set<uint64_t> g_refused;              // a request refused: not tried again this load
std::set<uint64_t> g_probeSaid;
uint64_t g_oniKinds[onigroups::kDefaultKindCount] = {};
uint32_t g_oniRefused = 0;
int g_nextOni = 0;
uint64_t g_sceneWatchUntil = 0;
std::string g_sceneWatchWhat;
bool g_saidGate = false;
std::string g_saidSave;
// A death's fortifies, kept over the reload that follows it (a slot read loads the book again).
constexpr uint64_t kDeathWindowMs = 30000;
uint64_t g_deathAt = 0;
struct Kept {
    int fort = 0, fails = 0;
};
std::map<uint64_t, Kept> g_keepOverLoad;
bool g_keepDue = false;

// The restore's one job at a time.
struct Ask {
    uint64_t task = 0;       // the mission's id
    int16_t slot = -1;       // its state slot
    int request = 0;
    int32_t from = -1;
    const char* what = "";
};
struct Job {
    bool active = false;
    uint64_t place = 0;
    RStep step = RStep::None;
    bool town = false;
    std::vector<Ask> asks;
    uint64_t checkAt = 0;
    bool testWin = false;  // a dev test's "won": the book frees it only once the game took it
    std::string why;       // testWin: the book's reason
    int rows = 0;          // the liberation's open tasks asked Complete first
};
Job g_job;

// A dev test's "won" on a camp, waiting for the task graph (TryWin).
struct Win {
    uint64_t id = 0;
    std::string why;
    uint64_t until = 0;
};
Win g_win;
bool g_quietBanner = false;  // a test's own moves: one banner, its own

// The challenge's Oni wave (CallOniWave, ChallengeOverhaul.h item 5): one at a time.
struct Wave {
    bool active = false;
    uint64_t id = 0;          // the place
    std::string name;
    int level = 0;
    int want = 0;             // members to make, the leader counted
    int made = 0, oniMade = 0;
    bool leader = false;      // a leader is wanted
    bool leaderMade = false;  // the leader was made (its own kind, or an Oni in its place)
    int leaderKind = 0;       // the next leader kind to try (kLeaderKinds)
    uint32_t group = 0;       // the spawn system's tag for its members (even: never a garrison's)
    uint64_t startAt = 0;
    bool seen = false;        // a member stood alive
    bool died = false;        // the onryō died since it was called
    bool saidWait = false;
    int living = 0;
};
Wave g_wave;
std::atomic<int> g_waveBeaten{0};  // beaten waves not yet taken (TakeOniWaveBeaten)
std::mutex g_waveNameLock;
std::string g_waveBeatenName;     // g_waveNameLock
// The leader's kinds, tried in turn (the Legends Oni Lord first); none taken: an Oni in its place.
constexpr const char* kLeaderKinds[] = {"oni_lord", "oni_lord_elite", "oni_brute_elite"};
constexpr int kLeaderKindCount = static_cast<int>(sizeof(kLeaderKinds) / sizeof(kLeaderKinds[0]));

// The in-headset banner of a level change (LevelBanner), and its log line.
void Banner(uint64_t id, int level, float distM) {
    if (g_quietBanner) return;
    const int town = TownOf(id);
    const std::string name = ShortName(town >= 0 ? kTowns[town].name : NameOf(id));
    std::string text = LevelBanner(name, level, g_now);
    if (level >= 1 && distM > g_now.rangeM) {
        text += " (within " + std::to_string(static_cast<int>(g_now.rangeM)) + " m)";
    }
    // The one voice (QuestsGame.h); the game's own banner says it short (QuestBook.h NativeLevel).
    quests::ShowBanner(kTag, text, kBannerMs, kBannerYawDeg, kBannerPitchDeg, quests::NativeLevel(name, level));
    Sayf("%s: banner: \"%s\"", kTag, text.c_str());
}

// Pools raised (level 2).
struct Raised {
    uintptr_t manager = 0;
    int index = -1;
    uint64_t name = 0;
    int32_t cap = 0, ours = 0;
};
std::vector<Raised> g_raised;

template <typename T>
T Get(uintptr_t at, T fallback = T{}) {
    if (at < 0x10000) return fallback;
    T v{};
    __try {
        std::memcpy(&v, reinterpret_cast<const void*>(at), sizeof(T));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return fallback;
    }
    return v;
}

bool Put32(uintptr_t at, int32_t v) {
    if (at < 0x10000) return false;
    __try {
        *reinterpret_cast<volatile int32_t*>(at) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

float FlatM(const float a[3], const float b[3]) { return lib::FlatMeters(a[0], a[1], b[0], b[1]); }

// --- Spawning: the ladder's members (the one spawn system, caller Fortress) ------------------------

struct Host {
    uintptr_t roster = 0, member = 0;
    float at[3] = {};
};

// The place's own rosters (hostile, standing within `camp` m), else the nearest hostile roster
// within kDonorM (CAMPS-AND-FORTRESSES.md: by place, the book's first place).
int HostsOf(const Place& p, float campM, Host* out, int most) {
    static enemies::HostileRoster found[kMostHosts];
    const float at[3] = {p.x, p.y, p.z};
    const int n = enemies::HostileRostersNear(at, kDonorM * 100.0f, found, kMostHosts);
    int k = 0, nearest = -1;
    float nearestM = 1.0e9f;
    for (int i = 0; i < n; ++i) {
        if (found[i].hostile <= 0) continue;
        const float m = FlatM(found[i].at, at);
        if (m < nearestM) {
            nearestM = m;
            nearest = i;
        }
        if (m <= campM && k < most) out[k++] = Host{found[i].roster, found[i].member, {found[i].at[0], found[i].at[1], found[i].at[2]}};
    }
    if (!k && nearest >= 0 && most > 0) {
        out[k++] = Host{found[nearest].roster, found[nearest].member,
                        {found[nearest].at[0], found[nearest].at[1], found[nearest].at[2]}};
    }
    return k;
}

// Mongols (and Oni) of the place standing now: the game's in its rosters, and the mod's.
int AliveAt(const Place& p, float campM) {
    static enemies::HostileRoster found[kMostHosts];
    const float at[3] = {p.x, p.y, p.z};
    const int n = enemies::HostileRostersNear(at, campM * 100.0f, found, kMostHosts);
    int alive = 0;
    for (int i = 0; i < n; ++i) alive += found[i].hostile;
    return alive + spawnsys::HostileAliveNear(at, campM * 100.0f);
}

enum class Made { Yes, Wait, No };

Made MakeOne(const Host& h, bool wantOni, uint32_t group, bool* oni, const char** why) {
    *oni = false;
    *why = "";
    const uintptr_t entry = spawnsys::EntryOf(h.roster, h.member);
    if (!entry) {
        *why = "its roster's entry is gone";
        return Made::No;
    }
    spawnsys::Request r;
    r.caller = spawnsys::Caller::Fortress;
    r.roster = h.roster;
    r.entry = entry;
    r.group = group;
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
    if (spawnsys::Spawn(r, why, &no)) {
        *oni = r.faction == spawnsys::Faction::Oni;
        return Made::Yes;
    }
    if ((no == spawnsys::Refusal::MayNot || no == spawnsys::Refusal::ForeignKind) &&
        r.faction == spawnsys::Faction::Oni) {
        for (int k = 0; k < onigroups::kDefaultKindCount; ++k) {
            if (g_oniKinds[k] == r.kind) g_oniRefused |= 1u << k;
        }
        Sayf("%s: an Oni kind refused by the spawn manager (%s): a Mongol in its place", kTag, *why);
        return Made::Wait;
    }
    return spawnsys::Limit(no) ? Made::Wait : Made::No;
}

// Up to kMakePerLook of `g`'s members into the hosts, in turn. False: none could be made (no host).
bool MakeSome(const Place& p, Grow& g, float campM, const char* what) {
    Host hosts[8];
    const int n = HostsOf(p, campM, hosts, 8);
    if (!n) {
        if (!g.saidWait) {
            g.saidWait = true;
            Sayf("%s: %s: %s waits: no Mongol roster of the game's within %.0f m of it", kTag, NameOf(p.id).c_str(), what,
                 kDonorM);
        }
        return false;
    }
    const uint32_t group = static_cast<uint32_t>(p.id & 0x7FFFFFFF) | 1u;
    int asked = 0;
    while (g.left > 0 && asked < kMakePerLook) {
        const Host& h = hosts[(g.made + asked) % n];
        bool oni = false;
        const char* why = "";
        const Made m = MakeOne(h, g.oni > g.oniMade, group, &oni, &why);
        ++asked;
        if (m == Made::Wait) break;
        if (m == Made::No) {
            Sayf("%s: %s: a member not made (%s)", kTag, NameOf(p.id).c_str(), why);
            --g.left;
            continue;
        }
        --g.left;
        ++g.made;
        g.oniMade += oni ? 1 : 0;
    }
    if (g.left <= 0) {
        Sayf("%s: %s: %s: %d made (%d Oni) in %d roster(s) of its garrison", kTag, NameOf(p.id).c_str(), what, g.made,
             g.oniMade, n);
    }
    return true;
}

// --- Seeing: the onryō's view and fight ----------------------------------------------------------

bool CentreSeen(const Place& p) {
    float eye[3] = {};
    float yaw = 0.0f;
    if (!overrun::LastView(eye, &yaw)) return true;  // not known: treated as seen
    const float at[3] = {p.x, p.y, p.z};
    return overrun::InView(at, eye, yaw);
}

bool InFight(const float jin[3]) {
    static enemies::HostileRoster found[kMostHosts];
    const int n = enemies::HostileRostersNear(jin, kFightM * 100.0f, found, kMostHosts);
    int alive = 0;
    for (int i = 0; i < n; ++i) alive += found[i].hostile;
    return alive + spawnsys::HostileAliveNear(jin, kFightM * 100.0f) > 0;
}

// --- Save safety ------------------------------------------------------------------------------------

// May the restore write the game's task graph now? Logs the reason once per change.
bool SaveAllows() {
    std::string why;
    bool ok = false;
    if (modsave::ActiveWhere() == modsave::Where::Mod) {
        ok = true;
        why = "the mod's own save is in use";
    } else if (g_now.allowOriginalSave) {
        ok = true;
        why = "the game's own save, allowed (allow_original_save)";
    } else {
        why = "the game's own save is in use (save.txt original): add allow_original_save to write it";
    }
    if (ok) {
        const int b = g_backup.load(std::memory_order_relaxed);
        if (b == 0) {
            g_backup.store(1, std::memory_order_relaxed);
            why = "the save folder is being backed up first";
            ok = false;
        } else if (b == 1) {
            why = "the save folder is being backed up first";
            ok = false;
        } else if (b < 0) {
            why = "the save folder could NOT be backed up: it is tried again every 60 s, nothing is written till then";
            ok = false;
        }
    }
    const std::string said = (ok ? "yes: " : "no: ") + why;
    if (said != g_saidSave) {
        g_saidSave = said;
        Sayf("%s: the restore %s the task graph: %s", kTag, ok ? "may write" : "waits to write", why.c_str());
    }
    return ok;
}

// --- The restore ------------------------------------------------------------------------------------

const occupation::Location* LocationOf(const std::vector<occupation::Location>& locs, uint64_t id) {
    for (const occupation::Location& l : locs) {
        if (l.classId == 0x116 && l.dataRead && tt::IdOf(l) == id) return &l;
    }
    return nullptr;
}

struct GraphTask {
    uintptr_t task = 0;
    int16_t slot = -1;
    int32_t state = -1;
};

// A mission by its id in the task graph (the story probe's reads, as the story stamp asks).
bool FindMission(const std::vector<storyprobe::TaskState>& graph, uint64_t id, GraphTask* out) {
    for (size_t w = 0; w < graph.size(); ++w) {
        if (graph[w].id != id || graph[w].slot < 0) continue;
        out->slot = graph[w].slot;
        out->state = graph[w].graph;
        const uintptr_t node = storyprobe::MissionNode(graph[w].slot, id);
        if (node) {
            occupation::Task t;
            t.set = true;
            t.read = true;
            t.ptr = node;
            out->task = occupation::GraphTask(t);
        }
        if (!out->task) out->task = storyprobe::RuntimeTask(static_cast<uint32_t>(w), id);
        return true;
    }
    return false;
}

void StageReached(uint64_t id, int stage, uint64_t now) {
    tt::Global().SetRestore(id, stage);
    g_stageAt[id] = now;
    g_stageLoad[id] = g_load;
}

// The open tasks (Locked, Available, Active) of `mission` asked Complete and the queue run: the
// count asked, -1 when the graph could not be read.
int CompleteRows(uint64_t mission, const std::string& name) {
    std::vector<storyprobe::TaskState> graph;
    if (!storyprobe::ReadsAllowed() || !storyprobe::GraphFound() || !storyprobe::ReadGraph(&graph)) {
        Sayf("%s: %s: its liberation's tasks not read (the task graph's reads): the mission alone is asked", kTag,
             name.c_str());
        return -1;
    }
    std::map<int16_t, uint64_t> missionOf;
    int open = 0, asked = 0, done = 0;
    for (size_t w = 0; w < graph.size(); ++w) {
        const storyprobe::TaskState& t = graph[w];
        if (!t.id || t.slot < 0 || t.id == mission) continue;
        auto it = missionOf.find(t.slot);
        if (it == missionOf.end()) it = missionOf.emplace(t.slot, storyprobe::MissionOfSlot(t.slot)).first;
        if (it->second != mission) continue;
        if (t.graph == 4) ++done;
        if (t.graph < 1 || t.graph > 3) continue;  // Unavailable (an unused branch) or Complete: left
        ++open;
        const uintptr_t task = storyprobe::RuntimeTask(static_cast<uint32_t>(w), t.id);
        if (!task || !taskgate::RequestState(taskgate::Writer::Fortress, task, fortress::kReqComplete)) continue;
        ++asked;  // not in fortress_changes.txt: `restore` puts the mission back, its rules the rest
    }
    const bool ran = asked > 0 && taskgate::RunRequests(taskgate::Writer::Fortress);
    Sayf("%s: %s: its liberation's tasks: %d open asked Complete first (%d asked, %d Complete already); the "
         "graph's queue %s",
         kTag, name.c_str(), open, asked, done, asked ? (ran ? "ran" : "FAILED to run") : "not needed");
    return asked;
}

// A camp's step: the requests, or the stage reached with none. False: nothing to do for it.
bool PlanCamp(const occupation::Location& l, const std::map<uint64_t, int>& shared, const Place& p, RStep step,
              Job* job, uint64_t now) {
    const occupation::Task& occ = l.task[occupation::kOccupied];
    const occupation::Task& amb = l.task[occupation::kNotOccupied];
    const std::string name = NameOf(p.id);
    const auto leave = [&](const char* why) {
        if (g_restoreSaid.insert(p.id).second) Sayf("%s: %s: not restored: %s", kTag, name.c_str(), why);
        g_refused.insert(p.id);
        return false;
    };
    if (fortress::CampMissionKind(l.kind) < 0) return leave("not a camp (a castle's liberation is the story's)");
    if (!occ.set || !occ.read || !occ.headRead) return leave("its liberation mission did not read");
    if (occupation::NodeMissionKind(occ) != fortress::CampMissionKind(l.kind)) {
        return leave("its liberation is not a camp mission (story, side tale or activity)");
    }
    if (ikigate::Camp(occ.id)) return leave("an Iki camp (its rules start the Iki expansion)");
    const auto sh = shared.find(occ.id);
    if (sh != shared.end() && sh->second > 1) return leave("its mission is shared with another location");
    Ask a;
    if (step == RStep::ClearOut) {
        if (occ.state == lib::kMissionComplete) {
            Sayf("%s: %s: cleared out (its liberation is Complete already)", kTag, name.c_str());
            StageReached(p.id, 1, now);
            return false;
        }
        a = Ask{occ.id, occ.slot, fortress::kReqComplete, occ.state, "its liberation"};
    } else if (step == RStep::People) {
        if (!amb.set || !amb.read || !amb.headRead || occupation::NodeMissionKind(amb) != fortress::kMsnkAmbient) {
            Sayf("%s: %s: no people of its own (no Ambient mission): restored as far as it goes", kTag, name.c_str());
            StageReached(p.id, 2, now);
            return false;
        }
        if (amb.state >= 1 && amb.state <= 3) {
            Sayf("%s: %s: its people are back already (its Ambient mission is %s)", kTag, name.c_str(),
                 fortress::TaskStateName(amb.state));
            StageReached(p.id, 2, now);
            return false;
        }
        a = Ask{amb.id, amb.slot, fortress::kReqAvailable, amb.state, "its Ambient mission (villagers)"};
    } else {
        return false;
    }
    const occupation::Task& t = step == RStep::ClearOut ? occ : amb;
    if (step == RStep::ClearOut) {
        // The game keeps an Active liberation Active when only the mission is asked Complete
        // (2026-12-15: "its liberation Active (NOT taken)"): its open tasks first, as the story
        // stamp completes a mission's rows before the mission (STORY-STAMP.md).
        job->rows = CompleteRows(occ.id, name);
    }
    const uintptr_t task = occupation::GraphTask(t);
    if (!task || !taskgate::RequestState(taskgate::Writer::Fortress, task, a.request)) {
        Sayf("%s: %s: %s NOT requested (its graph task, or the gate)", kTag, name.c_str(), a.what);
        g_refused.insert(p.id);
        return false;
    }
    Record(fortress::ChangeLine(step == RStep::ClearOut, a.task, a.from, a.request, p.id, l.kind, l.pos));
    job->asks.push_back(a);
    return true;
}

// A town's step: its ambient missions by id. False: nothing to do for it now.
bool PlanTown(int town, const Place& p, RStep step, Job* job, uint64_t now) {
    const Town& t = kTowns[town];
    const std::string name = NameOf(p.id);
    if (!storyprobe::ReadsAllowed() || !storyprobe::GraphFound()) {
        if (g_restoreSaid.insert(p.id).second) {
            Sayf("%s: %s: not this load: the task graph's reads are not found", kTag, name.c_str());
        }
        g_refused.insert(p.id);
        return false;
    }
    std::vector<storyprobe::TaskState> graph;
    if (!storyprobe::ReadGraph(&graph)) {
        g_refused.insert(p.id);
        return false;
    }
    // The guard: the town's own liberation (story or side tale) in play: left to the story.
    GraphTask lib;
    if (FindMission(graph, t.liberation, &lib) && lib.state >= 1 && lib.state <= 3) {
        if (g_restoreSaid.insert(p.id).second) {
            Sayf("%s: %s: left: its own liberation mission is %s (the story's to finish)", kTag, name.c_str(),
                 fortress::TaskStateName(lib.state));
        }
        g_refused.insert(p.id);
        return false;
    }
    const std::vector<TownAsk> asks = TownAsks(t, step);
    int requested = 0, already = 0;
    for (const TownAsk& q : asks) {
        GraphTask m;
        if (!FindMission(graph, q.task, &m)) {
            Sayf("%s: %s: %s %s not in the task graph: skipped", kTag, name.c_str(), t.name, q.what);
            continue;
        }
        if (fortress::StateTook(q.request, m.state)) {
            ++already;
            continue;
        }
        if (!m.task || !taskgate::RequestState(taskgate::Writer::Fortress, m.task, q.request)) {
            Sayf("%s: %s: %s%s NOT requested (its graph task, or the gate)", kTag, name.c_str(), t.name, q.what);
            continue;
        }
        Record(fortress::ChangeLine(false, q.task, m.state, q.request, p.id, -1, &p.x));
        job->asks.push_back(Ask{q.task, m.slot, q.request, m.state, q.what});
        ++requested;
    }
    if (!requested) {
        Sayf("%s: %s: %s: nothing to request (%d already so)", kTag, name.c_str(), RStepName(step), already);
        if (already == static_cast<int>(asks.size())) {
            StageReached(p.id, StageAfter(step, p.restore), now);
        } else {
            g_refused.insert(p.id);
        }
        return false;
    }
    return true;
}

void StartJob(const Place& p, RStep step, const std::vector<occupation::Location>& locs,
              const std::map<uint64_t, int>& shared, uint64_t now, const std::string& testWin = "") {
    const int town = TownOf(p.id);
    Job job;
    job.place = p.id;
    job.step = step;
    job.town = town >= 0;
    job.testWin = !testWin.empty();
    job.why = testWin;
    const std::string name = NameOf(p.id);
    if (!g_now.Real()) {
        if (g_probeSaid.insert(p.id * 8 + static_cast<uint64_t>(step)).second) {
            Sayf("%s: %s: would restore: %s (probe: logged only)", kTag, name.c_str(), RStepName(step));
        }
        return;
    }
    bool started = false;
    if (job.town) {
        started = PlanTown(town, p, step, &job, now);
    } else {
        const occupation::Location* l = LocationOf(locs, p.id);
        if (!l) {
            if (g_restoreSaid.insert(p.id).second) Sayf("%s: %s: not among the map locations now", kTag, name.c_str());
            g_refused.insert(p.id);
            return;
        }
        started = PlanCamp(*l, shared, p, step, &job, now);
        if (!started && job.testWin) {
            const bool complete = l->task[occupation::kOccupied].state == lib::kMissionComplete;
            const bool moved = complete && tt::Global().Move(p.id, State::Freed, testWin, GetTickCount64());
            Sayf("%s: won: %s: %s", kTag, name.c_str(),
                 moved ? "its liberation is Complete already: freed in the book"
                       : "NOT won: its liberation was not asked (the line above says why): the book left as it was");
            return;
        }
    }
    if (!started) return;
    const bool ran = taskgate::RunRequests(taskgate::Writer::Fortress);
    std::string what;
    for (const Ask& a : job.asks) what += std::string(what.empty() ? "" : ", ") + a.what + " -> " + fortress::TaskStateName(a.request == 2 ? 4 : a.request == 1 ? 1 : 0);
    Sayf("%s: %s: %s: %s requested; the graph's queue %s; checked in 2 s", kTag, name.c_str(), RStepName(step),
         what.c_str(), ran ? "ran" : "FAILED to run");
    if (job.town && step == RStep::People) {
        g_sceneWatchUntil = now + kSceneWatchMs;
        g_sceneWatchWhat = name + "'s _cleared";
    }
    job.active = true;
    job.checkAt = now + kCheckMs;
    g_job = std::move(job);
}

void CheckJob(uint64_t now) {
    if (!g_job.active || now < g_job.checkAt) return;
    int took = 0;
    std::vector<storyprobe::TaskState> graph;
    const bool graphRead = g_job.town && storyprobe::ReadGraph(&graph);
    std::string states;
    for (const Ask& a : g_job.asks) {
        int32_t st = -1;
        if (g_job.town) {
            GraphTask m;
            if (graphRead && FindMission(graph, a.task, &m)) st = m.state;
        } else {
            st = occupation::StateNow(a.slot);
        }
        const bool ok = fortress::StateTook(a.request, st);
        took += ok ? 1 : 0;
        states += std::string(states.empty() ? "" : ", ") + a.what + " " + fortress::TaskStateName(st) + (ok ? "" : " (NOT taken)");
        if (ok) Record(std::string("# fortress_react: ") + RStepName(g_job.step) + " " + Hex(a.task) + " took");
    }
    Place p;
    tt::Global().Get(g_job.place, &p);
    const std::string name = NameOf(g_job.place);
    if (g_job.testWin) {
        // The book follows the game: freed only once the game completed its liberation.
        if (took == static_cast<int>(g_job.asks.size())) {
            const bool moved = tt::Global().Move(g_job.place, State::Freed, g_job.why, GetTickCount64());
            Sayf("%s: won: %s: the game took it (%s; %d open task(s) asked first): %s", kTag, name.c_str(),
                 states.c_str(), g_job.rows, moved ? "freed in the book" : "the book refused the move (freed already?)");
        } else {
            Sayf("%s: won: %s: NOT won: the game kept it (%s; %d open task(s) asked first): the book left %s", kTag,
                 name.c_str(), states.c_str(), g_job.rows, tt::StateName(p.state));
        }
        g_job = Job{};
        return;
    }
    if (took == static_cast<int>(g_job.asks.size())) {
        const int stage = StageAfter(g_job.step, p.restore);
        StageReached(g_job.place, stage, now);
        Sayf("%s: %s restored: %s (%s); its stage now %s", kTag, name.c_str(), RStepName(g_job.step), states.c_str(),
             RestoreName(stage));
    } else {
        g_refused.insert(g_job.place);
        Sayf("%s: %s: %s: %d of %zu taken (%s; %d open task(s) asked first): not tried again this load%s", kTag,
             name.c_str(), RStepName(g_job.step), took, g_job.asks.size(), states.c_str(), g_job.rows,
             g_job.step == RStep::ClearOut ? ": the book holds it freed, the game does NOT (its map stays occupied)"
                                           : "");
    }
    g_job = Job{};
}

void LookRestore(const std::vector<Place>& book, const float jin[3], uint64_t now) {
    CheckJob(now);
    if (g_sceneWatchUntil && now < g_sceneWatchUntil && clockslot::CutsceneNow(now)) {
        Sayf("%s: a scripted scene started within %llu s of %s: the story may have taken it (watch the save)", kTag,
             static_cast<unsigned long long>((kSceneWatchMs - (g_sceneWatchUntil - now)) / 1000), g_sceneWatchWhat.c_str());
        g_sceneWatchUntil = 0;
    }
    if (!g_now.restore || g_job.active) return;
    const bool fight = InFight(jin);
    // Who is next: the first place with a step due.
    const Place* next = nullptr;
    RStep step = RStep::None;
    for (const Place& p : book) {
        if (g_refused.count(p.id)) continue;
        const int town = TownOf(p.id);
        const bool isTown = town >= 0 && g_now.TownOn(town);
        if (p.kind == Kind::Village && !isTown) continue;
        if (p.kind == Kind::Fortress) continue;  // castles: the story's
        RestoreIn in;
        in.state = p.state;
        in.fort = p.fort;
        in.stage = p.restore;
        in.town = isTown;
        in.hasPeople = !isTown || g_now.cleared;
        in.hasShops = isTown;
        const auto at = g_stageAt.find(p.id);
        if (at == g_stageAt.end()) g_stageAt[p.id] = now;  // a stage from the book: counted from now
        in.sinceStageMs = now - g_stageAt[p.id];
        const auto ld = g_stageLoad.find(p.id);
        in.newLoadSinceStage = ld == g_stageLoad.end() || ld->second != g_load;
        if (p.restore == 2 && ld == g_stageLoad.end()) g_stageLoad[p.id] = 0;  // from the book: a load ago
        in.fight = fight;
        in.centreSeen = p.restore == 1 ? CentreSeen(p) : false;
        const RStep s = NextRestore(in, g_now);
        if (s == RStep::None) continue;
        next = &p;
        step = s;
        break;
    }
    if (!next) return;
    if (!g_now.Real()) {
        StartJob(*next, step, {}, {}, now);  // logged only
        return;
    }
    if (!SaveAllows()) return;
    if (!taskgate::Allows(taskgate::Writer::Fortress) || !occupation::CanRequest()) {
        if (!g_saidGate) Sayf("%s: the restore waits: the task graph's gate is held, or its code not found", kTag);
        g_saidGate = true;
        return;
    }
    g_saidGate = false;
    if (clockslot::CutsceneNow(now)) return;
    std::vector<occupation::Location> locs;
    int bad = 0;
    if (!occupation::ReadLocations(&locs, &bad) ||
        occupation::LayoutLooksWrong(static_cast<int>(locs.size()) - bad, bad)) {
        return;
    }
    const std::map<uint64_t, int> shared = occupation::SharedCounts(locs);
    StartJob(*next, step, locs, shared, now);
}

// --- Failed attempts --------------------------------------------------------------------------------

void FortifyOne(uint64_t id, const std::string& why) {
    const std::string name = NameOf(id);
    if (!g_now.fortify) return;
    if (!g_now.Real()) {
        Sayf("%s: %s: would fortify (%s) (probe: logged only)", kTag, name.c_str(), why.c_str());
        return;
    }
    int after = 0;
    const int before = tt::Global().Fortify(id, g_now.maxLevel, &after);
    if (before < 0) {
        Sayf("%s: %s: not in the territory book: not fortified (%s)", kTag, name.c_str(), why.c_str());
        return;
    }
    Place p;
    tt::Global().Get(id, &p);
    Sayf("%s: %s fortify %d -> %d (%s) after a failed attempt: %s; %d failed in all", kTag, name.c_str(), before, after,
         LevelName(after), why.c_str(), p.fails);
    if (after != before) {
        float jin[3] = {};
        const float at[3] = {p.x, p.y, p.z};
        Banner(id, after, tt::JinPlace(jin) ? FlatM(jin, at) : 0.0f);
    }
    const uint64_t now = GetTickCount64();
    if (g_deathAt && now - g_deathAt < kDeathWindowMs) g_keepOverLoad[id] = Kept{p.fort, p.fails};
}

void TakeMoves() {
    std::vector<Moved> moved;
    {
        std::lock_guard lock(g_mutex);
        moved.swap(g_moved);
    }
    for (const Moved& m : moved) {
        if (m.counter) {
            FortifyOne(m.id, "a counter-attack LOST");
            continue;
        }
        if (FailedAttempt(m.from, m.to)) {
            // A death's abandon fortifies at most once per place per `death_every` min of play.
            if (m.why == kDeathWhy && g_now.fortify && g_now.Real() && !DeathFortifyNow(m.id, NameOf(m.id))) continue;
            FortifyOne(m.id, m.why + " (" + tt::StateName(m.from) + " -> " + tt::StateName(m.to) + ")");
            if (m.to == State::Lost && g_now.Real()) {
                tt::Global().SetRestore(m.id, 0);
                // Retaken (docs/MACRO-LOOP.md 2.1): its stock is the Mongols' now (book v3).
                Place lost;
                if (tt::Global().Get(m.id, &lost) && lost.stockMs > 0 && tt::Global().SetStock(m.id, 0)) {
                    Sayf("%s: %s retaken: its stock (%.1f h of production) is the Mongols' now", kTag,
                         NameOf(m.id).c_str(), lost.stockMs / 3600000.0);
                }
            }
            continue;
        }
        if (m.to == State::Freed && m.from != State::Raided && g_now.Real()) {
            Place p;
            tt::Global().Get(m.id, &p);
            tt::Global().SetFort(m.id, 0);
            tt::Global().SetRestore(m.id, 0);
            g_refused.erase(m.id);
            g_restoreSaid.erase(m.id);
            g_keepOverLoad.erase(m.id);
            g_stageAt[m.id] = GetTickCount64();
            g_stageLoad[m.id] = g_load;
            Sayf("%s: %s freed (%s): its level %d -> 0; the restore starts%s", kTag, NameOf(m.id).c_str(), m.why.c_str(),
                 p.fort, g_now.restore ? "" : " (no_restore: it does not)");
            // Pressure relief (MACRO-LOOP.md 2.2): its region's other dug-in places drop one level.
            if (g_now.relief && g_now.fortify) {
                const std::vector<Relief> soften = PressureRelief(tt::Global().Snapshot(), m.id);
                for (const Relief& r : soften) {
                    if (tt::Global().SetFort(r.id, r.to)) {
                        Sayf("%s: %s fort %d -> %d (pressure relief: %s freed in its region)", kTag, NameOf(r.id).c_str(),
                             r.from, r.to, NameOf(m.id).c_str());
                    }
                }
                if (soften.empty()) {
                    Sayf("%s: %s freed: no dug-in place left in its region to soften (pressure relief)", kTag,
                         NameOf(m.id).c_str());
                }
            }
        }
    }
}

// The onryō died (spirit::OnDeath, the game's thread).
void OnJinDeath(spirit::DeathEvent e, uintptr_t /*jin*/) {
    if (e == spirit::DeathEvent::Died && g_wave.active) g_wave.died = true;  // the Oni wave is lost
    if (e == spirit::DeathEvent::Died) StopSights("the onryō died");
    if (e != spirit::DeathEvent::Died || !g_on.load(std::memory_order_relaxed)) return;
    if (!g_now.death || !g_now.fortify || !tt::On()) return;
    float jin[3] = {};
    if (!tt::JinPlace(jin)) {
        Sayf("%s: a death: the onryō's place is not known this load: no verdict", kTag);
        return;
    }
    const lib::Settings ls = tt::Current();
    const uint64_t now = GetTickCount64();
    g_deathAt = now;
    const bool fight = InFight(jin);  // Mongols up within kFightM of the onryō
    int abandoned = 0, fortified = 0;
    std::string nearest = "none within " + std::to_string(static_cast<int>(ls.leaveM)) + " m";
    float nearestM = 1.0e9f;
    for (const Place& p : tt::Global().Snapshot()) {
        const float at[3] = {p.x, p.y, p.z};
        const float d = FlatM(jin, at);
        if (d > ls.leaveM) continue;
        // The held alarm: one read up for a moment (or the first read of all) is no alarm yet.
        int alarm = -1, read = -1;
        if ((p.state == State::Occupied || p.state == State::Lost) && d <= ls.clearM) {
            const fortress::PlaceAlarmRead r = fortress::HeldAlarm(p.id, at, ls.campM * 100.0f);
            alarm = r.held;
            read = r.read;
        }
        const auto last = g_deathFortAt.find(p.id);
        const DeathAct act = DeathVerdict(p.state, d, ls.clearM, ls.leaveM, alarm, fight,
                                          last == g_deathFortAt.end() ? 0 : last->second, g_playMs, DeathEveryMs());
        if (d < nearestM) {
            nearestM = d;
            nearest = NameOf(p.id) + " " + std::to_string(static_cast<int>(d)) + " m, " + tt::StateName(p.state);
            if (!MongolHeld(p.state)) {
                nearest += ": yours, a death there costs nothing";
            } else {
                nearest += alarm >= 0 ? ", alarm " + std::to_string(alarm) : ", no alarm held";
                if (read != alarm) nearest += " (read " + std::to_string(read) + " just now: not held)";
                if (act == DeathAct::None) {
                    nearest += p.state == State::Clearing ? ": no verdict"
                               : d > ls.clearM        ? ": no verdict (outside its " +
                                                            std::to_string(static_cast<int>(ls.clearM)) + " m)"
                                                      : ": no verdict (no alarm, no Mongols near, or fortified by a "
                                                        "death within the ceiling's play time)";
                }
            }
        }
        if (act == DeathAct::None) continue;
        if (!g_now.Real()) {
            Sayf("%s: a death %.0f m from %s: would %s (probe: logged only)", kTag, d, NameOf(p.id).c_str(),
                 act == DeathAct::Abandon ? "fail its attempt" : "fortify it (its alarm is up)");
            continue;
        }
        if (act == DeathAct::Abandon) {
            // The book's move (the listener fortifies it, as for riding off).
            if (tt::AbandonAtDeath(p.id, kDeathWhy)) ++abandoned;
        } else {
            g_deathFortAt[p.id] = g_playMs ? g_playMs : 1;
            FortifyOne(p.id, "a death in it, its alarm " + std::to_string(alarm) + (fight ? ", Mongols up near" : ""));
            ++fortified;
        }
    }
    Sayf("%s: a death at (%.0f, %.0f), Mongols up near: %s: %d attempt(s) failed, %d place(s) fortified; the nearest "
         "place: %s", kTag, jin[0], jin[1], fight ? "yes" : "no", abandoned, fortified, nearest.c_str());
}

// --- The ladder ---------------------------------------------------------------------------------------

// Alarmed on sight (FortressReact.h SightAlarm), one look at one place in its visit. `scene`: a
// cutscene runs (nothing is seen or written in it).
void LookSight(const Place& p, const std::string& name, Visit& v, float distM, float campM, bool scene) {
    const bool watch = !scene && AlarmsOnSight(g_now, p.fort, distM);
    if (!watch && !v.sight.Holding()) {
        v.sight.Look(false, 0, -1, g_playMs);
        return;
    }
    const float at[3] = {p.x, p.y, p.z};
    const fortress::PlaceAlarmRead r = fortress::HeldAlarm(p.id, at, campM * 100.0f);
    const uint64_t heldMs = v.sight.HeldMs(g_playMs);
    const SightAct act = v.sight.Look(watch, r.aware, r.read, g_playMs);
    switch (act) {
        case SightAct::None: break;
        case SightAct::Glimpse: {
            static uint64_t saidMs = 0;
            if (saidMs && g_playMs - saidMs < 10000) break;
            saidMs = g_playMs ? g_playMs : 1;
            Sayf("%s: %s: glimpsed for under %.0f s, then nobody there knew of the onryō: no alarm", kTag, name.c_str(),
                 kSightMs / 1000.0);
            break;
        }
        case SightAct::Raise: {
            const fortress::AlarmResult a = fortress::RaiseAlarmNear(at, campM * 100.0f, 2);
            Sayf("%s: %s: %s, the onryō SIGHTED (%d of its fighters know of the onryō, %.0f m from its centre): alarmed "
                 "(%d encounter(s) raised, %d already; it read %d); held while they know, at most %.0f s%s%s", kTag,
                 name.c_str(), LevelName(p.fort), r.aware, distM, a.raised, a.already, r.read, kSightHoldMs / 1000.0,
                 a.ready ? "" : "; NOT raised: ", a.ready ? "" : a.why);
            break;
        }
        case SightAct::Again: {
            const fortress::AlarmResult a = fortress::RaiseAlarmNear(at, campM * 100.0f, 2);
            Sayf("%s: %s: its alarm had fallen back to %d though %d there know of the onryō: raised again (%d of at most "
                 "%d; %d encounter(s))", kTag, name.c_str(), r.read, r.aware, v.sight.Again(), kAgainMost, a.raised);
            break;
        }
        case SightAct::Calm:
        case SightAct::TimeOut:
        case SightAct::GiveUp:
            Sayf("%s: %s: its alarm is the game's again after %.0f s (%s): raised again %d time(s); it reads %d, %d there "
                 "know of the onryō", kTag, name.c_str(), heldMs / 1000.0,
                 act == SightAct::Calm     ? "nobody there knows of the onryō any more"
                 : act == SightAct::GiveUp ? "the game keeps putting it back"
                                           : "the hold's time is over",
                 v.sight.Again(), r.read, r.aware);
            break;
    }
}

void LookLadder(const std::vector<Place>& book, const float jin[3], uint64_t now) {
    if (!g_now.fortify) return;
    const lib::Settings ls = tt::Current();
    const bool real = g_now.Real();
    const bool scene = clockslot::CutsceneNow(now);
    if (scene) StopSights("a cutscene");
    const Place* smokeAt = nullptr;
    float smokeM = g_now.smokeM;
    bool poolWanted = false;
    for (const Place& p : book) {
        if (!MongolHeld(p.state) || p.fort <= 0) {
            const auto gone = g_visits.find(p.id);
            if (gone != g_visits.end() && gone->second.sight.Stop()) {
                Sayf("%s: %s: its alarm is no longer held: %s", kTag, NameOf(p.id).c_str(),
                     MongolHeld(p.state) ? "no longer dug in" : "it fell");
            }
            continue;
        }
        const float at[3] = {p.x, p.y, p.z};
        const float d = FlatM(jin, at);
        if (p.fort >= 2 && g_now.poolM > 0 && d <= g_now.poolM) poolWanted = true;
        if (real && g_now.smokeOn && d < g_now.smokeNearM) {
            static uint64_t nearSaid = 0;
            if (nearSaid != p.id) {
                nearSaid = p.id;
                Sayf("%s: %s (level %d) is %.0f m away, nearer than smoke_near %.0f m: no signal smoke while this "
                     "near (it is for seeing from afar)",
                     kTag, NameOf(p.id).c_str(), p.fort, d, g_now.smokeNearM);
            }
        }
        if (SmokeInBand(g_now, d) && d <= smokeM) {
            smokeM = d;
            smokeAt = &p;
        }
        Visit& v = g_visits[p.id];
        const VisitEdge edge = UpdateVisit(v, d, g_now.rangeM);
        const std::string name = NameOf(p.id);
        if (edge == VisitEdge::Arrived) {
            int oni = 0;
            const int grow = GrowFor(g_now, p.fort, &oni);
            Sayf("%s: %s (level %d, %s) is %.0f m away: +%d (%d Oni)%s%s%s", kTag, name.c_str(), p.fort,
                 LevelName(p.fort), d, grow, oni,
                 p.fort >= 3 || (p.fort == 2 && Level2Alarms(g_now)) ? ", alarmed once one of its fighters has seen the onryō"
                 : p.fort == 2 ? ", not alarmed on approach (it can be crept)"
                               : "",
                 p.fort >= 3 ? (g_now.DeadBodies() > 0 ? ", a counter wave when it falls, the battlefield dead round it (zones.txt calls them)"
                                                       : ", a counter wave when it falls")
                             : "",
                 real ? "" : " (probe: logged only)");
            Grow& g = g_grows[p.id];
            g = Grow{};
            g.left = real ? grow : 0;  // made once the spawn system is ready (it may not be yet)
            g.oni = oni;
            g.test = g_testVisit.erase(p.id) > 0;
        } else if (edge == VisitEdge::Left) {
            if (v.sight.Stop()) Sayf("%s: %s: its alarm is no longer held: the onryō left", kTag, name.c_str());
            Grow& g = g_grows[p.id];
            if (g.left > 0) Sayf("%s: %s: left before its garrison grew (%d not made)", kTag, name.c_str(), g.left);
            g.left = 0;
        }
        if (!v.in || !real) continue;
        // The members, out of the onryō's view (as overrun's refill).
        Grow& g = g_grows[p.id];
        if (g.left > 0 && spawnsys::Ready() && (g.test || !CentreSeen(p))) {
            MakeSome(p, g, ls.campM, g.test ? "its garrison grows (a test: in view)" : "its garrison grows");
        }
        const int alive = AliveAt(p, ls.campM);
        v.maxAlive = std::max(v.maxAlive, alive);
        LookSight(p, name, v, d, ls.campM, scene);
        if (WaveDue(v, p.fort, alive, g_now.wave) && fortress::WavesHandedOff()) {
            v.waveSent = true;  // the relief director (reinforce.txt, WP3) sends what comes
            Sayf("%s: %s: three quarters of %d down: its counter wave steps aside for the relief director "
                 "(reinforce.txt)", kTag, name.c_str(), v.maxAlive);
        } else if (WaveDue(v, p.fort, alive, g_now.wave)) {
            v.waveSent = true;
            Grow& w = g_grows[p.id ^ 0x5741564555ull];  // the wave's own count
            w = Grow{};
            w.left = g_now.wave;
            const bool made = MakeSome(p, w, ls.campM, "its counter wave");
            const fortress::AlarmResult r = fortress::RaiseAlarmNear(at, ls.campM * 100.0f, 3);
            Sayf("%s: %s: three quarters of %d down: a counter wave of %d%s; the alarm critical (%d raised)", kTag,
                 name.c_str(), v.maxAlive, g_now.wave, made ? "" : " (no roster left to send it)", r.raised);
        }
    }
    // The signal smoke column: the nearest fortified place between `smoke_near` and `smoke` m (a
    // far signal: never beside the onryō), every `smoke_every` s, silent.
    if (smokeAt && real) {
        Visit& v = g_visits[smokeAt->id];
        const float at[3] = {smokeAt->x, smokeAt->y, smokeAt->z};
        if (SmokeDue(v, g_now, smokeAt->fort, smokeM, now) && smokeatpoint::Ready()) {
            const int made = smokeatpoint::SignalColumn(at, smokeAt->fort, "a fortified place's far signal");
            static uint64_t saidFor = 0;
            static uint64_t saidAt = 0;
            if (saidFor != smokeAt->id || now - saidAt >= 60000) {
                saidFor = smokeAt->id;
                saidAt = now;
                Sayf("%s: %s (level %d, %.0f m away): its far signal: %d of %d silent smoke bomb(s) made in a column "
                     "%.1f to %.1f m up (again every %.0f s while %.0f..%.0f m away; none nearer; %u bomb sound(s) "
                     "dropped so far)",
                     kTag, NameOf(smokeAt->id).c_str(), smokeAt->fort, smokeM, made,
                     smokeatpoint::SignalBombs(smokeAt->fort), smokeatpoint::SignalLift(0) / 100.0f,
                     smokeatpoint::SignalLift(smokeatpoint::SignalBombs(smokeAt->fort) - 1) / 100.0f,
                     g_now.smokeEveryS, g_now.smokeNearM, g_now.smokeM, smokeatpoint::MutedDrops());
            }
        }
    }
    // Level 2's pools: the MongolTertiary pools' cap raised while near one, put back after.
    const uintptr_t mgr = systemicdump::ManagerNow();
    if (!mgr || !real) return;
    if (!g_raised.empty() && g_raised.front().manager != mgr) g_raised.clear();  // another world's
    if (poolWanted && g_raised.empty() && g_now.poolAdd > 0) {
        const int32_t n = Get<int32_t>(mgr + systemicdump::kMgrPoolCount, -1);
        for (int i = 0; n > 0 && n <= 512 && i < n; ++i) {
            const uintptr_t pool = Get<uintptr_t>(mgr + systemicdump::kMgrPools) +
                                   static_cast<uintptr_t>(i) * systemicdump::kPoolStride;
            const uint32_t mask = Get<uint32_t>(pool + systemicdump::kPoolEncounterMask);
            if (!(mask & kTertiaryBit) || (mask & ~kMongolBits)) continue;
            const int32_t cap = Get<int32_t>(pool + systemicdump::kPoolCap, -1);
            const int32_t want = RaisedCap(cap, Get<int32_t>(pool + kPoolSlotRoom, -1), g_now.poolAdd);
            if (want < 0 || !Put32(pool + systemicdump::kPoolCap, want)) continue;
            g_raised.push_back({mgr, i, Get<uint64_t>(pool + systemicdump::kPoolName), cap, want});
        }
        Sayf("%s: near a fortified place: %zu MongolTertiary pool cap(s) raised by up to %d (outposts and "
             "watchtowers near fill with Mongols)", kTag, g_raised.size(), g_now.poolAdd);
        if (g_raised.empty()) g_raised.push_back({mgr, -1, 0, 0, 0});  // none: not looked again this stay
    } else if (!poolWanted && !g_raised.empty()) {
        int back = 0;
        for (const Raised& r : g_raised) {
            if (r.index < 0) continue;
            const uintptr_t pool = Get<uintptr_t>(mgr + systemicdump::kMgrPools) +
                                   static_cast<uintptr_t>(r.index) * systemicdump::kPoolStride;
            if (Get<uint64_t>(pool + systemicdump::kPoolName) == r.name &&
                Get<int32_t>(pool + systemicdump::kPoolCap, -1) == r.ours && Put32(pool + systemicdump::kPoolCap, r.cap)) {
                ++back;
            }
        }
        if (g_raised.front().index >= 0) Sayf("%s: away from the fortified places: %d pool cap(s) put back", kTag, back);
        g_raised.clear();
    }
}

void PutPoolsBack(const char* why) {
    if (g_raised.empty()) return;
    const uintptr_t mgr = systemicdump::ManagerNow();
    int back = 0;
    for (const Raised& r : g_raised) {
        if (r.index < 0 || mgr != r.manager) continue;
        const uintptr_t pool = Get<uintptr_t>(mgr + systemicdump::kMgrPools) +
                               static_cast<uintptr_t>(r.index) * systemicdump::kPoolStride;
        if (Get<uint64_t>(pool + systemicdump::kPoolName) == r.name &&
            Get<int32_t>(pool + systemicdump::kPoolCap, -1) == r.ours && Put32(pool + systemicdump::kPoolCap, r.cap)) {
            ++back;
        }
    }
    if (back) Sayf("%s: %d pool cap(s) put back (%s)", kTag, back, why);
    g_raised.clear();
}

// --- Testing words (dev only): won, a level, a failed attempt -----------------------------------------

// One test, on the game's thread. False: its place is not in the book yet (tried again).
bool RunTest(const Test& t, const float jin[3], const char* from) {
    uint64_t id = t.id;
    float d = -1.0f;
    if (t.nearest) {
        const std::vector<Place> book = tt::Global().Snapshot();
        const int i = NearestPlace(book, jin[0], jin[1], &d);
        if (i < 0) return false;
        id = book[i].id;
    }
    Place p;
    if (!tt::Global().Get(id, &p)) return false;
    if (d < 0) {
        const float at[3] = {p.x, p.y, p.z};
        d = FlatM(jin, at);
    }
    const std::string name = NameOf(id);
    char where[160];
    std::snprintf(where, sizeof(where), "%s (%s, level %d, %.0f m away)", name.c_str(), tt::StateName(p.state), p.fort,
                  d);
    const std::string why = std::string(from) + " " + t.word + " (testing)";
    if (t.fortify) {
        Sayf("%s: TEST %s: %s: one failed attempt", kTag, why.c_str(), where);
        FortifyOne(id, why);
    } else if (t.level >= 0 || t.level == kNextLevel) {
        const int level = t.level == kNextLevel ? NextTestLevel(p.fort) : t.level;
        if (!g_now.Real()) {
            Sayf("%s: TEST %s: %s: would set its level to %d (probe)", kTag, why.c_str(), where, level);
            return true;
        }
        std::string retaken;
        if (level >= 1 && !MongolHeld(p.state)) {
            // A freed place raised: the Mongols take it back (a raid lost, as the design's
            // "they win it back"): freed -> raided -> lost in the book, the map re-occupied.
            g_quietBanner = true;
            const uint64_t now = GetTickCount64();
            bool ok = p.state == State::Raided || tt::Global().Move(id, State::Raided, why, now);
            ok = ok && tt::Global().Move(id, State::Lost, why + ": the Mongols took it back", now);
            TakeMoves();  // the lost move's own failed attempt, before the level is set outright
            g_quietBanner = false;
            if (ok) {
                const float pos[3] = {p.x, p.y, p.z};
                fortress::RetakeForRaid(id, pos, true);
                retaken = "; it was freed: the Mongols took it back (book lost, the map re-occupied through fortress.txt)";
            } else {
                retaken = "; it was freed and the book refused to make it lost";
            }
            tt::Global().Get(id, &p);
        }
        tt::Global().SetFort(id, level);
        g_visits.erase(id);  // its visit starts again: the ladder applies at once within `range`
        g_grows.erase(id);
        if (level >= 1) g_testVisit.insert(id);  // made in view
        Sayf("%s: TEST %s: %s: level -> %d (%s)%s%s", kTag, why.c_str(), where, level, LevelName(level), retaken.c_str(),
             MongolHeld(p.state) ? (d <= g_now.rangeM ? "; the ladder applies now (within range)"
                                                      : "; the ladder applies on arrival within range")
                                 : "; it is not the Mongols' now: the level shows once it is again");
        Banner(id, level, d);
    } else if (!g_now.Real()) {
        Sayf("%s: TEST %s: %s: would be won (probe)", kTag, why.c_str(), where);
    } else if (p.kind == Kind::Camp && TownOf(id) < 0 && MongolHeld(p.state)) {
        // A camp: the game's liberation first; the book follows only if the game takes it.
        g_win = Win{id, why, GetTickCount64() + 15000};
        Sayf("%s: TEST %s: %s: the game is asked to complete its liberation first; the book frees it only if it "
             "takes", kTag, why.c_str(), where);
    } else {
        const bool ok = tt::Global().Move(id, State::Freed, why, GetTickCount64());
        Sayf("%s: TEST %s: %s: %s", kTag, why.c_str(), where,
             ok ? "won: freed in the book (its level to 0 and the restore follow)"
                : "NOT won (the book refused the move: freed already, or under raid)");
    }
    return true;
}

// A dev test's "won" on a camp: its liberation asked Complete (open tasks first) once the save,
// the gate and the locations allow; CheckJob frees it in the book if the game took it.
void TryWin(uint64_t now) {
    if (!g_win.id) return;
    const std::string name = NameOf(g_win.id);
    if (now > g_win.until) {
        Sayf("%s: won: %s: NOT asked within 15 s (the save's backup, the task graph's gate, a scene, or "
             "another restore under way): the book left as it was", kTag, name.c_str());
        g_win = Win{};
        return;
    }
    if (g_job.active || !SaveAllows()) return;
    if (!taskgate::Allows(taskgate::Writer::Fortress) || !occupation::CanRequest() || clockslot::CutsceneNow(now)) return;
    std::vector<occupation::Location> locs;
    int bad = 0;
    if (!occupation::ReadLocations(&locs, &bad) ||
        occupation::LayoutLooksWrong(static_cast<int>(locs.size()) - bad, bad)) {
        return;
    }
    Place p;
    if (!tt::Global().Get(g_win.id, &p)) {
        g_win = Win{};
        return;
    }
    const Win w = g_win;
    g_win = Win{};
    g_refused.erase(w.id);
    g_restoreSaid.erase(w.id);
    StartJob(p, RStep::ClearOut, locs, occupation::SharedCounts(locs), now, w.why);
}

void RunTests(const float jin[3]) {
    std::vector<Test> asked;
    {
        std::lock_guard lock(g_mutex);
        asked.swap(g_asked);
    }
    static bool saidNoDev = false;
    if (!g_now.dev) {
        if (!saidNoDev && (!asked.empty() || !g_now.tests.empty())) {
            saidNoDev = true;
            Sayf("%s: %zu testing word(s) ignored: fortress_react.txt has no `dev`", kTag,
                 g_now.tests.size() + asked.size());
        }
        g_testsDone = true;
        return;
    }
    saidNoDev = false;
    for (const Test& t : asked) {
        if (!RunTest(t, jin, "the war table's")) Sayf("%s: TEST %s: no place in the book yet", kTag, t.word.c_str());
    }
    if (g_testsDone || g_now.tests.empty()) return;
    int left = 0;
    for (const Test& t : g_now.tests) {
        if (!RunTest(t, jin, "fortress_react.txt")) ++left;
    }
    if (left == 0) g_testsDone = true;
}

// --- The challenge's Oni wave (ChallengeOverhaul.h item 5) -------------------------------------------

// A place won: the same path as the war table's "won" (RunTest): a camp asks the game to complete
// its liberation first and the book follows only if the game takes it (TryWin, CheckJob); any
// other place is freed in the book. The game's thread.
void AskWon(uint64_t id, const std::string& why) {
    Place p;
    if (!tt::Global().Get(id, &p)) return;
    const std::string name = NameOf(id);
    if (!MongolHeld(p.state)) {
        Sayf("%s: won: %s: %s, but it is not the Mongols' now (%s): nothing to free", kTag, name.c_str(), why.c_str(),
             tt::StateName(p.state));
    } else if (p.kind == Kind::Camp && TownOf(id) < 0) {
        g_win = Win{id, why, GetTickCount64() + 15000};
        Sayf("%s: won: %s: %s: the game is asked to complete its liberation first; the book frees it only if it "
             "takes", kTag, name.c_str(), why.c_str());
    } else {
        const bool ok = tt::Global().Move(id, State::Freed, why, GetTickCount64());
        Sayf("%s: won: %s: %s: %s", kTag, name.c_str(), why.c_str(),
             ok ? "freed in the book (its level to 0 and the restore follow)"
                : "NOT freed (the book refused the move: freed already, or under raid)");
    }
}

// One member of the wave into one of the place's rosters: the leader's kinds first, then the Oni
// kinds in turn (as MakeOne). The game's thread.
Made MakeWaveOne(const Host& h, bool* leaderOut, const char** why) {
    *leaderOut = false;
    *why = "";
    const uintptr_t entry = spawnsys::EntryOf(h.roster, h.member);
    if (!entry) {
        *why = "its roster's entry is gone";
        return Made::No;
    }
    spawnsys::Request r;
    r.caller = spawnsys::Caller::Fortress;
    r.roster = h.roster;
    r.entry = entry;
    r.group = g_wave.group;
    r.faction = spawnsys::Faction::Oni;
    const bool leaderTry = g_wave.leader && !g_wave.leaderMade && g_wave.leaderKind < kLeaderKindCount;
    if (leaderTry) {
        r.kind = legends::NameHash(kLeaderKinds[g_wave.leaderKind]);
    } else {
        r.kind = 0;
        for (int k = 0; k < onigroups::kDefaultKindCount; ++k) {
            const int which = (g_nextOni + k) % onigroups::kDefaultKindCount;
            if (g_oniRefused & (1u << which)) continue;
            r.kind = g_oniKinds[which];
            g_nextOni = which + 1;
            break;
        }
        if (!r.kind) {
            *why = "every Oni kind was refused by the spawn manager this load";
            return Made::No;
        }
    }
    spawnsys::Refusal no = spawnsys::Refusal::None;
    if (spawnsys::Spawn(r, why, &no)) {
        *leaderOut = leaderTry;
        return Made::Yes;
    }
    if (no == spawnsys::Refusal::MayNot || no == spawnsys::Refusal::ForeignKind) {
        if (leaderTry) {
            Sayf("%s: the Oni wave: the leader kind %s refused by the spawn manager (%s): the next one tried", kTag,
                 kLeaderKinds[g_wave.leaderKind], *why);
            ++g_wave.leaderKind;
            if (g_wave.leaderKind >= kLeaderKindCount) {
                Sayf("%s: the Oni wave: no leader kind taken: an Oni stands in for the leader", kTag);
            }
        } else {
            for (int k = 0; k < onigroups::kDefaultKindCount; ++k) {
                if (g_oniKinds[k] == r.kind) g_oniRefused |= 1u << k;
            }
        }
        return Made::Wait;
    }
    return spawnsys::Limit(no) ? Made::Wait : Made::No;
}

// Four times a second at most (the image's 1 s look here): the wave's members, then its state.
void StepWave(const float jin[3], uint64_t now) {
    if (!g_wave.active) return;
    Place p;
    if (!tt::Global().Get(g_wave.id, &p)) {
        Sayf("%s: the Oni wave: %s left the book: dropped", kTag, g_wave.name.c_str());
        g_wave = Wave{};
        return;
    }
    const lib::Settings ls = tt::Current();
    const float at[3] = {p.x, p.y, p.z};
    const float d = FlatM(jin, at);
    if (g_wave.made < g_wave.want && now - g_wave.startAt < challenge::kWaveFillMs && spawnsys::Ready()) {
        Host hosts[8];
        const int n = HostsOf(p, ls.campM, hosts, 8);
        if (!n) {
            if (!g_wave.saidWait) {
                g_wave.saidWait = true;
                Sayf("%s: the Oni wave: %s: waits: no Mongol roster of the game's within %.0f m of it", kTag,
                     g_wave.name.c_str(), kDonorM);
            }
        } else {
            int asked = 0;
            while (g_wave.made < g_wave.want && asked < kMakePerLook) {
                const Host& h = hosts[(g_wave.made + asked) % n];
                bool leader = false;
                const char* why = "";
                const Made m = MakeWaveOne(h, &leader, &why);
                ++asked;
                if (m == Made::Wait) {
                    if (g_wave.leader && !g_wave.leaderMade && g_wave.leaderKind >= kLeaderKindCount) {
                        g_wave.leaderMade = true;  // the stand-in is the next Oni
                    }
                    break;
                }
                if (m == Made::No) {
                    Sayf("%s: the Oni wave: %s: a member not made (%s)", kTag, g_wave.name.c_str(), why);
                    --g_wave.want;
                    continue;
                }
                ++g_wave.made;
                if (leader) {
                    g_wave.leaderMade = true;
                    Sayf("%s: the Oni wave: %s: its LEADER made (%s)", kTag, g_wave.name.c_str(),
                         kLeaderKinds[g_wave.leaderKind]);
                } else {
                    ++g_wave.oniMade;
                }
            }
            if (g_wave.made >= g_wave.want) {
                const fortress::AlarmResult r = fortress::RaiseAlarmNear(at, ls.campM * 100.0f, 3);
                Sayf("%s: the Oni wave: %s: %d of it made (%d Oni%s) in %d roster(s); the alarm critical (%d "
                     "encounter(s) raised, %d already)%s",
                     kTag, g_wave.name.c_str(), g_wave.made, g_wave.oniMade,
                     g_wave.leader ? (g_wave.made > g_wave.oniMade ? " and its leader" : ", the leader's place an Oni's")
                                   : "",
                     n, r.raised, r.already, r.ready ? "" : r.why);
            }
        }
    }
    const spawnsys::Filter f = spawnsys::ByGroup(spawnsys::Caller::Fortress, g_wave.group);
    g_wave.living = spawnsys::Count(f);
    if (spawnsys::AliveCount(f) > 0 && !g_wave.seen) {
        g_wave.seen = true;
        Sayf("%s: the Oni wave: %s: it stands (%d alive): beat it to free the place", kTag, g_wave.name.c_str(),
             spawnsys::AliveCount(f));
    }
    const challenge::WaveState st = challenge::WaveStep(g_wave.want, g_wave.made, g_wave.living, g_wave.seen,
                                                        g_wave.died, d, now - g_wave.startAt);
    if (st == challenge::WaveState::Filling || st == challenge::WaveState::Fighting) return;
    Sayf("%s: the Oni wave: %s: %s after %.0f s (%d made, %d left; the onryō %.0f m away%s)", kTag, g_wave.name.c_str(),
         challenge::WaveStateName(st), (now - g_wave.startAt) / 1000.0, g_wave.made, g_wave.living, d,
         g_wave.died ? ", died" : "");
    if (st == challenge::WaveState::Beaten) {
        {
            std::lock_guard lock(g_waveNameLock);
            g_waveBeatenName = g_wave.name;
        }
        g_waveBeaten.fetch_add(1, std::memory_order_relaxed);
        AskWon(g_wave.id, "the challenge's Oni wave beaten");
    }
    g_wave = Wave{};
}

void Status(const std::vector<Place>& book, uint64_t now) {
    if (now < g_nextStatus) return;
    g_nextStatus = now + kStatusMs;
    const Tally t = Count(book);
    if (!t.alerted && !t.fortified && !t.strongholds && !t.cleared && !t.people && !t.shops && !g_job.active) return;
    Sayf("%s: %d alerted, %d fortified, %d stronghold(s); %d cleared out, %d with people, %d with shops%s", kTag,
         t.alerted, t.fortified, t.strongholds, t.cleared, t.people, t.shops, g_job.active ? "; a restore under way" : "");
}

void NoteImage(bool gameplay, bool menu) {
    if (!g_on.load(std::memory_order_relaxed)) {
        if (!g_raised.empty()) PutPoolsBack("fortress_react.txt off");
        StopSights("fortress_react.txt off");
        std::lock_guard lock(g_mutex);
        g_moved.clear();
        return;
    }
    static bool listening = false;
    if (!listening) {
        listening = true;
        spirit::OnDeath(&OnJinDeath);
        for (int i = 0; i < onigroups::kDefaultKindCount; ++i) g_oniKinds[i] = legends::NameHash(onigroups::kDefaultKinds[i]);
    }
    const uint32_t gen = g_generation.load(std::memory_order_acquire);
    if (gen != g_seenGeneration) {
        g_seenGeneration = gen;
        std::lock_guard lock(g_mutex);
        g_now = g_settings;
        g_testsDone = false;
        g_probeSaid.clear();
    }
    const uintptr_t jin = occupation::JinNow();
    if (jin != g_jin) {
        g_jin = jin;
        if (jin) ++g_load;
        StopSights("a load");
        g_visits.clear();
        g_grows.clear();
        g_restoreSaid.clear();
        g_refused.clear();
        g_job = Job{};
        g_raised.clear();  // a new world's pools
        g_oniRefused = 0;
        g_keepDue = jin != 0;
        if (g_wave.active) Sayf("%s: the Oni wave at %s: dropped (a load)", kTag, g_wave.name.c_str());
        g_wave = Wave{};
    }
    TakeMoves();
    {
        const uint64_t tick = GetTickCount64();
        if (gameplay && !menu && jin && g_playTick) g_playMs += std::min<uint64_t>(tick - g_playTick, 250);
        g_playTick = tick;
    }
    if (!gameplay || menu || !jin) {
        StopSights(menu ? "a menu" : "not in play");
        return;
    }
    const uint64_t now = GetTickCount64();
    if (now < g_nextTick) return;
    g_nextTick = now + kTickMs;
    if (!tt::On()) return;
    float at[3] = {};
    if (!tt::JinPlace(at)) return;
    // The book of this load is in (the loop placed the onryō): a death's fortifies put back.
    if (g_deathAt && now - g_deathAt > 120000) {
        g_keepOverLoad.clear();  // no reload came after the death
        g_deathAt = 0;
    }
    if (g_keepDue && g_keepOverLoad.empty()) g_keepDue = false;
    if (g_keepDue) {
        g_keepDue = false;
        int kept = 0;
        for (const auto& [id, k] : g_keepOverLoad) {
            Place p;
            if (tt::Global().Get(id, &p) && (p.fort < k.fort || p.fails < k.fails) &&
                tt::Global().AtLeast(id, k.fort, k.fails)) {
                ++kept;
            }
        }
        Sayf("%s: after the death's reload: %d of %zu fortified place(s) put back to their level", kTag, kept,
             g_keepOverLoad.size());
        g_keepOverLoad.clear();
        g_deathAt = 0;
    }
    RunTests(at);
    TryWin(now);
    TakeMoves();
    const std::vector<Place> book = tt::Global().Snapshot();
    LookLadder(book, at, now);
    StepWave(at, now);
    LookRestore(book, at, now);
    Status(book, now);
}

// --- The control thread -------------------------------------------------------------------------------

// The backup runs on its own thread (src/game/SaveBackup.h: every share flag, 5 attempts over
// about 10 s); after all of them failed it is tried again every 60 s (2026-12-15: one locked file
// had stopped every write for the session).
savebackup::Job g_backupJob;

void Backup() {
    const int b = g_backup.load(std::memory_order_relaxed);
    if (b != 1 && b != -1) return;
    const int r = g_backupJob.Step(true, modsave::SavesBase(), modsave::PlayerFolder(), GetTickCount64(), kTag,
                                   [](const std::string& line) { Log("%s", line.c_str()); });
    if (r == 0) {
        if (b == -1) g_backup.store(1, std::memory_order_relaxed);  // tried again
        return;
    }
    if (b == (r > 0 ? 2 : -1)) return;
    const std::wstring folder = g_backupJob.Folder();
    Log("%s: before its first task-graph write: the save folder %ls %s %ls", kTag, modsave::PlayerFolder().c_str(),
        r > 0 ? "backed up to" : "could NOT be backed up (tried again in 60 s) to",
        folder.empty() ? L"(no folder: the player's folder is not under the saves)" : folder.c_str());
    g_backup.store(r > 0 ? 2 : -1, std::memory_order_relaxed);
}

void ReadSwitch(const std::wstring& dir) {
    ListenBook();
    bool present = false;
    const std::string text = switches::SwitchText(dir, kSwitch, &present);
    static std::string lastText = "?";
    static bool lastPresent = false;
    if (text != lastText || present != lastPresent) {
        int bad = 0;
        const Settings s = Parse(text, present, &bad);
        if (present || lastPresent) {
            Log("%s: fortress_react.txt %s; %d word(s) not understood", kTag, Describe(s).c_str(), bad);
            if (s.Real() && s.restore) {
                Log("%s: the restore CHANGES THE GAME'S TASK GRAPH, which the game saves: the save folder is backed "
                    "up before its first write; every change goes to fortress_changes.txt (fortress.txt `restore` "
                    "puts them back)",
                    kTag);
            }
        }
        lastText = text;
        lastPresent = present;
        {
            std::lock_guard lock(g_mutex);
            g_settings = s;
        }
        g_on.store(s.on, std::memory_order_release);
        g_dev.store(s.on && s.dev, std::memory_order_release);
        g_fortifyOn.store(s.on && s.fortify && !s.probe, std::memory_order_release);
        spawnzones::SetBattlefieldDead(s.DeadBodies());
        g_generation.fetch_add(1, std::memory_order_acq_rel);
    }
    Backup();
    std::vector<std::string> lines, record;
    {
        std::lock_guard lock(g_mutex);
        lines.swap(g_lines);
        record.swap(g_record);
    }
    for (const std::string& l : lines) Log("%s", l.c_str());
    if (!record.empty()) {
        const std::wstring path = dir + L"fortress_changes.txt";
        const bool fresh = GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES;
        std::ofstream file(path, std::ios::binary | std::ios::app);
        if (file && fresh) file << fortress::kChangesHeader;
        for (const std::string& r : record) {
            if (file) file << r << "\n";
        }
        if (!file) Log("%s: fortress_changes.txt could NOT be written: %zu change(s) only in this log", kTag, record.size());
        for (const std::string& r : record) Log("%s: recorded: %s", kTag, r.c_str());
    }
}

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "fortress_react"; }
    std::wstring_view Switch() const override { return kSwitch; }
    void ReadSwitch(const feature::SwitchView& v) override {
        fortressreact::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        fortressreact::NoteImage(c.gameplay, c.menu);
    }
    feature::FeatureHealth Health() const override {
        feature::FeatureHealth h;
        h.active = g_on.load(std::memory_order_relaxed);
        return h;
    }
};
TableRowFeature g_tableRow;

}  // namespace

void NoteCounterLost(uint64_t key) {
    if (!g_on.load(std::memory_order_relaxed) || !key) return;
    std::lock_guard lock(g_mutex);
    if (g_moved.size() < 256) g_moved.push_back(Moved{key, State::Freed, State::Freed, "", true});
}

int TownGarrison(uint64_t territoryId, int baseSize, int baseOni, int* oni) {
    if (oni) *oni = baseOni;
    if (!territoryId || !g_fortifyOn.load(std::memory_order_relaxed)) return baseSize;
    Place p;
    if (!tt::Global().Get(territoryId, &p) || p.fort <= 0) return baseSize;
    if (oni) *oni = TownOni(p.fort, baseOni);
    return TownSize(p.fort, baseSize);
}

bool DevOn() { return g_dev.load(std::memory_order_relaxed); }

bool LevelsReal() { return g_fortifyOn.load(std::memory_order_relaxed); }

void AskTest(bool won) {
    if (!DevOn()) return;
    Test t;
    t.nearest = true;
    t.level = won ? -1 : kNextLevel;
    t.word = won ? "test_won nearest" : "test_level nearest +1";
    std::lock_guard lock(g_mutex);
    if (g_asked.size() < 16) g_asked.push_back(t);
}

OniCall CallOniWave(int perLevel, bool leader) {
    OniCall c;
    if (!g_on.load(std::memory_order_relaxed)) {
        c.why = "fortress_react.txt is off";
        return c;
    }
    if (!g_now.Real()) {
        c.why = "fortress_react.txt probes only";
        return c;
    }
    if (!tt::On()) {
        c.why = "the territory book is off (liberation.txt)";
        return c;
    }
    float jin[3] = {};
    if (!tt::JinPlace(jin)) {
        c.why = "the onryō's place is not known";
        return c;
    }
    const lib::Settings ls = tt::Current();
    const Place* best = nullptr;
    float bestM = 1.0e9f;
    const std::vector<Place> book = tt::Global().Snapshot();
    for (const Place& p : book) {
        const float at[3] = {p.x, p.y, p.z};
        const float d = FlatM(jin, at);
        if (d <= ls.clearM && d < bestM) {
            bestM = d;
            best = &p;
        }
    }
    if (!best) {
        c.why = "no place of the book within its clear range";
        return c;
    }
    c.place = NameOf(best->id);
    c.level = best->fort;
    if (!MongolHeld(best->state)) {
        c.why = "the nearest place is not the Mongols'";
        return c;
    }
    if (best->fort < 1) {
        c.why = "the nearest place is not fortified (level 0)";
        return c;
    }
    if (g_wave.active) {
        c.why = g_wave.id == best->id ? "its Oni wave is already called" : "another place's Oni wave is under way";
        return c;
    }
    static uint32_t waves = 0;
    g_wave = Wave{};
    g_wave.active = true;
    g_wave.id = best->id;
    g_wave.name = c.place;
    g_wave.level = best->fort;
    g_wave.leader = leader;
    g_wave.want = challenge::OniWaveSize(best->fort, perLevel, leader) + (leader ? 1 : 0);
    g_wave.group = 0x7E000000u + 2u * (++waves & 0xFFFFFu);
    g_wave.startAt = GetTickCount64();
    c.called = true;
    c.oni = g_wave.want - (leader ? 1 : 0);
    c.leader = leader;
    Sayf("%s: the Oni wave CALLED at %s (level %d, %.0f m away): %d Oni%s, made in its own rosters as the "
         "spawn system allows (not oni.txt's pacing); beat them all to free it",
         kTag, c.place.c_str(), c.level, bestM, c.oni, leader ? " and their leader" : "");
    return c;
}

bool TakeOniWaveBeaten(std::string* place) {
    int n = g_waveBeaten.load(std::memory_order_relaxed);
    while (n > 0 && !g_waveBeaten.compare_exchange_weak(n, n - 1, std::memory_order_relaxed)) {
    }
    if (n <= 0) return false;
    if (place) {
        std::lock_guard lock(g_waveNameLock);
        *place = g_waveBeatenName;
    }
    return true;
}

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::fortressreact
