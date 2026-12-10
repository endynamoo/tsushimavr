#include "game/RescueGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "feature/Feature.h"
#include "game/FortressGame.h"
#include "game/MoreAttackers.h"
#include "game/RealHit.h"

// The rescue's game side (RescueGame.h, docs/RESCUE-AGGRESSION.md). Build v1053.9.1110.1020.
namespace tsv::rescue {
namespace {

// The melee wave's scheduler (+0xCCCF70), its second loop over the sorted members: at +0xCCD3E0
// `mov rsi,[rdi-8]` (the holder), `mov r13,[rdi-0x10]` (the actor), `mov eax,[rsi+0x50]` (his
// instruction), 4 and 6 skipped, `cmp dword [rdi],0` (role 0 only), then at +0xCCD40D the cap:
// `cmp r12d,[r15+0x708]; jge` and `cmp dword [rdi+8],0x7FFFFFFF` (an attack picked). At +0xCCD481
// the game's "attack now": `mov edx,3; mov rcx,rsi; call SetInstruction; mov rax,[r15]; inc r12d;
// mov rdx,r13; mov rcx,r15; call [rax+0xC0]; jmp` (the next member).
constexpr uintptr_t kLoopAt = 0xCCD3E0;
constexpr uint8_t kLoop[] = {0x48, 0x8B, 0x77, 0xF8, 0x4C, 0x8B, 0x6F, 0xF0, 0x8B, 0x46, 0x50, 0x83,
                             0xF8, 0x04, 0x75, 0x08, 0x41, 0xFF, 0xC4, 0xE9, 0xE3, 0x00, 0x00, 0x00,
                             0x83, 0xF8, 0x06, 0x0F, 0x84, 0xDA, 0x00, 0x00, 0x00, 0x83, 0x3F, 0x00,
                             0x74, 0x07, 0x33, 0xD2, 0xE9, 0xC6, 0x00, 0x00, 0x00};
constexpr uintptr_t kCapAt = 0xCCD40D;
constexpr uint8_t kCap[] = {0x45, 0x3B, 0xA7, 0x08, 0x07, 0x00, 0x00, 0x0F, 0x8D, 0x88, 0x00,
                            0x00, 0x00, 0x81, 0x7F, 0x08, 0xFF, 0xFF, 0xFF, 0x7F};
constexpr uintptr_t kTellNowAt = 0xCCD481;
constexpr uint8_t kTellNow[] = {0xBA, 0x03, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xCE, 0xE8, 0xF2, 0x6D,
                                0xDB, 0xFF, 0x49, 0x8B, 0x07, 0x41, 0xFF, 0xC4, 0x49, 0x8B, 0xD5,
                                0x49, 0x8B, 0xCF, 0xFF, 0x90, 0xC0, 0x00, 0x00, 0x00, 0xEB};
// The director's update: `mov rcx,rsi; call +0xAF5700` (which sets melee waves itself, at
// +0xAF652B), an 8-byte nop at +0xAEEE78, then the wave loop `mov rbx,[rsi+0x448]`. rsi the
// director.
constexpr uintptr_t kDirectorCodeAt = 0xAEEE70, kDirectorHookAt = 0xAEEE78;
constexpr uint8_t kDirectorCode[] = {0x48, 0x8B, 0xCE, 0xE8, 0x88, 0x68, 0x00, 0x00, 0x0F, 0x1F, 0x84, 0x00,
                                     0x00, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x9E, 0x48, 0x04, 0x00, 0x00};

constexpr uintptr_t kLocalHero = 0x34DBC30;
// A director: its target, members (0x90 each: +0 the actor, +8 his holder, +0x10 his role), a
// pending request's kind and a trainer's (-1 for none), its wave.
constexpr uintptr_t kTarget = 0x38, kMembers = 0x430, kMemberCount = 0x438, kStride = 0x90;
constexpr uintptr_t kRequest = 0xAB0, kTrainer = 0xD08, kDirectorWave = 0x448;
constexpr int kMostMembers = 64;
// A melee wave's attack list (+0x718 data, +0x720 count), and the wave vtables.
constexpr uintptr_t kWaveList = 0x718, kWaveListCount = 0x720;
constexpr uintptr_t kMeleeVtable = attackers::kMeleeWaveVtable;
constexpr uintptr_t kArrowVtable = attackers::kArrowWaveVtable;
constexpr uintptr_t kSpecialVtable = attackers::kSpecialWaveVtable;
// A person: his melee brain, its first holder (the one the waves tell), the instruction; health.
constexpr uintptr_t kBrain = 0xA58, kBrainHolders = 0x190, kInstruction = 0x50;
constexpr uintptr_t kHealth = 0x1974;
constexpr int kMostFoes = 32;

uintptr_t g_base = 0;
bool g_waveHook = false;
safetyhook::MidHook g_capHook, g_directorHook;

// The control thread's settings.
std::mutex g_settingsLock;
Settings g_settings;
std::atomic<bool> g_on{false};
bool g_said = false;
Settings g_saidSettings;
bool g_saidOn = false;

// The kill's rescuers, for the AI thread's hooks. Written by the game thread with g_active false.
std::atomic<bool> g_active{false};
std::atomic<uint32_t> g_generation{0};
std::atomic<int> g_count{0};
std::atomic<uintptr_t> g_who[kMostRescuers] = {};
std::atomic<uint32_t> g_told{0};  // bit i: rescuer i was told to attack by the cap hook

// The AI thread's directors given a wave in this kill, and what was done, for the game thread's
// lines.
struct DirectorNote {
    uintptr_t director = 0;
    Wave wave = Wave::None;
    int attackers = 0;  // the wave's attackers before
    int added = 0;      // rescuers added
    bool set = false;   // a melee wave was set
};
std::mutex g_dirLock;
uint32_t g_dirGeneration = 0;
uintptr_t g_handled[kMostDirectors] = {};
int g_handledCount = 0;
DirectorNote g_notes[kMostDirectors];
int g_noteCount = 0, g_notesTaken = 0;

// The game thread's own.
Window g_window;
Hits g_hits;
Foe g_rescuers[kMostRescuers];
int g_rescuerCount = 0;
uint32_t g_toldSaid = 0;
uint32_t g_began = 0;  // bit i: rescuer i was seen in an attack (instruction 4)
uint64_t g_lastHitMs = 0;
bool g_wasInMove = false;
int g_alarmsRaised = 0;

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

bool Matches(uintptr_t offset, const uint8_t* bytes, size_t size) {
    return std::memcmp(reinterpret_cast<const void*>(g_base + offset), bytes, size) == 0;
}

int RescuerIndex(uintptr_t actor) {
    if (!actor) return -1;
    const int n = g_count.load(std::memory_order_relaxed);
    for (int i = 0; i < n && i < kMostRescuers; ++i) {
        if (g_who[i].load(std::memory_order_relaxed) == actor) return i;
    }
    return -1;
}

// At +0xCCD40D (the AI thread): a rescuer who is a role-0 attacker goes to the game's "attack
// now", past the wave's cap and gap.
void OnCap(SafetyHookContext& ctx) {
    if (!g_active.load(std::memory_order_acquire)) return;
    const int i = RescuerIndex(ctx.r13);
    if (i < 0) return;
    int32_t ready = 0;
    if (!Read(ctx.rdi + 8, &ready, sizeof(ready))) return;
    if (!TellNow(true, static_cast<int32_t>(ctx.rax), ready)) return;
    g_told.fetch_or(1u << i, std::memory_order_relaxed);
    ctx.rip = g_base + kTellNowAt;
}

// The director's state the rescue reads: it fights Jin with no request and no trainer, its
// members' actors, its wave's kind and attackers. No C++ objects here (__try).
struct DirectorView {
    int members = 0;
    uintptr_t actors[kMostMembers] = {};
    Wave wave = Wave::None;
    int attackers = 0;
    uintptr_t list[attackers::kMostCrowd] = {};
};
bool ReadDirector(uintptr_t director, DirectorView* v) {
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
        v->members = n;
        for (int32_t i = 0; i < n; ++i) {
            v->actors[i] = *reinterpret_cast<const uintptr_t*>(members + static_cast<uintptr_t>(i) * kStride);
        }
        const uintptr_t wave = *reinterpret_cast<const uintptr_t*>(director + kDirectorWave);
        v->wave = Wave::None;
        v->attackers = 0;
        if (wave >= 0x10000) {
            const uintptr_t vt = *reinterpret_cast<const uintptr_t*>(wave);
            if (vt == g_base + kMeleeVtable) {
                v->wave = Wave::Melee;
                const uintptr_t data = *reinterpret_cast<const uintptr_t*>(wave + kWaveList);
                const int32_t count = *reinterpret_cast<const int32_t*>(wave + kWaveListCount);
                if (count < 0 || count > attackers::kMostCrowd || (count > 0 && data < 0x10000)) {
                    return false;
                }
                for (int32_t i = 0; i < count; ++i) {
                    v->list[i] = reinterpret_cast<const uintptr_t*>(data)[i];
                }
                v->attackers = count;
            } else if (vt == g_base + kArrowVtable || vt == g_base + kSpecialVtable) {
                v->wave = Wave::Ranged;
            } else {
                v->wave = Wave::Other;
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Under g_dirLock: this director was seen in this kill.
bool Handled(uintptr_t director, uint32_t generation) {
    if (g_dirGeneration != generation) {
        g_dirGeneration = generation;
        g_handledCount = 0;
        g_noteCount = 0;
        g_notesTaken = 0;
    }
    for (int i = 0; i < g_handledCount; ++i) {
        if (g_handled[i] == director) return true;
    }
    return g_handledCount >= kMostDirectors;
}

void Note(uintptr_t director, const DirectorNote& note) {
    if (g_handledCount < kMostDirectors) g_handled[g_handledCount++] = director;
    if (g_noteCount < kMostDirectors) g_notes[g_noteCount++] = note;
}

// At +0xAEEE78 (the AI thread, the director's update, where the game sets melee waves itself): a
// director that fights Jin and holds rescuers gets a melee wave with them as attackers, once a
// kill.
void OnDirector(SafetyHookContext& ctx) {
    if (!g_active.load(std::memory_order_acquire)) return;
    const uintptr_t director = ctx.rsi;
    const uint32_t generation = g_generation.load(std::memory_order_relaxed);
    {
        std::lock_guard lock(g_dirLock);
        if (Handled(director, generation)) return;
    }
    static thread_local DirectorView v;
    v = DirectorView{};
    if (!ReadDirector(director, &v)) return;  // not (yet) against Jin: asked again next update
    uintptr_t here[kMostRescuers] = {};
    int found = 0;
    const int n = g_count.load(std::memory_order_relaxed);
    for (int i = 0; i < n && i < kMostRescuers; ++i) {
        const uintptr_t who = g_who[i].load(std::memory_order_relaxed);
        for (int k = 0; k < v.members && who; ++k) {
            if (v.actors[k] == who) {
                here[found++] = who;
                break;
            }
        }
    }
    DirectorNote note{director, v.wave, v.attackers, 0, false};
    if (found == 0) {
        std::lock_guard lock(g_dirLock);
        if (!Handled(director, generation)) {
            if (g_handledCount < kMostDirectors) g_handled[g_handledCount++] = director;
        }
        return;
    }
    uintptr_t list[attackers::kMostCrowd] = {};
    std::memcpy(list, v.list, sizeof(uintptr_t) * static_cast<size_t>(v.attackers));
    const int total = attackers::TopUp(list, v.attackers, attackers::kMostCrowd, here, found,
                                       attackers::kMostCrowd);
    note.added = total - v.attackers;
    if (v.wave != Wave::Melee) {
        // A ranged wave or none: the new melee wave has the rescuers only (the archers' turn
        // comes with the next wave).
        note.added = found;
    }
    {
        std::lock_guard lock(g_dirLock);
        if (Handled(director, generation)) return;
        if (!SetsWave(v.wave, note.added) || !g_waveHook) {
            Note(director, note);
            return;
        }
        note.set = true;
        Note(director, note);
    }
    if (v.wave == Wave::Melee) {
        attackers::RescueWave(director, list, total);
    } else {
        attackers::RescueWave(director, here, found);
    }
}

const char* WaveName(Wave w) {
    switch (w) {
        case Wave::None: return "none";
        case Wave::Melee: return "a melee wave";
        case Wave::Ranged: return "a ranged wave";
        case Wave::Other: return "another kind (left to the script)";
    }
    return "?";
}

void Join(const uintptr_t* who, int n, char* out, size_t size) {
    size_t used = 0;
    out[0] = 0;
    for (int i = 0; i < n && used + 1 < size; ++i) {
        const int w = std::snprintf(out + used, size - used, "%s%llX", i ? ", " : "",
                                    static_cast<unsigned long long>(who[i]));
        if (w < 0) break;
        used += static_cast<size_t>(w) < size - used ? static_cast<size_t>(w) : size - used - 1;
    }
}

int32_t InstructionOf(uintptr_t person) {
    const uintptr_t brain = Get<uintptr_t>(person + kBrain, 0);
    const uintptr_t holders = brain ? Get<uintptr_t>(brain + kBrainHolders, 0) : 0;
    const uintptr_t holder = holders ? Get<uintptr_t>(holders, 0) : 0;
    return holder ? Get<int32_t>(holder + kInstruction, -1) : -1;
}

float HealthOf(uintptr_t person) { return person ? Get<float>(person + kHealth, -1.0f) : -1.0f; }

void Summary(uint64_t now) {
    int told = 0, began = 0;
    for (int i = 0; i < g_rescuerCount; ++i) {
        told += (g_told.load(std::memory_order_relaxed) >> i) & 1u;
        began += (g_began >> i) & 1u;
    }
    const char* name = KillName(g_window.kind());
    Log("rescue: the %s of %llX is over (%.1f s with the tail): %d of %d rescuers told to attack "
        "past the cap, %d began an attack; Jin hit %d time(s) (health %.1f -> %.1f)%s",
        name ? name : "kill", static_cast<unsigned long long>(g_window.victim()),
        static_cast<double>(now - g_window.startMs()) / 1000.0, told, g_rescuerCount, began,
        g_hits.hits(), static_cast<double>(g_hits.first()), static_cast<double>(g_hits.last()),
        g_alarmsRaised > 0 ? "; their encounters alarmed" : "");
}

void Start(const Settings& s, uintptr_t jin) {
    g_active.store(false, std::memory_order_release);
    debugtools::NearFoe seen[kMostFoes];
    debugtools::FoeCount fc;
    const int n = debugtools::AllFoesNear(seen, kMostFoes, s.rangeM * 100.0f, &fc);
    Foe foes[kMostFoes];
    bool anyAware = false;
    for (int i = 0; i < n; ++i) {
        foes[i] = Foe{seen[i].who, seen[i].dx, seen[i].dy, seen[i].aware};
        anyAware = anyAware || (seen[i].aware && seen[i].who != g_window.victim());
    }
    g_rescuerCount = Choose(foes, n, g_window.victim(), s.count, s.rangeM, g_rescuers);
    for (int i = 0; i < kMostRescuers; ++i) {
        g_who[i].store(i < g_rescuerCount ? g_rescuers[i].who : 0, std::memory_order_relaxed);
    }
    g_count.store(g_rescuerCount, std::memory_order_relaxed);
    g_told.store(0, std::memory_order_relaxed);
    g_generation.fetch_add(1, std::memory_order_relaxed);
    g_toldSaid = 0;
    g_began = 0;
    g_lastHitMs = 0;
    g_alarmsRaised = 0;
    g_hits.Start(HealthOf(jin));
    // The alarm: the unaware rescuers' encounters, when Jin is in a fight.
    uintptr_t unaware[kMostRescuers] = {};
    int quiet = 0;
    for (int i = 0; i < g_rescuerCount; ++i) {
        if (!g_rescuers[i].aware) unaware[quiet++] = g_rescuers[i].who;
    }
    char alarm[160] = "";
    if (quiet > 0 && ShouldAlarm(s, g_window.kind(), anyAware)) {
        const fortress::AlarmResult r = fortress::RaiseAlarmFor(unaware, quiet);
        g_alarmsRaised = r.raised;
        if (r.ready) {
            std::snprintf(alarm, sizeof(alarm), "; %d unaware: %d in an encounter, %d alarmed now, %d already",
                          quiet, r.found, r.raised, r.already);
        } else {
            std::snprintf(alarm, sizeof(alarm), "; %d unaware: NOT alarmed (%s)", quiet, r.why);
        }
    } else if (quiet > 0) {
        std::snprintf(alarm, sizeof(alarm), "; %d unaware, not alarmed (%s)", quiet,
                      !s.alarm ? "rescue_alarm off" : "a quiet kill: nobody near is aware of Jin");
    }
    g_active.store(g_rescuerCount > 0, std::memory_order_release);
    uintptr_t who[kMostRescuers] = {};
    char dist[96] = "";
    size_t used = 0;
    for (int i = 0; i < g_rescuerCount; ++i) {
        who[i] = g_rescuers[i].who;
        const int w = std::snprintf(dist + used, sizeof(dist) - used, "%s%.1f", i ? " " : "",
                                    static_cast<double>(Flat(g_rescuers[i]) / 100.0f));
        if (w > 0 && static_cast<size_t>(w) < sizeof(dist) - used) used += static_cast<size_t>(w);
    }
    char list[kMostRescuers * 20];
    Join(who, g_rescuerCount, list, sizeof(list));
    const char* name = KillName(g_window.kind());
    if (g_rescuerCount == 0) {
        Log("rescue: Jin's %s of %llX: nobody to send in (%d enemies within %.0f m, the victim "
            "left out)",
            name ? name : "kill", static_cast<unsigned long long>(g_window.victim()), n,
            static_cast<double>(s.rangeM));
        return;
    }
    Log("rescue: Jin's %s of %llX: %d enemies sent in (%s), the hold lifted (%s m away; of %d "
        "within %.0f m%s)",
        name ? name : "kill", static_cast<unsigned long long>(g_window.victim()), g_rescuerCount,
        list, dist, n, static_cast<double>(s.rangeM), alarm);
}

// The AI thread's director notes and the cap hook's tells, as lines (the game thread).
void SayProgress() {
    DirectorNote notes[kMostDirectors];
    int count = 0;
    {
        std::lock_guard lock(g_dirLock);
        if (g_dirGeneration == g_generation.load(std::memory_order_relaxed)) {
            for (int i = g_notesTaken; i < g_noteCount; ++i) notes[count++] = g_notes[i];
            g_notesTaken = g_noteCount;
        }
    }
    for (int i = 0; i < count; ++i) {
        const DirectorNote& d = notes[i];
        if (d.set) {
            Log("rescue: director %p: melee wave set, %d rescuer(s) added to %d attacker(s) (its "
                "wave was %s)",
                reinterpret_cast<const void*>(d.director), d.added, d.attackers, WaveName(d.wave));
        } else {
            Log("rescue: director %p: no wave set (its wave is %s; %d rescuer(s) missing from it)",
                reinterpret_cast<const void*>(d.director), WaveName(d.wave), d.added);
        }
    }
    const uint32_t told = g_told.load(std::memory_order_relaxed);
    for (int i = 0; i < g_rescuerCount; ++i) {
        const uint32_t bit = 1u << i;
        if ((told & bit) && !(g_toldSaid & bit)) {
            g_toldSaid |= bit;
            Log("rescue: %llX told to attack (past the wave's cap)",
                static_cast<unsigned long long>(g_rescuers[i].who));
        }
        if (!(g_began & bit) && InstructionOf(g_rescuers[i].who) == attackers::kDrawing) {
            g_began |= bit;
            Log("rescue: %llX began his attack", static_cast<unsigned long long>(g_rescuers[i].who));
        }
    }
}

}  // namespace

void Install(uintptr_t base, bool waveHook) {
    g_base = base;
    g_waveHook = waveHook;
    const bool cap = Matches(kLoopAt, kLoop, sizeof(kLoop)) && Matches(kCapAt, kCap, sizeof(kCap)) &&
                     Matches(kTellNowAt, kTellNow, sizeof(kTellNow));
    const bool director = Matches(kDirectorCodeAt, kDirectorCode, sizeof(kDirectorCode));
    if (cap) {
        g_capHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kCapAt), &OnCap);
    }
    if (director && waveHook) {
        g_directorHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kDirectorHookAt), &OnDirector);
    }
    Log("rescue: the scheduler's cap hook (+0x%llX) %s, the director's wave hook (+0x%llX) %s",
        static_cast<unsigned long long>(kCapAt),
        g_capHook ? "is in" : (cap ? "could NOT be made" : "NOT made (the code differs)"),
        static_cast<unsigned long long>(kDirectorHookAt),
        g_directorHook ? "is in"
        : !waveHook    ? "NOT made (no SetMeleeWave hook)"
        : director     ? "could NOT be made"
                       : "NOT made (the code differs)");
}

void Remove() {
    g_active.store(false, std::memory_order_release);
    g_on.store(false, std::memory_order_relaxed);
    g_directorHook = {};
    g_capHook = {};
}

void SetSettings(bool fileOn, const Settings& settings) {
    const bool on = fileOn && settings.on && (g_capHook || g_directorHook);
    std::lock_guard lock(g_settingsLock);
    g_settings = settings;
    g_on.store(on, std::memory_order_relaxed);
    const bool changed = !g_said || on != g_saidOn || settings.count != g_saidSettings.count ||
                         settings.rangeM != g_saidSettings.rangeM ||
                         settings.alarm != g_saidSettings.alarm || settings.on != g_saidSettings.on;
    if (!changed) return;
    g_said = true;
    g_saidOn = on;
    g_saidSettings = settings;
    if (!on) {
        Log("rescue: off (%s)", !fileOn        ? "no more_attackers.txt"
                                : !settings.on ? "rescue off in more_attackers.txt"
                                               : "its hooks are not in");
        return;
    }
    Log("rescue: ON: during Jin's finishers, executions, assassinations, backstabs and Kage-Kubi "
        "cuts (and %.1f s after), the nearest %d enemies within %.0f m are sent in: their director "
        "gets a melee wave with them%s, the wave's cap does not hold them%s; the alarm %s",
        static_cast<double>(kTailMs) / 1000.0, settings.count, static_cast<double>(settings.rangeM),
        g_directorHook ? "" : " (NOT: no director hook)", g_capHook ? "" : " (NOT: no cap hook)",
        settings.alarm ? "on when Jin is in a fight" : "off");
}

void OnImage(const feature::ImageCtx& ctx) {
    const uint64_t now = ctx.nowMs ? ctx.nowMs : GetTickCount64();
    Settings s;
    {
        std::lock_guard lock(g_settingsLock);
        s = g_settings;
    }
    gamemove::Kind kind = gamemove::Kind::Finisher;
    uintptr_t victim = 0;
    const bool on = g_on.load(std::memory_order_relaxed) && ctx.gameplay;
    const bool moving = on && realhit::CurrentMove(&kind, &victim) && KillName(kind) != nullptr;
    const uintptr_t jin = ctx.jin ? ctx.jin : Get<uintptr_t>(g_base + kLocalHero, 0);
    const Window::Step step = g_window.Update(moving, kind, victim, now);
    if (step == Window::Step::Started) {
        if (g_window.TakeReplaced()) Summary(now);
        Start(s, jin);
    }
    if (g_window.active()) {
        SayProgress();
        if (g_wasInMove && !g_window.inMove() && g_lastHitMs && now - g_lastHitMs < 500) {
            Log("rescue: the game's move ended %llu ms after a hit (the hit may have broken it)",
                static_cast<unsigned long long>(now - g_lastHitMs));
        }
        const float health = HealthOf(jin);
        if (g_hits.Read(health)) {
            g_lastHitMs = now;
            const char* name = KillName(g_window.kind());
            Log("rescue: Jin was hit during his %s (health -> %.1f, %d hit(s)): the game's move %s",
                name ? name : "kill", static_cast<double>(health), g_hits.hits(),
                g_window.inMove() ? "went on" : "was already over (the tail)");
        }
    }
    g_wasInMove = g_window.inMove();
    if (step == Window::Step::Ended) {
        g_active.store(false, std::memory_order_release);
        SayProgress();
        Summary(now);
    }
    if (!on && g_active.load(std::memory_order_relaxed)) {
        g_active.store(false, std::memory_order_release);
    }
}

}  // namespace tsv::rescue
