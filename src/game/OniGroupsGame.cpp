#include "game/OniGroupsGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/AnimalKind.h"
#include "game/IntroHorde.h"
#include "game/LegendsLooks.h"
#include "game/MoreEnemies.h"
#include "game/OniGroups.h"
#include "game/SpawnSystem.h"

// oni.txt's Oni groups (OniGroups.h has the rules and how a group is started).
namespace tsv::onigroups {
namespace {

constexpr uint64_t kLookMs = 250;
constexpr uint64_t kSummaryMs = 10000;
constexpr uint64_t kNoHostSayMs = 10000;
constexpr uint64_t kAskAgainMs = 30000;  // a kind refused by the spawn manager is asked again
constexpr int kMostHosts = 64;

std::mutex g_settingsLock;
Settings g_settings;
bool g_known = false;
std::atomic<uint32_t> g_version{0};

// The game thread's own.
uint32_t g_seenVersion = 0;
Settings g_now;
Groups g_groups;
uint32_t g_refused = 0;      // bit i: kind i refused by the spawn manager lately
uint32_t g_refusedSaid = 0;  // bit i: said in the log since the last load
uint64_t g_refusedAt = 0;
uint64_t g_lastLook = 0, g_lastSummary = 0, g_lastNoHost = 0;
uintptr_t g_lastJin = 0;
uint64_t g_started = 0, g_made = 0, g_appeared = 0, g_died = 0, g_never = 0;

bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
T Get(uintptr_t address, T fallback) {
    T value{};
    return Read(address, &value, sizeof(T)) ? value : fallback;
}

const char* KindText(uint64_t kind, char* buffer, size_t size) {
    if (const char* name = legends::GuessName(kind)) return name;
    std::snprintf(buffer, size, "0x%016llX", static_cast<unsigned long long>(kind));
    return buffer;
}

float FlatM(const float a[3], const float b[3]) {
    return std::hypot(a[0] - b[0], a[1] - b[1]) / 100.0f;
}

// The notes of the Oni members (appeared, died, never appeared), into their groups.
void TakeNotes(const float jinAt[3]) {
    spawnsys::Note notes[spawnsys::Inbox::kSize];
    const int n = spawnsys::TakeNotes(spawnsys::Caller::Oni, notes, spawnsys::Inbox::kSize);
    for (int i = 0; i < n; ++i) {
        const spawnsys::Note& e = notes[i];
        Group* g = g_groups.Find(e.group);
        if (e.event == spawnsys::Event::Appeared) {
            ++g_appeared;
            if (g) ++g->appeared;
            const int32_t a = Get<int32_t>(e.person + horde::kArchetype, -1);
            float at[3] = {};
            Read(e.person + horde::kPlace, at, sizeof(at));
            Log("%s: group %u: Oni %p appeared %.1f s after it was made: %s, %.0f health, %.0f m "
                "from Jin",
                kName, e.group, reinterpret_cast<void*>(e.person),
                static_cast<double>(e.ms - e.madeMs) / 1000.0, animal::Name(a),
                static_cast<double>(Get<float>(e.person + horde::kHealth, 0.0f)), FlatM(at, jinAt));
        } else if (e.event == spawnsys::Event::Died) {
            ++g_died;
            if (g) ++g->died;
            Log("%s: group %u: Oni %p is down (%d of %d down)", kName, e.group,
                reinterpret_cast<void*>(e.person), g ? g->died : 0, g ? g->made : 0);
        } else if (e.event == spawnsys::Event::NeverAppeared) {
            ++g_never;
            if (g) ++g->failures;
            Log("%s: group %u: an Oni member never appeared (retired in its roster; %d of %d for "
                "this group)",
                kName, e.group, g ? g->failures : 0, kMostFailures);
        }
    }
}

// Groups whose roster went, or that make no more and have none left, end.
void EndGroups(uint64_t now) {
    g_groups.ForEach([&](Group& g) {
        const bool live = spawnsys::IsRoster(g.roster);
        const int ours = spawnsys::Count(spawnsys::ByGroup(spawnsys::Caller::Oni, g.id));
        if (!Ended(g, live, ours, now)) return;
        Log("%s: group %u ended (%s): %d of %d made, %d appeared, %d down, %d never appeared; "
            "%.0f s",
            kName, g.id, live ? "none of its Oni left" : "its roster ended", g.made, g.wanted,
            g.appeared, g.died, g.failures, static_cast<double>(now - g.startMs) / 1000.0);
        g_groups.End(g.id);
    });
}

void TryStart(const float jinAt[3], const float eye[3], float yaw, uint64_t now) {
    if (!g_groups.StartDue(g_now, now)) return;
    static enemies::HostileRoster found[kMostHosts];  // large: not on the game's stack
    static Host hosts[kMostHosts];
    const int n = enemies::HostileRostersNear(jinAt, g_now.farM * 100.0f, found, kMostHosts);
    for (int i = 0; i < n; ++i) {
        Host& h = hosts[i];
        h = Host{};
        h.roster = found[i].roster;
        h.donor = found[i].member;
        h.distM = found[i].cm / 100.0f;
        h.hostile = found[i].hostile;
        h.hosting = g_groups.Hosting(found[i].roster);
        h.view = horde::SpotScore(found[i].at, eye, yaw);
        std::memcpy(h.at, found[i].at, sizeof(h.at));
    }
    const int best = ChooseHost(hosts, n, g_now.nearM, g_now.farM);
    if (best < 0) {
        if (now - g_lastNoHost >= kNoHostSayMs) {
            g_lastNoHost = now;
            int inBand = 0, hosting = 0;
            for (int i = 0; i < n; ++i) {
                inBand += hosts[i].distM >= g_now.nearM && hosts[i].distM <= g_now.farM ? 1 : 0;
                hosting += hosts[i].hosting ? 1 : 0;
            }
            Log("%s: a group is due, but no host: %d hostile roster(s) of the game's within %.0f m, "
                "%d between %.0f and %.0f m, %d hosting a group already (waiting for Mongols near)",
                kName, n, static_cast<double>(g_now.farM), inBand, static_cast<double>(g_now.nearM),
                static_cast<double>(g_now.farM), hosting);
        }
        return;
    }
    Group* g = g_groups.Start(hosts[best], g_now.size, now);
    if (!g) return;
    ++g_started;
    const Host& h = hosts[best];
    Log("%s: group %u starts: %d Oni in roster %p (the host: %d Mongol(s) of the game's, the "
        "nearest %.0f m from Jin, %s); %d group(s) live of %d",
        kName, g->id, g->wanted, reinterpret_cast<void*>(h.roster), h.hostile,
        static_cast<double>(h.distM),
        h.view >= 2.0f ? "out of view" : (h.view >= 1.0f ? "far, in view" : "near, in view"),
        g_groups.Live(), g_now.groups);
}

void Fill(uint64_t now) {
    if (g_refused && now - g_refusedAt >= kAskAgainMs) g_refused = 0;
    int batchLeft = kFillBatch;
    g_groups.ForEach([&](Group& g) {
        if (batchLeft <= 0 || !FillDue(g, now)) return;
        g.lastMakeMs = now;
        const uintptr_t entry = spawnsys::EntryOf(g.roster, g.donor);
        if (!entry) {
            g.stopped = true;
            Log("%s: group %u: its host's entry is gone: no more Oni for it (%d made)", kName, g.id,
                g.made);
            return;
        }
        int k = g.wanted - g.made;
        if (k > batchLeft) k = batchLeft;
        for (int j = 0; j < k; ++j) {
            const int which = NextKind(&g.nextKind, g_now.kindCount, g_refused);
            if (which < 0) {
                g.stopped = g.made == 0 ? true : g.stopped;
                Log("%s: group %u: the spawn manager refuses every Oni kind now (%d made): %s",
                    kName, g.id, g.made,
                    g.made == 0 ? "the group gives up" : "asked again in 30 s");
                return;
            }
            spawnsys::Request r;
            r.caller = spawnsys::Caller::Oni;
            r.faction = spawnsys::Faction::Oni;
            r.roster = g.roster;
            r.entry = entry;
            r.kind = g_now.kinds[which];
            r.group = g.id;
            const char* why = "";
            spawnsys::Refusal no = spawnsys::Refusal::None;
            const uintptr_t member = spawnsys::Spawn(r, &why, &no);
            char hex[24];
            if (member) {
                ++g.made;
                ++g_made;
                --batchLeft;
                Log("%s: group %u: made %s (%d of %d)", kName, g.id,
                    KindText(r.kind, hex, sizeof(hex)), g.made, g.wanted);
                continue;
            }
            if (no == spawnsys::Refusal::MayNot || no == spawnsys::Refusal::ForeignKind) {
                if (!g_refused) g_refusedAt = now;
                g_refused |= 1u << which;
                if (!(g_refusedSaid & (1u << which))) {
                    g_refusedSaid |= 1u << which;
                    Log("%s: %s not made: %s (the other kinds go on)", kName,
                        KindText(r.kind, hex, sizeof(hex)), why);
                }
                continue;
            }
            if (spawnsys::Limit(no)) return;  // a wait: the next look tries again
            ++g.failures;
            Log("%s: group %u: %s not made: %s (%d of %d)", kName, g.id,
                KindText(r.kind, hex, sizeof(hex)), why, g.failures, kMostFailures);
            return;
        }
    });
}

void Summary(uint64_t now) {
    int filling = 0;
    g_groups.ForEach([&](Group& g) { filling += Filling(g, now) ? 1 : 0; });
    const spawnsys::Filter oni = spawnsys::ByCaller(spawnsys::Caller::Oni);
    const uint64_t last = g_groups.lastStartMs();
    const double next = last && now - last < g_now.everyMs
                            ? static_cast<double>(g_now.everyMs - (now - last)) / 1000.0
                            : 0.0;
    Log("%s: %d group(s) live of %d (%d filling); Oni %d alive, %d waiting; %llu started, %llu "
        "made, %llu appeared, %llu down, %llu never appeared; the next may start in %.0f s",
        kName, g_groups.Live(), g_now.groups, filling, spawnsys::AliveCount(oni),
        spawnsys::Count(oni) - spawnsys::AliveCount(oni), static_cast<unsigned long long>(g_started),
        static_cast<unsigned long long>(g_made), static_cast<unsigned long long>(g_appeared),
        static_cast<unsigned long long>(g_died), static_cast<unsigned long long>(g_never), next);
}

}  // namespace

void SetSettings(bool exists, const std::string& text) {
    int bad = 0;
    const Settings s = ParseFile(exists, text.c_str(), &bad);
    {
        std::lock_guard lock(g_settingsLock);
        if (g_known && Same(s, g_settings)) return;
        g_known = true;
        g_settings = s;
    }
    g_version.fetch_add(1, std::memory_order_release);
    if (!s.on) {
        Log("%s: oni.txt %s: no Oni groups (those made stay with their rosters)", kName,
            exists ? "says off" : "not there");
        return;
    }
    legends::GuessName(0);  // the dictionary made here, on the control thread, not the game's
    char kinds[256] = "";
    size_t at = 0;
    for (int i = 0; i < s.kindCount; ++i) {
        char hex[24];
        const int w = std::snprintf(kinds + at, sizeof(kinds) - at, "%s%s", i ? ", " : "",
                                    KindText(s.kinds[i], hex, sizeof(hex)));
        if (w < 0 || static_cast<size_t>(w) >= sizeof(kinds) - at) break;
        at += static_cast<size_t>(w);
    }
    Log("%s: oni.txt there: ON, up to %d Oni group(s) at once, %d Oni each, one every %.0f s, "
        "started %.0f to %.0f m from Jin in a hostile roster of the game's; kinds %s%s",
        kName, s.groups, s.size, s.everyMs / 1000.0, static_cast<double>(s.nearM),
        static_cast<double>(s.farM), at ? kinds : "none",
        bad ? "; some words not understood (ignored)" : "");
}

void Tick(const float eye[3], float yaw, bool playing) {
    const uint32_t version = g_version.load(std::memory_order_acquire);
    if (version != g_seenVersion) {
        std::lock_guard lock(g_settingsLock);
        g_seenVersion = version;
        if (!g_settings.on && g_now.on) g_groups.Clear();
        g_now = g_settings;
    }
    if (!g_now.on || !playing || !spawnsys::Ready()) return;
    const uint64_t now = GetTickCount64();
    if (now - g_lastLook < kLookMs) return;
    g_lastLook = now;
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const uintptr_t jin = Get<uintptr_t>(base + horde::kLocalHero, 0);
    float jinAt[3] = {};
    const uintptr_t vt = Get<uintptr_t>(jin, 0);
    if (!jin || vt != base + animal::kHeroVtable || !Read(jin + horde::kPlace, jinAt, sizeof(jinAt)) ||
        !std::isfinite(jinAt[0])) {
        return;
    }
    if (jin != g_lastJin) {
        // A load: the groups' rosters are the old world's; the next starts at once.
        if (g_lastJin && g_groups.Live()) {
            Log("%s: a load: %d group(s) forgotten", kName, g_groups.Live());
        }
        g_lastJin = jin;
        g_groups.Clear();
        g_refused = 0;
        g_refusedSaid = 0;
    }
    TakeNotes(jinAt);
    EndGroups(now);
    // Not in the story's big battles (intro_horde.txt's): those are the horde's.
    if (!enemies::HordeBigBattle()) {
        TryStart(jinAt, eye, yaw, now);
        Fill(now);
    }
    if (now - g_lastSummary >= kSummaryMs) {
        g_lastSummary = now;
        Summary(now);
    }
}

}  // namespace tsv::onigroups
