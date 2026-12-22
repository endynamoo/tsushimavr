#include "game/ReinforceGame.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/FortressGame.h"
#include "game/Heat.h"
#include "game/Liberation.h"
#include "game/MoreEnemies.h"
#include "game/QuestsGame.h"
#include "game/Sneak.h"
#include "game/SneakNotice.h"
#include "game/SpawnSystem.h"
#include "game/SpiritGame.h"
#include "game/Territory.h"
#include "game/TerritoryGame.h"

namespace tsv::reinforce {
namespace {

namespace tt = territory;
constexpr const char* kTag = "relief";

// --- The control thread's settings ---------------------------------------------------------------

std::mutex g_mutex;
Settings g_settings;  // under g_mutex
std::atomic<bool> g_on{false};
std::atomic<bool> g_probe{false};
std::atomic<uint32_t> g_generation{0};

// --- Any thread's inputs -------------------------------------------------------------------------

std::atomic<int> g_straw{0};
std::atomic<int> g_legends{0};
std::atomic<float> g_muffled{0.0f};
std::atomic<float> g_rally{0.0f};
std::atomic<float> g_swiftS{0.0f};
std::atomic<int> g_deaths{0};  // the samurai's deaths (spirit::OnDeath), taken by the tick

// The book's moves (its listener may run on any thread): a fixed ring, taken by the tick.
struct Moved {
    uint64_t id = 0;
    tt::State from = tt::State::Occupied;
    tt::State to = tt::State::Occupied;
};
constexpr int kMostMoves = 32;
std::mutex g_movesLock;
Moved g_moves[kMostMoves];  // g_movesLock
int g_moveCount = 0;        // g_movesLock

// The heat left at places, and the verdicts (any thread reads them).
struct Kept {
    uint64_t id = 0;
    float heat = 0.0f;
    uint64_t ms = 0;
};
constexpr int kMostKept = 16;
struct KeptVerdict {
    uint64_t id = 0;
    Verdict v;
    uint64_t ms = 0;
};
constexpr int kMostVerdicts = 8;
std::mutex g_keptLock;
Kept g_kept[kMostKept];                   // g_keptLock
KeptVerdict g_verdicts[kMostVerdicts];    // g_keptLock
int g_nextVerdict = 0;                    // g_keptLock

void KeepHeat(uint64_t id, float heat, uint64_t ms) {
    std::lock_guard lock(g_keptLock);
    int slot = -1, oldest = 0;
    for (int i = 0; i < kMostKept; ++i) {
        if (g_kept[i].id == id) {
            slot = i;
            break;
        }
        if (g_kept[i].ms < g_kept[oldest].ms) oldest = i;
    }
    if (slot < 0) slot = oldest;
    g_kept[slot] = Kept{id, heat, ms ? ms : 1};
}

// --- The game thread's ---------------------------------------------------------------------------

Settings g_now;
uint32_t g_seenGeneration = ~0u;
uint64_t g_lastTickMs = 0;
uint64_t g_playMs = 0;      // play time (ms) counted only on ticks in play: the director's clock
uint64_t g_nextBookMs = 0;  // the book's places read again
uint64_t g_bookRevision = ~0ull;
uint64_t g_deathCursor = 0;
uint64_t g_nextAlarmMs = 0;
uint64_t g_nextSummaryMs = 0;
uint64_t g_jinUnknownSinceMs = 0;
bool g_liberationSaid = false;

// The book's places, copied (no strings) when it changes or every 2 s: the director's list.
struct Spot {
    uint64_t id = 0;
    float at[3] = {};
    tt::State state = tt::State::Occupied;
    tt::Kind kind = tt::Kind::Other;
    int fort = 0;
};
constexpr int kMostSpots = 160;
Spot g_spots[kMostSpots];
int g_spotCount = 0;

bool MongolHeld(tt::State s) { return s == tt::State::Occupied || s == tt::State::Clearing || s == tt::State::Lost; }

float FlatM(const float a[3], const float b[3]) { return liberation::FlatMeters(a[0], a[1], b[0], b[1]); }

const Spot* SpotOf(uint64_t id) {
    for (int i = 0; i < g_spotCount; ++i) {
        if (g_spots[i].id == id) return &g_spots[i];
    }
    return nullptr;
}

void ReadBook(uint64_t playMs) {
    const uint64_t rev = tt::Global().Revision();
    if (rev == g_bookRevision && playMs < g_nextBookMs) return;
    g_bookRevision = rev;
    g_nextBookMs = playMs + 2000;
    // The book's own copy (its strings too): at most twice a second's change, or every 2 s.
    const std::vector<tt::Place> book = tt::Global().Snapshot();
    g_spotCount = 0;
    for (const tt::Place& p : book) {
        if (g_spotCount >= kMostSpots) break;
        if (p.kind == tt::Kind::Other) continue;
        Spot& s = g_spots[g_spotCount++];
        s.id = p.id;
        s.at[0] = p.x;
        s.at[1] = p.y;
        s.at[2] = p.z;
        s.state = p.state;
        s.kind = p.kind;
        s.fort = p.fort;
    }
}

// The place's name for the log (the book's), into `out`.
const char* NameInto(uint64_t id, char* out, size_t size) {
    tt::Place p;
    if (tt::Global().Get(id, &p) && !p.name.empty()) {
        std::snprintf(out, size, "%s", p.name.c_str());
    } else {
        std::snprintf(out, size, "place 0x%llX", static_cast<unsigned long long>(id));
    }
    return out;
}

const char* KindWord(tt::Kind k) {
    switch (k) {
        case tt::Kind::Camp: return "camp";
        case tt::Kind::Village: return "village";
        case tt::Kind::Fortress: return "fortress";
        default: return "place";
    }
}

// --- The attempt -----------------------------------------------------------------------------------

constexpr int kMostMade = 48;
constexpr int kMostPulled = 8;
constexpr int kMakePerTick = 2;  // members asked a tick at most (the budget refills 4 a second)

struct Run {
    Attempt a;
    bool arrivalNoted = false;  // the territory told that relief arrived (Swift lost)
    char name[96] = "";
    tt::Kind kind = tt::Kind::Other;
    float at[3] = {};
    float heat = 0.0f;
    int alarm = -1;                  // the alarm that counts (AlarmHold.h): flaps under 1.5 s do not
    int64_t flapsSeen = -1;          // of the place's flaps so far (-1: before the attempt's first read)
    uint64_t flapSaidMs = 0;         // the "did not hold" line, at most one each 10 s
    int flapsUnsaid = 0;
    float approach[2] = {};          // the samurai from the place when the clock started
    uint64_t pulled[kMostPulled] = {};
    int pulledCount = 0;
    int pulledPeople = 0;
    PulledRosters pulledRosters;     // their rosters, followed until one's people stand at the place
    int pendAdd = 0, pendFar = 0;    // members still to make (b, c)
    int madeAdd = 0, madeFar = 0;
    int failed = 0;                  // members the game would not make
    uintptr_t made[kMostMade] = {};
    int madeCount = 0;
    int appeared = 0;
    int openKills = 0;
    float lastLoggedHeat = 0.0f;
    bool failSaid = false;
};
Run g_run;

// Whether `member` is one this attempt made (its relief, b and c).
bool MadeHere(uintptr_t member) {
    if (!member) return false;
    for (int i = 0; i < g_run.madeCount; ++i) {
        if (g_run.made[i] == member) return true;
    }
    return false;
}

void EndRun(const char* why, uint64_t now) {
    if (!g_run.a.active) return;
    KeepHeat(g_run.a.id, g_run.heat, now);
    Log("%s: %s: the attempt ends (%s): heat %.0f (peak %.0f), alarm peak %d, %d wave(s), %d relief asked (%d pulled, "
        "%d made, %d not made), spotted %d time(s), %d open kill(s)%s",
        kTag, g_run.name, why, static_cast<double>(g_run.heat), static_cast<double>(g_run.a.peakHeat), g_run.a.peakAlarm,
        g_run.a.waves, g_run.a.sent, g_run.pulledPeople, g_run.madeAdd + g_run.madeFar, g_run.failed, g_run.a.spotted,
        g_run.openKills, g_run.a.died ? "; the samurai died in it" : "");
    g_run = Run{};
}

void BeginRun(const Spot& s, float distM, uint64_t playMs) {
    g_run = Run{};
    g_run.a.id = s.id;
    g_run.a.active = true;
    g_run.a.beganMs = playMs;
    g_run.kind = s.kind;
    std::memcpy(g_run.at, s.at, sizeof(g_run.at));
    NameInto(s.id, g_run.name, sizeof(g_run.name));
    // Heat left from an earlier fight here carries over, cooled by the time since.
    g_run.heat = HeatOf(s.id);
    g_run.lastLoggedHeat = g_run.heat;
    int halves = 0, spotted = 0;
    sneak::TakeNoticed(&halves, &spotted);  // what was noticed before it was contested is not its
    sneak::TakeCalls();
    Log("%s: %s (%s, fort %d, %s) is %.0f m away: watching its heat (%.0f); no alarm, no relief%s", kTag, g_run.name,
        KindWord(s.kind), s.fort, tt::StateName(s.state), static_cast<double>(distM), static_cast<double>(g_run.heat),
        g_now.probe ? " (probe: logged only)" : "");
}

// The held places near the contested one not pulled yet, nearest first (at most kMostHeld), and
// the hostile people standing in each.
int HeldNear(const Spot** out, int* alive, float campM) {
    int n = 0;
    float dist[kMostHeld] = {};
    for (int i = 0; i < g_spotCount; ++i) {
        const Spot& s = g_spots[i];
        if (s.id == g_run.a.id || !MongolHeld(s.state)) continue;
        bool done = false;
        for (int k = 0; k < g_run.pulledCount; ++k) done = done || g_run.pulled[k] == s.id;
        if (done) continue;
        const float m = FlatM(s.at, g_run.at);
        if (m > g_now.heldM) continue;
        // Insert by distance (a short list).
        int at = n < kMostHeld ? n : kMostHeld;
        while (at > 0 && dist[at - 1] > m) --at;
        if (at >= kMostHeld) continue;
        for (int k = (n < kMostHeld ? n : kMostHeld - 1); k > at; --k) {
            out[k] = out[k - 1];
            dist[k] = dist[k - 1];
        }
        out[at] = &s;
        dist[at] = m;
        if (n < kMostHeld) ++n;
    }
    static enemies::HostileRoster found[16];
    for (int i = 0; i < n; ++i) {
        const int r = enemies::HostileRostersNear(out[i]->at, campM * 100.0f, found, 16);
        int people = 0;
        for (int k = 0; k < r; ++k) people += found[k].hostile > 0 ? found[k].hostile : 0;
        alive[i] = people;
    }
    return n;
}

struct Donors {
    int own = 0, farOnes = 0;
};
constexpr int kMostHosts = 16;
enemies::HostileRoster g_own[kMostHosts];
enemies::HostileRoster g_far[kMostHosts];

// The place's own live rosters (within `camp` m) and the far band's, on the side away from the
// approach first.
Donors FindDonors(float campM) {
    Donors d;
    static enemies::HostileRoster found[kMostHosts];
    const int n = enemies::HostileRostersNear(g_run.at, g_now.farM * 100.0f, found, kMostHosts);
    enemies::HostileRoster other[kMostHosts];
    int others = 0;
    for (int i = 0; i < n; ++i) {
        if (found[i].hostile <= 0 || !found[i].roster || !found[i].member) continue;
        const float m = FlatM(found[i].at, g_run.at);
        if (m <= campM) {
            if (d.own < kMostHosts) g_own[d.own++] = found[i];
        } else if (m >= g_now.farNearM) {
            const float dx = found[i].at[0] - g_run.at[0], dy = found[i].at[1] - g_run.at[1];
            if (AwaySide(dx, dy, g_run.approach[0], g_run.approach[1])) {
                if (d.farOnes < kMostHosts) g_far[d.farOnes++] = found[i];
            } else if (others < kMostHosts) {
                other[others++] = found[i];
            }
        }
    }
    // None on the far side: any side of the band.
    for (int i = 0; d.farOnes == 0 && i < others; ++i) g_far[d.farOnes++] = other[i];
    return d;
}

// One member of `h`'s roster, of its own kind, through the guarded caller. 1 made, 0 wait (a
// limit), -1 refused by the game.
int MakeOne(const enemies::HostileRoster& h, const char** why) {
    const uintptr_t entry = spawnsys::EntryOf(h.roster, h.member);
    if (!entry) {
        *why = "its roster's entry is gone";
        return -1;
    }
    spawnsys::Request r;
    r.caller = spawnsys::Caller::Relief;
    r.faction = spawnsys::Faction::Mongol;
    r.roster = h.roster;
    r.entry = entry;
    r.group = static_cast<uint32_t>(g_run.a.id & 0x7FFFFFFF) | 1u;
    spawnsys::Refusal no = spawnsys::Refusal::None;
    const uintptr_t m = spawnsys::Spawn(r, why, &no);
    if (m) {
        if (g_run.madeCount < kMostMade) g_run.made[g_run.madeCount++] = m;
        return 1;
    }
    return spawnsys::Limit(no) ? 0 : -1;
}

// The wave's members, a few a tick (b, then c).
void MakePending(float campM) {
    if (g_run.pendAdd <= 0 && g_run.pendFar <= 0) return;
    if (!spawnsys::Ready()) return;
    const Donors d = FindDonors(campM);
    if (g_run.pendAdd > 0 && d.own == 0) {
        Log("%s: %s: no live roster of its own to add %d to: they come from far out", kTag, g_run.name, g_run.pendAdd);
        g_run.pendFar += g_run.pendAdd;
        g_run.pendAdd = 0;
    }
    if (g_run.pendFar > 0 && d.farOnes == 0) {
        Log("%s: %s: no Mongol roster %.0f..%.0f m out: %d relief not made", kTag, g_run.name,
            static_cast<double>(g_now.farNearM), static_cast<double>(g_now.farM), g_run.pendFar);
        g_run.failed += g_run.pendFar;
        g_run.pendFar = 0;
    }
    int asked = 0, farMade = 0;
    int farFirst = -1;
    while (asked < kMakePerTick && (g_run.pendAdd > 0 || g_run.pendFar > 0)) {
        const bool own = g_run.pendAdd > 0;
        const int total = g_run.madeAdd + g_run.madeFar + g_run.failed;
        const enemies::HostileRoster& h = own ? g_own[total % d.own] : g_far[total % d.farOnes];
        const char* why = "";
        const int got = MakeOne(h, &why);
        ++asked;
        if (got == 0) break;  // a limit (the cap, the frame rate, the budget): the next tick
        int& pend = own ? g_run.pendAdd : g_run.pendFar;
        --pend;
        if (got > 0) {
            (own ? g_run.madeAdd : g_run.madeFar)++;
            if (!own) {
                ++farMade;
                if (farFirst < 0) farFirst = static_cast<int>(&h - g_far);
            }
        } else {
            ++g_run.failed;
            if (!g_run.failSaid) {
                g_run.failSaid = true;
                Log("%s: %s: a relief member not made (%s)", kTag, g_run.name, why);
            }
        }
    }
    // The far ones' encounter alarmed, so they walk in (the game's own AI).
    if (farMade > 0 && farFirst >= 0) {
        const fortress::AlarmResult r = fortress::RaiseAlarmNear(g_far[farFirst].at, 2000.0f, kAlarmed);
        Log("%s: %s: %d relief made %.0f m out (the far side), their encounter alarmed (%d raised, %d already)%s", kTag,
            g_run.name, farMade, static_cast<double>(FlatM(g_far[farFirst].at, g_run.at)), r.raised, r.already,
            r.ready ? "" : r.why);
    }
    if (g_run.pendAdd <= 0 && g_run.pendFar <= 0 && asked > 0) {
        Log("%s: %s: the wave's members are asked: %d added out of view, %d far out, %d not made in all "
            "(%d of ours alive or waiting, the cap %d)",
            kTag, g_run.name, g_run.madeAdd, g_run.madeFar, g_run.failed, spawnsys::CapCount(), spawnsys::Cap());
    }
}

// The rosters with a hostile person of the game's standing within `campM` m of `at`.
constexpr int kMostHere = 32;
int RostersAt(const float at[3], float campM, uintptr_t* out) {
    static enemies::HostileRoster found[kMostHere];
    const int n = enemies::HostileRostersNear(at, campM * 100.0f, found, kMostHere);
    for (int i = 0; i < n; ++i) out[i] = found[i].roster;
    return n;
}

// A held place pulled: its rosters followed to the contested one. Returns how many.
int FollowPulled(const float from[3], float campM) {
    uintptr_t theirs[kMostHere] = {}, here[kMostHere] = {};
    const int n = RostersAt(from, campM, theirs);
    const int h = RostersAt(g_run.at, campM, here);
    int followed = 0;
    for (int i = 0; i < n; ++i) followed += g_run.pulledRosters.Add(theirs[i], here, h) ? 1 : 0;
    return followed;
}

void SendWave(const Decision& d, float campM) {
    const Spot* held[kMostHeld] = {};
    int alive[kMostHeld] = {};
    const int n = g_now.pull ? HeldNear(held, alive, campM) : 0;
    const Donors donors = (g_now.bodies && (g_now.add || g_now.farOn)) ? FindDonors(campM) : Donors{};
    const Plan p = Split(d.size, alive, n, donors.own > 0, donors.farOnes > 0, g_now);
    char from[160] = "";
    size_t used = 0;
    int raised = 0, already = 0;
    for (int i = 0; i < n; ++i) {
        if (!p.pull[i]) continue;
        char nm[96];
        NameInto(held[i]->id, nm, sizeof(nm));
        const int w = std::snprintf(from + used, sizeof(from) - used, "%s%d from %s", used ? ", " : "", alive[i], nm);
        if (w > 0 && static_cast<size_t>(w) < sizeof(from) - used) used += static_cast<size_t>(w);
        if (g_run.pulledCount < kMostPulled) g_run.pulled[g_run.pulledCount++] = held[i]->id;
        if (!g_now.probe) {
            const fortress::AlarmResult r = fortress::RaiseAlarmNear(held[i]->at, campM * 100.0f, kAlarmed);
            raised += r.raised;
            already += r.already;
            if (r.raised + r.already > 0) {
                const int followed = FollowPulled(held[i]->at, campM);
                Log("%s: %s: %s is pulled: %d of its roster(s) followed (relief arrives when one of their people stands "
                    "within %.0f m of the place)%s",
                    kTag, g_run.name, nm, followed, static_cast<double>(campM),
                    followed ? "" : ": its people stand there already, or were not read: their arrival cannot be told");
            }
        }
    }
    g_run.pulledPeople += p.pulled;
    const int lost = d.size - p.pulled - p.add - p.fromFar;
    Log("%s: wave %d of %d at %s: %d wanted (heat %.0f, fort %d, party %d): %d by the alarm pull (%s; %d encounter(s) "
        "raised, %d already) + %d to add out of view + %d from far out%s%s",
        kTag, d.wave, MaxWaves(SpotOf(g_run.a.id) ? SpotOf(g_run.a.id)->fort : 0), g_run.name, d.size,
        static_cast<double>(g_run.heat), SpotOf(g_run.a.id) ? SpotOf(g_run.a.id)->fort : 0,
        heat::PartyWeight({g_straw.load(std::memory_order_relaxed), g_legends.load(std::memory_order_relaxed)}),
        p.pulled, p.places ? from : "no held place near fits", raised, already, p.add, p.fromFar,
        lost > 0 ? (g_now.bodies ? "; the rest has no source near" : "; the rest: no_bodies") : "",
        g_now.probe ? " (probe: logged only)" : "");
    if (lost > 0) g_run.failed += lost;
    if (!g_now.probe) {
        g_run.pendAdd += p.add;
        g_run.pendFar += p.fromFar;
    }
}

// The place fell: the verdicts, the banner, relief on the road released.
void Fell(uint64_t now) {
    const Verdict v = Judge(g_run.a, g_playMs, g_now);
    char text[64];
    VerdictText(v, text, sizeof(text));
    int released = 0, nearOnes = 0;
    for (int i = 0; i < g_run.madeCount; ++i) {
        spawnsys::Member m;
        if (!spawnsys::Record(g_run.made[i], &m)) continue;
        const bool onRoad = m.life != spawnsys::Life::Alive || !m.atKnown || FlatM(m.at, g_run.at) > g_now.fallM;
        if (!onRoad) {
            ++nearOnes;
            continue;
        }
        spawnsys::Release(g_run.made[i], "relief turned back: the place fell");
        ++released;
    }
    {
        std::lock_guard lock(g_keptLock);
        g_verdicts[g_nextVerdict] = KeptVerdict{g_run.a.id, v, now};
        g_nextVerdict = (g_nextVerdict + 1) % kMostVerdicts;
    }
    char arrived[64];
    if (g_run.a.arrivedMs) {
        std::snprintf(arrived, sizeof(arrived), "relief arrived %.0f s before the fall",
                      g_playMs > g_run.a.arrivedMs ? (g_playMs - g_run.a.arrivedMs) / 1000.0 : 0.0);
    } else {
        std::snprintf(arrived, sizeof(arrived), "no relief arrived");
    }
    Log("%s: %s FREED: %s (spotted %d time(s); %d wave(s), the first %s, %s; %s); heat peak %.0f; %d relief still on "
        "the road released, %d near left to the fight",
        kTag, g_run.name, text[0] ? text : "no verdict earned", g_run.a.spotted, g_run.a.waves,
        g_run.a.firstWaveMs ? "sent" : (g_run.a.clock ? "never sent" : "never due (no alarm)"), arrived,
        g_run.a.died ? "the samurai died in it" : "no death", static_cast<double>(g_run.a.peakHeat), released, nearOnes);
    if (text[0] && g_now.banner) {
        char body[200];
        std::snprintf(body, sizeof(body), "%s%s%s", v.unseen ? "Unseen: no one saw you. " : "",
                      v.swift ? "Swift: it fell before help came. " : "", v.unbroken ? "Unbroken: you never fell." : "");
        char title[64];
        std::snprintf(title, sizeof(title), "The %s is yours", KindWord(g_run.kind));
        quests::ShowAlert(kTag, title, body, 6000);
    }
    EndRun("it fell", now);
}

void OnJinDeath(spirit::DeathEvent e, uintptr_t /*jin*/) {
    if (e == spirit::DeathEvent::Died) g_deaths.fetch_add(1, std::memory_order_relaxed);
}

void ListenOnce() {
    static std::once_flag once;
    std::call_once(once, [] {
        tt::Global().Listen([](const tt::Change& c) {
            if (!g_on.load(std::memory_order_relaxed)) return;
            std::lock_guard lock(g_movesLock);
            if (g_moveCount < kMostMoves) g_moves[g_moveCount++] = Moved{c.id, c.from, c.to};
        });
        spirit::OnDeath(&OnJinDeath);
    });
}

// The gait for the heat (Sneak.h's, from the samurai's own speed).
heat::Gait GaitNow() {
    const sneak::Gait g = sneak::GaitOf(sneak::SpeedRead());
    return g == sneak::Gait::Sprint ? heat::Gait::Sprint : g == sneak::Gait::Run ? heat::Gait::Run : heat::Gait::Quiet;
}

// One tick (four times a second in play).
void StepAll(uint64_t now, uint64_t dtMs) {
    const liberation::Settings ls = tt::Current();
    if (!tt::On()) {
        if (!g_liberationSaid) {
            g_liberationSaid = true;
            Log("%s: liberation.txt is off: no places to watch (the director waits for the territory book)", kTag);
        }
        EndRun("liberation.txt off", now);
        return;
    }
    g_liberationSaid = false;
    ReadBook(g_playMs);
    float jin[3] = {};
    if (!tt::JinPlace(jin)) {
        if (!g_jinUnknownSinceMs) g_jinUnknownSinceMs = g_playMs ? g_playMs : 1;
        if (g_run.a.active && g_playMs - g_jinUnknownSinceMs > 2000) EndRun("the samurai's place is not known: a load", now);
        return;
    }
    g_jinUnknownSinceMs = 0;
    // The book's moves since the last tick: a fall ends the attempt with its verdicts.
    Moved moves[kMostMoves];
    int moveCount = 0;
    {
        std::lock_guard lock(g_movesLock);
        moveCount = g_moveCount;
        for (int i = 0; i < moveCount; ++i) moves[i] = g_moves[i];
        g_moveCount = 0;
    }
    for (int i = 0; i < moveCount; ++i) {
        for (int k = 0; k < g_spotCount; ++k) {
            if (g_spots[k].id == moves[i].id) g_spots[k].state = moves[i].to;  // the copy may be older than the move
        }
        if (!g_run.a.active || moves[i].id != g_run.a.id) continue;
        if (moves[i].to == tt::State::Freed) {
            Fell(now);
        } else if (moves[i].to == tt::State::Occupied && moves[i].from == tt::State::Clearing) {
            Log("%s: %s: the book put it back to occupied (a failed attempt): the director keeps its heat and clock", kTag,
                g_run.name);
        }
    }
    // The samurai's deaths.
    const int deaths = g_deaths.exchange(0, std::memory_order_relaxed);
    if (deaths > 0 && g_run.a.active) g_run.a.died = true;
    // The contested place: kept while within `leave` m and the Mongols'; else the nearest held one
    // within `clear` m.
    if (g_run.a.active) {
        const Spot* s = SpotOf(g_run.a.id);
        if (!s) {
            EndRun("it left the book", now);
        } else if (!MongolHeld(s->state)) {
            EndRun(tt::StateName(s->state), now);
        } else if (FlatM(s->at, jin) > ls.leaveM) {
            EndRun("the samurai left it", now);
        } else if (!g_run.a.clock && FlatM(s->at, jin) > ls.clearM) {
            // Not alarmed and the samurai is out of its reach: another held place in reach takes over.
            for (int i = 0; i < g_spotCount; ++i) {
                if (g_spots[i].id == s->id || !MongolHeld(g_spots[i].state)) continue;
                if (FlatM(g_spots[i].at, jin) <= ls.clearM) {
                    EndRun("the samurai moved on to another place", now);
                    break;
                }
            }
        }
    }
    if (!g_run.a.active) {
        const Spot* best = nullptr;
        float bestM = ls.clearM;
        for (int i = 0; i < g_spotCount; ++i) {
            if (!MongolHeld(g_spots[i].state)) continue;
            const float m = FlatM(g_spots[i].at, jin);
            if (m <= bestM) {
                bestM = m;
                best = &g_spots[i];
            }
        }
        if (!best) return;
        BeginRun(*best, bestM, g_playMs);
    }
    const Spot* place = SpotOf(g_run.a.id);
    const int fort = place ? place->fort : 0;
    const float distM = FlatM(g_run.at, jin);
    // The inputs.
    heat::Inputs in;
    in.dtS = static_cast<float>(dtMs) / 1000.0f;
    sneak::TakeNoticed(&in.halves, &in.spotted);
    in.horns = sneak::TakeCalls();
    in.filling = sneak::FillingWithin(500);
    in.inside = distM <= ls.campM;
    in.gait = GaitNow();
    in.party.straw = g_straw.load(std::memory_order_relaxed);
    in.party.legends = g_legends.load(std::memory_order_relaxed);
    in.alarm = g_run.alarm;
    if (g_playMs >= g_nextAlarmMs) {
        g_nextAlarmMs = g_playMs + 500;
        // The pulled places' people (no body of ours, so no Appeared note): arrived once one stands here.
        if (!g_run.a.arrivedMs && g_run.pulledRosters.count > 0) {
            uintptr_t here[kMostHere] = {};
            const int n = PulledHere(g_run.pulledRosters, here, RostersAt(g_run.at, ls.campM, here));
            if (NoteAppeared(g_run.a, n, g_playMs)) {
                g_run.arrivalNoted = true;
                territory::NoteReliefArrived(g_run.a.id);
                Log("%s: relief: the first of the pulled people stands within %.0f m of %s, %.0f s after the first wave: "
                    "relief arrived, Swift is lost",
                    kTag, static_cast<double>(ls.campM), g_run.name,
                    g_playMs > g_run.a.firstWaveMs ? (g_playMs - g_run.a.firstWaveMs) / 1000.0 : 0.0);
            }
        }
        // Shared with the territory's and fortress_react's verdicts: one read, one held level.
        const fortress::PlaceAlarmRead st = fortress::HeldAlarm(g_run.a.id, g_run.at, ls.campM * 100.0f);
        const uint64_t readMs = g_playMs > 0 ? g_playMs : 1;
        if (g_run.flapsSeen >= 0 && st.flaps > g_run.flapsSeen) {
            // The game put it back (AlarmHold.h: nobody there knows of the samurai): no heat, no
            // clock. One line each 10 s at most.
            if (g_run.flapSaidMs == 0 || readMs - g_run.flapSaidMs >= 10000) {
                Log("%s: %s: its alarm read %d for %.1f s, back to %d: held back, not counted (a change counts after "
                    "1.5 s up, 5 s down, 10 s unknown)%s",
                    kTag, g_run.name, st.flapLevel, static_cast<double>(st.flapMs) / 1000.0, st.read,
                    g_run.flapsUnsaid > 0 ? (" (+" + std::to_string(g_run.flapsUnsaid) + " more since the last line)").c_str()
                                          : "");
                g_run.flapSaidMs = readMs;
                g_run.flapsUnsaid = 0;
            } else {
                ++g_run.flapsUnsaid;
            }
        }
        g_run.flapsSeen = st.flaps;
        if (st.known && st.held != g_run.alarm) {
            in.alarmFrom = g_run.alarm;
            in.alarmTo = st.held;
            Log("%s: %s: its alarm %d -> %d (%s)%s", kTag, g_run.name, g_run.alarm, st.held,
                st.held >= kCritical ? "critical" : st.held >= kAlarmed ? "alarmed" : st.held == 1 ? "normal" : "quiet",
                st.held >= kAlarmed || g_run.alarm >= kAlarmed ? " (held)" : "");
            g_run.alarm = st.held;
        }
        in.alarm = g_run.alarm;
    }
    // Open kills: deaths near the place while an enemy near is aware of the samurai, or the place is
    // alarmed (Rescue.h's rule: a quiet kill nobody is aware of stays quiet).
    {
        spawnsys::Death dead[16];
        const int n = spawnsys::DeathsSince(&g_deathCursor, dead, 16);
        int nearPlace = 0;
        for (int i = 0; i < n; ++i) {
            if (spawnsys::Hostile(dead[i].faction) && FlatM(dead[i].at, g_run.at) <= ls.campM + 20.0f) ++nearPlace;
        }
        if (nearPlace > 0) {
            bool open = in.alarm >= kAlarmed;
            if (!open) {
                static debugtools::NearFoe foes[32];
                debugtools::FoeCount fc;
                const int k = debugtools::AllFoesNear(foes, 32, 3000.0f, &fc);
                for (int i = 0; i < k && !open; ++i) open = foes[i].aware;
            }
            if (open) {
                in.openKills = nearPlace;
                g_run.openKills += nearPlace;
            } else {
                Log("%s: %s: %d quiet kill(s): nobody near aware of the samurai, no heat", kTag, g_run.name, nearPlace);
            }
        }
    }
    g_run.a.spotted += in.spotted;
    if (in.spotted > 0) territory::NoteSpotted(g_run.a.id);  // the territory's verdict: Unseen lost
    heat::Perks perks;
    perks.muffled = g_muffled.load(std::memory_order_relaxed);
    perks.rally = g_rally.load(std::memory_order_relaxed);
    const heat::Result hr = heat::Step(g_run.heat, in, g_now.weights, perks);
    g_run.heat = hr.after;
    if (hr.Event() && std::fabs(hr.after - hr.before) >= 0.5f) {
        char why[160];
        heat::WhyText(hr.why, why, sizeof(why));
        Log("heat: %s %.0f -> %.0f (%s; spotted %d, halves %d, open kills %d, horn %d, alarm %d, party %d)", g_run.name,
            static_cast<double>(hr.before), static_cast<double>(hr.after), why, in.spotted, in.halves, in.openKills,
            in.horns, in.alarm, heat::PartyWeight(in.party));
        g_run.lastLoggedHeat = hr.after;
    }
    KeepHeat(g_run.a.id, g_run.heat, now);
    // The director.
    Obs o;
    o.alarm = in.alarm;
    o.heat = g_run.heat;
    o.fort = fort;
    o.partyWeight = heat::PartyWeight(in.party);
    o.swiftS = g_swiftS.load(std::memory_order_relaxed);
    o.nowMs = g_playMs;
    const Decision d = reinforce::Tick(g_run.a, o, g_now);
    switch (d.act) {
        case Act::StartClock:
            // The samurai's side now: the far relief comes from the other (Reinforce.h AwaySide).
            g_run.approach[0] = jin[0] - g_run.at[0];
            g_run.approach[1] = jin[1] - g_run.at[1];
            Log("%s: %s alarmed: first relief in %.0f s (%s; heat %.0f, fort %d, at most %d wave(s), %d in all)%s", kTag,
                g_run.name, static_cast<double>(d.delayS), d.why, static_cast<double>(g_run.heat), fort, MaxWaves(fort),
                g_now.most, g_now.probe ? " (probe)" : "");
            break;
        case Act::Wave:
            SendWave(d, ls.campM);
            break;
        case Act::Held:
            Log("%s: %s: a wave is due but waits: %s", kTag, g_run.name, d.why);
            break;
        case Act::Spent:
            Log("%s: %s: no more relief (%s; %d wave(s), %d asked)", kTag, g_run.name, d.why, g_run.a.waves, g_run.a.sent);
            break;
        case Act::None:
            break;
    }
    if (!g_now.probe) MakePending(ls.campM);
    // Relief members that appeared (the spawn system's notes). Only this attempt's own members count:
    // a note of a member released by an earlier attempt can still be in the inbox.
    {
        spawnsys::Note notes[16];
        const int n = spawnsys::TakeNotes(spawnsys::Caller::Relief, notes, 16);
        int fresh = 0;
        const spawnsys::Note* first = nullptr;
        for (int i = 0; i < n; ++i) {
            if (notes[i].event != spawnsys::Event::Appeared || !MadeHere(notes[i].member)) continue;
            if (!first) first = &notes[i];
            ++fresh;
        }
        g_run.appeared += fresh;
        // The first relief member in the world is the relief's arrival (Reinforce.h NoteAppeared): the
        // territory is told once (Swift lost). No timer: if none ever appears, relief never arrived.
        if (NoteAppeared(g_run.a, fresh, g_playMs)) {
            g_run.arrivalNoted = true;
            territory::NoteReliefArrived(g_run.a.id);
            // Where it stands, when the spawn system knew it (a note's spot is zero until it was seen).
            char where[48] = "";
            if (first && (first->at[0] != 0.0f || first->at[1] != 0.0f || first->at[2] != 0.0f)) {
                std::snprintf(where, sizeof(where), ", %.0f m from the place",
                              static_cast<double>(FlatM(first->at, g_run.at)));
            }
            Log("%s: relief: first member appeared at %s %.0f s after the alarm (%.0f s after the first wave%s): relief "
                "arrived, Swift is lost",
                kTag, g_run.name,
                g_run.a.clockMs && g_playMs > g_run.a.clockMs ? (g_playMs - g_run.a.clockMs) / 1000.0 : 0.0,
                g_playMs > g_run.a.firstWaveMs ? (g_playMs - g_run.a.firstWaveMs) / 1000.0 : 0.0, where);
        }
    }
    // The summary, every 10 s while contested.
    if (g_playMs >= g_nextSummaryMs) {
        g_nextSummaryMs = g_playMs + 10000;
        char clock[96];
        if (!g_run.a.clock) {
            std::snprintf(clock, sizeof(clock), "no clock (no alarm, no relief)");
        } else if (g_run.a.waves >= MaxWaves(fort)) {
            std::snprintf(clock, sizeof(clock), "every wave sent");
        } else {
            const double in_s = g_run.a.nextWaveMs > g_playMs ? (g_run.a.nextWaveMs - g_playMs) / 1000.0 : 0.0;
            std::snprintf(clock, sizeof(clock), "wave %d of %d in %.0f s", g_run.a.waves + 1, MaxWaves(fort), in_s);
        }
        Log("heat: %s %.0f at %.0f m (alarm %d; %s; relief %d of %d asked: %d pulled, %d made, %d appeared, %d to make; "
            "spotted %d, open kills %d)",
            g_run.name, static_cast<double>(g_run.heat), static_cast<double>(distM), g_run.alarm, clock, g_run.a.sent,
            g_now.most, g_run.pulledPeople, g_run.madeAdd + g_run.madeFar, g_run.appeared,
            g_run.pendAdd + g_run.pendFar, g_run.a.spotted, g_run.openKills);
    }
}

std::string Describe(const Settings& s) {
    char b[420];
    std::snprintf(b, sizeof(b),
                  "%s%s: first relief after %.0f s - heat/2 (at least %.0f), then every %.0f s while heat >= %.0f; the "
                  "clock at the alarm or heat %.0f; at most %d a wave, %d an attempt; sources: %s%s%s (held %.0f m, far "
                  "%.0f..%.0f m)%s%s",
                  s.on ? "ON" : "off", s.probe ? " (probe: logged only)" : "", static_cast<double>(s.delayS),
                  static_cast<double>(s.leastS), static_cast<double>(s.gapS), static_cast<double>(s.gapHeat),
                  static_cast<double>(s.startHeat), s.perWave, s.most, s.pull ? "a) the alarm pull " : "",
                  s.bodies && s.add ? "b) added out of view " : "", s.bodies && s.farOn ? "c) far out" : "",
                  static_cast<double>(s.heldM), static_cast<double>(s.farNearM), static_cast<double>(s.farM),
                  s.bodies ? "" : "; no_bodies", s.banner ? "" : "; no_banner");
    return b;
}

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    bool present = false;
    const std::string text = switches::SwitchText(dir, L"reinforce.txt", &present);
    static std::string lastText = "?";
    static bool lastPresent = false;
    if (text == lastText && present == lastPresent) return;
    int bad = 0;
    Settings s = Parse(text, present, &bad);
    if (present || lastPresent) {
        Log("%s: reinforce.txt %s; %d word(s) not understood%s", kTag, Describe(s).c_str(), bad,
            s.on && !s.probe ? "; the director sends the waves (the fixed waves step aside once the territory part reads "
                               "Directs)"
                             : "");
    }
    g_on.store(s.on, std::memory_order_relaxed);
    g_probe.store(s.probe, std::memory_order_relaxed);
    // WP1 and WP3 together: while the director sends the waves, the fixed counter waves step aside.
    fortress::HandOffWaves(s.on && !s.probe);
    {
        std::lock_guard lock(g_mutex);
        g_settings = s;
    }
    g_generation.fetch_add(1, std::memory_order_release);
    lastText = text;
    lastPresent = present;
}

void NoteImage(bool gameplay, bool /*menu*/) {
    if (!g_on.load(std::memory_order_relaxed)) {
        if (g_run.a.active) EndRun("reinforce.txt off", GetTickCount64());
        return;
    }
    ListenOnce();
    const uint32_t gen = g_generation.load(std::memory_order_acquire);
    if (gen != g_seenGeneration) {
        g_seenGeneration = gen;
        std::lock_guard lock(g_mutex);
        g_now = g_settings;
    }
    const uint64_t now = GetTickCount64();
    if (!gameplay) {
        g_lastTickMs = 0;  // the play clock stops (a menu, a cutscene)
        return;
    }
    if (g_lastTickMs && now - g_lastTickMs < 250) return;
    // The play clock: at most half a second a tick (a pause or a hitch is not play).
    const uint64_t dt = g_lastTickMs ? (now - g_lastTickMs > 500 ? 500 : now - g_lastTickMs) : 250;
    g_lastTickMs = now;
    g_playMs += dt;
    StepAll(now, dt);
}

bool Directs() { return g_on.load(std::memory_order_relaxed) && !g_probe.load(std::memory_order_relaxed); }

void SetParty(int straw, int legends) {
    g_straw.store(straw > 0 ? straw : 0, std::memory_order_relaxed);
    g_legends.store(legends > 0 ? legends : 0, std::memory_order_relaxed);
}

void SetPerks(float muffled, float rally, float swiftS) {
    g_muffled.store(heat::Clamp(muffled, 0.0f, 0.9f), std::memory_order_relaxed);
    g_rally.store(heat::Clamp(rally, 0.0f, 0.9f), std::memory_order_relaxed);
    g_swiftS.store(heat::Clamp(swiftS, 0.0f, 60.0f), std::memory_order_relaxed);
}

float HeatOf(uint64_t id) {
    if (!id) return 0.0f;
    std::lock_guard lock(g_keptLock);
    for (const Kept& k : g_kept) {
        if (k.id != id) continue;
        // Left heat cools at the default rate per second of real time since (2/s: 100 gone in 50 s
        // away; the plan's 30 min memory of a loud clear is WP1's book field).
        const double away = static_cast<double>(GetTickCount64() - k.ms) / 1000.0;
        const double left = static_cast<double>(k.heat) - 2.0 * away;
        return left > 0.0 ? static_cast<float>(left) : 0.0f;
    }
    return 0.0f;
}

bool VerdictFor(uint64_t id, Verdict* out) {
    std::lock_guard lock(g_keptLock);
    for (const KeptVerdict& k : g_verdicts) {
        if (k.id == id && k.ms) {
            if (out) *out = k.v;
            return true;
        }
    }
    return false;
}

namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "reinforce"; }
    std::wstring_view Switch() const override { return L"reinforce.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        reinforce::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        reinforce::NoteImage(c.gameplay, c.menu);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::reinforce
