#include "game/BrutePressGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/Broken.h"
#include "game/KanashibariGame.h"
#include "game/MoreAttackers.h"

// Build v1053.9.1110.1020.
namespace tsv::brutepress {
namespace {

// Pick(holder, kind) +0xA7B1F0 (static, 2026-12-17): the melee wave's update calls it for each of
// its attackers (+0xCCD2CD, kind 0: Melee) before it tells them anything. It picks his next attack
// (his brain +0x228) if he has none, and says whether he has one; not while he is staggered or
// downed (+0x6918F0). The ranged waves' update calls it only for the shooting role (+0xCCE78B), so
// a melee attacker told to attack there has nothing to attack with.
constexpr uintptr_t kPickAt = 0xA7B1F0;
constexpr uint8_t kPick[] = {0x4C, 0x8B, 0xC1, 0x44, 0x8B, 0xCA, 0x48, 0x8B, 0x49, 0x28, 0x48, 0x85, 0xC9, 0x74};
using PickFn = bool (*)(uintptr_t holder, int32_t kind);

constexpr uintptr_t kLocalHero = 0x34DBC30;
// A director, as RescueGame.cpp has it.
constexpr uintptr_t kTarget = 0x38, kMembers = 0x430, kMemberCount = 0x438, kStride = 0x90;
constexpr uintptr_t kRequest = 0xAB0, kTrainer = 0xD08, kDirectorWave = 0x448;
constexpr uintptr_t kHolder = 8, kRole = 0x10, kInstruction = 0x50;
constexpr int kMostMembers = 64;
// A person.
constexpr uintptr_t kPlace = 0x180, kDead = 0x3DFC, kArchetype = animal::kArchetype;
constexpr uintptr_t kMostGuard = 0x197C, kGuard = 0x1980;

uintptr_t g_base = 0;
bool g_pickReady = false;

std::mutex g_lock;  // the settings, the turns, the sums
Settings g_settings;
bool g_fileOn = false, g_said = false;
Turns g_turns;
std::atomic<uintptr_t> g_presser{0};

// The sums since the last line, under g_lock.
struct Sums {
    int looks = 0, waiting = 0, noOrder = 0, told = 0, attacking = 0;  // of heavy enemies
    double cm = 0.0;
    float least = 1.0e9f, most = 0.0f;
    int pressLooks = 0, lifted = 0, otherWave = 0;
    double pressCm = 0.0;
    int picked = 0, notPicked = 0;
};
Sums g_sums;
std::atomic<uint32_t> g_events[kEvents][kKinds] = {};
std::atomic<uint32_t> g_ranged[4] = {};
uint64_t g_lineMs = 0;  // the game's thread's

struct Member {
    uintptr_t at = 0, who = 0;
    int32_t archetype = -1, role = -1, order = -1;
    float cm = 0.0f;
    bool alive = false, broken = false;
};
struct View {
    Wave wave = Wave::None;
    int count = 0;
    Member heavy[kMostHeavies];
};

// No C++ objects in the functions with __try.
bool ReadDirector(uintptr_t director, View* v) {
    __try {
        const uintptr_t hero = *reinterpret_cast<const uintptr_t*>(g_base + kLocalHero);
        if (!hero || *reinterpret_cast<const uintptr_t*>(director + kTarget) != hero ||
            *reinterpret_cast<const int32_t*>(director + kRequest) != -1 ||
            *reinterpret_cast<const int32_t*>(director + kTrainer) != -1) {
            return false;
        }
        const uintptr_t members = *reinterpret_cast<const uintptr_t*>(director + kMembers);
        const int32_t n = *reinterpret_cast<const int32_t*>(director + kMemberCount);
        if (members < 0x10000 || n < 1 || n > kMostMembers) return false;
        const float* jin = reinterpret_cast<const float*>(hero + kPlace);
        for (int32_t i = 0; i < n && v->count < kMostHeavies; ++i) {
            const uintptr_t m = members + static_cast<uintptr_t>(i) * kStride;
            const uintptr_t who = *reinterpret_cast<const uintptr_t*>(m);
            const uintptr_t holder = *reinterpret_cast<const uintptr_t*>(m + kHolder);
            if (who < 0x10000 || holder < 0x10000) continue;
            const int32_t archetype = *reinterpret_cast<const int32_t*>(who + kArchetype);
            if (!Presses(archetype)) continue;
            Member& h = v->heavy[v->count++];
            h.at = m;
            h.who = who;
            h.archetype = archetype;
            h.role = *reinterpret_cast<const int32_t*>(m + kRole);
            h.order = *reinterpret_cast<const int32_t*>(holder + kInstruction);
            h.alive = *reinterpret_cast<const int32_t*>(who + kDead) == 0;
            const broken::Guard guard{*reinterpret_cast<const float*>(who + kMostGuard),
                                      *reinterpret_cast<const float*>(who + kGuard),
                                      *reinterpret_cast<const float*>(who + attackers::kHealth)};
            h.broken = broken::IsBroken(guard);
            const float* at = reinterpret_cast<const float*>(who + kPlace);
            const float dx = at[0] - jin[0], dy = at[1] - jin[1];
            h.cm = std::sqrt(dx * dx + dy * dy);
        }
        const uintptr_t wave = *reinterpret_cast<const uintptr_t*>(director + kDirectorWave);
        if (wave >= 0x10000) {
            const uintptr_t vt = *reinterpret_cast<const uintptr_t*>(wave) - g_base;
            v->wave = vt == attackers::kMeleeWaveVtable ? Wave::Melee
                      : vt == attackers::kArrowWaveVtable || vt == attackers::kSpecialWaveVtable
                          ? Wave::Ranged
                          : Wave::Other;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// As the game's own +0xAEB0EF writes it.
bool WriteRole(uintptr_t member, uintptr_t who) {
    __try {
        if (*reinterpret_cast<const uintptr_t*>(member) != who) return false;
        *reinterpret_cast<int32_t*>(member + kRole) = 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallPick(uintptr_t holder) {
    __try {
        return reinterpret_cast<PickFn>(g_base + kPickAt)(holder, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int32_t ArchetypeOf(uintptr_t person) {
    __try {
        return person >= 0x10000 ? *reinterpret_cast<const int32_t*>(person + kArchetype) : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    g_pickReady = std::memcmp(reinterpret_cast<const void*>(base + kPickAt), kPick, sizeof(kPick)) == 0;
    Log("brute press: the game's attack picker (+0x%llX) %s", static_cast<unsigned long long>(kPickAt),
        g_pickReady ? "found" : "NOT as expected: a brute does not press while archers shoot");
}

void SetSettings(bool fileOn, const Settings& settings) {
    std::lock_guard lock(g_lock);
    if (g_said && g_fileOn == fileOn && g_settings == settings) return;
    g_said = true;
    g_fileOn = fileOn;
    g_settings = settings;
    if (!fileOn || !settings.on) {
        Log("brute press: off (%s)", fileOn ? "press off in more_attackers.txt" : "no more_attackers.txt");
        return;
    }
    Log("brute press: ON: one heavy enemy within %.0f m at a time is always one of his wave's attackers, "
        "also while archers shoot and when he joined late; another one's turn after %.0f s; never with a "
        "broken guard",
        static_cast<double>(settings.rangeM), static_cast<double>(settings.turnS));
}

void OnDirector(uintptr_t director) {
    static thread_local View v;
    v = View{};
    if (!g_base || !ReadDirector(director, &v) || v.count == 0) return;
    const uint64_t now = GetTickCount64();
    bool changed = false, sayLift = false;
    uintptr_t presser = 0;
    float cm = 0.0f;
    int32_t archetype = -1;
    {
        std::lock_guard lock(g_lock);
        Settings s = g_settings;
        s.on = s.on && g_fileOn;
        for (int i = 0; i < v.count; ++i) {
            const Member& h = v.heavy[i];
            Heavy seen;
            seen.who = h.who;
            seen.seenMs = now;
            seen.cm = h.cm;
            seen.fit = h.alive && !h.broken && std::isfinite(h.cm) && !kanashibari::IsBound(h.who);
            g_turns.See(seen);
        }
        presser = g_turns.Update(now, s, &changed);
        g_presser.store(presser, std::memory_order_relaxed);
        for (int i = 0; i < v.count; ++i) {
            const Member& h = v.heavy[i];
            if (!h.alive || !std::isfinite(h.cm)) continue;
            ++g_sums.looks;
            g_sums.waiting += h.role == 2;
            g_sums.noOrder += h.role == 0 && h.order == 0;
            g_sums.told += h.order >= 1 && h.order <= 3;
            g_sums.attacking += h.order >= 4;
            g_sums.cm += h.cm;
            g_sums.least = h.cm < g_sums.least ? h.cm : g_sums.least;
            g_sums.most = h.cm > g_sums.most ? h.cm : g_sums.most;
            if (h.who != presser) continue;
            cm = h.cm;
            archetype = h.archetype;
            ++g_sums.pressLooks;
            g_sums.pressCm += h.cm;
            g_sums.otherWave += v.wave == Wave::Other || v.wave == Wave::None;
            if (Lifts(v.wave, h.role) && WriteRole(h.at, h.who)) {
                ++g_sums.lifted;
                static uint64_t said = 0;
                sayLift = now - said >= 2000;
                if (sayLift) said = now;
            }
        }
    }
    if (changed && archetype >= 0) {
        Log("brute press: %llX (%s) presses, %.1f m away", static_cast<unsigned long long>(presser),
            animal::Name(archetype), static_cast<double>(cm / 100.0f));
    }
    if (sayLift) {
        Log("brute press: %llX made an attacker of the %s wave (he was told to wait), %.1f m away",
            static_cast<unsigned long long>(presser), v.wave == Wave::Melee ? "melee" : "ranged",
            static_cast<double>(cm / 100.0f));
    }
}

bool PickInRangedWave(uintptr_t actor, uintptr_t holder) {
    if (!actor || actor != g_presser.load(std::memory_order_relaxed) || !g_pickReady) return false;
    const bool picked = CallPick(holder);
    std::lock_guard lock(g_lock);
    ++(picked ? g_sums.picked : g_sums.notPicked);
    return picked;
}

void Count(Event event, uintptr_t person) {
    const int32_t archetype = ArchetypeOf(person);
    if (!(animal::Flags(archetype) & animal::kPersonFlag)) return;
    g_events[static_cast<int>(event)][static_cast<int>(KindOf(archetype))].fetch_add(1, std::memory_order_relaxed);
}

void CountRanged(Ranged outcome) { g_ranged[static_cast<int>(outcome)].fetch_add(1, std::memory_order_relaxed); }

void OnImage(uint64_t now) {
    if (now - g_lineMs < 10000) return;
    g_lineMs = now;
    Sums s;
    {
        std::lock_guard lock(g_lock);
        s = g_sums;
        g_sums = Sums{};
    }
    uint32_t e[kEvents][kKinds], r[4], any = 0;
    for (int i = 0; i < kEvents; ++i) {
        for (int k = 0; k < kKinds; ++k) any += e[i][k] = g_events[i][k].exchange(0, std::memory_order_relaxed);
    }
    for (int i = 0; i < 4; ++i) r[i] = g_ranged[i].exchange(0, std::memory_order_relaxed);
    if (!any && s.looks == 0) return;
    const auto of = [&e](Event event, Kind k) { return e[static_cast<int>(event)][static_cast<int>(k)]; };
    Log("brute press: the last 10 s, brute/shield/light: attacks begun %u/%u/%u (updates at an attack's start step "
        "%u/%u/%u); sidesteps %u/%u/%u (asked "
        "%u/%u/%u, held back by kind %u/%u/%u); the game's own dodges %u/%u/%u",
        of(Event::Attack, Kind::Heavy), of(Event::Attack, Kind::Shield), of(Event::Attack, Kind::Light),
        of(Event::Try, Kind::Heavy), of(Event::Try, Kind::Shield), of(Event::Try, Kind::Light),
        of(Event::Sidestep, Kind::Heavy), of(Event::Sidestep, Kind::Shield), of(Event::Sidestep, Kind::Light),
        of(Event::Asked, Kind::Heavy), of(Event::Asked, Kind::Shield), of(Event::Asked, Kind::Light),
        of(Event::HeldBack, Kind::Heavy), of(Event::HeldBack, Kind::Shield), of(Event::HeldBack, Kind::Light),
        of(Event::GameDodge, Kind::Heavy), of(Event::GameDodge, Kind::Shield), of(Event::GameDodge, Kind::Light));
    if (s.looks > 0) {
        const double all = 100.0 / s.looks;
        Log("brute press: brutes kept %.1f m away (%.1f to %.1f): told to wait %.0f%%, an attacker with no order "
            "%.0f%%, told to attack or close in %.0f%%, in an attack %.0f%% of %d looks; the presser %.1f m away in "
            "%d looks: made an attacker %d time(s), in a wave of another kind or none %d; while archers shot: an "
            "attack picked %d, none %d",
            s.cm / s.looks / 100.0, static_cast<double>(s.least / 100.0f), static_cast<double>(s.most / 100.0f),
            s.waiting * all, s.noOrder * all, s.told * all, s.attacking * all, s.looks,
            s.pressLooks ? s.pressCm / s.pressLooks / 100.0 : 0.0, s.pressLooks, s.lifted, s.otherWave, s.picked,
            s.notPicked);
    }
    if (r[0] + r[1] + r[2] + r[3] > 0) {
        Log("brute press: melee attackers in ranged waves, the last 10 s: told to attack %u, to close in %u, left as "
            "told %u, not readable %u",
            r[0], r[1], r[2], r[3]);
    }
}

}  // namespace tsv::brutepress
