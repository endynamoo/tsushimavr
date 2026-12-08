#include "game/FortressGame.h"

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
#include "game/Fortress.h"
#include "game/MoreEnemies.h"
#include "game/Occupation.h"
#include "game/OccupationGame.h"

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
// A roster (CRoster, IntroHorde.h): its vtable, its members (+0x220, count +0x228 = the
// TOTAL_COUNT the game reads) and the undefeated count (+0x238).
constexpr uintptr_t kRosterVtable = 0x126E580;
constexpr uintptr_t kMembers = 0x220, kMemberCount = 0x228, kUndefeated = 0x238;
constexpr int kMostMembers = 64;
// A member's person (+0x70 once spawned); a person's team (+0xB8, its byte +4) against the
// hero's team byte, its place (+0x180, cm) and life state (+0x3DFC: 0 alive).
constexpr uintptr_t kMemberPerson = 0x70;
constexpr uintptr_t kHeroTeam = 0x3496774;
constexpr uintptr_t kTeam = 0xB8, kTeamId = 0x4, kPersonPlace = 0x180, kLife = 0x3DFC;
constexpr uintptr_t kSetAlarmFn = 0xA59240;  // (encounter, level): what ENSURE_ALARMED calls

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
std::atomic<int> g_readOk{-1}, g_writeOk{-1};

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
    g_readOk.store(read ? 1 : 0, std::memory_order_relaxed);
    g_writeOk.store(read && write ? 1 : 0, std::memory_order_relaxed);
    Log("fortress: the encounters' code %s; the alarm %s",
        read ? "found (alarm, rosters)" : "NOT found: fortresses are read without their garrisons",
        read && write ? "can be raised" : "can NOT be raised (its code was not found)");
}

// --- Shared between the threads -------------------------------------------------------------

std::atomic<bool> g_on{false};
std::mutex g_mutex;
Settings g_settings;               // under g_mutex
std::vector<std::string> g_lines;  // from the game thread (under g_mutex)

void Say(const std::string& line) {
    std::lock_guard lock(g_mutex);
    if (g_lines.size() < 4000) g_lines.push_back(line);
}

// --- The game thread's -------------------------------------------------------------------------

struct RosterSeen {
    uintptr_t roster = 0;
    uintptr_t encounter = 0;
    int alarm = -1;
    bool hostile = false;  // a member's person is not on the hero's team
    bool placed = false;
    float at[3] = {};
    int total = 0, undefeated = 0;
};

struct Reading {
    std::vector<fortress::View> forts;
    std::vector<RosterSeen> rosters;  // every live roster of every encounter, this reading
    std::map<uint64_t, std::vector<size_t>> garrison;  // fort key -> its hostile rosters
    int encounters = 0, encountersOdd = 0;
    bool encountersRead = false;
    float jin[3] = {};
};

occupation::LoadWatch g_watch;
Tracker g_tracker;
uint64_t g_nextRead = 0;
bool g_keyWas = false;
bool g_listDue = false;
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
        if (id != 0xFF && id != heroTeam) r->hostile = true;
        float at[3] = {};
        if (Copy(who + kPersonPlace, at, sizeof(at)) && at[0] > -1.0e8f && at[0] < 1.0e8f &&
            at[1] > -1.0e8f && at[1] < 1.0e8f && (!r->placed || Get<int32_t>(who + kLife, -1) == 0)) {
            std::memcpy(r->at, at, sizeof(at));
            r->placed = true;
        }
    }
}

void ReadEncounters(Reading* rd) {
    if (g_readOk.load(std::memory_order_relaxed) != 1) return;
    const uint8_t heroTeam = Get<uint8_t>(Base() + kHeroTeam, 0xFF);
    for (uint32_t id : {kEncounter, kDefendEncounter}) {
        for (uintptr_t enc : Objects(id)) {
            ++rd->encounters;
            const int32_t alarm = Get<int32_t>(enc + kEncAlarm, -100);
            const uintptr_t list = Get<uintptr_t>(enc + kEncRosters, 0);
            const int32_t count = Get<int32_t>(enc + kEncRosterCount, -1);
            if (alarm < 0 || alarm > 3 || count < 0 || count > kMostRosters || (count > 0 && !HeapLike(list))) {
                ++rd->encountersOdd;
                continue;
            }
            for (int i = 0; i < count; ++i) {
                const uintptr_t roster = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
                if (!HeapLike(roster) || Get<uintptr_t>(roster, 0) != Base() + kRosterVtable) continue;
                RosterSeen r;
                r.encounter = enc;
                r.alarm = alarm;
                ReadRoster(roster, heroTeam, &r);
                rd->rosters.push_back(r);
            }
        }
    }
    rd->encountersRead = true;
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

void Wave(const Settings& s, const Reading& rd, const Event& e, uint64_t now) {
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
        return;
    }
    if (garrison.empty()) {
        Say(std::string(head) + "NOT sent: no live Mongol group within " +
            std::to_string(static_cast<int>(s.radiusM)) + " m (its garrison unloaded or never seen)");
        return;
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

void List(const Reading& rd, const char* why) {
    char b[256];
    std::snprintf(b, sizeof(b),
                  "fortress: %s: Jin at (%.0f, %.0f, %.0f); %zu fortress(es) in range; %d encounters "
                  "read (%d odd), %zu live rosters",
                  why, rd.jin[0], rd.jin[1], rd.jin[2], rd.forts.size(), rd.encounters,
                  rd.encountersOdd, rd.rosters.size());
    Say(b);
    for (const View& v : rd.forts) {
        const auto it = g_tracker.forts.find(v.key);
        std::string extra;
        if (it != g_tracker.forts.end()) {
            const Counter& c = it->second.counter;
            if (c.active) extra = "; counter-attack under way, " + std::to_string(c.sent) + " wave(s) sent";
            if (c.held) extra = "; HELD this session";
            if (c.lost) extra = "; LOST this session";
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

}  // namespace

void NoteImage(bool gameplay, bool menu) {
    if (!g_on.load(std::memory_order_relaxed)) return;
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
    }
    if (g_watch.Update(now, jin, jin != 0, play, 5000)) {
        g_listDue = true;
        g_listWhy = "the fortresses near Jin after the load";
        g_nextRead = 0;
    }
    if (KeyPressed()) {
        g_listDue = true;
        g_listWhy = "the fortresses near Jin (Ctrl+F11)";
        g_nextRead = 0;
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
            " encounters do not read as expected (alarm 0..3, at most 64 rosters): the garrisons may "
            "be wrong");
    }
    Remember(rd);
    const std::vector<Event> events = g_tracker.Update(now, rd.forts, s);
    const bool listed = g_listDue;
    if (g_listDue) {
        g_listDue = false;
        List(rd, g_listWhy);
    }
    for (const Event& e : events) {
        const View* v = Find(rd, e.key);
        const std::string name = v ? Name(*v) : "fortress " + occupation::Hex64(e.key);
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
                Say("fortress: RE-OCCUPIED by the game: " + name);
                break;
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
                if (e.step == Step::Wave) {
                    Wave(s, rd, e, now);
                } else {
                    Say(std::string("fortress: counter-attack on ") + name + ": " + StepName(e.step) +
                        (e.step == Step::Held ? " (every wave beaten; spreading control is the next step)"
                                              : " (Jin left it under attack; the map is not changed in "
                                                "this slice)"));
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
    const std::string text = ReadText(dir + L"fortress.txt", &present);
    static std::string lastText = "?";
    static bool lastPresent = false;
    if (text != lastText || present != lastPresent) {
        int bad = 0;
        Settings s = Parse(text, present, &bad);
        if (present || lastPresent) {
            Log("fortress: fortress.txt %s; %d word(s) not understood%s", Describe(s).c_str(), bad,
                s.on ? "; Ctrl+F11 lists the fortresses near Jin" : "");
        }
        g_on.store(s.on, std::memory_order_relaxed);
        std::lock_guard lock(g_mutex);
        g_settings = std::move(s);
        lastText = text;
        lastPresent = present;
    }
    std::vector<std::string> lines;
    {
        std::lock_guard lock(g_mutex);
        lines.swap(g_lines);
    }
    for (const std::string& l : lines) Log("%s", l.c_str());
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
            const int32_t alarm = Get<int32_t>(enc + kEncAlarm, -100);
            const uintptr_t list = Get<uintptr_t>(enc + kEncRosters, 0);
            const int32_t count = Get<int32_t>(enc + kEncRosterCount, -1);
            if (alarm < 0 || alarm > 3 || count < 0 || count > kMostRosters || (count > 0 && !HeapLike(list))) {
                continue;
            }
            bool holds = false;
            for (int i = 0; i < count && !holds; ++i) {
                const uintptr_t roster = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
                if (!HeapLike(roster) || Get<uintptr_t>(roster, 0) != Base() + kRosterVtable) continue;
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

}  // namespace tsv::fortress
