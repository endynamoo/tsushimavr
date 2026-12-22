#include "game/FortressGame.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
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
#include "game/AlarmHold.h"
#include "game/Camps.h"
#include "game/Fortress.h"
#include "game/FortressReactGame.h"
#include "game/IntroHorde.h"
#include "game/MoreEnemies.h"
#include "game/Occupation.h"
#include "game/OccupationGame.h"
#include "game/RealHit.h"
#include "game/TaskGraphGateGame.h"
#include "game/TerritoryGame.h"

namespace tsv::fortress {
namespace {

// --- The game's (FORTRESS-SYSTEMS-2026-12-08.md; static, build v1053.9.1110.1020) ------------
//
// The registry of live objects by class (as OccupationGame.cpp walks it; its byte checks gate
// ReadLocations, so nothing here runs when they fail): the slot of class `id` is
// game + 0x194C8 + id*0x10, its qword the first object, each object's next at +0x70.
constexpr uintptr_t kGame = 0x1ED1FD0;
constexpr uintptr_t kRegistry = 0x194C8;
constexpr uintptr_t kNext = 0x70;
constexpr uint32_t kEncounter = 0xB2, kDefendEncounter = 0xB3;  // CEncounter, CDefendEncounter
constexpr int kMostObjects = 4096;

// An encounter: its alarm (IS_ALARMED +0xBF76B0 reads it, the setter +0xA59240 writes it) and
// its rosters (ENSURE_ALARMED +0xA41EE0 walks them).
constexpr uintptr_t kEncAlarm = 0x2D8, kEncRosters = 0x2A0, kEncRosterCount = 0x2A8;
constexpr int kMostRosters = 64;
// The +0x2A0 list holds roster members, more than 64 in a big encounter: an encounter reads as odd
// only past this.
constexpr int kMostEntries = 256;
constexpr uint32_t kRosterClass = 0x1AD;  // CRoster in the class registry
// A roster (CRoster, IntroHorde.h): its vtable, its members (+0x220, count +0x228 = the
// TOTAL_COUNT the game reads) and the undefeated count (+0x238).
constexpr uintptr_t kRosterVtable = 0x126E580;
constexpr uintptr_t kMembers = 0x220, kMemberCount = 0x228, kUndefeated = 0x238;
constexpr int kMostMembers = 64;
// A member's person (+0x70 once spawned); its side by the game's side test (horde::SideOf; the
// team byte +0xB8 byte +4 against +0x3496774 is logged only: before fix/sides-everywhere a roster
// was hostile when a member's byte DIFFERED from it, which is Jin's side, so the Mongols'
// garrisons were never hostile), its place (+0x180, cm) and life state (+0x3DFC: 0 alive).
constexpr uintptr_t kMemberPerson = 0x70;
constexpr uintptr_t kHeroTeam = 0x3496774;
constexpr uintptr_t kTeam = 0xB8, kTeamId = 0x4, kPersonPlace = 0x180, kLife = 0x3DFC;
constexpr uintptr_t kSetAlarmFn = 0xA59240;  // (encounter, level): what ENSURE_ALARMED calls
// A person's awareness (person+0x39B0): four records from +0x50, 0xB0 apart, each with its target
// (+0x70) and how sure he is of him (+0x80: 3 he knows). The encounter's update keeps its alarm at
// Alarmed by the same records (AlarmHold.h) [static].
constexpr uintptr_t kAwareness = 0x39B0, kAwareRecords = 0x50, kAwareStride = 0xB0;
constexpr uintptr_t kAwareTarget = 0x70, kAwareState = 0x80;
constexpr int kAwareCount = 4, kAwareKnows = 3;

struct Spot {
    uintptr_t at;
    const uint8_t* code;
    size_t size;
    const char* what;
    bool write;  // needed only to raise the alarm
};

// +0xBF76B0, IS_ALARMED: cmp dword [rcx+0x2D8], 2; setge al; ret.
constexpr uint8_t kIsAlarmedCode[] = {0x83, 0xB9, 0xD8, 0x02, 0x00, 0x00, 0x02, 0x0F, 0x9D, 0xC0, 0xC3};
// +0xA41EEF, ENSURE_ALARMED: mov rbx,[rcx+0x2A0]; mov rsi,rcx; movsxd rax,[rcx+0x2A8];
// lea rdi,[rbx+rax*8]; cmp rbx,rdi.
constexpr uint8_t kRosterListCode[] = {0x48, 0x8B, 0x99, 0xA0, 0x02, 0x00, 0x00, 0x48,
                                       0x8B, 0xF1, 0x48, 0x63, 0x81, 0xA8, 0x02, 0x00,
                                       0x00, 0x48, 0x8D, 0x3C, 0xC3, 0x48, 0x3B, 0xDF};
// +0xA41F3D: cmp dword [rsi+0x2D8], 2; jge; mov edx, 2; mov rcx, rsi; call +0xA59240.
constexpr uint8_t kEnsureCallCode[] = {0x83, 0xBE, 0xD8, 0x02, 0x00, 0x00, 0x02, 0x7D, 0x0D, 0xBA, 0x02,
                                       0x00, 0x00, 0x00, 0x48, 0x8B, 0xCE, 0xE8, 0xED, 0x72, 0x01, 0x00};
// +0xA59240, the alarm's setter: push rsi; sub rsp,0x20; mov eax,[rcx+0x2D8]; mov rsi,rcx;
// cmp eax,edx; je ...; ...; mov [rcx+0x2D8],edx.
constexpr uint8_t kSetAlarmCode[] = {0x40, 0x56, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0x81, 0xD8, 0x02,
                                     0x00, 0x00, 0x48, 0x8B, 0xF1, 0x3B, 0xC2, 0x0F, 0x84, 0xE7,
                                     0x00, 0x00, 0x00, 0x48, 0x89, 0x5C, 0x24, 0x30, 0x48, 0x89,
                                     0x7C, 0x24, 0x38, 0x89, 0x91, 0xD8, 0x02, 0x00, 0x00};

const Spot kSpots[] = {
    {0xBF76B0, kIsAlarmedCode, sizeof(kIsAlarmedCode), "IS_ALARMED (+0x2D8)", false},
    {0xA41EEF, kRosterListCode, sizeof(kRosterListCode), "an encounter's rosters (+0x2A0)", false},
    {0xA41F3D, kEnsureCallCode, sizeof(kEnsureCallCode), "ENSURE_ALARMED's call of the setter", true},
    {kSetAlarmFn, kSetAlarmCode, sizeof(kSetAlarmCode), "the alarm's setter", true},
};

// The awareness records' own reader, by itself: the alarm works without it.
// +0x6918E0: add rcx,0x39B0; jmp +0x9506E0.
constexpr uint8_t kAwarePersonCode[] = {0x48, 0x81, 0xC1, 0xB0, 0x39, 0x00, 0x00, 0xE9, 0xF4, 0xED, 0x2B, 0x00};
// +0x9506E0: the highest state (+0x80) of the four records from +0x50 with a target (+0x70); >= 3.
constexpr uint8_t kAwareKnowsCode[] = {
    0x48, 0x83, 0xC1, 0x50, 0xBA, 0xFF, 0xFF, 0xFF, 0xFF, 0x48, 0x8D, 0x81, 0xC0, 0x02, 0x00, 0x00,
    0x48, 0x3B, 0xC8, 0x73, 0x23, 0x48, 0x8D, 0x81, 0x80, 0x00, 0x00, 0x00, 0x44, 0x8D, 0x42, 0x05,
    0x48, 0x83, 0x78, 0xF0, 0x00, 0x74, 0x05, 0x39, 0x10, 0x0F, 0x4F, 0x10, 0x48, 0x05, 0xB0, 0x00,
    0x00, 0x00, 0x49, 0x83, 0xE8, 0x01, 0x75, 0xE8, 0x83, 0xFA, 0x03, 0x0F, 0x9D, 0xC0, 0xC3};
constexpr uintptr_t kAwarePersonFn = 0x6918E0, kAwareKnowsFn = 0x9506E0;

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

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
T Get(uintptr_t from, T fallback) {
    T v{};
    return Copy(from, &v, sizeof(T)) ? v : fallback;
}

uintptr_t g_imageFrom = 0, g_imageTo = 0;

bool HeapLike(uintptr_t v) {
    return v >= 0x10000 && v < 0x00007FFFFFFFFFFFull && !(v >= g_imageFrom && v < g_imageTo) &&
           (v & 7) == 0;
}

bool CallSetAlarm(uintptr_t encounter, int level) {
    using Fn = void(__fastcall*)(uintptr_t, int);
    const Fn fn = reinterpret_cast<Fn>(Base() + kSetAlarmFn);
    __try {
        fn(encounter, level);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// -1 not checked, 0 failed, 1 ready.
std::atomic<int> g_readOk{-1}, g_writeOk{-1}, g_awareOk{-1};

void CheckCode() {
    if (g_readOk.load(std::memory_order_relaxed) >= 0) return;
    const uintptr_t base = Base();
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    g_imageFrom = base;
    g_imageTo = base + nt->OptionalHeader.SizeOfImage;
    bool read = true, write = true;
    for (const Spot& s : kSpots) {
        uint8_t code[64] = {};
        const bool same = s.size <= sizeof(code) && Copy(base + s.at, code, s.size) &&
                          std::memcmp(code, s.code, s.size) == 0;
        if (!same) {
            Log("fortress: the code at +0x%X is not %s (another game build?)",
                static_cast<unsigned>(s.at), s.what);
            (s.write ? write : read) = false;
        }
    }
    uint8_t person[sizeof(kAwarePersonCode)] = {}, knows[sizeof(kAwareKnowsCode)] = {};
    const bool aware = Copy(base + kAwarePersonFn, person, sizeof(person)) &&
                       std::memcmp(person, kAwarePersonCode, sizeof(person)) == 0 &&
                       Copy(base + kAwareKnowsFn, knows, sizeof(knows)) &&
                       std::memcmp(knows, kAwareKnowsCode, sizeof(knows)) == 0;
    g_awareOk.store(aware ? 1 : 0, std::memory_order_relaxed);
    Log("fortress: who knows of the samurai %s", aware ? "can be read (a stronghold is alarmed on sight)"
                                                       : "can NOT be read (its code was not found): no stronghold is alarmed on sight");
    g_readOk.store(read ? 1 : 0, std::memory_order_relaxed);
    g_writeOk.store(read && write ? 1 : 0, std::memory_order_relaxed);
    Log("fortress: the encounters' code %s; the alarm %s",
        read ? "found (alarm, rosters)" : "NOT found: fortresses are read without their garrisons",
        read && write ? "can be raised" : "can NOT be raised (its code was not found)");
}

// --- Shared between the threads -------------------------------------------------------------

std::atomic<bool> g_on{false};
std::atomic<uint32_t> g_generation{0};  // fortress.txt changed (so a new word applies at once)
std::mutex g_mutex;
Settings g_settings;               // under g_mutex
std::vector<std::string> g_lines;  // from the game thread (under g_mutex)
std::vector<std::string> g_record;  // lines for fortress_changes.txt (under g_mutex)
std::string g_changesText;          // fortress_changes.txt as last read, for restore (under g_mutex)
bool g_changesPresent = false;      // (under g_mutex)

void Record(const std::string& line) {
    std::lock_guard lock(g_mutex);
    if (g_record.size() < 4000) g_record.push_back(line);
}

void Say(const std::string& line) {
    std::lock_guard lock(g_mutex);
    if (g_lines.size() < 4000) g_lines.push_back(line);
}

// --- The game thread's -------------------------------------------------------------------------

struct RosterSeen {
    uintptr_t roster = 0;
    uintptr_t encounter = 0;
    int alarm = -1;
    bool hostile = false;  // a member's person is an enemy (horde::SideOf)
    horde::SideCount sides;
    bool placed = false;
    float at[3] = {};
    int total = 0, undefeated = 0;
};

struct Reading {
    std::vector<fortress::View> forts;
    std::vector<RosterSeen> rosters;  // every live roster of every encounter, this reading
    std::map<uint64_t, std::vector<size_t>> garrison;  // fort key -> its hostile rosters
    int encounters = 0, encountersOdd = 0, encountersNotStarted = 0;
    horde::SideCount sides;  // of every member read, this reading
    bool encountersRead = false;
    float jin[3] = {};
};

occupation::LoadWatch g_watch;
Tracker g_tracker;
uint64_t g_nextRead = 0;
bool g_keyWas = false;
bool g_listDue = false;
bool g_campsDue = false;            // the camp catalogue probe (`camps`), after a load or Ctrl+F11
const char* g_campsWhy = "";
const char* g_listWhy = "";
bool g_saidLayout = false, g_saidEncounters = false;
// The garrison seen while a fortress was occupied: its rosters (and their encounters), kept
// for the counter-attack. Checked against each reading before use.
std::map<uint64_t, std::vector<std::pair<uintptr_t, uintptr_t>>> g_garrison;
struct Check {
    uint64_t at = 0;
    uint64_t key = 0;
    std::vector<uintptr_t> rosters;
    int made = 0;
};
std::vector<Check> g_checks;

// Raids (raids.txt, RaidsGame.cpp): the game's thread only, like the tracker.
std::atomic<bool> g_raidsOn{false};
std::map<uint64_t, uint64_t> g_raidIds;               // fortress key -> the raid's place id
std::map<uint64_t, std::set<uintptr_t>> g_raidRosters;  // fortress key -> the rosters its waves filled
std::vector<RaidNews> g_raidNews;
std::vector<View> g_lastForts;                        // the last reading's fortresses
struct RaidRetake {
    uint64_t id = 0;
    float pos[3] = {};
    bool real = false;
};
std::vector<RaidRetake> g_raidRetakes;

// The places' held alarms (HeldAlarm; AlarmHold.h): the game's thread only. The play clock stands
// still in a menu or a cutscene; a load drops them all.
std::map<uint64_t, alarmhold::PlaceAlarm> g_placeAlarms;
std::map<uint64_t, int> g_placeAware;  // with its last read: fighters who know of the samurai
uintptr_t g_placeJin = 0;
uint64_t g_playMs = 0, g_playTick = 0;

void RaidNote(uint64_t key, Step step, int made) {
    const auto it = g_raidIds.find(key);
    if (it == g_raidIds.end()) return;
    RaidNews n;
    n.id = it->second;
    n.step = step == Step::Wave ? 1 : (step == Step::Held ? 2 : 3);
    n.made = made;
    if (g_raidNews.size() < 64) g_raidNews.push_back(n);
    if (step != Step::Wave) {
        g_raidRosters.erase(key);
        g_raidIds.erase(it);
    }
}

std::vector<uintptr_t> Objects(uint32_t classId) {
    std::vector<uintptr_t> out;
    uintptr_t p = Get<uintptr_t>(Base() + kGame + kRegistry + static_cast<uintptr_t>(classId) * 0x10, 0);
    while (p && HeapLike(p) && static_cast<int>(out.size()) < kMostObjects) {
        out.push_back(p);
        p = Get<uintptr_t>(p + kNext, 0);
    }
    return out;
}

void ReadRoster(uintptr_t roster, uint8_t heroTeam, RosterSeen* r) {
    r->roster = roster;
    r->total = Get<int32_t>(roster + kMemberCount, 0);
    r->undefeated = Get<int32_t>(roster + kUndefeated, 0);
    const uintptr_t list = Get<uintptr_t>(roster + kMembers, 0);
    const int n = std::min<int>(r->total, kMostMembers);
    for (int i = 0; HeapLike(list) && i < n; ++i) {
        const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
        const uintptr_t who = HeapLike(member) ? Get<uintptr_t>(member + kMemberPerson, 0) : 0;
        if (!HeapLike(who)) continue;
        const uintptr_t team = Get<uintptr_t>(who + kTeam, 0);
        const uint8_t id = HeapLike(team) ? Get<uint8_t>(team + kTeamId, 0xFF) : 0xFF;
        r->sides.Add(horde::SideOf(realhit::SideOfPerson(who), realhit::HostileSide()),
                     horde::ByteSaidAlly(id, heroTeam));
        float at[3] = {};
        if (Copy(who + kPersonPlace, at, sizeof(at)) && at[0] > -1.0e8f && at[0] < 1.0e8f &&
            at[1] > -1.0e8f && at[1] < 1.0e8f && (!r->placed || Get<int32_t>(who + kLife, -1) == 0)) {
            std::memcpy(r->at, at, sizeof(at));
            r->placed = true;
        }
    }
    r->hostile = r->sides.Hostile();
}

// An encounter's alarm and its +0x2A0 list. The list holds roster MEMBERS: ENSURE_ALARMED
// (+0xA41EE0) hands each entry to +0x9456A0, which reads entry+0x40, the archetype hash the member
// constructor +0x945020 writes, and is otherwise called with a person's roster member
// (CAMPS-AND-FORTRESSES.md 4). Before 12-18 the entries were read as rosters, every one failed the
// roster check, and no encounter was ever found ("0 encounter(s) raised" on every stronghold, the
// war horn's 0 camps). An entry that is a roster is still taken as one. False: the encounter does
// not read as one, or has not started (`how`, Fortress.h JudgeEncounter).
struct EncRead {
    EncounterRead how = EncounterRead::Odd;
    int32_t alarm = -1;
    std::vector<uintptr_t> rosters;  // entries that are rosters (none seen so far)
    std::vector<uintptr_t> members;  // the rest: roster members
};

bool ReadEncounterList(uintptr_t enc, EncRead* out) {
    const int32_t alarm = Get<int32_t>(enc + kEncAlarm, -100);
    const uintptr_t list = Get<uintptr_t>(enc + kEncRosters, 0);
    const int32_t count = Get<int32_t>(enc + kEncRosterCount, -1);
    out->how = JudgeEncounter(alarm, count, HeapLike(list), kMostEntries);
    if (out->how != EncounterRead::Ok) return false;
    out->alarm = alarm;
    for (int i = 0; i < count; ++i) {
        const uintptr_t e = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
        if (!HeapLike(e)) continue;
        if (Get<uintptr_t>(e, 0) == Base() + kRosterVtable) {
            out->rosters.push_back(e);
        } else {
            out->members.push_back(e);
        }
    }
    return true;
}

// A list member's person (checked to be a person: enemies::ClonePerson), standing alive and hostile
// by the game's side test, within `cm` (flat) of `at`. 0: not.
uintptr_t HostileMemberNear(uintptr_t member, const float at[3], float cm) {
    const uintptr_t who = enemies::ClonePerson(member);
    if (!who || Get<int32_t>(who + kLife, -1) != 0) return 0;
    if (horde::SideOf(realhit::SideOfPerson(who), realhit::HostileSide()) != horde::Side::Enemy) return 0;
    float p[3] = {};
    if (!Copy(who + kPersonPlace, p, sizeof(p)) || !(p[0] > -1.0e8f && p[0] < 1.0e8f && p[1] > -1.0e8f && p[1] < 1.0e8f)) {
        return 0;
    }
    const float dx = p[0] - at[0], dy = p[1] - at[1];
    return dx * dx + dy * dy <= cm * cm ? who : 0;
}

void AddRoster(Reading* rd, uintptr_t roster, uintptr_t enc, int32_t alarm, uint8_t heroTeam) {
    RosterSeen r;
    r.encounter = enc;
    r.alarm = alarm;
    ReadRoster(roster, heroTeam, &r);
    rd->sides.allies += r.sides.allies;
    rd->sides.enemies += r.sides.enemies;
    rd->sides.unknown += r.sides.unknown;
    rd->sides.byteAllies += r.sides.byteAllies;
    rd->rosters.push_back(r);
}

void ReadEncounters(Reading* rd) {
    if (g_readOk.load(std::memory_order_relaxed) != 1) return;
    const uint8_t heroTeam = Get<uint8_t>(Base() + kHeroTeam, 0xFF);
    std::map<uintptr_t, std::pair<uintptr_t, int32_t>> byMember;  // member -> (its encounter, the alarm)
    std::set<uintptr_t> taken;
    for (uint32_t id : {kEncounter, kDefendEncounter}) {
        for (uintptr_t enc : Objects(id)) {
            ++rd->encounters;
            EncRead er;
            if (!ReadEncounterList(enc, &er)) {
                ++(er.how == EncounterRead::NotStarted ? rd->encountersNotStarted : rd->encountersOdd);
                continue;
            }
            for (uintptr_t roster : er.rosters) {
                if (taken.insert(roster).second) AddRoster(rd, roster, enc, er.alarm, heroTeam);
            }
            for (uintptr_t m : er.members) byMember.emplace(m, std::make_pair(enc, er.alarm));
        }
    }
    // Each live roster with a member in an encounter's list belongs to that encounter.
    if (!byMember.empty()) {
        for (uintptr_t roster : Objects(kRosterClass)) {
            if (taken.count(roster) || Get<uintptr_t>(roster, 0) != Base() + kRosterVtable) continue;
            const uintptr_t list = Get<uintptr_t>(roster + kMembers, 0);
            const int n = std::min<int>(Get<int32_t>(roster + kMemberCount, 0), kMostMembers);
            for (int i = 0; HeapLike(list) && i < n; ++i) {
                const auto it = byMember.find(Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0));
                if (it == byMember.end()) continue;
                taken.insert(roster);
                AddRoster(rd, roster, it->second.first, it->second.second, heroTeam);
                break;
            }
        }
    }
    rd->encountersRead = true;
}

// --- The camp catalogue probe (`camps`, read only; Camps.h, docs/CAMPS-AND-FORTRESSES.md) ------
//
// Every live roster and encounter grouped by the mission its owning task word (+0xD8) resolves
// to, linked to the map location that registers that mission. Static, build v1053.9.1110.1020:
//  - +0x846910, the only writer of +0xD8/+0xDA (the prefab instancer hands the parent's word to
//    every child object): mov [rcx+0xD8],dx; mov [rcx+0xDA],r8w; ret.
//  - +0x6CD560, word -> mission (the roster's +0xB4AF70 jumps here): task = [+0x33C9D18][word];
//    slot = task+0xA; node = [+0x33C9D28][slot]; up node+0xC until byte node+8 == 0. The two
//    arrays are taken from this code's own rip displacements.
//  - +0x8B3AB0, an encounter's ALL_ROSTERS: [rcx+0x740], count [rcx+0x748] (checked live: the
//    probe counts the entries that are rosters).
constexpr uintptr_t kOwnerWord = 0xD8;
constexpr uintptr_t kNodeKind = 0x40;  // a mission node's MSNK (Fortress.h)
constexpr uintptr_t kEncAllRosters = 0x740, kEncAllRosterCount = 0x748;
constexpr uint8_t kOwnerSetCode[] = {0x66, 0x89, 0x91, 0xD8, 0x00, 0x00, 0x00, 0x66,
                                     0x44, 0x89, 0x81, 0xDA, 0x00, 0x00, 0x00, 0xC3};
constexpr uint8_t kMissionOfCode[] = {
    0x4C, 0x8B, 0xC9, 0x66, 0x83, 0xFA, 0xFF, 0x74, 0x40, 0x48, 0x8B, 0x05, 0xA8, 0xC7, 0xCF, 0x02,
    0x48, 0x0F, 0xBF, 0xD2, 0x4C, 0x8B, 0x04, 0xD0, 0x4D, 0x85, 0xC0, 0x74, 0x2C, 0x49, 0x0F, 0xBF,
    0x40, 0x0A, 0x66, 0x83, 0xF8, 0xFF, 0x74, 0x21, 0x48, 0x8B, 0x15, 0x99, 0xC7, 0xCF, 0x02, 0x48,
    0x8B, 0x0C, 0xC2, 0x48, 0x85, 0xC9, 0x74, 0x11, 0x80, 0x79, 0x08, 0x00, 0x74, 0x0E, 0x48, 0x0F,
    0xBF, 0x41, 0x0C, 0x66, 0x83, 0xF8, 0xFF, 0x75, 0xE6, 0x33, 0xC0, 0xC3};
constexpr uint8_t kAllRostersCode[] = {0x48, 0x8B, 0x91, 0x40, 0x07, 0x00, 0x00, 0x41, 0xB1, 0x01,
                                       0x8B, 0x89, 0x48, 0x07, 0x00, 0x00, 0x41, 0xB0, 0x1A};
constexpr uintptr_t kOwnerSetFn = 0x846910, kMissionOfFn = 0x6CD560, kAllRostersFn = 0x8B3AB0;

bool CodeIs(uintptr_t at, const uint8_t* code, size_t n) {
    uint8_t got[128] = {};
    return n <= sizeof(got) && Copy(Base() + at, got, n) && std::memcmp(got, code, n) == 0;
}

struct MissionRead {
    uint64_t id = 0;
    int32_t msnk = -1;
    int32_t state = -1;
};

// The mission a task word belongs to, as +0x6CD560 walks it (0 id: not resolved).
MissionRead MissionOf(uint16_t word, uintptr_t tasks, uintptr_t nodes, std::map<uint16_t, MissionRead>* cache) {
    if (word == 0xFFFF || word >= 0x8000) return {};
    const auto it = cache->find(word);
    if (it != cache->end()) return it->second;
    MissionRead m;
    const uintptr_t task = Get<uintptr_t>(tasks + static_cast<uintptr_t>(word) * 8, 0);
    int16_t slot = HeapLike(task) ? Get<int16_t>(task + 0xA, -1) : -1;
    for (int step = 0; slot >= 0 && step < 64; ++step) {
        const uintptr_t node = Get<uintptr_t>(nodes + static_cast<uintptr_t>(slot) * 8, 0);
        if (!HeapLike(node)) break;
        if (Get<uint8_t>(node + 8, 1) == 0) {
            m.id = Get<uint64_t>(node, 0);
            m.msnk = Get<int32_t>(node + kNodeKind, -1);
            m.state = occupation::StateNow(slot);
            break;
        }
        slot = Get<int16_t>(node + 0xC, -1);
    }
    (*cache)[word] = m;
    return m;
}

void CampsProbe(const char* why) {
    if (g_readOk.load(std::memory_order_relaxed) != 1) {
        Say(std::string("camps: ") + why + ": not read (the encounters' code was not found)");
        return;
    }
    const bool ownerOk = CodeIs(kOwnerSetFn, kOwnerSetCode, sizeof(kOwnerSetCode));
    const bool missionOk = CodeIs(kMissionOfFn, kMissionOfCode, sizeof(kMissionOfCode));
    const bool allOk = CodeIs(kAllRostersFn, kAllRostersCode, sizeof(kAllRostersCode));
    if (!ownerOk || !missionOk) {
        Say(std::string("camps: ") + why + ": not read: the owner word's code (" + (ownerOk ? "ok" : "differs") +
            ") or the word-to-mission walk (" + (missionOk ? "ok" : "differs") + ") is not this build's");
        return;
    }
    // The two arrays, from +0x6CD560's own `mov rax,[rip+d]` (+0x6CD569) and `mov rdx,[rip+d]`
    // (+0x6CD588).
    const uintptr_t base = Base();
    const uintptr_t tasksAt = base + 0x6CD570 + static_cast<uintptr_t>(static_cast<intptr_t>(Get<int32_t>(base + 0x6CD56C, 0)));
    const uintptr_t nodesAt = base + 0x6CD58F + static_cast<uintptr_t>(static_cast<intptr_t>(Get<int32_t>(base + 0x6CD58B, 0)));
    const uintptr_t tasks = Get<uintptr_t>(tasksAt, 0), nodes = Get<uintptr_t>(nodesAt, 0);
    if (!HeapLike(tasks) || !HeapLike(nodes)) {
        Say(std::string("camps: ") + why + ": not read: the task graph is not up");
        return;
    }
    const uintptr_t jinObj = occupation::JinNow();
    float jin[3] = {};
    if (!jinObj || !occupation::PlaceOf(jinObj, jin)) {
        Say(std::string("camps: ") + why + ": not read: Jin's place did not read");
        return;
    }
    std::map<uint16_t, MissionRead> cache;
    std::vector<camps::Group> groups;
    const uint8_t heroTeam = Get<uint8_t>(base + kHeroTeam, 0xFF);
    // Rosters, and every member pointer (to tell what an encounter's +0x2A0 list holds).
    std::set<uintptr_t> rosterSet, memberSet;
    int rosterObjects = 0, notRosters = 0, unresolved = 0;
    for (uintptr_t r : Objects(kRosterClass)) {
        ++rosterObjects;
        if (Get<uintptr_t>(r, 0) != base + kRosterVtable) {
            ++notRosters;
            continue;
        }
        rosterSet.insert(r);
        const uintptr_t list = Get<uintptr_t>(r + kMembers, 0);
        const int n = std::min<int>(Get<int32_t>(r + kMemberCount, 0), kMostMembers);
        for (int i = 0; HeapLike(list) && i < n; ++i) {
            const uintptr_t m = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
            if (HeapLike(m)) memberSet.insert(m);
        }
        RosterSeen seen;
        ReadRoster(r, heroTeam, &seen);
        camps::Group g;
        g.word = Get<uint16_t>(r + kOwnerWord, 0xFFFF);
        const MissionRead m = MissionOf(g.word, tasks, nodes, &cache);
        g.mission = m.id;
        g.msnk = m.msnk;
        g.state = m.state;
        g.total = seen.total;
        g.undefeated = seen.undefeated;
        g.enemies = seen.sides.enemies;
        g.allies = seen.sides.allies;
        g.placed = seen.placed;
        std::memcpy(g.at, seen.at, sizeof(g.at));
        if (!g.mission) ++unresolved;
        groups.push_back(g);
    }
    // Encounters, and what their two lists hold.
    int encounters = 0, allEntries = 0, allRosters = 0, oddEntries = 0, oddRosters = 0, oddMembers = 0;
    for (uint32_t id : {kEncounter, kDefendEncounter}) {
        for (uintptr_t e : Objects(id)) {
            ++encounters;
            camps::Group g;
            g.encounter = true;
            g.word = Get<uint16_t>(e + kOwnerWord, 0xFFFF);
            const MissionRead m = MissionOf(g.word, tasks, nodes, &cache);
            g.mission = m.id;
            g.msnk = m.msnk;
            g.state = m.state;
            const int32_t alarm = Get<int32_t>(e + kEncAlarm, -1);
            g.alarm = alarm >= 0 && alarm <= 3 ? alarm : -1;
            g.placed = occupation::PlaceOf(e, g.at);
            if (!g.mission) ++unresolved;
            groups.push_back(g);
            if (allOk) {
                const uintptr_t list = Get<uintptr_t>(e + kEncAllRosters, 0);
                const int n = Get<int32_t>(e + kEncAllRosterCount, 0);
                for (int i = 0; HeapLike(list) && n > 0 && i < std::min(n, kMostRosters); ++i) {
                    ++allEntries;
                    if (rosterSet.count(Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0))) ++allRosters;
                }
            }
            const uintptr_t odd = Get<uintptr_t>(e + kEncRosters, 0);
            const int n = Get<int32_t>(e + kEncRosterCount, 0);
            for (int i = 0; HeapLike(odd) && n > 0 && i < std::min(n, kMostRosters); ++i) {
                const uintptr_t p = Get<uintptr_t>(odd + static_cast<uintptr_t>(i) * 8, 0);
                ++oddEntries;
                if (rosterSet.count(p)) ++oddRosters;
                if (memberSet.count(p)) ++oddMembers;
            }
        }
    }
    // The markers: every location that registers a mission.
    std::vector<occupation::Location> locations;
    int bad = 0;
    std::vector<camps::Marker> markers;
    const bool locOk = occupation::ReadLocations(&locations, &bad);
    for (const occupation::Location& l : locations) {
        camps::Marker mk;
        for (int slot = 0; slot < 2; ++slot) {
            const occupation::Task& t = l.task[slot];
            if (t.set && t.read) mk.ids[slot] = t.id;
        }
        if (!mk.ids[0] && !mk.ids[1]) continue;
        mk.kind = l.kind;
        mk.occupied = l.occupiedRead ? l.occupied : -9;
        mk.placed = l.posRead;
        std::memcpy(mk.at, l.pos, sizeof(mk.at));
        markers.push_back(mk);
    }
    std::vector<camps::Camp> catalogue = camps::Build(groups, markers);
    camps::SortByDistance(&catalogue, jin);
    char b[512];
    std::snprintf(b, sizeof(b),
                  "camps: %s: %d roster objects (%d not rosters), %d encounters, %zu locations read%s; "
                  "%zu camps (%s); %d groups with no mission; Jin at (%.0f, %.0f, %.0f)",
                  why, rosterObjects, notRosters, encounters, locations.size(), locOk ? "" : " (NOT read)",
                  catalogue.size(), camps::CountByClass(catalogue).c_str(), unresolved, jin[0], jin[1], jin[2]);
    Say(b);
    std::snprintf(b, sizeof(b),
                  "camps: lists: ALL_ROSTERS (+0x740) entries that are rosters: %d of %d%s; +0x2A0 entries: "
                  "%d rosters, %d roster members, %d neither, of %d",
                  allRosters, allEntries, allOk ? "" : " (its code differs: not read)", oddRosters, oddMembers,
                  oddEntries - oddRosters - oddMembers, oddEntries);
    Say(b);
    const int shown = std::min<int>(static_cast<int>(catalogue.size()), 40);
    for (int i = 0; i < shown; ++i) {
        const camps::Camp& c = catalogue[static_cast<size_t>(i)];
        Say("camps:   " + camps::Line(c, jin, MissionKindName(c.msnk), KindName(c.markerKind)));
    }
    if (static_cast<int>(catalogue.size()) > shown) {
        Say("camps:   ... and " + std::to_string(catalogue.size() - static_cast<size_t>(shown)) + " farther");
    }
    float d = 0.0f;
    const int in = camps::JinIn(catalogue, jin, 40.0f, &d);  // 40 m past its spread
    if (in >= 0) {
        const camps::Camp& c = catalogue[static_cast<size_t>(in)];
        std::snprintf(b, sizeof(b), "camps: Jin is IN %s, %.0f m from its centre (radius %.0f m): ", camps::ClassName(c.cls),
                      d, c.radiusM);
        Say(b + camps::Line(c, jin, MissionKindName(c.msnk), KindName(c.markerKind)));
    } else {
        const int nearest = camps::Nearest(catalogue, jin, &d);
        if (nearest >= 0) {
            const camps::Camp& c = catalogue[static_cast<size_t>(nearest)];
            std::snprintf(b, sizeof(b), "camps: Jin is in no camp; the nearest, %.0f m: ", d);
            Say(b + camps::Line(c, jin, MissionKindName(c.msnk), KindName(c.markerKind)));
        } else {
            Say("camps: Jin is in no camp, and no camp is placed");
        }
    }
}

bool Take(const Settings& s, Reading* rd, std::string* why) {
    std::vector<occupation::Location> locations;
    int bad = 0;
    if (!occupation::ReadLocations(&locations, &bad)) {
        *why = "the locations could not be read (the game's code, or the world is not ready)";
        return false;
    }
    if (occupation::LayoutLooksWrong(static_cast<int>(locations.size()) - bad, bad)) {
        *why = std::to_string(bad) + " of " + std::to_string(locations.size()) +
               " locations do not read as this build's: not trusted";
        return false;
    }
    const uintptr_t jin = occupation::JinNow();
    if (!jin || !occupation::PlaceOf(jin, rd->jin)) {
        *why = "Jin's place did not read";
        return false;
    }
    std::set<uint64_t> keys;
    for (const occupation::Location& l : locations) {
        const occupation::Task& t = l.task[occupation::kOccupied];
        if (l.classId != 0x116 || !s.IsFort(l.kind) || !t.set || !t.read || !l.posRead) continue;
        View v;
        v.key = t.id;
        v.kind = l.kind;
        v.occupied = l.occupiedRead ? l.occupied : -9;
        v.state = t.state;
        std::memcpy(v.pos, l.pos, sizeof(v.pos));
        v.distM = FlatMeters(v.pos, rd->jin);
        if (v.distM > s.radiusM || !keys.insert(v.key).second) continue;
        rd->forts.push_back(v);
    }
    std::sort(rd->forts.begin(), rd->forts.end(),
              [](const View& a, const View& b) { return a.distM < b.distM; });
    if (rd->forts.empty()) return true;
    ReadEncounters(rd);
    // Each placed roster to the nearest fortress within `camp`.
    std::map<uint64_t, std::set<uintptr_t>> encs;
    for (size_t i = 0; i < rd->rosters.size(); ++i) {
        const RosterSeen& r = rd->rosters[i];
        if (!r.placed || !r.hostile) continue;
        int best = -1;
        float bestM = s.campM;
        for (size_t f = 0; f < rd->forts.size(); ++f) {
            const float m = FlatMeters(r.at, rd->forts[f].pos);
            if (m <= bestM) {
                bestM = m;
                best = static_cast<int>(f);
            }
        }
        if (best < 0) continue;
        View& v = rd->forts[static_cast<size_t>(best)];
        ++v.rosters;
        v.alive += std::max(0, r.undefeated);
        v.total += std::max(0, r.total);
        v.alarm = std::max(v.alarm, r.alarm);
        encs[v.key].insert(r.encounter);
        rd->garrison[v.key].push_back(i);
    }
    for (View& v : rd->forts) v.encounters = static_cast<int>(encs[v.key].size());
    return true;
}

const View* Find(const Reading& rd, uint64_t key) {
    for (const View& v : rd.forts) {
        if (v.key == key) return &v;
    }
    return nullptr;
}

// The rosters of `key`'s garrison that are live in this reading.
std::vector<const RosterSeen*> LiveGarrison(const Reading& rd, uint64_t key) {
    std::vector<const RosterSeen*> out;
    const auto it = g_garrison.find(key);
    if (it == g_garrison.end()) return out;
    for (const auto& [roster, enc] : it->second) {
        for (const RosterSeen& r : rd.rosters) {
            if (r.roster == roster && r.encounter == enc) {
                out.push_back(&r);
                break;
            }
        }
    }
    return out;
}

// Returns the Mongols made, or -1 when the wave was only logged or could not be sent.
int Wave(const Settings& s, const Reading& rd, const Event& e, uint64_t now) {
    const View* v = Find(rd, e.key);
    const std::string name = v ? Name(*v) : occupation::Hex64(e.key);
    // Its garrison seen while it was occupied, if still live; else hostile rosters standing in
    // it now; else the nearest hostile roster within `radius` (a donor: its new members appear
    // where that group first stood and, alarmed, come at Jin).
    std::vector<const RosterSeen*> garrison = LiveGarrison(rd, e.key);
    const char* source = "its garrison";
    if (garrison.empty() && v) {
        const RosterSeen* nearest = nullptr;
        float nearestM = s.radiusM;
        for (const RosterSeen& r : rd.rosters) {
            if (!r.placed || !r.hostile) continue;
            const float m = FlatMeters(r.at, v->pos);
            if (m <= s.campM) garrison.push_back(&r);
            if (m < nearestM) {
                nearestM = m;
                nearest = &r;
            }
        }
        source = "Mongols standing in it";
        if (garrison.empty() && nearest) {
            garrison.push_back(nearest);
            source = "the nearest Mongol group (a donor)";
        }
    }
    char head[256];
    std::snprintf(head, sizeof(head), "fortress: counter-attack on %s, wave %d of %d: ", name.c_str(),
                  e.wave, s.waves);
    if (!s.Sends()) {
        Say(std::string(head) + "would send " + std::to_string(s.size) + " Mongols into " +
            std::to_string(garrison.size()) + " live roster(s) of " + source +
            (s.alarm ? " and raise the alarm" : "") + (s.counter ? " (probe: log only)" : " (probe)"));
        return -1;
    }
    if (garrison.empty()) {
        Say(std::string(head) + "NOT sent: no live Mongol group within " +
            std::to_string(static_cast<int>(s.radiusM)) + " m (its garrison unloaded or never seen)");
        return 0;
    }
    int made = 0;
    std::string whys;
    Check check;
    check.key = e.key;
    std::set<uintptr_t> alarmed;
    for (size_t k = 0; k < garrison.size() && made < s.size; ++k) {
        const RosterSeen* r = garrison[(k + static_cast<size_t>(e.wave)) % garrison.size()];
        const int want = (s.size - made + static_cast<int>(garrison.size() - k) - 1) /
                         static_cast<int>(garrison.size() - k);
        const char* why = "";
        const int got = enemies::ReinforceRoster(r->roster, want, e.wave, &why);
        made += got;
        check.rosters.push_back(r->roster);
        if (e.raid && got > 0) g_raidRosters[e.key].insert(r->roster);
        if (got < want && why && *why) whys += std::string(" [") + why + "]";
        if (s.alarm && got > 0 && !Alarmed(r->alarm) && g_writeOk.load(std::memory_order_relaxed) == 1 &&
            alarmed.insert(r->encounter).second) {
            CallSetAlarm(r->encounter, 2);
        }
    }
    check.made = made;
    check.at = now + 5000;
    if (made > 0) g_checks.push_back(check);
    Say(std::string(head) + std::to_string(made) + " of " + std::to_string(s.size) +
        " Mongols made in " + std::to_string(garrison.size()) + " roster(s) of " + source +
        (alarmed.empty() ? "" : ", the alarm raised on " + std::to_string(alarmed.size()) + " encounter(s)") +
        whys + "; checked in 5 s");
    return made;
}

void RunChecks(uint64_t now) {
    for (auto it = g_checks.begin(); it != g_checks.end();) {
        if (now < it->at) {
            ++it;
            continue;
        }
        int people = 0, alive = 0, members = 0;
        for (uintptr_t roster : it->rosters) {
            if (Get<uintptr_t>(roster, 0) != Base() + kRosterVtable) continue;
            const int n = std::min<int>(Get<int32_t>(roster + kMemberCount, 0), kMostMembers);
            const uintptr_t list = Get<uintptr_t>(roster + kMembers, 0);
            members += n;
            for (int i = 0; HeapLike(list) && i < n; ++i) {
                const uintptr_t m = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
                const uintptr_t who = HeapLike(m) ? Get<uintptr_t>(m + kMemberPerson, 0) : 0;
                if (!HeapLike(who)) continue;
                ++people;
                if (Get<int32_t>(who + kLife, -1) == 0) ++alive;
            }
        }
        char b[256];
        std::snprintf(b, sizeof(b),
                      "fortress: 5 s after a wave of %d at 0x%016llX: its rosters hold %d members, "
                      "%d of them standing in the world (%d alive)%s",
                      it->made, static_cast<unsigned long long>(it->key), members, people, alive,
                      people == 0 ? ": NONE appeared (the roster does not spawn any more?)" : "");
        Say(b);
        it = g_checks.erase(it);
    }
}

void List(const Settings& s, const Reading& rd, const char* why) {
    char b[400];
    std::snprintf(b, sizeof(b),
                  "fortress: %s: Jin at (%.0f, %.0f, %.0f); %zu fortress(es) in range; %d encounters "
                  "read (%d not started, %d odd), %zu live rosters; their people by the game's side test: %d "
                  "enemies, %d allies, %d neither (the old team byte called %d allies)",
                  why, rd.jin[0], rd.jin[1], rd.jin[2], rd.forts.size(), rd.encounters,
                  rd.encountersNotStarted, rd.encountersOdd, rd.rosters.size(), rd.sides.enemies, rd.sides.allies,
                  rd.sides.unknown, rd.sides.byteAllies);
    Say(b);
    for (const View& v : rd.forts) {
        const auto it = g_tracker.forts.find(v.key);
        std::string extra;
        if (it != g_tracker.forts.end()) {
            const Counter& c = it->second.counter;
            if (c.active) extra = "; counter-attack under way, " + std::to_string(c.sent) + " wave(s) sent";
            if (c.held) extra = "; HELD this session";
            if (c.lost) extra = "; LOST this session";
            const Repeat& r = it->second.repeat;
            if (r.armed) {
                const uint64_t gone = GetTickCount64() - r.since;
                const uint64_t left = gone >= s.againMs ? 0 : (s.againMs - gone) / 1000;
                extra += "; re-occupied again in " + std::to_string(left) + " s or once Jin is " +
                         std::to_string(static_cast<int>(s.awayM)) + " m away";
            }
            if (r.count) extra += "; retaken " + std::to_string(r.count) + " time(s)";
        }
        Say("fortress:   " + Line(v) + extra);
    }
}

bool KeyPressed() {
    const bool down = (GetAsyncKeyState(VK_F11) & 0x8000) != 0 &&
                      (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool edge = down && !g_keyWas;
    g_keyWas = down;
    if (!edge) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

void Remember(const Reading& rd) {
    for (const View& v : rd.forts) {
        if (v.occupied != 1) continue;
        const auto it = rd.garrison.find(v.key);
        if (it == rd.garrison.end()) continue;
        auto& keep = g_garrison[v.key];
        for (size_t i : it->second) {
            const std::pair<uintptr_t, uintptr_t> p{rd.rosters[i].roster, rd.rosters[i].encounter};
            if (keep.size() < 16 && std::find(keep.begin(), keep.end(), p) == keep.end()) keep.push_back(p);
        }
    }
}

// --- Re-occupation and restore (Fortress.h, "Re-occupation") ---------------------------------

// One location as re-occupation reads it: the pure part's Candidate and the task nodes behind it.
struct Place {
    Candidate c;
    occupation::Task occ, notOcc;
};

bool ReadPlaces(const Settings& s, std::vector<Place>* out, std::string* why) {
    std::vector<occupation::Location> locations;
    int bad = 0;
    if (!occupation::ReadLocations(&locations, &bad)) {
        *why = "the locations could not be read (the game's code, or the world is not ready)";
        return false;
    }
    if (occupation::LayoutLooksWrong(static_cast<int>(locations.size()) - bad, bad)) {
        *why = std::to_string(bad) + " of " + std::to_string(locations.size()) +
               " locations do not read as this build's: not trusted";
        return false;
    }
    const std::map<uint64_t, int> shared = occupation::SharedCounts(locations);
    const bool canRequest = occupation::CanRequest();
    for (const occupation::Location& l : locations) {
        const occupation::Task& t = l.task[occupation::kOccupied];
        if (l.classId != 0x116 || !t.set) continue;
        Place p;
        p.occ = t;
        p.notOcc = l.task[occupation::kNotOccupied];
        Candidate& c = p.c;
        c.key = t.read ? t.id : 0;
        c.kind = l.dataRead ? l.kind : -1;
        c.occupied = l.occupiedRead ? l.occupied : -9;
        const auto fill = [canRequest](const occupation::Task& from, TaskSlot* to) {
            to->set = from.set;
            to->read = from.set && from.read && from.headRead;
            to->id = from.id;
            to->msnk = occupation::NodeMissionKind(from);
            to->state = from.state;
            to->graphOk = canRequest && to->read && occupation::GraphTask(from) != 0;
        };
        fill(t, &c.occ);
        fill(p.notOcc, &c.notOcc);
        const occupation::Task& replay = l.task[occupation::kReplay];
        c.sameAsOther = t.read && ((p.notOcc.set && p.notOcc.read && p.notOcc.id == t.id) ||
                                   (replay.set && replay.read && replay.id == t.id));
        const auto n = shared.find(t.id);
        c.shared = t.read && n != shared.end() && n->second > 1;
        std::memcpy(c.pos, l.pos, sizeof(c.pos));
        if (!s.IsFort(c.kind)) continue;  // only fortresses are ever looked at
        out->push_back(p);
    }
    return true;
}

std::string PlaceName(const Candidate& c) {
    char b[160];
    std::snprintf(b, sizeof(b), "%s 0x%016llX at (%.0f, %.0f, %.0f)", KindName(c.kind),
                  static_cast<unsigned long long>(c.key), c.pos[0], c.pos[1], c.pos[2]);
    return b;
}

std::string MissionText(const TaskSlot& t) {
    if (!t.set) return "none";
    char b[96];
    std::snprintf(b, sizeof(b), "%s %s", MissionKindName(t.msnk), TaskStateName(t.state));
    return b;
}

struct Job {
    Candidate c;
    int16_t occSlot = -1, notOccSlot = -1;
    uintptr_t notOccTask = 0;  // the Ambient mission's runtime task (when it is lowered)
    bool wantNotOcc = false;
    bool occTook = false;
};

struct RestoreJob {
    RestoreItem item;
    int16_t slot = -1;
};

enum class Phase { Idle, CheckOcc, CheckNotOcc, Final, CheckRestore };
Phase g_phase = Phase::Idle;
uint64_t g_phaseAt = 0;
const char* g_jobWhy = "";
std::vector<Job> g_jobs;
std::vector<RestoreJob> g_restoreJobs;
std::vector<std::pair<uint64_t, int>> g_retakes;  // retakes waiting while a job runs (key, why)
bool g_reoccupyDue = false, g_restoreDue = false;
const char* g_dueWhy = "";
uint32_t g_seenGeneration = 0;

// Re-occupy the liberated camps (`only`: these keys; empty: every one). `real` false: log only.
void StartReoccupy(const Settings& s, const std::set<uint64_t>& only, const char* why, bool real, uint64_t now) {
    std::vector<Place> places;
    std::string bad;
    if (!ReadPlaces(s, &places, &bad)) {
        Say(std::string("fortress: re-occupy (") + why + "): NOT done: " + bad);
        return;
    }
    if (real && !occupation::CanRequest()) {
        Say(std::string("fortress: re-occupy (") + why +
            "): NOT done: the state request's code was not found as expected (another game build?)");
        return;
    }
    int count[static_cast<int>(ReWhy::Count)] = {};
    std::vector<Job> jobs;
    for (const Place& p : places) {
        if (!only.empty() && !only.count(p.c.key)) continue;
        // 0.2b: a camp the territory book holds freed stays free (liberation.txt).
        if (territory::KeepsFreed(p.c.key)) {
            Say("fortress:   left: " + PlaceName(p.c) + ": freed in the territory book (liberation.txt)");
            continue;
        }
        const RePlan plan = PlanReoccupy(p.c, s);
        ++count[static_cast<int>(plan.why)];
        const std::string where = PlaceName(p.c) + " (liberation: " + MissionText(p.c.occ) +
                                  "; NotOccupied: " + MissionText(p.c.notOcc) + "; map: " +
                                  OccupiedText(p.c.occupied) + ")";
        if (plan.why != ReWhy::Reoccupy) {
            // The occupied ones are many and say nothing; everything else is worth a line.
            if (plan.why != ReWhy::Occupied || !only.empty()) {
                Say("fortress:   left: " + where + ": " + ReWhyText(plan.why));
            }
            continue;
        }
        Job j;
        j.c = p.c;
        j.occSlot = p.occ.slot;
        j.notOccSlot = p.notOcc.slot;
        j.wantNotOcc = plan.notOcc;
        j.notOccTask = plan.notOcc ? occupation::GraphTask(p.notOcc) : 0;
        if (!real) {
            Say("fortress:   would re-occupy: " + where + ": liberation -> Available" +
                (plan.notOcc ? ", then NotOccupied -> Unavailable" : ""));
            continue;
        }
        const uintptr_t occTask = occupation::GraphTask(p.occ);
        if (!occTask || (plan.notOcc && !j.notOccTask)) {
            Say("fortress:   left: " + where + ": " + ReWhyText(ReWhy::NoGraphTask));
            continue;
        }
        const bool queued = taskgate::RequestState(taskgate::Writer::Fortress, occTask, kReqAvailable);
        Record(ChangeLine(true, p.c.occ.id, p.c.occ.state, kReqAvailable, p.c.key, p.c.kind, p.c.pos));
        Say("fortress:   re-occupy: " + where + ": liberation mission requested Available" +
            (queued ? "" : " (NOT queued: the graph is not ready or an exception)"));
        if (queued) jobs.push_back(j);
    }
    std::string line = std::string("fortress: re-occupy (") + why + (real ? "" : ", probe: logged only") + "): " +
                       std::to_string(places.size()) + " fortress location(s) read;";
    for (int w = 0; w < static_cast<int>(ReWhy::Count); ++w) {
        if (count[w]) line += " " + std::to_string(count[w]) + " " + ReWhyText(static_cast<ReWhy>(w)) + ";";
    }
    if (!only.empty() && count[static_cast<int>(ReWhy::Reoccupy)] + count[static_cast<int>(ReWhy::Occupied)] == 0 &&
        places.size() > 0) {
        bool found = false;
        for (const Place& p : places) found = found || only.count(p.c.key);
        if (!found) line += " (its location was not found)";
    }
    Say(line);
    if (!real || jobs.empty()) return;
    const bool ran = taskgate::RunRequests(taskgate::Writer::Fortress);
    Say(std::string("fortress: re-occupy: the graph's queue ") + (ran ? "ran" : "FAILED to run") +
        "; checked in 2 s, then the NotOccupied missions");
    g_jobs = std::move(jobs);
    g_jobWhy = why;
    g_phase = Phase::CheckOcc;
    g_phaseAt = now + 2000;
}

void StartRestore(const Settings& s, uint64_t now) {
    std::string text;
    bool present = false;
    {
        std::lock_guard lock(g_mutex);
        text = g_changesText;
        present = g_changesPresent;
    }
    if (!present) {
        Say("fortress: restore: there is no fortress_changes.txt in the game folder: nothing to put back");
        return;
    }
    int bad = 0;
    const std::vector<RestoreItem> items = PlanRestore(text, &bad);
    if (items.empty()) {
        Say("fortress: restore: fortress_changes.txt holds nothing still changed" +
            (bad ? " (" + std::to_string(bad) + " line(s) not understood)" : std::string()));
        return;
    }
    std::vector<occupation::Location> locations;
    int unread = 0;
    if (!occupation::ReadLocations(&locations, &unread) ||
        occupation::LayoutLooksWrong(static_cast<int>(locations.size()) - unread, unread)) {
        Say("fortress: restore: NOT done: the locations did not read as this build's");
        return;
    }
    const bool real = s.Restores();
    if (real && !occupation::CanRequest()) {
        Say("fortress: restore: NOT done: the state request's code was not found as expected");
        return;
    }
    std::vector<RestoreJob> jobs;
    for (const RestoreItem& item : items) {
        const occupation::Task* node = nullptr;
        for (const occupation::Location& l : locations) {
            const occupation::Task& t = l.task[item.occupiedRole ? occupation::kOccupied : occupation::kNotOccupied];
            if (l.classId == 0x116 && t.set && t.read && t.id == item.task) {
                node = &t;
                break;
            }
        }
        char head[200];
        std::snprintf(head, sizeof(head), "fortress:   restore %s mission 0x%016llX of fort 0x%016llX: now %s, back to %s",
                      item.occupiedRole ? "the liberation" : "the NotOccupied",
                      static_cast<unsigned long long>(item.task), static_cast<unsigned long long>(item.fort),
                      node ? TaskStateName(node->state) : "?", TaskStateName(item.fromRaw));
        if (!node) {
            Say(std::string(head) + ": NOT found now (kept for the next restore)");
            continue;
        }
        if (!real) {
            Say(std::string(head) + " (probe: logged only)");
            continue;
        }
        const uintptr_t task = occupation::GraphTask(*node);
        if (!task || !taskgate::RequestState(taskgate::Writer::Fortress, task, item.request)) {
            Say(std::string(head) + ": NOT queued (its graph task, or the graph not ready)");
            continue;
        }
        Say(head);
        RestoreJob j;
        j.item = item;
        j.slot = node->slot;
        jobs.push_back(j);
    }
    Say("fortress: restore: " + std::to_string(items.size()) + " change(s) to put back, " +
        std::to_string(jobs.size()) + " requested" + (real ? "" : " (probe: logged only)"));
    if (jobs.empty()) return;
    const bool ran = taskgate::RunRequests(taskgate::Writer::Fortress);
    Say(std::string("fortress: restore: the graph's queue ") + (ran ? "ran" : "FAILED to run") + "; checked in 2 s");
    g_restoreJobs = std::move(jobs);
    g_phase = Phase::CheckRestore;
    g_phaseAt = now + 2000;
}

void RunPhase(const Settings& s, uint64_t now) {
    if (g_phase == Phase::Idle || now < g_phaseAt) return;
    if (g_phase == Phase::CheckOcc) {
        int lowered = 0;
        for (Job& j : g_jobs) {
            const int32_t st = occupation::StateNow(j.occSlot);
            j.occTook = StateTook(kReqAvailable, st);
            std::string line = "fortress:   " + PlaceName(j.c) + ": liberation mission Complete -> " +
                               TaskStateName(st) + (j.occTook ? "" : " (REFUSED by the game: the camp stays free)");
            if (j.occTook && j.wantNotOcc) {
                if (taskgate::RequestState(taskgate::Writer::Fortress, j.notOccTask, kReqUnavailable)) {
                    Record(ChangeLine(false, j.c.notOcc.id, j.c.notOcc.state, kReqUnavailable, j.c.key, j.c.kind,
                                      j.c.pos));
                    line += std::string("; its NotOccupied mission (") + TaskStateName(j.c.notOcc.state) +
                            ") requested Unavailable";
                    ++lowered;
                } else {
                    line += "; its NotOccupied mission NOT queued";
                }
            }
            Say(line);
        }
        if (lowered) {
            const bool ran = taskgate::RunRequests(taskgate::Writer::Fortress);
            Say(std::string("fortress: re-occupy: the graph's queue ") + (ran ? "ran" : "FAILED to run") +
                " for " + std::to_string(lowered) + " NotOccupied mission(s)");
        }
        g_phase = Phase::Final;
        g_phaseAt = now + 2000;
        return;
    }
    if (g_phase == Phase::Final) {
        std::vector<Place> places;
        std::string why;
        std::map<uint64_t, const Place*> byKey;
        if (ReadPlaces(s, &places, &why)) {
            for (const Place& p : places) byKey[p.c.key] = &p;
        }
        int occupied = 0;
        for (const Job& j : g_jobs) {
            const auto it = byKey.find(j.c.key);
            if (it == byKey.end()) {
                Say("fortress:   " + PlaceName(j.c) + ": not read again");
                continue;
            }
            const Candidate& c = it->second->c;
            if (c.occupied == 1) ++occupied;
            Say("fortress:   " + PlaceName(j.c) + ": the map reads it " + OccupiedText(c.occupied) +
                " (liberation " + TaskStateName(c.occ.state) + ", NotOccupied " +
                (c.notOcc.set ? TaskStateName(c.notOcc.state) : "none") + ")");
        }
        Say(std::string("fortress: re-occupy (") + g_jobWhy + "): " + std::to_string(occupied) + " of " +
            std::to_string(g_jobs.size()) + " camp(s) read occupied again; fortress_changes.txt has every change "
            "(fortress.txt `restore` puts them back). Its garrison: ride near and watch the 'near' lines.");
        g_jobs.clear();
        g_phase = Phase::Idle;
        return;
    }
    if (g_phase == Phase::CheckRestore) {
        int took = 0;
        for (const RestoreJob& j : g_restoreJobs) {
            const int32_t st = occupation::StateNow(j.slot);
            const bool ok = StateTook(j.item.request, st);
            if (ok) {
                ++took;
                Record(RestoredLine(j.item.occupiedRole, j.item.task, j.item.request));
            }
            char b[200];
            std::snprintf(b, sizeof(b), "fortress:   restored 0x%016llX: now %s%s",
                          static_cast<unsigned long long>(j.item.task), TaskStateName(st),
                          ok ? "" : " (NOT taken: kept for the next restore)");
            Say(b);
        }
        Say("fortress: restore: " + std::to_string(took) + " of " + std::to_string(g_restoreJobs.size()) +
            " put back. Take `restore` out of fortress.txt now.");
        g_restoreJobs.clear();
        g_phase = Phase::Idle;
    }
}

}  // namespace

void NoteImage(bool gameplay, bool menu) {
    {
        const uint64_t tick = GetTickCount64();
        if (gameplay && !menu && g_playTick) g_playMs += std::min<uint64_t>(tick - g_playTick, 250);
        g_playTick = tick;
    }
    // fortress.txt off: only a raid keeps the reader running, and only the raid's lines are said.
    const bool fortOn = g_on.load(std::memory_order_relaxed);
    if (!fortOn && !g_raidsOn.load(std::memory_order_relaxed)) return;
    CheckCode();
    Settings s;
    {
        std::lock_guard lock(g_mutex);
        s = g_settings;
    }
    const uint64_t now = GetTickCount64();
    const uintptr_t jin = occupation::JinNow();
    const bool play = gameplay && !menu;
    if (jin != g_watch.jin) {
        // A load: the session's fortress state goes (it is not saved in this slice).
        g_tracker.Reset();
        g_garrison.clear();
        g_checks.clear();
        g_jobs.clear();
        g_restoreJobs.clear();
        g_retakes.clear();
        g_phase = Phase::Idle;
        g_reoccupyDue = g_restoreDue = false;
        g_raidIds.clear();
        g_raidRosters.clear();
        g_raidNews.clear();
        g_raidRetakes.clear();
        g_lastForts.clear();
    }
    const bool settled = g_watch.Update(now, jin, jin != 0, play, 5000);
    if (settled) {
        g_listDue = true;
        g_listWhy = "the fortresses near Jin after the load";
        g_nextRead = 0;
        g_campsDue = true;
        g_campsWhy = "the camps after the load";
    }
    // Re-occupation and restore: once per load, and at once when fortress.txt gains the word.
    const uint32_t generation = g_generation.load(std::memory_order_relaxed);
    const bool changed = generation != g_seenGeneration;
    g_seenGeneration = generation;
    if (fortOn && (settled || (changed && jin && !g_watch.armed))) {
        g_restoreDue = s.restore;
        g_reoccupyDue = !s.restore && s.reoccupy;
        g_dueWhy = settled ? "after the load" : "fortress.txt changed";
    }
    if (KeyPressed() && fortOn) {
        g_listDue = true;
        g_listWhy = "the fortresses near Jin (Ctrl+F11)";
        g_nextRead = 0;
        g_campsDue = true;
        g_campsWhy = "the camps (Ctrl+F11)";
    }
    if (g_campsDue && play && jin) {
        g_campsDue = false;
        if (fortOn && s.camps) CampsProbe(g_campsWhy);
    }
    if (play && jin) RunPhase(s, now);
    // Not while another part holds the task graph's gate (the story stamp, through the spirit
    // start: TaskGraphGateGame.h): the requests wait, still due.
    if (play && jin && g_phase == Phase::Idle && (g_restoreDue || g_reoccupyDue) &&
        taskgate::Allows(taskgate::Writer::Fortress)) {
        if (g_restoreDue) {
            StartRestore(s, now);
        } else {
            StartReoccupy(s, {}, g_dueWhy, s.Reoccupies(), now);
        }
        g_restoreDue = g_reoccupyDue = false;
    }
    if (play && jin && g_phase == Phase::Idle && !g_retakes.empty()) {
        const auto [key, why] = g_retakes.front();
        g_retakes.erase(g_retakes.begin());
        const bool real = why == static_cast<int>(RetakeWhy::Lost) ? s.LostReoccupies() : s.Repeats();
        StartReoccupy(s, {key}, RetakeWhyText(why), real, now);
    }
    // A lost raid's camp (RetakeForRaid): its key by the place's id, else the fortress nearest
    // its place within `camp`.
    if (play && jin && g_phase == Phase::Idle && !g_raidRetakes.empty() &&
        taskgate::Allows(taskgate::Writer::Fortress)) {
        const RaidRetake r = g_raidRetakes.front();
        g_raidRetakes.erase(g_raidRetakes.begin());
        std::vector<Place> places;
        std::string bad;
        uint64_t key = 0;
        float best = s.campM;
        if (ReadPlaces(s, &places, &bad)) {
            for (const Place& p : places) {
                if (p.c.key == r.id) {
                    key = p.c.key;
                    break;
                }
                const float m = FlatMeters(p.c.pos, r.pos);
                if (m <= best) {
                    best = m;
                    key = p.c.key;
                }
            }
        }
        if (!key) {
            Say("raids: retake of " + occupation::Hex64(r.id) + ": NOT done: no fortress location at its place (" +
                (bad.empty() ? std::string("none within the garrison distance") : bad) + "); the map stays as it is");
        } else {
            StartReoccupy(s, {key}, "a raid lost", r.real, now);
        }
    }
    if (!play || !jin || now < g_nextRead) return;
    g_nextRead = now + 1000;
    Reading rd;
    std::string why;
    if (!Take(s, &rd, &why)) {
        if (!g_saidLayout) Say("fortress: not read: " + why);
        g_saidLayout = true;
        return;
    }
    g_saidLayout = false;
    if (rd.encountersRead && rd.encounters >= 8 && rd.encountersOdd * 4 > rd.encounters && !g_saidEncounters) {
        g_saidEncounters = true;
        Say("fortress: " + std::to_string(rd.encountersOdd) + " of " + std::to_string(rd.encounters) +
            " encounters do not read as expected (alarm -1..3, at most " + std::to_string(kMostEntries) +
            " members): the garrisons may be wrong");
    }
    Remember(rd);
    // A raid's waves went into donor rosters that may stand away from the place: their
    // undefeated count with the place's own, so HELD waits for them.
    for (View& v : rd.forts) {
        const auto it = g_raidRosters.find(v.key);
        if (it == g_raidRosters.end()) continue;
        std::set<uintptr_t> counted;
        for (size_t i : rd.garrison[v.key]) counted.insert(rd.rosters[i].roster);
        for (const RosterSeen& r : rd.rosters) {
            if (it->second.count(r.roster) && counted.insert(r.roster).second) {
                v.alive += std::max(0, r.undefeated);
                v.total += std::max(0, r.total);
            }
        }
    }
    g_lastForts = rd.forts;
    const std::vector<Event> events = g_tracker.Update(now, rd.forts, s);
    const bool listed = g_listDue;
    if (g_listDue && fortOn) {
        g_listDue = false;
        List(s, rd, g_listWhy);
    }
    for (const Event& e : events) {
        const View* v = Find(rd, e.key);
        const std::string name = v ? Name(*v) : "fortress " + occupation::Hex64(e.key);
        if (e.kind == EventKind::Step && e.raid) {
            // A raid's counter-attack: its own numbers (Fortress.h ForCounter), told to the raid.
            const auto& rec = g_tracker.forts[e.key];
            if (e.step == Step::Wave) {
                RaidNote(e.key, e.step, Wave(ForCounter(s, rec.counter), rd, e, now));
            } else {
                Say(std::string("fortress: raid on ") + name + ": " + StepName(e.step));
                RaidNote(e.key, e.step, 0);
            }
            continue;
        }
        if (!fortOn) continue;
        switch (e.kind) {
            case EventKind::Seen:
                if (v && !listed) Say("fortress: near: " + Line(*v));  // else in the list
                break;
            case EventKind::Gone:
                Say("fortress: out of range: " + name);
                break;
            case EventKind::Liberated:
                Say("fortress: LIBERATED: " + name + (v ? " (" + Line(*v) + ")" : "") +
                    "; the counter-attack comes in " + std::to_string(s.delayMs / 1000) +
                    " s if Jin stays within " + std::to_string(static_cast<int>(s.holdM)) + " m" +
                    (s.Sends() ? "" : " (probe: logged only)"));
                break;
            case EventKind::Reoccupied:
                Say("fortress: RE-OCCUPIED (the map reads it occupied again): " + name);
                break;
            case EventKind::Retake: {
                const bool real = e.from == static_cast<int>(RetakeWhy::Lost) ? s.LostReoccupies() : s.Repeats();
                Say("fortress: retake " + name + " (" + RetakeWhyText(e.from) + ")" +
                    (real ? ": re-occupying it" : ": would re-occupy it (probe)"));
                if (g_retakes.size() < 64) g_retakes.emplace_back(e.key, e.from);
                break;
            }
            case EventKind::Alarm:
                Say(std::string("fortress: alarm at ") + name + ": " + AlarmName(e.from) + " -> " +
                    AlarmName(e.to));
                break;
            case EventKind::Garrison:
                if (v) {
                    Say("fortress: garrison at " + name + ": " + std::to_string(e.from) + " -> " +
                        std::to_string(e.to) + " undefeated (of " + std::to_string(v->total) + ")");
                }
                break;
            case EventKind::Step:
                if (e.step == Step::Wave && WavesHandedOff()) {
                    // The relief director (reinforce.txt, WP3) sends what comes after a fall.
                    static uint64_t saidFor = 0;
                    if (saidFor != e.key) {
                        saidFor = e.key;
                        Say("fortress: counter-attack on " + name + ": its waves step aside: the relief director "
                            "(reinforce.txt) sends what comes");
                    }
                } else if (e.step == Step::Wave) {
                    Wave(s, rd, e, now);
                } else {
                    // fortress_react.txt: a counter-attack LOST is a failed attempt (it fortifies).
                    if (e.step == Step::Lost) fortressreact::NoteCounterLost(e.key);
                    Say(std::string("fortress: counter-attack on ") + name + ": " + StepName(e.step) +
                        (e.step == Step::Held ? " (every wave beaten; spreading control is the next step)"
                                              : " (Jin left it under attack: it goes back to the Mongols)"));
                }
                break;
        }
    }
    RunChecks(now);
}

namespace {

std::string ReadText(const std::wstring& path, bool* present) {
    std::ifstream file(path, std::ios::binary);
    *present = static_cast<bool>(file);
    if (!file) return {};
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    bool present = false;
    const std::string text = switches::SwitchText(dir, L"fortress.txt", &present);
    static std::string lastText = "?";
    static bool lastPresent = false;
    if (text != lastText || present != lastPresent) {
        int bad = 0;
        Settings s = Parse(text, present, &bad);
        if (present || lastPresent) {
            Log("fortress: fortress.txt %s; %d word(s) not understood%s", Describe(s).c_str(), bad,
                s.on ? "; Ctrl+F11 lists the fortresses near Jin" : "");
        }
        if (s.on && !s.probe && (s.reoccupy || s.restore)) {
            Log("fortress: %s CHANGES THE GAME'S TASK GRAPH, which the game saves: back up the save "
                "folder first; every change is written to fortress_changes.txt",
                s.restore ? "restore" : "reoccupy");
        }
        g_on.store(s.on, std::memory_order_relaxed);
        g_generation.fetch_add(1, std::memory_order_relaxed);
        std::lock_guard lock(g_mutex);
        g_settings = std::move(s);
        lastText = text;
        lastPresent = present;
    }
    // restore reads fortress_changes.txt (the game thread asks for it once per load).
    bool restoring = false;
    {
        std::lock_guard lock(g_mutex);
        restoring = g_settings.on && g_settings.restore;
    }
    if (restoring) {
        bool changesPresent = false;
        std::string changes = ReadText(dir + L"fortress_changes.txt", &changesPresent);
        std::lock_guard lock(g_mutex);
        g_changesText = std::move(changes);
        g_changesPresent = changesPresent;
    }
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
        if (file && fresh) file << kChangesHeader;
        for (const std::string& r : record) {
            if (file) file << r << "\n";
        }
        if (!file) Log("fortress: fortress_changes.txt could NOT be written: %zu change(s) only in this log", record.size());
        for (const std::string& r : record) Log("fortress: recorded: %s", r.c_str());
    }
}

void WantRaids(bool on) { g_raidsOn.store(on, std::memory_order_relaxed); }

bool StartRaid(const RaidOrder& order) {
    Settings s;
    {
        std::lock_guard lock(g_mutex);
        s = g_settings;
    }
    // The place's own fortress by key, else the nearest one read within `camp` of its place.
    uint64_t key = 0;
    float best = s.campM;
    for (const View& v : g_lastForts) {
        if (v.key == order.id) {
            key = v.key;
            break;
        }
        const float m = FlatMeters(v.pos, order.pos);
        if (m <= best) {
            best = m;
            key = v.key;
        }
    }
    if (!key) {
        Say("raids: no fortress location read within " + std::to_string(static_cast<int>(s.campM)) +
            " m of " + occupation::Hex64(order.id) + ": its attackers cannot be sent");
        return false;
    }
    auto& r = g_tracker.forts[key];
    r.counter.StartRaid(GetTickCount64(), order.real, order.waves, order.size, order.gapMs, order.holdM);
    g_raidIds[key] = order.id;
    g_raidRosters.erase(key);
    char b[200];
    std::snprintf(b, sizeof(b), "fortress: raid on %s%s: %d wave(s) of %d, %.0f s apart, held within %.0f m",
                  occupation::Hex64(key).c_str(), order.real ? "" : " (probe: logged only)", order.waves, order.size,
                  order.gapMs / 1000.0, order.holdM);
    Say(b);
    return true;
}

void EndRaid(uint64_t id) {
    for (auto it = g_raidIds.begin(); it != g_raidIds.end();) {
        if (it->second != id) {
            ++it;
            continue;
        }
        const auto rec = g_tracker.forts.find(it->first);
        if (rec != g_tracker.forts.end() && rec->second.counter.raid) rec->second.counter = Counter();
        g_raidRosters.erase(it->first);
        it = g_raidIds.erase(it);
    }
}

std::vector<RaidNews> TakeRaidNews() {
    std::vector<RaidNews> out;
    out.swap(g_raidNews);
    return out;
}

void RetakeForRaid(uint64_t id, const float pos[3], bool real) {
    RaidRetake r;
    r.id = id;
    r.pos[0] = pos[0];
    r.pos[1] = pos[1];
    r.pos[2] = pos[2];
    r.real = real;
    if (g_raidRetakes.size() < 16) g_raidRetakes.push_back(r);
}

AlarmResult RaiseAlarmFor(const uintptr_t* people, int n) {
    AlarmResult r;
    CheckCode();
    if (g_readOk.load(std::memory_order_relaxed) != 1 || g_writeOk.load(std::memory_order_relaxed) != 1) {
        r.why = "the encounters' code is not as expected (another game build?)";
        return r;
    }
    r.ready = true;
    std::set<uintptr_t> wanted(people, people + (n > 0 ? n : 0));
    std::set<uintptr_t> found, raised;
    for (uint32_t id : {kEncounter, kDefendEncounter}) {
        for (uintptr_t enc : Objects(id)) {
            EncRead er;
            if (!ReadEncounterList(enc, &er)) continue;
            const int32_t alarm = er.alarm;
            bool holds = false;
            // Its list's members (what the list holds), then any roster in it (as read before 12-18).
            for (uintptr_t member : er.members) {
                const uintptr_t who = Get<uintptr_t>(member + kMemberPerson, 0);
                if (who && wanted.count(who)) {
                    found.insert(who);
                    holds = true;
                }
            }
            for (uintptr_t roster : er.rosters) {
                const uintptr_t members = Get<uintptr_t>(roster + kMembers, 0);
                const int total = std::min<int>(Get<int32_t>(roster + kMemberCount, 0), kMostMembers);
                for (int k = 0; HeapLike(members) && k < total; ++k) {
                    const uintptr_t member = Get<uintptr_t>(members + static_cast<uintptr_t>(k) * 8, 0);
                    const uintptr_t who = HeapLike(member) ? Get<uintptr_t>(member + kMemberPerson, 0) : 0;
                    if (who && wanted.count(who)) {
                        found.insert(who);
                        holds = true;
                    }
                }
            }
            if (!holds || raised.count(enc)) continue;
            if (Alarmed(alarm)) {
                ++r.already;
                raised.insert(enc);
            } else if (CallSetAlarm(enc, 2)) {
                ++r.raised;
                raised.insert(enc);
            }
        }
    }
    r.found = static_cast<int>(found.size());
    return r;
}

namespace {

// Whether `who` knows of `hero` (the samurai): a record of his awareness with that target at the
// game's state 3. Read only.
bool KnowsOf(uintptr_t who, uintptr_t hero) {
    for (int i = 0; i < kAwareCount; ++i) {
        const uintptr_t rec = who + kAwareness + kAwareRecords + static_cast<uintptr_t>(i) * kAwareStride;
        if (Get<uintptr_t>(rec + kAwareTarget, 0) == hero && Get<int32_t>(rec + kAwareState, -1) >= kAwareKnows) return true;
    }
    return false;
}

struct EncNear {
    uintptr_t enc = 0;
    int32_t alarm = -1;
};

// Every live encounter with a hostile member standing within `cm` of `at` (its list's members, or
// a roster in its list), with its alarm. `aware`: also how many of those encounters' living hostile
// members know of the samurai, wherever they stand (they are what keeps its alarm up). Read only.
std::vector<EncNear> EncountersNear(const float at[3], float cm, int* aware = nullptr) {
    std::vector<EncNear> out;
    CheckCode();
    if (g_readOk.load(std::memory_order_relaxed) != 1) return out;
    const uint8_t heroTeam = Get<uint8_t>(Base() + kHeroTeam, 0xFF);
    const uintptr_t hero = aware && g_awareOk.load(std::memory_order_relaxed) == 1
                               ? Get<uintptr_t>(Base() + horde::kLocalHero, 0) : 0;
    constexpr float kAnywhereCm = 1.0e9f;
    for (uint32_t id : {kEncounter, kDefendEncounter}) {
        for (uintptr_t enc : Objects(id)) {
            EncRead er;
            if (!ReadEncounterList(enc, &er)) continue;
            bool inIt = false;
            for (size_t i = 0; i < er.members.size() && !inIt; ++i) inIt = HostileMemberNear(er.members[i], at, cm) != 0;
            for (size_t i = 0; i < er.rosters.size() && !inIt; ++i) {
                RosterSeen r;
                ReadRoster(er.rosters[i], heroTeam, &r);
                if (!r.placed || !r.hostile) continue;
                const float dx = r.at[0] - at[0], dy = r.at[1] - at[1];
                inIt = dx * dx + dy * dy <= cm * cm;
            }
            if (!inIt) continue;
            out.push_back(EncNear{enc, er.alarm});
            if (!hero) continue;
            for (uintptr_t member : er.members) {
                const uintptr_t who = HostileMemberNear(member, at, kAnywhereCm);
                if (who && KnowsOf(who, hero)) ++*aware;
            }
        }
    }
    return out;
}

}  // namespace

int AlarmNear(const float at[3], float cm) {
    int most = -1;
    for (const EncNear& e : EncountersNear(at, cm)) most = std::max<int>(most, e.alarm);
    return most;
}

PlaceAlarmRead HeldAlarm(uint64_t id, const float at[3], float cm) {
    const uintptr_t jin = occupation::JinNow();
    if (jin != g_placeJin) {  // a load: another world's encounters
        g_placeJin = jin;
        g_placeAlarms.clear();
        g_placeAware.clear();
    }
    alarmhold::PlaceAlarm& p = g_placeAlarms[id];
    if (p.ReadDue(g_playMs)) {
        int most = -1, aware = 0;
        for (const EncNear& e : EncountersNear(at, cm, &aware)) most = std::max<int>(most, e.alarm);
        p.Note(most, g_playMs);
        g_placeAware[id] = aware;
    }
    PlaceAlarmRead r;
    r.known = p.known;
    r.held = p.Held();
    r.read = p.hold.lastRead;
    r.aware = g_placeAware[id];
    r.flaps = p.flaps;
    r.flapLevel = p.flapLevel;
    r.flapMs = p.flapMs;
    return r;
}

AlarmResult RaiseAlarmNear(const float at[3], float cm, int level) {
    AlarmResult r;
    CheckCode();
    if (g_readOk.load(std::memory_order_relaxed) != 1 || g_writeOk.load(std::memory_order_relaxed) != 1) {
        r.why = "the encounters' code is not as expected (another game build?)";
        return r;
    }
    r.ready = true;
    const int want = std::clamp(level, 2, 3);
    for (const EncNear& e : EncountersNear(at, cm)) {
        ++r.found;
        if (e.alarm >= want) {
            ++r.already;
        } else if (CallSetAlarm(e.enc, want)) {
            ++r.raised;
        }
    }
    return r;
}

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "fortress"; }
    std::wstring_view Switch() const override { return L"fortress.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        fortress::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        fortress::NoteImage(c.gameplay, c.menu);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

namespace {
std::atomic<bool> g_wavesHandedOff{false};
}  // namespace

void HandOffWaves(bool toRelief) {
    if (g_wavesHandedOff.exchange(toRelief, std::memory_order_relaxed) != toRelief) {
        Log("fortress: the counter waves after a fall %s", toRelief ? "are handed to the relief director (reinforce.txt)"
                                                                     : "are fortress.txt's and fortress_react's again");
    }
}

bool WavesHandedOff() { return g_wavesHandedOff.load(std::memory_order_relaxed); }

GarrisonReading GarrisonsByMission(const float jin[3]) {
    GarrisonReading r;
    CheckCode();
    if (g_readOk.load(std::memory_order_relaxed) != 1) {
        r.why = "the encounters' code is not this build's";
        return r;
    }
    // The owner word's writer and the word-to-mission walk checked once (as the camps probe does).
    static int codeOk = -1;
    if (codeOk < 0) {
        codeOk = CodeIs(kOwnerSetFn, kOwnerSetCode, sizeof(kOwnerSetCode)) &&
                         CodeIs(kMissionOfFn, kMissionOfCode, sizeof(kMissionOfCode))
                     ? 1
                     : 0;
        Log("fortress: the garrison by mission %s", codeOk ? "can be read (the owner word and its mission walk are "
                                                             "this build's)"
                                                           : "can NOT be read: the owner word's code or its mission "
                                                             "walk is not this build's (the territory counts by distance)");
    }
    if (!codeOk) {
        r.why = "the owner word's code is not this build's";
        return r;
    }
    const uintptr_t base = Base();
    const uintptr_t tasksAt = base + 0x6CD570 + static_cast<uintptr_t>(static_cast<intptr_t>(Get<int32_t>(base + 0x6CD56C, 0)));
    const uintptr_t nodesAt = base + 0x6CD58F + static_cast<uintptr_t>(static_cast<intptr_t>(Get<int32_t>(base + 0x6CD58B, 0)));
    const uintptr_t tasks = Get<uintptr_t>(tasksAt, 0), nodes = Get<uintptr_t>(nodesAt, 0);
    if (!HeapLike(tasks) || !HeapLike(nodes)) {
        r.why = "the task graph is not up";
        return r;
    }
    // Words are stable across loads (the same game data), the arrays may move: the cache goes with them.
    static uintptr_t cachedTasks = 0, cachedNodes = 0;
    static std::map<uint16_t, MissionRead> cache;
    if (tasks != cachedTasks || nodes != cachedNodes || cache.size() > 8192) {
        cache.clear();
        cachedTasks = tasks;
        cachedNodes = nodes;
    }
    constexpr int kMost = 1024;
    static enemies::HostileRoster found[kMost];
    const int n = enemies::HostileRostersNear(jin, 1.0e12f, found, kMost);
    r.ready = true;
    r.complete = n < kMost;
    r.rosters = n;
    for (int i = 0; i < n; ++i) {
        const MissionRead m = MissionOf(Get<uint16_t>(found[i].roster + kOwnerWord, 0xFFFF), tasks, nodes, &cache);
        if (!m.id) {
            ++r.unresolved;
            continue;
        }
        MissionGarrison& g = r.byMission[m.id];
        if (!g.rosters) std::memcpy(g.at, found[i].at, sizeof(g.at));
        ++g.rosters;
        g.standing += found[i].hostile;
    }
    return r;
}

}  // namespace tsv::fortress
