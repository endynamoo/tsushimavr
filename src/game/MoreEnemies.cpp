#include "game/MoreEnemies.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/HeapWatchGame.h"
#include "debug/DebugTools.h"
#include "feature/Feature.h"
#include "game/AnimalKind.h"
#include "game/LegendsWorldGame.h"
#include "game/OniGroupsGame.h"
#include "game/BattlefieldDead.h"  // ConstructorCount (battlefield.txt dead_cap)
#include "game/OverrunGame.h"
#include "game/GroupWatchGame.h"
#include "game/PracticeYardGame.h"
#include "game/RealHit.h"
#include "game/SpawnSystem.h"

namespace tsv::enemies {
namespace {

// The game's code at and around each hook, byte for byte (build v1053.9.0623.1807).
// mov ebx,[clock]; lea rcx,[rsi+0x10]; call random(lo..hi)
constexpr uint8_t kCooldownStart[] = {0x8B, 0x1D, 0x32, 0x19, 0xAA, 0x00, 0x48, 0x8D,
                                      0x4E, 0x10, 0xE8, 0x75, 0xEE, 0xD6, 0xFF};
constexpr uintptr_t kCooldownStartAt = 0x9FD4BC;
// cvttsd2si eax,xmm0; mov rdx,rdi; mov rcx,rsi; mov [rsi+0x10C0],eax; mov r8d,[rdi+0x234]
constexpr uint8_t kCooldownCode[] = {0xF2, 0x0F, 0x2C, 0xC0, 0x48, 0x8B, 0xD7, 0x48,
                                     0x8B, 0xCE, 0x89, 0x86, 0xC0, 0x10, 0x00, 0x00,
                                     0x44, 0x8B, 0x87, 0x34, 0x02, 0x00, 0x00};
constexpr uintptr_t kCooldownCodeAt = 0x9FD507;
// mov eax,[rdi+0x1D0]; cmp [pawn count],eax; jge (no new systemic)
constexpr uint8_t kSuppressCode[] = {0x8B, 0x87, 0xD0, 0x01, 0x00, 0x00, 0x39, 0x05, 0x03,
                                     0xF0, 0x9C, 0x02, 0x0F, 0x8D, 0xD8, 0x01, 0x00, 0x00};
constexpr uintptr_t kSuppressCodeAt = 0x9FA639;
// mov eax,[r13+0x1D4]; cmp [pawn count],eax; jl (keep the idle systemics)
constexpr uint8_t kUnspawnCode[] = {0x41, 0x8B, 0x85, 0xD4, 0x01, 0x00, 0x00, 0x39,
                                    0x05, 0x71, 0xA2, 0x9C, 0x02, 0x0F, 0x8C};
constexpr uintptr_t kUnspawnCodeAt = 0x9FF3CA;

// The pool's constructor (+0x9F2070) up to `movsxd rsi,r9d`: the hook is at +0x9F2086.
constexpr uint8_t kPoolStart[] = {
    0x40, 0x57, 0x48, 0x83, 0xEC, 0x50, 0x48, 0x89, 0x5C, 0x24, 0x60, 0x48, 0x8B,
    0xF9, 0x48, 0x8B, 0x8C, 0x24, 0x80, 0x00, 0x00, 0x00, 0x41, 0x8B, 0xD8, 0x48,
    0x89, 0x6C, 0x24, 0x68, 0x48, 0x8B, 0xEA, 0x48, 0x89, 0x74, 0x24, 0x70, 0x48,
    0x89, 0x0F, 0x4C, 0x89, 0x7C, 0x24, 0x40, 0x49, 0x63, 0xF1};
constexpr uintptr_t kPoolStartAt = 0x9F2070;
// It keeps esi as pool+0x28, makes no slots for "no limit", and makes esi slots
// (0x50 bytes each) at +0x1048, with esi as their capacity (+0x105C).
constexpr uint8_t kPoolKeep[] = {0x89, 0x77, 0x28};                          // +0x9F2104
constexpr uint8_t kPoolNoLimit[] = {0x81, 0xFE, 0xFF, 0xFF, 0xFF, 0x7F};     // +0x9F2174
constexpr uint8_t kPoolSlots[] = {0x8D, 0x04, 0xB6, 0x4C, 0x89, 0x74, 0x24,  // +0x9F21A0
                                  0x48, 0xC1, 0xE0, 0x04};
constexpr uint8_t kPoolCapacity[] = {0x89, 0xB7, 0x5C, 0x10, 0x00, 0x00};    // +0x9F223C
// ADD_POOL calls it with r9d = its count (+0x9F4337, +0x9F4368), and the only place
// that reads pool+0x28 is the check that the pool has room (+0x9FEA66).
constexpr uint8_t kAddPoolCount[] = {0x44, 0x8B, 0xCB};
constexpr uint8_t kAddPoolCall[] = {0xE8, 0x03, 0xDD, 0xFF, 0xFF};
constexpr uint8_t kPoolRoom[] = {0x41, 0x8B, 0x47, 0x28, 0x41, 0x39, 0x87,
                                 0x68, 0x10, 0x00, 0x00, 0x0F, 0x8D};

// In a pool (the manager's +0x198, stride 0x10D0): its shortest and longest cooldown in
// seconds, how many may live at once, and how many do.
constexpr uintptr_t kPoolLeast = 0x10, kPoolMost = 0x14, kPoolLimit = 0x28,
                    kPoolLive = 0x1068;

uintptr_t g_base = 0;
SafetyHookMid g_cooldownHook;
SafetyHookMid g_suppressHook;
SafetyHookMid g_unspawnHook;
SafetyHookMid g_poolHook;
std::atomic<bool> g_on{false};
std::atomic<int> g_deadCap{0};  // battlefield.txt dead_cap (0: step A off), SetDeadCap
std::atomic<float> g_often{1.0f};
std::atomic<float> g_many{1.0f};
std::atomic<float> g_groups{1.0f};
// Bigger groups (`size`, `garrison`, `cap`, `fps`; MoreEnemies.h groups): the game's thread
// reads them in GroupTick.
std::atomic<float> g_size{1.0f};
std::atomic<float> g_garrison{1.0f};
std::atomic<float> g_animals{1.0f};
std::atomic<int> g_groupCap{kDefaultGroupCap};
std::atomic<float> g_groupFps{kDefaultGroupFps};
std::atomic<uint64_t> g_pools{0};  // pools made while on, and raised
std::atomic<uint64_t> g_cooldowns{0};
std::atomic<uint64_t> g_lastCooldownLog{0};
std::atomic<int32_t> g_lastSuppress{0};
std::atomic<int32_t> g_lastUnspawn{0};
std::atomic<uint64_t> g_lastThresholdLog{0};

bool Matches(uintptr_t offset, const uint8_t* bytes, size_t size) {
    return std::memcmp(reinterpret_cast<const void*>(g_base + offset), bytes, size) == 0;
}

bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) {
        return false;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteFloat(uintptr_t address, float value) {
    if (address < 0x10000) {
        return false;
    }
    __try {
        *reinterpret_cast<float*>(address) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void SetEax(SafetyHookContext& ctx, int32_t value) {
    ctx.rax = (ctx.rax & ~uintptr_t{0xFFFFFFFF}) | static_cast<uint32_t>(value);
}

// A pool's cooldown is rolled (every try, spawned or not): it is shortened. At most one line a
// second in the log.
void OnCooldown(SafetyHookContext& ctx) {
    if (!g_on.load(std::memory_order_relaxed)) {
        return;
    }
    const int32_t until = static_cast<int32_t>(ctx.rax);
    const int32_t now = static_cast<int32_t>(ctx.rbx);
    const int32_t shorter = Cooldown(until, now, g_often.load(std::memory_order_relaxed));
    SetEax(ctx, shorter);
    const uint64_t n = g_cooldowns.fetch_add(1, std::memory_order_relaxed) + 1;
    const uint64_t tick = GetTickCount64();
    if (tick - g_lastCooldownLog.load(std::memory_order_relaxed) < 1000) {
        return;
    }
    g_lastCooldownLog.store(tick, std::memory_order_relaxed);
    float least = 0.0f, most = 0.0f;
    int32_t limit = 0, live = 0;
    const uintptr_t pool = static_cast<uintptr_t>(ctx.rsi);
    Read(pool + kPoolLeast, &least, 4);
    Read(pool + kPoolMost, &most, 4);
    Read(pool + kPoolLimit, &limit, 4);
    Read(pool + kPoolLive, &live, 4);
    int32_t pawns = 0;
    Read(g_base + kPawnCount, &pawns, 4);
    // Not a spawn: the manager rolls a pool's cooldown on every try (state 3, +0x9FCFB2), before
    // it knows whether the pool has room or the place is masked (RE-NOTES "Open-world spawns"),
    // so the count is of tries, all pools together (docs/NPC-SPAWN-TRACE.md).
    Log("enemies: pool %p tried (%llu tries in all, spawned or not): next in %.1f s, not %.1f "
        "(its cooldown %.1f..%.1f s; %d of %d live; %d pawns)",
        reinterpret_cast<void*>(pool), static_cast<unsigned long long>(n),
        static_cast<double>(static_cast<int64_t>(shorter) - now) / kTicksPerSecond,
        static_cast<double>(static_cast<int64_t>(until) - now) / kTicksPerSecond, least, most,
        live, limit, pawns);
}

// A threshold is raised. Logged when the game's value changes, and every 30 s.
void Raise(SafetyHookContext& ctx, std::atomic<int32_t>& last, const char* name) {
    if (!g_on.load(std::memory_order_relaxed)) {
        return;
    }
    const int32_t game = static_cast<int32_t>(ctx.rax);
    const int32_t raised = Threshold(game, g_many.load(std::memory_order_relaxed));
    SetEax(ctx, raised);
    const uint64_t tick = GetTickCount64();
    if (last.exchange(game, std::memory_order_relaxed) == game &&
        tick - g_lastThresholdLog.load(std::memory_order_relaxed) < 30000) {
        return;
    }
    g_lastThresholdLog.store(tick, std::memory_order_relaxed);
    int32_t pawns = 0;
    Read(g_base + kPawnCount, &pawns, 4);
    Log("enemies: %s threshold %d pawns, raised to %d (now %d pawns)", name, game, raised,
        pawns);
}

void OnSuppress(SafetyHookContext& ctx) { Raise(ctx, g_lastSuppress, "new-systemics"); }
void OnUnspawn(SafetyHookContext& ctx) { Raise(ctx, g_lastUnspawn, "unspawn"); }

// A pool is being made: more of its groups may live at once. The first 64 are logged,
// then every 50th.
void OnPoolMade(SafetyHookContext& ctx) {
    const int32_t game = static_cast<int32_t>(ctx.r9);
    // battlefield.txt (BattlefieldDead.h step A): the JapaneseDead pool (rdx, its name) gets
    // dead_cap slots, whatever more_enemies.txt says (its x12 is for the fighting pools).
    const int32_t dead = battlefield::ConstructorCount(static_cast<uint64_t>(ctx.rdx), game,
                                                       g_deadCap.load(std::memory_order_relaxed));
    if (dead < 0 && !g_on.load(std::memory_order_relaxed)) {
        return;
    }
    const int32_t raised = dead >= 0 ? dead : Live(game, g_groups.load(std::memory_order_relaxed));
    if (raised == game) {
        return;
    }
    ctx.r9 = (ctx.r9 & ~uintptr_t{0xFFFFFFFF}) | static_cast<uint32_t>(raised);
    tsv::heapwatch::Event(dead >= 0 ? "battlefield: the dead pool resized" : "enemies: a pool's groups raised");
    if (dead >= 0) {
        Log("battlefield: the dead pool %p made: %d may live at once, not %d (dead_cap)",
            reinterpret_cast<void*>(ctx.rdi), raised, game);
        return;
    }
    const uint64_t n = g_pools.fetch_add(1, std::memory_order_relaxed) + 1;
    if (n <= 64 || n % 50 == 0) {
        Log("enemies: pool %p made (%llu): %d groups may live at once, not %d (kind %d)",
            reinterpret_cast<void*>(ctx.rdi), static_cast<unsigned long long>(n), raised, game,
            static_cast<int32_t>(ctx.r8));
    }
}

}  // namespace

// --- Story rosters: more enemies in the big story battles (intro_horde.txt) -------------------

namespace {

// The game's code that the horde relies on, byte for byte (build v1053.9.1110.1020).
// The roster's start and end (hooked at their first instruction).
constexpr uint8_t kRosterStartCode[] = {0x40, 0x55, 0x48, 0x81, 0xEC, 0xD0,
                                        0x00, 0x00, 0x00, 0x48, 0x8B, 0xE9};
constexpr uint8_t kRosterEndCode[] = {0x48, 0x89, 0x6C, 0x24, 0x18, 0x57,
                                      0x48, 0x83, 0xEC, 0x20, 0xBA, 0x01};
// In the start: mov r14,[rbp+0x28] (its data); mov edi,[r14+0x58] (entries); mov r14,
// [r14+0x50]; add r12,0x30 (an entry's size).
constexpr uint8_t kStartData[] = {0x4C, 0x8B, 0x75, 0x28};
constexpr uint8_t kStartCount[] = {0x41, 0x8B, 0x7E, 0x58};
constexpr uint8_t kStartEntries[] = {0x4D, 0x8B, 0x76, 0x50};
constexpr uint8_t kStartStride[] = {0x49, 0x83, 0xC4, 0x30};
// The start's loop body: mov rdx,[r14]; mov rcx,[manager]; call MaySpawn; test al,al; je;
// mov rcx,[manager]; lea rdx,[rsp+0xE8]; mov r9,r14; mov [rsp+0x20],ebx; mov r8,rbp;
// call MakeMember; cmp [rsp+0xE8],0; je; lea rcx,[rbp+0x220]; lea rdx,[rsp+0xE8];
// call AddToList. Its calls and the manager's address are checked with it.
constexpr uint8_t kStartLoopCode[] = {
    0x49, 0x8B, 0x16, 0x48, 0x8B, 0x0D, 0x13, 0xA1, 0x9B, 0x02, 0xE8, 0x9E, 0x87, 0x04,
    0x00, 0x84, 0xC0, 0x0F, 0x84, 0x8A, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x0D, 0xFF, 0xA0,
    0x9B, 0x02, 0x48, 0x8D, 0x94, 0x24, 0xE8, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0xCE, 0x89,
    0x5C, 0x24, 0x20, 0x4C, 0x8B, 0xC5, 0xE8, 0x18, 0x92, 0x04, 0x00, 0x48, 0x83, 0xBC,
    0x24, 0xE8, 0x00, 0x00, 0x00, 0x00, 0x74, 0x61, 0x48, 0x8D, 0x8D, 0x20, 0x02, 0x00,
    0x00, 0x48, 0x8D, 0x94, 0x24, 0xE8, 0x00, 0x00, 0x00, 0xE8, 0xA9, 0xAF, 0xAA, 0xFF};
constexpr uint8_t kMakeMemberCode[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48,
                                       0x89, 0x74, 0x24, 0x10, 0x57, 0x48};
constexpr uint8_t kMaySpawnCode[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57,
                                     0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B};
constexpr uint8_t kAddToListCode[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x50,
                                      0x8B, 0x41, 0x08, 0x48, 0x8B, 0xD9};
// test rcx,rcx; je; mov rax,[rcx]; mov edx,1; jmp [rax+0x10]
constexpr uint8_t kReleaseCode[] = {0x48, 0x85, 0xC9, 0x74, 0x0C, 0x48, 0x8B, 0x01,
                                    0xBA, 0x01, 0x00, 0x00};
// A member's life state (+0x945730): +0x28 its roster, +0xA4, +0x70 its person, +0x3DFC.
constexpr uint8_t kMemberStateCode[] = {
    0x48, 0x83, 0x79, 0x28, 0x00, 0x74, 0x07, 0x8B, 0x81, 0xA4, 0x00, 0x00,
    0x00, 0xC3, 0x48, 0x8B, 0x41, 0x70, 0x48, 0x85, 0xC0, 0x74, 0x07, 0x8B,
    0x80, 0xFC, 0x3D, 0x00, 0x00, 0xC3, 0xB8, 0xFF, 0xFF, 0xFF, 0xFF, 0xC3};
constexpr uintptr_t kMemberStateAt = 0x945730;
// The member's constructor (+0x945020) from +0x945053: its roster at +0x28, the entry's 0x30
// bytes at +0x40, no person yet at +0x70.
constexpr uint8_t kMemberMadeCode[] = {
    0x48, 0x89, 0x7B, 0x28, 0x48, 0x85, 0xFF, 0x74, 0x0D, 0x48, 0x8D, 0x4F, 0x10, 0x48,
    0x8D, 0x53, 0x28, 0xE8, 0x37, 0xD7, 0xEF, 0xFF, 0x45, 0x33, 0xFF, 0x4C, 0x89, 0x7B,
    0x30, 0x4C, 0x89, 0x7B, 0x38, 0x0F, 0x10, 0x45, 0x00, 0x0F, 0x11, 0x43, 0x40, 0x0F,
    0x10, 0x4D, 0x10, 0x0F, 0x11, 0x4B, 0x50, 0x0F, 0x10, 0x45, 0x20, 0x0F, 0x11, 0x43,
    0x60, 0x4C, 0x89, 0x7B, 0x70};
constexpr uintptr_t kMemberMadeAt = 0x945053;
// The side of a target (+0x847D80): movzx edx,[hero team]; ...; mov rax,[rbx+0xB8];
// cmp [rax+4],dl.
constexpr uint8_t kSideCode[] = {0x0F, 0xB6, 0x15, 0xD4, 0xE9, 0xC4, 0x02, 0x8D, 0x48, 0xF1,
                                 0x48, 0x8B, 0x83, 0xB8, 0x00, 0x00, 0x00, 0x38, 0x50, 0x04};
constexpr uintptr_t kSideCodeAt = 0x847D99;
// The game's "defeat this member" (+0x9455A0, also the script's, thunk +0xCFB4D0): nothing if
// its state (+0xA4) is 3; with a person, the person's own defeat (+0x6959C0); with none, the
// roster's member state setter (+0xB4AB00, state 3, which tells the roster) or, for a roster
// +0x846CE0 refuses, state 3 written. The member stays in the roster's list.
constexpr uint8_t kDefeatMemberCode[] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x83, 0xB9, 0xA4, 0x00, 0x00, 0x00, 0x03, 0x48,
    0x8B, 0xD9, 0x74, 0x46, 0x48, 0x8B, 0x49, 0x70, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48,
    0x83, 0xC4, 0x20, 0x5B, 0xE9, 0xFB, 0x03, 0xD5, 0xFF, 0x48, 0x8B, 0x4B, 0x28, 0x48,
    0x85, 0xC9, 0x74, 0x20, 0xE8, 0x0D, 0x17, 0xF0, 0xFF, 0x84, 0xC0, 0x74, 0x17, 0x48,
    0x8B, 0x4B, 0x28, 0x41, 0xB8, 0x03, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xD3, 0x48, 0x83,
    0xC4, 0x20, 0x5B, 0xE9, 0x12, 0x55, 0x20, 0x00, 0xC7, 0x83, 0xA4, 0x00, 0x00, 0x00,
    0x03, 0x00, 0x00, 0x00, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3};
constexpr uintptr_t kDefeatMemberAt = 0x9455A0;
// The calls themselves (MaySpawn, MakeMember, AddToList, the defeat) are the spawn system's
// (SpawnSystem.cpp): every member the mod makes goes through spawnsys::Spawn.

constexpr int kMostMembersRead = 128;  // a group x9 has up to 60 of ours after the game's
constexpr int kMostEntriesRead = 256;
constexpr int kMostSpots = 512;
constexpr uint64_t kScanMs = 250;
constexpr uint64_t kCensusLogMs = 5000;
constexpr int kPedMale = 14, kPedFemale = 15;

struct Spot {
    uintptr_t member = 0;
    uintptr_t roster = 0;
    float at[3] = {};
};

SafetyHookMid g_rosterStartHook;
// overrun.txt peds (OverrunGame.h): at the roster start's `test al,al` after its MaySpawn call
// (kStartLoop + 15, checked with kStartLoopCode): a villager's kind is answered "no", the game's
// own path for a kind the spawn manager refuses (no member made, none freed).
SafetyHookMid g_mayStartHook;
constexpr uintptr_t kMayAnswerAt = 15;  // into kStartLoopCode: 84 C0 0F 84 (test al,al; je)
SafetyHookMid g_rosterEndHook;
bool g_hordeReady = false;  // both hooks, and every byte above, as expected
std::atomic<bool> g_hordeOn{false};
// The spawn system's one lock (a call into the game may start or end a roster): the rosters'
// list, the groups and the registry of the mod's members under the same lock.
std::recursive_mutex& g_hordeLock = spawnsys::Lock();
horde::Settings g_horde;  // under g_hordeLock
// When full, the one seen longest ago goes (IntroHorde.h RosterList; bout 160 was full).
horde::RosterList g_rosterList;
uint64_t g_rostersEvicted = 0;
uint64_t g_rostersSeen = 0;
Spot g_spots[kMostSpots];
int g_nextSpot = 0;
// Bigger groups (more_enemies.txt `size` / `garrison`, GroupTick): the rosters multiplied (their
// members are the spawn system's, caller groups). Under g_hordeLock.
struct Group {
    uintptr_t roster = 0;
    groups::Kind kind = groups::Kind::Garrison;
    uint64_t startMs = 0;   // the roster's start (the hook's time)
    uint64_t firstMs = 0;   // its first hostile member seen near Jin
    float at[3] = {};       // where that one was
    int base = 0;           // the most of the game's own hostile members seen at once
    int added = 0;          // ours made for it
    int failures = 0;       // ours that never appeared
    int nextDonor = 0;
    float slotCm = -1.0f;   // to the nearest live systemic slot when first seen (-1 none)
    uint64_t lastWhyMs = 0; // the last time a refusal for this group was logged
};
constexpr int kMostBigGroups = 128;
Group g_bigGroups[kMostBigGroups];
// The game thread's own (the frame rate is the spawn system's: spawnsys::Rate()).
uint64_t g_lastScan = 0;
uint64_t g_lastCensusLog = 0;
uint64_t g_lastWave = 0;
uint64_t g_waveWanted = 0;  // since when a wave waits for a spot out of view
uint64_t g_fightSeen = 0;   // the last time allies or enemies were near
int g_made = 0;             // added in this fight
int g_failures = 0;         // ours that never appeared, in this fight
uint64_t g_fights = 0;
int g_lastTarget = -1;
bool g_big = false;         // this fight is a big battle (horde::Big)
// For the damage function (HordeHit), from the game thread's last look.
std::atomic<bool> g_harmBig{false};
std::atomic<bool> g_bigShared{false};  // g_big for HordeBigBattle(), any thread
std::atomic<int> g_harmAllies{0};
std::atomic<int> g_harmTeam{-1};        // the +0x3496774 byte; -1 until the horde ticks (a gate)
std::atomic<float> g_harmJinX{0.0f}, g_harmJinY{0.0f};
std::atomic<float> g_harmScale{1.0f};   // <ally harm>
std::atomic<int> g_harmKeep{1};         // <keep>
std::atomic<uint32_t> g_harmed{0};      // hits on allies made harder, this fight
// Every Mongol hit on an ally near Jin, by why it was or was not made harder (this fight).
std::atomic<uint32_t> g_allyWhy[static_cast<int>(horde::AllyWhy::Count)] = {};
std::atomic<int32_t> g_allyWhyArchetype{-1};  // the last not a samurai
std::atomic<float> g_allyWhyMost{0.0f};       // the last too strong one's most health
// Hits on the hero's team whose attacker is no person (or not found): none can be harder.
std::atomic<uint32_t> g_allyHitNoAttacker{0};
std::atomic<uintptr_t> g_allyHitAttackerVt{0};  // the last such attacker's vtable (RVA)
std::atomic<uint32_t> g_bled{0};                // allies who bled this fight (images of it)

std::string AllyWhyText() {
    std::string text;
    char part[96];
    if (const uint32_t n = g_allyHitNoAttacker.load(std::memory_order_relaxed)) {
        std::snprintf(part, sizeof(part), "%u with no person as the attacker (the last +0x%llX)",
                      n, static_cast<unsigned long long>(g_allyHitAttackerVt.load()));
        text += part;
    }
    for (int i = 0; i < static_cast<int>(horde::AllyWhy::Count); ++i) {
        const uint32_t n = g_allyWhy[i].load(std::memory_order_relaxed);
        if (!n) continue;
        const auto why = static_cast<horde::AllyWhy>(i);
        if (why == horde::AllyWhy::NotSamurai) {
            std::snprintf(part, sizeof(part), "%u %s (the last archetype %d)", n,
                          horde::AllyWhyName(why), g_allyWhyArchetype.load());
        } else if (why == horde::AllyWhy::TooStrong) {
            std::snprintf(part, sizeof(part), "%u %s (the last %.0f, the limit %.0f)", n,
                          horde::AllyWhyName(why), static_cast<double>(g_allyWhyMost.load()),
                          static_cast<double>(horde::kMostAllyHealth));
        } else {
            std::snprintf(part, sizeof(part), "%u %s", n, horde::AllyWhyName(why));
        }
        if (!text.empty()) text += ", ";
        text += part;
    }
    return text.empty() ? std::string("none seen") : text;
}

template <typename T>
T Get(uintptr_t address, T fallback) {
    T value{};
    return Read(address, &value, sizeof(T)) ? value : fallback;
}

uintptr_t VtableRva(uintptr_t object) {
    const uintptr_t vt = Get<uintptr_t>(object, 0);
    return vt > g_base && vt - g_base < 0x4000000 ? vt - g_base : 0;
}

bool IsRoster(uintptr_t object) { return VtableRva(object) == horde::kRosterVtable; }

bool IsPerson(uintptr_t object) {
    const uintptr_t vt = VtableRva(object);
    return vt == animal::kStepVtable || vt == animal::kStepSwapVtable;
}

// Its spots and our members, as the roster goes (it lets its members go, ours too).
void ForgetMembers(uintptr_t roster) {
    for (Spot& s : g_spots) {
        if (s.roster == roster) s = Spot{};
    }
    for (Group& g : g_bigGroups) {
        if (g.roster == roster) g = Group{};
    }
    spawnsys::ForgetRoster(roster);  // the mod's members of it, every caller's
}

// A roster starts or ends (any thread the game runs them on).
void OnRosterStart(SafetyHookContext& ctx) {
    const uintptr_t roster = static_cast<uintptr_t>(ctx.rcx);
    std::lock_guard lock(g_hordeLock);
    const int was = g_rosterList.count();
    const uintptr_t evicted = g_rosterList.Add(roster, GetTickCount64());
    if (evicted) {
        ++g_rostersEvicted;
        ForgetMembers(evicted);
    }
    if (evicted || g_rosterList.count() != was) {
        ++g_rostersSeen;
    }
    onigroups::AtRosterStart(roster);  // a systemic roster may become an Oni group's own
    groupwatch::RosterStart(roster);   // one of a group the mod asked for (GroupWatch.h)
}

void Forget(uintptr_t roster) {
    g_rosterList.Remove(roster);
    ForgetMembers(roster);
}

// The roster's start asked MaySpawn for an entry's kind ([r14]) and has the answer in al.
// An Oni group's own roster (OniGroupsGame.cpp): the entry MakeMember is given (r9 = r14 next)
// is a copy with an Oni kind, and the answer the spawn manager's for that kind. rbp is the roster,
// ebx the entry's index (the start's loop).
void OnMayStart(SafetyHookContext& ctx) {
    const uintptr_t asker = static_cast<uintptr_t>(ctx.rbp);
    const uint64_t kind = *reinterpret_cast<const uint64_t*>(ctx.r14);  // the game just read it
    if (!(ctx.rax & 0xFF)) {
        groupwatch::MayAnswer(asker, kind, groupwatch::Said::Game);
        return;
    }
    uintptr_t oniEntry = 0;
    bool oniMay = false;
    if (onigroups::EntryAtStart(static_cast<uintptr_t>(ctx.rbp),
                                static_cast<int>(static_cast<uint32_t>(ctx.rbx)),
                                static_cast<uintptr_t>(ctx.r14), &oniEntry, &oniMay)) {
        if (oniMay && oniEntry) {
            ctx.r14 = oniEntry;
        } else {
            ctx.rax &= ~static_cast<uintptr_t>(0xFF);  // no Oni kind for it: no member
        }
        groupwatch::MayAnswer(asker, kind, (ctx.rax & 0xFF) ? groupwatch::Said::Yes : groupwatch::Said::Oni);
        return;
    }
    const bool refused = overrun::RefuseStart(kind);
    if (refused) ctx.rax &= ~static_cast<uintptr_t>(0xFF);
    groupwatch::MayAnswer(asker, kind, refused ? groupwatch::Said::Overrun : groupwatch::Said::Yes);
}

void OnRosterEnd(SafetyHookContext& ctx) {
    std::lock_guard lock(g_hordeLock);
    groupwatch::RosterEnd(static_cast<uintptr_t>(ctx.rcx));
    // The members the spawn system left in it go with it (its cleanup).
    spawnsys::RosterEnded(static_cast<uintptr_t>(ctx.rcx));
    Forget(static_cast<uintptr_t>(ctx.rcx));
    onigroups::AtRosterEnd(static_cast<uintptr_t>(ctx.rcx));
}

bool IsOursAny(uintptr_t member) { return spawnsys::IsOurs(member); }

bool CallMaySpawn(uintptr_t manager, uint64_t kind) {
    bool yes = false;
    return manager && spawnsys::MaySpawn(kind, &yes) && yes;
}

uintptr_t EntryOf(uintptr_t roster, uintptr_t member) { return spawnsys::EntryOf(roster, member); }

struct Person {
    uintptr_t who = 0;
    float at[3] = {};
    bool alive = false;
    bool ally = false;     // of Jin's side, by the game's side test (horde::SideOf)
    bool enemy = false;    // of the hostile side; neither when the side is not known
    bool byteAlly = false; // what the old team-byte test said (logged, for the comparison)
    bool fighter = false;  // a person who fights: not a villager, not an animal
};

Person ReadPerson(uintptr_t who, uint8_t heroTeam) {
    Person p;
    if (!IsPerson(who) || !Read(who + horde::kPlace, p.at, sizeof(p.at)) ||
        !std::isfinite(p.at[0])) {
        return p;
    }
    p.who = who;
    p.alive = Get<int32_t>(who + horde::kLife, -1) == 0 && Get<float>(who + horde::kHealth, 0.0f) > 0.0f;
    const int32_t archetype = Get<int32_t>(who + horde::kArchetype, -1);
    p.fighter = animal::Known(archetype) && !animal::IsAnimal(archetype) &&
                (animal::Flags(archetype) & animal::kPersonFlag) != 0 && archetype != kPedMale &&
                archetype != kPedFemale;
    const uintptr_t team = Get<uintptr_t>(who + horde::kTeam, 0);
    p.byteAlly = team && Get<uint8_t>(team + horde::kTeamId, 0xFF) == heroTeam;
    const horde::Side side = horde::SideOf(realhit::SideOfPerson(who), realhit::HostileSide());
    p.ally = side == horde::Side::Ally;
    p.enemy = side == horde::Side::Enemy;
    return p;
}

float Meters(const float a[3], const float b[3]) {
    const float dx = a[0] - b[0], dy = a[1] - b[1];
    return std::sqrt(dx * dx + dy * dy) / 100.0f;
}

void RememberSpot(uintptr_t member, uintptr_t roster, const float at[3]) {
    for (const Spot& s : g_spots) {
        if (s.member == member) return;
    }
    Spot& s = g_spots[g_nextSpot];
    g_nextSpot = (g_nextSpot + 1) % kMostSpots;
    s.member = member;
    s.roster = roster;
    std::memcpy(s.at, at, sizeof(s.at));
}

const Spot* SpotOf(uintptr_t member) {
    for (const Spot& s : g_spots) {
        if (s.member == member) return &s;
    }
    return nullptr;
}

// One of the horde's own members (the spawn system's caller horde).
bool HordeMember(uintptr_t member) {
    spawnsys::Caller c = spawnsys::Caller::Groups;
    return spawnsys::IsOurs(member, &c) && c == spawnsys::Caller::Horde;
}

// One look at the fight (under g_hordeLock, the game thread).
struct Census {
    horde::Count count;
    int extrasAlive = 0;
    int rosters = 0;      // tracked
    int enemyRosters = 0; // with Mongols near and no allies
    // Members of the enemy rosters whose place of appearing is known, as candidates.
    uintptr_t candidate[kMostSpots] = {};
    uintptr_t candidateRoster[kMostSpots] = {};
    int candidates = 0;
    // The allies counted, so that one the damage function saw hit is not counted twice.
    uintptr_t ally[kMostSpots] = {};
    int allyCount = 0;
    // The enemies counted from the rosters, for the union with the world's list.
    uintptr_t enemy[kMostSpots] = {};
    int enemyCount = 0;
    // The world's list (debugtools::AllFoesNear and AlliesNear): how many it had near Jin, and
    // how many of them the rosters had not.
    int worldEnemies = 0, worldAllies = 0;
    int addedEnemies = 0, addedAllies = 0;
    // The rosters' living fighters near Jin by the game's side test, and how many of them the
    // old team-byte test would have called allies (fix/horde-sides: it called the enemies so).
    int sideAllies = 0, sideEnemies = 0, sideUnknown = 0, byteAllies = 0;
};

void Look(const float jinAt[3], uint8_t heroTeam, Census* c) {
    for (int r = 0; r < g_rosterList.count(); ++r) {
        const uintptr_t roster = g_rosterList.at(r);
        if (!IsRoster(roster)) {
            Forget(roster);
            --r;
            continue;
        }
        const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
        const int32_t n = Get<int32_t>(roster + horde::kMemberCount, 0);
        int allies = 0, enemies = 0;
        const int firstCandidate = c->candidates;
        for (int i = 0; list && i < n && i < kMostMembersRead; ++i) {
            const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
            const uintptr_t who = Get<uintptr_t>(member + horde::kMemberPerson, 0);
            if (!member || !who) continue;
            const Person p = ReadPerson(who, heroTeam);
            if (!p.who || !p.fighter) continue;
            // Any of the mod's members (every caller's): never a donor, no spot of the game's.
            const bool mine = IsOursAny(member);
            const bool ours = mine && HordeMember(member);
            if (!mine) {
                RememberSpot(member, roster, p.at);  // where the game's own appeared
            }
            if (!mine && p.enemy && c->candidates < kMostSpots) {
                c->candidate[c->candidates] = member;
                c->candidateRoster[c->candidates] = roster;
                ++c->candidates;
            }
            if (!p.alive || Meters(p.at, jinAt) * 100.0f > horde::kNearCm) continue;
            if (p.byteAlly) ++c->byteAllies;
            if (p.ally) {
                ++c->sideAllies;
                ++allies;
                if (c->allyCount < kMostSpots) c->ally[c->allyCount++] = who;
            } else if (!p.enemy) {
                ++c->sideUnknown;  // the side not known (yet): neither ally nor enemy
            } else {
                ++c->sideEnemies;
                ++enemies;
                if (c->enemyCount < kMostSpots) c->enemy[c->enemyCount++] = who;
                if (ours) ++c->extrasAlive;
            }
        }
        c->count.allies += allies;
        c->count.enemies += enemies;
        // Only rosters with enemies that fight near Jin now give new members (their enemy
        // members only). A roster with allies in it too counts: the intro's may mix them.
        if (enemies > 0) {
            ++c->enemyRosters;
        } else {
            c->candidates = firstCandidate;
        }
    }
    c->rosters = g_rosterList.count();
}

// The world's list (AllFoes.h): every person the game put in the world, so the intro's
// scripted Mongols and samurai count even when no tracked roster has them (bout 160: "16
// allies, 0 enemies" while the census fought IntroShieldmen). Each counted once with the
// rosters' (horde::CountUnion).
constexpr int kMostWorld = 96;
void CountWorld(Census* c) {
    static debugtools::NearFoe listed[kMostWorld];  // large: not on the stack
    static uintptr_t who[kMostWorld];
    const int foes = debugtools::AllFoesNear(listed, kMostWorld, horde::kNearCm, nullptr);
    for (int i = 0; i < foes; ++i) who[i] = listed[i].who;
    c->worldEnemies = foes;
    const int enemies = horde::CountUnion(c->enemy, c->enemyCount, who, foes);
    c->addedEnemies = enemies > c->count.enemies ? enemies - c->count.enemies : 0;
    c->count.enemies += c->addedEnemies;
    const int allies = debugtools::AlliesNear(listed, kMostWorld, horde::kNearCm, nullptr);
    for (int i = 0; i < allies; ++i) who[i] = listed[i].who;
    c->worldAllies = allies;
    const int both = horde::CountUnion(c->ally, c->allyCount, who, allies);
    c->addedAllies = both > c->count.allies ? both - c->count.allies : 0;
    c->count.allies += c->addedAllies;
    // So the damage function's samurai are not counted twice (CountRecentAllies).
    for (int i = 0; i < allies && c->allyCount < kMostSpots; ++i) {
        bool known = false;
        for (int k = 0; k < c->allyCount && !known; ++k) known = c->ally[k] == who[i];
        if (!known) c->ally[c->allyCount++] = who[i];
    }
}

// The samurai that the Mongols hit near Jin lately (HordeHit), still alive and near, that the
// rosters did not already count: allies too (they may not be roster members).
horde::Recent g_recent;  // under g_recentLock
std::mutex g_recentLock;

void CountRecentAllies(const float jinAt[3], uint8_t heroTeam, uint64_t now, Census* c) {
    uintptr_t lately[horde::Recent::kKept] = {};
    int n = 0;
    {
        std::lock_guard lock(g_recentLock);
        n = g_recent.Lately(now, lately, horde::Recent::kKept);
    }
    for (int i = 0; i < n; ++i) {
        bool counted = false;
        for (int k = 0; k < c->allyCount && !counted; ++k) counted = c->ally[k] == lately[i];
        if (counted) continue;
        const Person p = ReadPerson(lately[i], heroTeam);
        if (!p.who || !p.ally || !p.alive || !p.fighter ||
            Meters(p.at, jinAt) * 100.0f > horde::kNearCm) {
            continue;
        }
        ++c->count.allies;
        if (c->allyCount < kMostSpots) c->ally[c->allyCount++] = lately[i];
    }
}

// Ours that appeared, and ours that never did (the spawn system retired those in their roster).
void CheckExtras(uint64_t now, const float jinAt[3], const float eye[3], float yaw) {
    spawnsys::Note notes[spawnsys::Inbox::kSize];
    const int n = spawnsys::TakeNotes(spawnsys::Caller::Horde, notes, spawnsys::Inbox::kSize);
    for (int i = 0; i < n; ++i) {
        const spawnsys::Note& e = notes[i];
        if (e.event == spawnsys::Event::Appeared) {
            float at[3] = {};
            Read(e.person + horde::kPlace, at, sizeof(at));
            const float score = horde::SpotScore(at, eye, yaw);
            Log("horde: enemy %p appeared %.1f s after it was made, %.1f m from Jin, %s",
                reinterpret_cast<void*>(e.person), static_cast<double>(now - e.madeMs) / 1000.0,
                Meters(at, jinAt),
                score >= 2.0f ? "out of view" : (score >= 1.0f ? "far, in view" : "near, in view"));
        } else if (e.event == spawnsys::Event::NeverAppeared) {
            ++g_failures;
            Log("horde: a member of roster %p did not appear in %.0f s (retired by the spawn "
                "system; %d of %d in this fight)",
                reinterpret_cast<void*>(e.roster), static_cast<double>(horde::kAppearMs) / 1000.0,
                g_failures, horde::kMostFailures);
        }
    }
}

// A wave: up to `n` new members, each a copy of a member of an enemy roster whose place of
// appearing is out of view (the best first). Returns how many were made.
int MakeWave(const Census& c, int n, uint64_t now, const float eye[3], float yaw) {
    const uintptr_t manager = Get<uintptr_t>(g_base + horde::kSpawnManager, 0);
    if (!manager || c.candidates == 0) {
        return 0;
    }
    float score[kMostSpots];
    for (int i = 0; i < c.candidates; ++i) {
        const Spot* s = SpotOf(c.candidate[i]);
        score[i] = s ? horde::SpotScore(s->at, eye, yaw) : -1000.0f;
    }
    bool used[kMostSpots] = {};
    int made = 0;
    for (int k = 0; k < n; ++k) {
        int best = -1;
        for (int i = 0; i < c.candidates; ++i) {
            if (!used[i] && (best < 0 || score[i] > score[best])) best = i;
        }
        if (best < 0) {
            std::memset(used, 0, sizeof(used));  // fewer places than the wave: again
            for (int i = 0; i < c.candidates; ++i) {
                if (best < 0 || score[i] > score[best]) best = i;
            }
        }
        if (best < 0) break;
        if (!horde::SpotOk(score[best], g_waveWanted ? now - g_waveWanted : 0)) {
            if (!g_waveWanted) g_waveWanted = now;
            break;
        }
        used[best] = true;
        const uintptr_t roster = c.candidateRoster[best];
        const uintptr_t entry = EntryOf(roster, c.candidate[best]);
        const uint64_t kind = Get<uint64_t>(entry, 0);
        if (!entry || !CallMaySpawn(manager, kind)) {
            continue;
        }
        spawnsys::Request r;
        r.caller = spawnsys::Caller::Horde;
        r.faction = spawnsys::Faction::Mongol;
        r.roster = roster;
        r.entry = entry;
        const char* why = "";
        spawnsys::Refusal refusal = spawnsys::Refusal::None;
        const uintptr_t member = spawnsys::Spawn(r, &why, &refusal);
        if (!member) {
            if (spawnsys::Limit(refusal)) break;  // the system's limits: the rest wait too
            Log("horde: roster %p could not make a member (kind %016llX): %s",
                reinterpret_cast<void*>(roster), static_cast<unsigned long long>(kind), why);
            continue;
        }
        ++made;
    }
    if (made > 0) {
        g_waveWanted = 0;
    }
    return made;
}

// --- Bigger groups (more_enemies.txt `size` and `garrison`; MoreEnemies.h groups) ------------

// The systemic manager and its pools (SystemicDump.h has the same, read live in
// systemic_dump_*.log: "pool 2: ... live 2 (slots 8) / live slot 0: ... 137 m").
constexpr uintptr_t kSystemicManager = 0x34EEDA0;
constexpr uintptr_t kMgrPools = 0x198, kMgrPoolCount = 0x1A0, kPoolStride = 0x10D0;
constexpr uintptr_t kPoolSlotArray = 0x1048, kPoolSlotCount = 0x1050, kPoolLiveIndex = 0x1060;
constexpr uintptr_t kSlotStride = 0x50, kSlotPlace = 0x20;
constexpr int kMostPoolsRead = 64, kMostSlotsRead = 128, kMostRises = 8, kMostGroupFoes = 400;
constexpr int kMostDonors = 16;
constexpr uint64_t kGroupSummaryMs = 10000;

// The game thread's own.
uint64_t g_groupLastLook = 0, g_groupLastBatch = 0, g_groupLastSummary = 0;
int32_t g_liveSum = -1;
uint64_t g_rises[kMostRises] = {};
int g_nextRise = 0;
float g_slotAt[kMostSlotsRead][3] = {};
int g_slotCount = 0;
uint64_t g_groupsAdded = 0, g_groupsFailed = 0, g_groupsRefused = 0;
uint64_t g_fpsWaits = 0, g_viewWaits = 0, g_capWaits = 0;
// Why a member was not made (2026-12-09, bout 243: the extras' every decision is logged).
uint64_t g_noEntry = 0, g_noSlot = 0, g_mayNo = 0, g_makeNo = 0, g_failStops = 0, g_noManager = 0;
uint64_t g_nearWaits = 0, g_budgetWaits = 0;
uint64_t g_animalsAdded = 0;
constexpr uint64_t kWhyLogMs = 10000;  // one refusal line a group at most this often

// The live slots' places, and whether the pools' live counts rose (a group was spawned).
void ReadSystemic(uint64_t now) {
    g_slotCount = 0;
    const uintptr_t manager = Get<uintptr_t>(g_base + kSystemicManager, 0);
    const uintptr_t pools = manager ? Get<uintptr_t>(manager + kMgrPools, 0) : 0;
    const int32_t n = manager ? Get<int32_t>(manager + kMgrPoolCount, 0) : 0;
    if (!pools || n <= 0 || n > kMostPoolsRead) {
        return;
    }
    int32_t sum = 0;
    for (int i = 0; i < n; ++i) {
        const uintptr_t pool = pools + static_cast<uintptr_t>(i) * kPoolStride;
        const int32_t live = Get<int32_t>(pool + kPoolLive, 0);
        const int32_t slotCount = Get<int32_t>(pool + kPoolSlotCount, 0);
        if (live <= 0 || live > slotCount || slotCount > 4096) continue;
        sum += live;
        const uintptr_t slots = Get<uintptr_t>(pool + kPoolSlotArray, 0);
        const uintptr_t index = Get<uintptr_t>(pool + kPoolLiveIndex, 0);
        if (!slots || !index) continue;
        for (int l = 0; l < live && g_slotCount < kMostSlotsRead; ++l) {
            const int32_t at = Get<int32_t>(index + static_cast<uintptr_t>(l) * 4, -1);
            if (at < 0 || at >= slotCount) continue;
            float* place = g_slotAt[g_slotCount];
            if (Read(slots + static_cast<uintptr_t>(at) * kSlotStride + kSlotPlace, place,
                     3 * sizeof(float)) &&
                std::isfinite(place[0]) && std::isfinite(place[1])) {
                ++g_slotCount;
            }
        }
    }
    if (g_liveSum >= 0 && sum > g_liveSum) {
        g_rises[g_nextRise] = now;
        g_nextRise = (g_nextRise + 1) % kMostRises;
    }
    g_liveSum = sum;
}

Group* FindGroup(uintptr_t roster) {
    for (Group& g : g_bigGroups) {
        if (g.roster == roster) return &g;
    }
    return nullptr;
}

// The groups' members that never appeared (the spawn system retired them in their roster):
// their group's failures. Returns the cap's count (the mod's members of every caller alive or
// waiting); `alive` the groups' own alive.
int CheckOurs(int* alive) {
    spawnsys::Note notes[spawnsys::Inbox::kSize];
    const int n = spawnsys::TakeNotes(spawnsys::Caller::Groups, notes, spawnsys::Inbox::kSize);
    for (int i = 0; i < n; ++i) {
        if (notes[i].event != spawnsys::Event::NeverAppeared) continue;
        Group* g = FindGroup(notes[i].roster);
        if (g) ++g->failures;
        ++g_groupsFailed;
        Log("groups: a member added to roster %p did not appear in %.0f s (retired by the spawn "
            "system; %d of %d for this group)",
            reinterpret_cast<void*>(notes[i].roster), static_cast<double>(horde::kAppearMs) / 1000.0,
            g ? g->failures : 0, groups::kMostFailures);
    }
    if (alive) *alive = spawnsys::AliveCount(spawnsys::ByCaller(spawnsys::Caller::Groups));
    return spawnsys::CapCount();
}

// A living hostile animal of a wildlife group (groups::WildFighter) within kNearCm of Jin: a
// CStep or CStepSwap (wolves, boars) or a CHorse (bears), all CSteps underneath.
bool WildAnimalNear(uintptr_t who, const float jinAt[3], float at[3]) {
    const uintptr_t vt = VtableRva(who);
    if (vt != animal::kStepVtable && vt != animal::kStepSwapVtable && vt != animal::kHorseVtable) {
        return false;
    }
    if (!groups::WildFighter(Get<int32_t>(who + horde::kArchetype, -1))) return false;
    if (!(Get<int32_t>(who + horde::kLife, -1) == 0 && Get<float>(who + horde::kHealth, 0.0f) > 0.0f)) {
        return false;
    }
    if (!Read(who + horde::kPlace, at, 3 * sizeof(float)) || !std::isfinite(at[0]) ||
        !std::isfinite(at[1])) {
        return false;
    }
    const float dx = at[0] - jinAt[0], dy = at[1] - jinAt[1];
    return dx * dx + dy * dy <= groups::kNearCm * groups::kNearCm;
}

// Four times a second on the game's thread (HordeTick): every tracked roster with hostile
// members near Jin is a group; each gets <size> or <garrison> times its members, copies of its
// own hostile members' entries, a batch at a time while the frame rate has room and the cap
// is not reached, where Jin's head does not look (or far) where possible.
void GroupTick(const float eye[3], float yaw, bool playing) {
    const float size = g_size.load(std::memory_order_relaxed);
    const float garrison = g_garrison.load(std::memory_order_relaxed);
    const float animals = g_animals.load(std::memory_order_relaxed);
    if (!playing || !g_on.load(std::memory_order_relaxed) ||
        !(size > 1.0f || garrison > 1.0f || animals > 1.0f)) {
        return;
    }
    const uint64_t now = GetTickCount64();
    if (now - g_groupLastLook < kScanMs) {
        return;
    }
    g_groupLastLook = now;
    const uintptr_t jin = Get<uintptr_t>(g_base + horde::kLocalHero, 0);
    float jinAt[3] = {};
    if (!jin || VtableRva(jin) != animal::kHeroVtable ||
        !Read(jin + horde::kPlace, jinAt, sizeof(jinAt)) || !std::isfinite(jinAt[0])) {
        return;
    }
    ReadSystemic(now);
    // The hostile people near Jin (AllFoes.h: living, not animals or villagers, of the hostile
    // side): the horde's team byte reads open-world enemies as allies, this does not.
    static debugtools::NearFoe listed[kMostGroupFoes];  // large: not on the game's stack
    static uintptr_t foes[kMostGroupFoes];
    const int nf = debugtools::AllFoesNear(listed, kMostGroupFoes, groups::kNearCm, nullptr);
    for (int i = 0; i < nf; ++i) foes[i] = listed[i].who;
    std::sort(foes, foes + nf);
    const uintptr_t manager = Get<uintptr_t>(g_base + horde::kSpawnManager, 0);
    const int cap = g_groupCap.load(std::memory_order_relaxed);
    const float fps = g_groupFps.load(std::memory_order_relaxed);
    const bool room = spawnsys::Rate().Room(fps);

    std::lock_guard lock(g_hordeLock);
    int alive = 0;
    int ours = CheckOurs(&alive);
    const bool due = groups::Due(room, now, g_groupLastBatch);
    int batchLeft = groups::kBatch;
    int madeNow = 0, wanting = 0, nearCount = 0, systemic = 0, wildlife = 0;
    for (int r = 0; r < g_rosterList.count(); ++r) {
        const uintptr_t roster = g_rosterList.at(r);
        // An Oni group's own roster is not made bigger with copies of its Mongol data entries.
        if (!IsRoster(roster) || onigroups::OwnsRoster(roster)) continue;
        const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
        const int32_t n = Get<int32_t>(roster + horde::kMemberCount, 0);
        int hostile = 0, donors = 0, beasts = 0, beastDonors = 0;
        uintptr_t donor[kMostDonors] = {};
        uintptr_t beastDonor[kMostDonors] = {};
        float firstAt[3] = {}, beastAt[3] = {};
        for (int i = 0; list && i < n && i < kMostMembersRead; ++i) {
            const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
            const uintptr_t who = member ? Get<uintptr_t>(member + horde::kMemberPerson, 0) : 0;
            if (!who || IsOursAny(member)) continue;
            if (!std::binary_search(foes, foes + nf, who)) {
                // Not a hostile person: a hostile animal of the game's own (a wildlife group)?
                float at[3] = {};
                if (animals > 1.0f && WildAnimalNear(who, jinAt, at)) {
                    if (beasts == 0) std::memcpy(beastAt, at, sizeof(beastAt));
                    ++beasts;
                    if (beastDonors < kMostDonors) beastDonor[beastDonors++] = member;
                }
                continue;
            }
            if (hostile == 0) Read(who + horde::kPlace, firstAt, sizeof(firstAt));
            ++hostile;
            if (donors < kMostDonors) donor[donors++] = member;
        }
        Group* g = FindGroup(roster);
        // A roster with no hostile people near but hostile animals is a wildlife group (one with
        // both stays a group of people: its animals are not copied).
        const bool wild = hostile == 0 && beasts > 0 && (!g || g->kind == groups::Kind::Wildlife);
        if (wild) {
            hostile = beasts;
            donors = beastDonors;
            std::memcpy(donor, beastDonor, sizeof(donor));
            std::memcpy(firstAt, beastAt, sizeof(firstAt));
        } else if (g && g->kind == groups::Kind::Wildlife) {
            continue;  // a wildlife group with no animal near now
        }
        if (hostile == 0) {
            continue;  // none of the game's own hostile members near now (a known group stays)
        }
        g_rosterList.Touch(r, now);
        if (!g) {
            for (Group& spare : g_bigGroups) {
                if (!spare.roster) {
                    g = &spare;
                    break;
                }
            }
            if (!g) continue;
            *g = Group{};
            g->roster = roster;
            g->startMs = g_rosterList.seen(r);
            g->firstMs = now;
            std::memcpy(g->at, firstAt, sizeof(firstAt));
            float nearest = -1.0f;
            for (int s = 0; s < g_slotCount; ++s) {
                const float dx = g_slotAt[s][0] - firstAt[0], dy = g_slotAt[s][1] - firstAt[1];
                const float cm = std::sqrt(dx * dx + dy * dy);
                if (nearest < 0.0f || cm < nearest) nearest = cm;
            }
            g->slotCm = nearest;
            const bool bySlot = nearest >= 0.0f && nearest <= groups::kSlotNearCm;
            const bool byRise = groups::NearRise(g->startMs, g_rises, kMostRises);
            g->kind = wild ? groups::Kind::Wildlife
                           : (bySlot || byRise ? groups::Kind::Systemic : groups::Kind::Garrison);
            g->base = hostile;
            const float mult = groups::Mult(g->kind, size, garrison, animals);
            const uintptr_t firstWho = Get<uintptr_t>(donor[0] + horde::kMemberPerson, 0);
            Log("groups: a %s group (roster %p, task word %u, %s, the first %s): %d of the game's "
                "members, %.0f m from Jin; x%.2f: %d to add",
                groups::KindName(g->kind), reinterpret_cast<void*>(roster),
                static_cast<unsigned>(Get<uint16_t>(roster + 0xD8, 0xFFFF)),
                bySlot ? "near a live systemic slot" : (byRise ? "started as a pool spawned" : "no systemic spawn near"),
                animal::Name(firstWho ? Get<int32_t>(firstWho + horde::kArchetype, -1) : -1),
                hostile, Meters(firstAt, jinAt), static_cast<double>(mult),
                groups::Wanted(hostile, mult));
        }
        if (hostile > g->base) g->base = hostile;
        ++nearCount;
        if (g->kind == groups::Kind::Systemic) ++systemic;
        if (g->kind == groups::Kind::Wildlife) ++wildlife;
        const float mult = groups::Mult(g->kind, size, garrison, animals);
        const int wanted = groups::Wanted(g->base, mult);
        // Each refusal is logged, at most once in kWhyLogMs a group.
        const auto why = [&](const char* reason) {
            if (now - g->lastWhyMs < kWhyLogMs) return;
            g->lastWhyMs = now;
            Log("groups: %s group, roster %p: %d of %d added to the game's %d (x%.2f), none now: %s",
                groups::KindName(g->kind), reinterpret_cast<void*>(roster), g->added, wanted,
                g->base, static_cast<double>(mult), reason);
        };
        if (wanted <= g->added) continue;
        if (g->failures >= groups::kMostFailures) {
            ++g_failStops;
            why("stopped: its members did not appear twice");
            continue;
        }
        if (!manager) {
            ++g_noManager;
            why("no spawn manager");
            continue;
        }
        ++wanting;
        if (!due) {
            if (!room) why("the frame rate is under the guard (more_enemies.txt fps)");
            continue;
        }
        if (batchLeft <= 0) continue;
        // In view, or nearer than horde::kNearestCm (the place first seen; the spawn system puts
        // each copy's person beside a living member of the group, SpawnSystem.h PersonSpot):
        // waits kWaitInViewMs, too near twice that. Before
        // 2026-12-09 a group first seen within 12 m of the eye never got any.
        const float score = horde::SpotScore(g->at, eye, yaw);
        const uint64_t waited = now - g->firstMs;
        if (!horde::SpotOk(score, waited) && !(score <= -1000.0f && waited >= 2 * horde::kWaitInViewMs)) {
            if (score <= -1000.0f) {
                ++g_nearWaits;
                why("its place is too near Jin's eyes; waiting");
            } else {
                ++g_viewWaits;
                why("its place is in view; waiting");
            }
            continue;
        }
        const int k = groups::Batch(wanted, g->added, ours, cap, batchLeft);
        if (k <= 0) {
            ++g_capWaits;
            why("ours are at the cap (more_enemies.txt cap)");
            continue;
        }
        int made = 0;
        const char* refused = nullptr;
        for (int j = 0; j < k && donors > 0; ++j) {
            const uintptr_t from = donor[g->nextDonor++ % donors];
            spawnsys::Request req;
            req.caller = spawnsys::Caller::Groups;
            req.faction = spawnsys::Faction::Mongol;
            req.roster = roster;
            req.entry = EntryOf(roster, from);
            spawnsys::Refusal no = spawnsys::Refusal::None;
            const char* reason = "";
            const uintptr_t member = spawnsys::Spawn(req, &reason, &no);
            if (!member) {
                switch (no) {
                    case spawnsys::Refusal::NoEntry: ++g_noEntry; break;
                    case spawnsys::Refusal::Full: ++g_noSlot; break;
                    case spawnsys::Refusal::MayNot: ++g_mayNo; break;
                    case spawnsys::Refusal::MakeFailed: ++g_makeNo; break;
                    case spawnsys::Refusal::Cap: ++g_capWaits; break;
                    case spawnsys::Refusal::Fps: ++g_fpsWaits; break;
                    case spawnsys::Refusal::Budget: ++g_budgetWaits; break;
                    default: break;
                }
                if (!spawnsys::Limit(no)) ++g_groupsRefused;
                refused = reason;
                if (spawnsys::Limit(no)) break;  // a wait, not a refusal: the next look tries
                continue;
            }
            ++made;
            if (g->kind == groups::Kind::Wildlife) ++g_animalsAdded;
        }
        if (made < k && refused) why(refused);
        if (made > 0) {
            g->added += made;
            ours += made;
            batchLeft -= made;
            madeNow += made;
            g_groupsAdded += static_cast<uint64_t>(made);
            Log("groups: %s group, roster %p: +%d (%d of %d added to the game's %d, x%.2f); ours "
                "%d alive and %d waiting to appear (cap %d); %d foes within %.0f m; %.0f fps",
                groups::KindName(g->kind), reinterpret_cast<void*>(roster), made, g->added,
                wanted, g->base, static_cast<double>(mult), alive, ours - alive, cap, nf,
                static_cast<double>(groups::kNearCm) / 100.0, spawnsys::Rate().Fps());
        }
    }
    if (madeNow > 0) {
        g_groupLastBatch = now;
    } else if (wanting > 0 && !room) {
        ++g_fpsWaits;
    }
    // Every 10 s while on, even with no group (bout 243 had no "groups:" line at all, so
    // nothing said whether a group was seen).
    if (now - g_groupLastSummary >= kGroupSummaryMs) {
        g_groupLastSummary = now;
        unsigned long long u[] = {g_groupsAdded, g_groupsFailed, g_groupsRefused, g_noEntry, g_noSlot,
                                  g_mayNo,       g_makeNo,       g_failStops,     g_noManager,
                                  g_fpsWaits,    g_viewWaits,    g_nearWaits,     g_capWaits};
        Log("groups: x%.2f systemic, x%.2f garrison, x%.2f animals; %d groups near Jin (%d systemic, "
            "%d wildlife; %llu animals added in all), %d wanting "
            "more; %llu added in all, %llu never appeared, %llu refused (%llu no entry, %llu no "
            "room, %llu MaySpawn, %llu MakeMember), %llu stops after failures, %llu with no "
            "manager; ours %d alive, %d waiting (cap %d); waits: %llu frame rate (under %.0f "
            "fps), %llu in view, %llu too near, %llu at the cap, %llu for the spawn budget; %.0f fps; %d foes within %.0f "
            "m (living hostile people near Jin); the game's pawns %d; %d rosters tracked (%llu "
            "evicted); %d live systemic slots",
            static_cast<double>(size), static_cast<double>(garrison), static_cast<double>(animals),
            nearCount, systemic, wildlife, static_cast<unsigned long long>(g_animalsAdded), wanting,
            u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7], u[8], alive, ours - alive, cap, u[9],
            static_cast<double>(fps), u[10], u[11], u[12],
            static_cast<unsigned long long>(g_budgetWaits), spawnsys::Rate().Fps(), nf,
            static_cast<double>(groups::kNearCm) / 100.0, Get<int32_t>(g_base + kPawnCount, -1),
            g_rosterList.count(), static_cast<unsigned long long>(g_rostersEvicted), g_slotCount);
    }
}

}  // namespace

void SetHorde(bool on, const horde::Settings& settings) {
    bool changed = false;
    {
        std::lock_guard lock(g_hordeLock);
        const horde::Settings& o = g_horde;
        changed = o.enemies != settings.enemies || o.ratio != settings.ratio ||
                  o.cap != settings.cap || o.minFps != settings.minFps ||
                  o.minAllies != settings.minAllies || o.wave != settings.wave ||
                  o.gap != settings.gap || o.most != settings.most ||
                  o.allyHarm != settings.allyHarm || o.keep != settings.keep;
        g_horde = settings;
    }
    g_harmScale.store(settings.allyHarm, std::memory_order_relaxed);
    g_harmKeep.store(settings.keep, std::memory_order_relaxed);
    const bool was = g_hordeOn.exchange(on);
    if (!on) {
        g_harmBig.store(false, std::memory_order_relaxed);
        g_bigShared.store(false, std::memory_order_relaxed);
    }
    if (was == on && !changed) {
        return;
    }
    if (!on) {
        Log("horde: off (the enemies it added stay with their rosters; allies take the game's "
            "own damage)");
        return;
    }
    Log("horde: ON%s: in a story battle where at least %d allies fought near Jin, at least %d "
        "Mongols near him (%.2f for each of Jin and his allies if more), at most %d at once, "
        "waves of up to %d every %.0f s while the game makes at least %.0f frames a second, at "
        "most %d added in one fight; no allies added; the Mongols' hits on samurai allies do "
        "%.2f times the damage while more than %d allies are near",
        g_hordeReady ? "" : " (NOT ready: the game's code is not as expected, nothing is added)",
        settings.minAllies, settings.enemies, static_cast<double>(settings.ratio), settings.cap,
        settings.wave, static_cast<double>(settings.gap), static_cast<double>(settings.minFps),
        settings.most, static_cast<double>(settings.allyHarm), settings.keep);
}

bool HordeBigBattle() { return g_bigShared.load(std::memory_order_relaxed); }

int RosterKinds(RosterKind* out, int most) {
    if (!g_hordeReady || !out || most <= 0) {
        return 0;
    }
    std::lock_guard lock(g_hordeLock);
    int n = 0;
    auto note = [&](uint64_t kind, int32_t archetype) {
        if (!kind) return;
        for (int i = 0; i < n; ++i) {
            if (out[i].kind == kind) {
                if (out[i].archetype < 0) out[i].archetype = archetype;
                return;
            }
        }
        if (n < most) out[n++] = RosterKind{kind, archetype};
    };
    for (int r = 0; r < g_rosterList.count(); ++r) {
        const uintptr_t roster = g_rosterList.at(r);
        if (!IsRoster(roster)) continue;
        // Its members first: the kind and what it spawned.
        const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
        const int32_t members = Get<int32_t>(roster + horde::kMemberCount, 0);
        for (int i = 0; list && i < members && i < kMostMembersRead; ++i) {
            const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
            const uintptr_t who = Get<uintptr_t>(member + horde::kMemberPerson, 0);
            const int32_t archetype =
                who && IsPerson(who) ? Get<int32_t>(who + horde::kArchetype, -1) : -1;
            if (member) note(Get<uint64_t>(member + horde::kMemberKind, 0), archetype);
        }
        // Then its data's entries, spawned or not.
        const uintptr_t data = Get<uintptr_t>(roster + horde::kRosterData, 0);
        const uintptr_t entries = Get<uintptr_t>(data + horde::kEntries, 0);
        const int32_t count = Get<int32_t>(data + horde::kEntryCount, 0);
        for (int i = 0; data && entries && i < count && i < kMostEntriesRead; ++i) {
            note(Get<uint64_t>(entries + static_cast<uintptr_t>(i) * horde::kEntryStride, 0), -1);
        }
    }
    return n;
}

int CloneDonors(const float around[3], CloneDonor* out, int most) {
    if (!g_hordeReady || !out || most <= 0 || !around) {
        return 0;
    }
    const uintptr_t manager = Get<uintptr_t>(g_base + horde::kSpawnManager, 0);
    const uint8_t heroTeam = Get<uint8_t>(g_base + horde::kHeroTeam, 0xFF);
    std::lock_guard lock(g_hordeLock);
    int n = 0;
    for (int r = 0; r < g_rosterList.count(); ++r) {
        const uintptr_t roster = g_rosterList.at(r);
        if (!IsRoster(roster)) continue;
        const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
        const int32_t members = Get<int32_t>(roster + horde::kMemberCount, 0);
        CloneDonor best;
        float bestCm = 0.0f;
        for (int i = 0; list && i < members && i < kMostMembersRead; ++i) {
            const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
            const uintptr_t who = Get<uintptr_t>(member + horde::kMemberPerson, 0);
            if (!member || !who || IsOursAny(member)) continue;
            const Person p = ReadPerson(who, heroTeam);
            if (!p.who) continue;
            const float cm = Meters(p.at, around) * 100.0f;
            // The living before the dead, then the nearest: a group whose nearest member has fallen still has
            // a donor (the follower probe, 2026-12-28 09:49: 4 m from a friendly camp and "0 friendly").
            if (best.member && (p.alive == best.alive ? cm >= bestCm : best.alive)) continue;
            best = CloneDonor{};
            best.roster = roster;
            best.member = member;
            best.person = who;
            best.kind = Get<uint64_t>(member + horde::kMemberKind, 0);
            best.archetype = Get<int32_t>(who + horde::kArchetype, -1);
            best.faction = Get<int32_t>(who + 0x3670, -1);
            best.relation = Get<int32_t>(who + 0x367C, -1);
            std::memcpy(best.at, p.at, sizeof(best.at));
            best.alive = p.alive;
            best.fighter = p.fighter;
            best.heroTeam = p.ally;
            bestCm = cm;
        }
        if (!best.member) continue;
        best.maySpawn = manager && best.kind && CallMaySpawn(manager, best.kind);
        // Kept nearest first; the farthest goes when full.
        int at = n;
        while (at > 0 && Meters(out[at - 1].at, around) * 100.0f > bestCm) --at;
        if (at >= most) continue;
        const int last = n < most ? n : most - 1;
        for (int k = last; k > at; --k) out[k] = out[k - 1];
        out[at] = best;
        if (n < most) ++n;
    }
    return n;
}

bool TracksRoster(uintptr_t roster) {
    std::lock_guard lock(g_hordeLock);
    for (int r = 0; r < g_rosterList.count(); ++r) {
        if (roster && g_rosterList.at(r) == roster) return true;
    }
    return false;
}

uintptr_t RosterMemberOf(uintptr_t person, uintptr_t* roster) {
    if (roster) *roster = 0;
    if (!g_hordeReady || !person) {
        return 0;
    }
    std::lock_guard lock(g_hordeLock);
    for (int r = 0; r < g_rosterList.count(); ++r) {
        const uintptr_t ro = g_rosterList.at(r);
        if (!IsRoster(ro)) continue;
        const uintptr_t list = Get<uintptr_t>(ro + horde::kMembers, 0);
        const int32_t members = Get<int32_t>(ro + horde::kMemberCount, 0);
        for (int i = 0; list && i < members && i < kMostMembersRead; ++i) {
            const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
            if (member && Get<uintptr_t>(member + horde::kMemberPerson, 0) == person) {
                if (roster) *roster = ro;
                return member;
            }
        }
    }
    return 0;
}

int HostileRostersNear(const float jinAt[3], float farCm, HostileRoster* out, int most) {
    if (!g_hordeReady || !out || most <= 0 || !jinAt) return 0;
    const uint8_t heroTeam = Get<uint8_t>(g_base + horde::kHeroTeam, 0xFF);
    std::lock_guard lock(g_hordeLock);
    int n = 0;
    for (int r = 0; r < g_rosterList.count() && n < most; ++r) {
        const uintptr_t roster = g_rosterList.at(r);
        if (!IsRoster(roster) || onigroups::OwnsRoster(roster)) continue;  // an Oni group's own
        const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
        const int32_t members = Get<int32_t>(roster + horde::kMemberCount, 0);
        HostileRoster h;
        for (int i = 0; list && i < members && i < kMostMembersRead; ++i) {
            const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
            const uintptr_t who = member ? Get<uintptr_t>(member + horde::kMemberPerson, 0) : 0;
            if (!who || IsOursAny(member)) continue;
            const Person p = ReadPerson(who, heroTeam);
            if (!p.who || !p.fighter || !p.enemy || !p.alive) continue;
            const float cm = Meters(p.at, jinAt) * 100.0f;
            if (cm > farCm) continue;
            ++h.hostile;
            if (!h.member || cm < h.cm) {
                h.member = member;
                h.cm = cm;
                std::memcpy(h.at, p.at, sizeof(h.at));
            }
        }
        if (!h.member) continue;
        h.roster = roster;
        out[n++] = h;
    }
    return n;
}

uintptr_t MakeClone(uintptr_t roster, uintptr_t member, const char** why) {
    const char* unused = nullptr;
    const char** reason = why ? why : &unused;
    if (!g_hordeReady) {
        *reason = "the roster code is not as expected";
        return 0;
    }
    std::lock_guard lock(g_hordeLock);
    if (!IsRoster(roster)) {
        *reason = "the roster is gone";
        return 0;
    }
    spawnsys::Request r;
    r.caller = spawnsys::Caller::Clones;
    r.faction = spawnsys::Faction::Ally;  // Jin's side (turned when it appears): no census, no feed
    r.roster = roster;
    r.entry = EntryOf(roster, member);
    return spawnsys::Spawn(r, reason);
}

uintptr_t ClonePerson(uintptr_t member) {
    const uintptr_t who = member ? Get<uintptr_t>(member + horde::kMemberPerson, 0) : 0;
    return who && IsPerson(who) ? who : 0;
}

const char* ReleaseClone(uintptr_t roster, uintptr_t member) {
    if (!g_hordeReady || !member) return "no member";
    (void)roster;  // the registry knows it
    // Never taken out of its roster and freed (bout 241's crash): defeated by the game's code.
    return spawnsys::Release(member, "clones");
}

namespace {
uintptr_t MakeOfKindAs(uint64_t kind, const float jinAt[3], float nearCm, const char** why,
                       spawnsys::Caller caller, spawnsys::Faction faction);
}  // namespace

uintptr_t MakeOfKind(uint64_t kind, const float jinAt[3], float nearCm, const char** why) {
    return MakeOfKindAs(kind, jinAt, nearCm, why, spawnsys::Caller::Legends,
                        spawnsys::Faction::Oni);
}

uintptr_t MakeAllyOfKind(uint64_t kind, const float jinAt[3], float nearCm, const char** why) {
    return MakeOfKindAs(kind, jinAt, nearCm, why, spawnsys::Caller::Spirit,
                        spawnsys::Faction::Ally);
}

namespace {
uintptr_t MakeOfKindAs(uint64_t kind, const float jinAt[3], float nearCm, const char** why,
                       spawnsys::Caller caller, spawnsys::Faction faction) {
    const char* dummy = nullptr;
    const char*& reason = why ? *why : dummy;
    reason = "";
    if (!g_hordeReady) {
        reason = "the horde's code is not as expected";
        return 0;
    }
    const uintptr_t manager = Get<uintptr_t>(g_base + horde::kSpawnManager, 0);
    if (!manager || !kind) {
        reason = "no spawn manager";
        return 0;
    }
    if (!CallMaySpawn(manager, kind)) {
        reason = "the spawn manager may not spawn it (its prefab is not loaded)";
        return 0;
    }
    const uint8_t heroTeam = Get<uint8_t>(g_base + horde::kHeroTeam, 0xFF);
    std::lock_guard lock(g_hordeLock);
    for (int r = 0; r < g_rosterList.count(); ++r) {
        const uintptr_t roster = g_rosterList.at(r);
        if (!IsRoster(roster)) continue;
        const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
        const int32_t n = Get<int32_t>(roster + horde::kMemberCount, 0);
        for (int i = 0; list && i < n && i < kMostMembersRead; ++i) {
            const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
            const uintptr_t who = Get<uintptr_t>(member + horde::kMemberPerson, 0);
            if (!member || !who || IsOursAny(member)) continue;
            const Person p = ReadPerson(who, heroTeam);
            if (!p.who || !p.fighter || !p.enemy || !p.alive ||
                Meters(p.at, jinAt) * 100.0f > nearCm) {
                continue;
            }
            spawnsys::Request q;
            q.caller = caller;
            q.faction = faction;
            q.roster = roster;
            q.entry = EntryOf(roster, member);
            q.kind = kind;  // a copy of the fighter's entry with the Oni kind
            if (!q.entry) continue;
            return spawnsys::Spawn(q, &reason);
        }
    }
    reason = "no roster with an enemy near Jin";
    return 0;
}
}  // namespace

uintptr_t MakeCopyNear(const float jinAt[3], float nearCm, spawnsys::Caller caller,
                       spawnsys::Faction faction, bool (*takes)(int32_t archetype),
                       const char** why, int32_t* donor) {
    const char* dummy = nullptr;
    const char*& reason = why ? *why : dummy;
    reason = "";
    if (!g_hordeReady) {
        reason = "the horde's code is not as expected";
        return 0;
    }
    const uint8_t heroTeam = Get<uint8_t>(g_base + horde::kHeroTeam, 0xFF);
    std::lock_guard lock(g_hordeLock);
    uintptr_t bestRoster = 0, bestMember = 0;
    int32_t bestArchetype = -1;
    float bestCm = nearCm;
    int fighters = 0;
    for (int r = 0; r < g_rosterList.count(); ++r) {
        const uintptr_t roster = g_rosterList.at(r);
        if (!IsRoster(roster)) continue;
        const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
        const int32_t n = Get<int32_t>(roster + horde::kMemberCount, 0);
        for (int i = 0; list && i < n && i < kMostMembersRead; ++i) {
            const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
            const uintptr_t who = Get<uintptr_t>(member + horde::kMemberPerson, 0);
            if (!member || !who || IsOursAny(member)) continue;
            const Person p = ReadPerson(who, heroTeam);
            if (!p.who || !p.fighter || !p.enemy || !p.alive) continue;
            const float cm = Meters(p.at, jinAt) * 100.0f;
            if (!(cm <= nearCm)) continue;
            ++fighters;
            const int32_t archetype = Get<int32_t>(who + horde::kArchetype, -1);
            if (takes && !takes(archetype)) continue;
            if (cm <= bestCm && EntryOf(roster, member)) {
                bestCm = cm;
                bestRoster = roster;
                bestMember = member;
                bestArchetype = archetype;
            }
        }
    }
    if (!bestRoster) {
        reason = fighters ? "no enemy of a kind it takes near Jin (only archers, villagers or named ones)"
                          : "no roster with an enemy of the game's near Jin";
        return 0;
    }
    if (donor) *donor = bestArchetype;
    spawnsys::Request q;
    q.caller = caller;
    q.faction = faction;
    q.roster = bestRoster;
    q.entry = EntryOf(bestRoster, bestMember);
    q.kind = 0;  // the entry's own kind
    return spawnsys::Spawn(q, &reason);
}

int CheckKindMade(uintptr_t* appeared, int most, int* alive) {
    spawnsys::Note notes[spawnsys::Inbox::kSize];
    const int n = spawnsys::TakeNotes(spawnsys::Caller::Legends, notes, spawnsys::Inbox::kSize);
    int shown = 0;
    for (int i = 0; i < n; ++i) {
        if (notes[i].event == spawnsys::Event::Appeared && appeared && shown < most) {
            appeared[shown++] = notes[i].person;
        } else if (notes[i].event == spawnsys::Event::NeverAppeared) {
            Log("legends: a member made by `spawn` in roster %p did not appear in %.0f s (retired "
                "by the spawn system)",
                reinterpret_cast<void*>(notes[i].roster),
                static_cast<double>(horde::kAppearMs) / 1000.0);
        }
    }
    if (alive) *alive = spawnsys::AliveCount(spawnsys::ByCaller(spawnsys::Caller::Legends));
    return shown;
}

bool MaySpawnKind(uint64_t kind, bool* answer) {
    return g_hordeReady && spawnsys::MaySpawn(kind, answer);
}

int ReinforceRoster(uintptr_t roster, int n, int firstEntry, const char** why) {
    const char* dummy = nullptr;
    const char*& reason = why ? *why : dummy;
    reason = "";
    if (!g_hordeReady) {
        reason = "the roster code is not as expected";
        return 0;
    }
    if (n <= 0) return 0;
    std::lock_guard lock(g_hordeLock);
    const uintptr_t manager = Get<uintptr_t>(g_base + horde::kSpawnManager, 0);
    if (!manager) {
        reason = "no spawn manager";
        return 0;
    }
    if (!IsRoster(roster)) {
        reason = "not a roster (its vtable)";
        return 0;
    }
    const uintptr_t data = Get<uintptr_t>(roster + horde::kRosterData, 0);
    const uintptr_t entries = Get<uintptr_t>(data + horde::kEntries, 0);
    const int32_t count = Get<int32_t>(data + horde::kEntryCount, 0);
    if (!data || !entries || count <= 0 || count > kMostEntriesRead) {
        reason = "the roster has no entries";
        return 0;
    }
    int made = 0, refused = 0;
    for (int k = 0; k < count * 2 && made < n; ++k) {
        const int i = (firstEntry + k) % count;
        const uintptr_t entry = entries + static_cast<uintptr_t>(i) * horde::kEntryStride;
        const uint64_t kind = Get<uint64_t>(entry, 0);
        if (!kind || !CallMaySpawn(manager, kind)) {
            ++refused;
            continue;
        }
        // Through the spawn system (caller fortress: counted, never refused by its limits), so
        // a member that never appears is retired as every other.
        spawnsys::Request r;
        r.caller = spawnsys::Caller::Fortress;
        r.faction = spawnsys::Faction::Mongol;
        r.roster = roster;
        r.entry = entry;
        const char* said = "";
        if (spawnsys::Spawn(r, &said)) {
            ++made;
        } else {
            reason = said;
        }
    }
    if (made == 0 && !*reason) reason = refused ? "the spawn manager refused every entry" : "none";
    return made;
}

void HordeHit(uintptr_t target, uintptr_t hit) {
    if (!g_hordeOn.load(std::memory_order_relaxed)) {
        return;
    }
    const int team = g_harmTeam.load(std::memory_order_relaxed);
    if (team < 0 || !IsPerson(target)) {
        return;
    }
    uintptr_t by = Get<uintptr_t>(hit + horde::kHitAttacker, 0);
    const uintptr_t raw = by;
    if (by && VtableRva(by) == horde::kWeaponVtable) {
        // A weapon: its owner (RE-NOTES "Real hits").
        by = Get<uintptr_t>(Get<uintptr_t>(by + horde::kWeaponHolder, 0) + horde::kHolderOwner, 0);
    }
    const int hostile = realhit::HostileSide();
    const horde::Side targetSide = horde::SideOf(realhit::SideOfPerson(target), hostile);
    if (!by || by == target || !IsPerson(by)) {
        // Bouts 160 and 161 never harmed an ally: say what hit Jin's side instead.
        if (targetSide == horde::Side::Ally && by != target) {
            g_allyHitNoAttacker.fetch_add(1, std::memory_order_relaxed);
            g_allyHitAttackerVt.store(raw ? VtableRva(raw) : 0, std::memory_order_relaxed);
        }
        return;  // Jin (CHero) is never "by": his hits are left alone
    }
    // By the game's side test (horde::SideOf), not the team byte, which reads the enemies as
    // allies (fix/horde-sides).
    horde::AllyHit h;
    h.targetAlly = targetSide == horde::Side::Ally;
    h.byEnemy = horde::SideOf(realhit::SideOfPerson(by), hostile) == horde::Side::Enemy;
    if (!h.targetAlly || !h.byEnemy) {
        return;
    }
    h.archetype = Get<int32_t>(target + horde::kArchetype, -1);
    float at[3] = {};
    const float jin[2] = {g_harmJinX.load(std::memory_order_relaxed),
                          g_harmJinY.load(std::memory_order_relaxed)};
    if (Read(target + horde::kPlace, at, sizeof(at))) {
        const float dx = at[0] - jin[0], dy = at[1] - jin[1];
        h.nearJin = std::isfinite(dx) && std::isfinite(dy) &&
                    dx * dx + dy * dy <= horde::kNearCm * horde::kNearCm;
    }
    if (!h.nearJin) {
        return;
    }
    if (h.archetype == horde::kSamurai) {
        std::lock_guard lock(g_recentLock);
        g_recent.Note(target, GetTickCount64());
    }
    h.big = g_harmBig.load(std::memory_order_relaxed);
    h.alliesNear = g_harmAllies.load(std::memory_order_relaxed);
    h.targetMost = Get<float>(target + horde::kMostHealth, 0.0f);
    horde::Settings s;
    s.allyHarm = g_harmScale.load(std::memory_order_relaxed);
    s.keep = g_harmKeep.load(std::memory_order_relaxed);
    const horde::AllyWhy why = horde::Judge(s, h);
    g_allyWhy[static_cast<int>(why)].fetch_add(1, std::memory_order_relaxed);
    if (why == horde::AllyWhy::NotSamurai) {
        g_allyWhyArchetype.store(h.archetype, std::memory_order_relaxed);
    } else if (why == horde::AllyWhy::TooStrong) {
        g_allyWhyMost.store(h.targetMost, std::memory_order_relaxed);
    }
    if (why != horde::AllyWhy::Harmed) {
        return;
    }
    float amount = 0.0f;
    if (!Read(hit + horde::kHitAmount, &amount, sizeof(amount))) {
        return;
    }
    const float harder = horde::Harmed(amount, s.allyHarm);
    if (harder == amount) {
        return;
    }
    if (!WriteFloat(hit + horde::kHitAmount, harder)) {
        return;
    }
    const uint32_t n = g_harmed.fetch_add(1, std::memory_order_relaxed) + 1;
    if (n <= 3 || n % 10 == 0) {
        Log("horde: a Mongol's hit on samurai %p: %.1f made %.1f (%u in this fight, %d allies "
            "near)",
            reinterpret_cast<void*>(target), static_cast<double>(amount),
            static_cast<double>(harder), n, h.alliesNear);
    }
}

void HordeTick(const float eye[3], float yaw, bool playing) {
    if (!g_hordeReady) {
        return;
    }
    // The headset's view for the spawn system's never-in-view rule (SpawnView.h), and what leaves
    // Jin out of rays (the camera update's, realhit::RayIgnore: the world between the eyes and a spot).
    if (eye && playing) spawnsys::NoteView(eye, yaw, realhit::RayIgnore());
    // The spawn system first: the frame rate (each game frame), and every member of the mod's
    // (appeared, died, retired) four times a second, before its callers look.
    spawnsys::Tick(playing);
    // more_enemies.txt `size` / `garrison`: bigger groups (needs only the roster hooks).
    GroupTick(eye, yaw, playing);
    // oni.txt: the Oni groups, beside the game's Mongols (OniGroups.h).
    onigroups::Tick(eye, yaw, playing);
    // The menu's practice yard: its dummies (PracticeYard.h).
    practiceyard::Tick(eye, yaw, playing);
    // legends_world.txt's red: where the head looks, for "an Oni ahead" (LegendsWorld.h).
    legendsworld::NoteView(eye, yaw);
    overrun::NoteView(eye, yaw);
    if (!g_hordeOn.load(std::memory_order_relaxed) || !playing) {
        g_harmBig.store(false, std::memory_order_relaxed);  // no harder hits in a cutscene
        return;
    }
    const uint64_t now = GetTickCount64();
    if (now - g_lastScan < kScanMs) {
        return;
    }
    g_lastScan = now;
    const uintptr_t jin = Get<uintptr_t>(g_base + horde::kLocalHero, 0);
    float jinAt[3] = {};
    if (!jin || VtableRva(jin) != animal::kHeroVtable ||
        !Read(jin + horde::kPlace, jinAt, sizeof(jinAt)) || !std::isfinite(jinAt[0])) {
        return;
    }
    const uint8_t heroTeam = Get<uint8_t>(g_base + horde::kHeroTeam, 0xFF);
    std::lock_guard lock(g_hordeLock);
    const horde::Settings s = g_horde;
    static Census c;  // large: not on the stack of the game's thread
    c = Census{};
    Look(jinAt, heroTeam, &c);
    CountWorld(&c);
    CountRecentAllies(jinAt, heroTeam, now, &c);
    c.count.ours = c.extrasAlive;
    CheckExtras(now, jinAt, eye, yaw);
    if (horde::Fighting(c.count)) {
        if (!g_fightSeen || now - g_fightSeen > horde::kFightGapMs) {
            ++g_fights;
            g_made = 0;
            g_failures = 0;
            g_lastWave = 0;
            g_waveWanted = 0;
            g_lastTarget = -1;
            g_big = false;
            g_harmed.store(0, std::memory_order_relaxed);
            for (auto& n : g_allyWhy) n.store(0, std::memory_order_relaxed);
            g_allyHitNoAttacker.store(0, std::memory_order_relaxed);
            g_bled.store(0, std::memory_order_relaxed);
        }
        g_fightSeen = now;
    } else if (g_fightSeen && now - g_fightSeen > horde::kFightGapMs) {
        g_big = false;  // quiet for long: the battle is over
    }
    const bool wasBig = g_big;
    g_big = horde::Big(s, g_big, c.count.allies, c.count.enemies);
    if (g_big && !wasBig) {
        Log("horde: fight %llu is a big battle (%d allies near Jin): at least %d Mongols from "
            "now on, however many allies fall",
            static_cast<unsigned long long>(g_fights), c.count.allies, s.enemies);
    }
    // For the damage function: the allies fall faster while this is a big battle.
    g_harmTeam.store(heroTeam == 0xFF ? -1 : heroTeam, std::memory_order_relaxed);
    g_harmJinX.store(jinAt[0], std::memory_order_relaxed);
    g_harmJinY.store(jinAt[1], std::memory_order_relaxed);
    g_harmAllies.store(c.count.allies, std::memory_order_relaxed);
    g_harmBig.store(g_big, std::memory_order_relaxed);
    g_bigShared.store(g_big, std::memory_order_relaxed);
    // The allies bleed (IntroHorde.h Bled): they fall whether or not a Mongol's hit is seen.
    static uint64_t lastBleed = 0;
    const float bleedSeconds = lastBleed ? static_cast<float>(now - lastBleed) / 1000.0f : 0.0f;
    lastBleed = now;
    if (g_big && c.count.allies > s.keep && c.count.enemies > 0) {
        for (int i = 0; i < c.allyCount; ++i) {
            const uintptr_t who = c.ally[i];
            if (!IsPerson(who) || Get<int32_t>(who + horde::kArchetype, -1) != horde::kSamurai ||
                Get<int32_t>(who + horde::kLife, -1) != 0) {
                continue;
            }
            const float health = Get<float>(who + horde::kHealth, 0.0f);
            const float after = horde::Bled(s, health, Get<float>(who + horde::kMostHealth, 0.0f),
                                            bleedSeconds);
            if (after < health && WriteFloat(who + horde::kHealth, after)) {
                g_bled.fetch_add(1, std::memory_order_relaxed);
            }
        }
    }
    c.count.made = g_made;
    const int target = horde::Target(s, g_big, c.count.allies);
    const int want = g_failures < horde::kMostFailures ? horde::Wave(s, g_big, c.count) : 0;
    int made = 0;
    if (want > 0 && c.enemyRosters > 0 && horde::WaveDue(s, spawnsys::Rate(), now, g_lastWave)) {
        made = MakeWave(c, want, now, eye, yaw);
        if (made > 0) {
            g_made += made;
            g_lastWave = now;
        }
    }
    // Logged in a fight: enemies near, or allies enough for a big battle (not a town's guards).
    const bool fight = c.count.enemies > 0 || g_big;
    if (made > 0 || (fight && (target != g_lastTarget || now - g_lastCensusLog >= kCensusLogMs))) {
        g_lastCensusLog = now;
        g_lastTarget = target;
        Log("horde: fight %llu: %d allies, %d enemies (%d of them added, alive), target %d%s; "
            "%d added in this fight%s; %u ally hits made harder; %.0f fps%s; %d rosters (%d of "
            "the enemy near, %llu evicted); the world's list %d enemies and %d allies near (%d "
            "and %d not in a roster); ally hits: %s; %u ally bleeds; sides near (game's test, "
            "hostile side %d, 0 not learned: 2): %d allies, %d enemies, %d unknown (the old "
            "team byte: %d allies)",
            static_cast<unsigned long long>(g_fights), c.count.allies, c.count.enemies,
            c.extrasAlive, target, g_big ? "" : " (not a big battle)", g_made,
            g_failures > 0 ? " (some never appeared)" : "",
            g_harmed.load(std::memory_order_relaxed), spawnsys::Rate().Fps(),
            spawnsys::Rate().Room(s.minFps) ? "" : " (no room: no new enemies)", c.rosters,
            c.enemyRosters, static_cast<unsigned long long>(g_rostersEvicted), c.worldEnemies,
            c.worldAllies, c.addedEnemies, c.addedAllies, AllyWhyText().c_str(),
            g_bled.load(std::memory_order_relaxed), realhit::HostileSide(), c.sideAllies,
            c.sideEnemies, c.sideUnknown, c.byteAllies);
        if (made > 0) {
            Log("horde: a wave of %d (wanted %d)", made, want);
        }
    }
}

void Install(uintptr_t base) {
    g_base = base;
    if (Matches(kCooldownStartAt, kCooldownStart, sizeof(kCooldownStart)) &&
        Matches(kCooldownCodeAt, kCooldownCode, sizeof(kCooldownCode))) {
        g_cooldownHook =
            safetyhook::create_mid(reinterpret_cast<void*>(base + kCooldownAt), TSV_PERF_MID(OnCooldown, "MoreEnemies: OnCooldown"));
    }
    // Both or neither: a raised new-systemics threshold with the old unspawn one would
    // spawn groups only to take them away again.
    if (Matches(kSuppressCodeAt, kSuppressCode, sizeof(kSuppressCode)) &&
        Matches(kUnspawnCodeAt, kUnspawnCode, sizeof(kUnspawnCode))) {
        g_suppressHook =
            safetyhook::create_mid(reinterpret_cast<void*>(base + kSuppressAt), TSV_PERF_MID(OnSuppress, "MoreEnemies: OnSuppress"));
        g_unspawnHook =
            safetyhook::create_mid(reinterpret_cast<void*>(base + kUnspawnAt), TSV_PERF_MID(OnUnspawn, "MoreEnemies: OnUnspawn"));
        if (!g_suppressHook || !g_unspawnHook) {
            g_suppressHook = {};
            g_unspawnHook = {};
        }
    }
    // Groups at once: the constructor, what it makes from the count, and its one caller.
    if (Matches(kPoolStartAt, kPoolStart, sizeof(kPoolStart)) &&
        Matches(0x9F2104, kPoolKeep, sizeof(kPoolKeep)) &&
        Matches(0x9F2174, kPoolNoLimit, sizeof(kPoolNoLimit)) &&
        Matches(0x9F21A0, kPoolSlots, sizeof(kPoolSlots)) &&
        Matches(0x9F223C, kPoolCapacity, sizeof(kPoolCapacity)) &&
        Matches(0x9F4337, kAddPoolCount, sizeof(kAddPoolCount)) &&
        Matches(0x9F4368, kAddPoolCall, sizeof(kAddPoolCall)) &&
        Matches(0x9FEA66, kPoolRoom, sizeof(kPoolRoom))) {
        g_poolHook =
            safetyhook::create_mid(reinterpret_cast<void*>(base + kPoolMadeAt), TSV_PERF_MID(OnPoolMade, "MoreEnemies: OnPoolMade"));
    }
    Log("enemies: cooldown hook %s, threshold hooks %s, pool size hook %s "
        "(more_enemies.txt turns them on)",
        g_cooldownHook ? "ready" : "NOT ready", g_suppressHook ? "ready" : "NOT ready",
        g_poolHook ? "ready" : "NOT ready");
    // The story rosters (intro_horde.txt): every byte it relies on, and the roster's vtable
    // pointing at the start and end that are hooked.
    const uintptr_t vtable = base + horde::kRosterVtable;
    const bool code =
        Matches(horde::kRosterStart, kRosterStartCode, sizeof(kRosterStartCode)) &&
        Matches(horde::kRosterEnd, kRosterEndCode, sizeof(kRosterEndCode)) &&
        Matches(0xB4A8D6, kStartData, sizeof(kStartData)) &&
        Matches(0xB4A903, kStartCount, sizeof(kStartCount)) &&
        Matches(0xB4A932, kStartEntries, sizeof(kStartEntries)) &&
        Matches(0xB4AA1E, kStartStride, sizeof(kStartStride)) &&
        Matches(horde::kStartLoop, kStartLoopCode, sizeof(kStartLoopCode)) &&
        Matches(horde::kMakeMember, kMakeMemberCode, sizeof(kMakeMemberCode)) &&
        Matches(horde::kMaySpawn, kMaySpawnCode, sizeof(kMaySpawnCode)) &&
        Matches(horde::kAddToList, kAddToListCode, sizeof(kAddToListCode)) &&
        Matches(horde::kRelease, kReleaseCode, sizeof(kReleaseCode)) &&
        Matches(kMemberStateAt, kMemberStateCode, sizeof(kMemberStateCode)) &&
        Matches(kMemberMadeAt, kMemberMadeCode, sizeof(kMemberMadeCode)) &&
        Matches(kDefeatMemberAt, kDefeatMemberCode, sizeof(kDefeatMemberCode)) &&
        Matches(kSideCodeAt, kSideCode, sizeof(kSideCode)) &&
        Get<uintptr_t>(vtable + 0x60, 0) == base + horde::kRosterStart &&
        Get<uintptr_t>(vtable + 0x130, 0) == base + horde::kRosterEnd;
    if (code) {
        g_rosterStartHook = safetyhook::create_mid(
            reinterpret_cast<void*>(base + horde::kRosterStart), &OnRosterStart);
        g_rosterEndHook = safetyhook::create_mid(reinterpret_cast<void*>(base + horde::kRosterEnd),
                                                 &OnRosterEnd);
        g_hordeReady = g_rosterStartHook && g_rosterEndHook;
        if (!g_hordeReady) {
            g_rosterStartHook = {};
            g_rosterEndHook = {};
        } else {
            g_mayStartHook = safetyhook::create_mid(
                reinterpret_cast<void*>(base + horde::kStartLoop + kMayAnswerAt), &OnMayStart);
            Log("horde: the roster start's spawn answer hook %s (overrun.txt peds, Oni groups)",
                g_mayStartHook ? "ready" : "NOT ready (hook failed)");
        }
    }
    onigroups::Install(g_hordeReady && static_cast<bool>(g_mayStartHook));
    Log("horde: story roster hooks %s (intro_horde.txt turns it on)",
        g_hordeReady ? "ready" : (code ? "NOT ready (hook failed)" : "NOT ready (code differs)"));
    // The spawn system makes every member through the calls checked above.
    spawnsys::SetGame(base, g_hordeReady);
}

void Remove() {
    g_on.store(false);
    g_hordeOn.store(false);
    g_harmBig.store(false);
    g_hordeReady = false;
    spawnsys::SetGame(g_base, false);
    onigroups::Remove();
    g_cooldownHook = {};
    g_suppressHook = {};
    g_unspawnHook = {};
    g_poolHook = {};
    g_mayStartHook = {};
    g_rosterStartHook = {};
    g_rosterEndHook = {};
}

void SetDeadCap(int cap) { g_deadCap.store(cap > 0 ? cap : 0, std::memory_order_relaxed); }

bool DeadCapHookReady() { return static_cast<bool>(g_poolHook); }

void Set(bool on, const Settings& settings) {
    const float often = on ? settings.often : 1.0f;
    const float many = on ? settings.many : 1.0f;
    const float groups = on ? settings.groups : 1.0f;
    const float size = on ? settings.size : 1.0f;
    const float garrison = on ? settings.garrison : 1.0f;
    const float animals = on ? settings.animals : 1.0f;
    const bool was = g_on.exchange(on);
    const float oldOften = g_often.exchange(often);
    const float oldMany = g_many.exchange(many);
    const float oldGroups = g_groups.exchange(groups);
    const float oldSize = g_size.exchange(size);
    const float oldGarrison = g_garrison.exchange(garrison);
    const float oldAnimals = g_animals.exchange(animals);
    const int oldCap = g_groupCap.exchange(settings.cap);
    const float oldFps = g_groupFps.exchange(settings.fps);
    // The one cap and frame-rate guard of every caller's members (SpawnSystem.h).
    spawnsys::SetLimits(settings.cap, settings.fps);
    // `person`: each new member's person asked of the game (docs/SPAWN-NEVER-APPEARS.md).
    spawnsys::SetPersonMode(settings.person);
    if (was == on && oldOften == often && oldMany == many && oldGroups == groups &&
        oldSize == size && oldGarrison == garrison && oldAnimals == animals &&
        oldCap == settings.cap &&
        oldFps == settings.fps) {
        return;
    }
    if (!on) {
        Log("enemies: off (%llu cooldowns were shortened, %llu pools made bigger; those keep "
            "their size until the game makes them again)",
            static_cast<unsigned long long>(g_cooldowns.load()),
            static_cast<unsigned long long>(g_pools.load()));
        return;
    }
    g_lastSuppress.store(0);
    g_lastUnspawn.store(0);
    Log("enemies: ON: systemic pools spawn %.1f times as often (at least %.1f s apart)%s, "
        "pawn thresholds x%.1f%s, groups of a pool at once x%.1f, at most %d%s (pools made "
        "from now on)",
        often, static_cast<double>(kLeastWait) / kTicksPerSecond,
        g_cooldownHook ? "" : " (NOT ready)", many, g_suppressHook ? "" : " (NOT ready)",
        groups, kMostLive, g_poolHook ? "" : " (NOT ready)");
    if (!(size > 1.0f || garrison > 1.0f || animals > 1.0f)) {
        Log("enemies: bigger groups off (size, garrison and animals 1: the game's own members)");
    } else {
        Log("enemies: bigger groups: systemic groups and ambushes x%.2f, camps, garrisons and "
            "story rosters x%.2f, hostile animals (bears, wolves, boars) x%.2f (members copied from "
            "each group's own, at most %d a group); at "
            "most %d added alive at once, none while under %.0f fps%s",
            static_cast<double>(size), static_cast<double>(garrison), static_cast<double>(animals),
            groups::kMostAddedPerGroup,
            settings.cap, static_cast<double>(settings.fps),
            g_hordeReady ? "" : " (NOT ready: the roster code is not as expected, nothing is added)");
    }
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "enemies"; }
    bool Install(const feature::InstallCtx& c) override {
        enemies::Install(c.base);
        return true;
    }
    void Remove() override {
        enemies::Remove();
    }
    // The image's body block, after the gaze (P5): intro_horde.txt, more Mongols in the big
    // story battles, where the head does not look.
    void OnBody(const feature::BodyCtx& c) override {
        enemies::HordeTick(c.eye, c.gaze, c.bodyHero);
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // more_enemies.txt: "<how often> <how many> <groups>", each optional. The open
        // world's wandering groups and ambushes spawn more often, more of them, and more
        // of each pool at once (MoreEnemies.h).
        // The launcher's developer mode may turn it on or off for this run (launcher_run.txt):
        // on with no file is the mod's own numbers (MoreEnemies.h).
        {
            std::ifstream file(v.Dir() + L"more_enemies.txt");
            const bool own = static_cast<bool>(file);
            std::string text;
            if (own) {
                text.assign(std::istreambuf_iterator<char>(file), {});
            }
            const runoverride::Say say = runoverride::Find(switches::Load(v.Dir()), "more_enemies.txt");
            const bool on = say == runoverride::Say::None ? own : say == runoverride::Say::On;
            static std::string logged;
            std::string mine = own ? "on \"" + text + "\"" : std::string("off (no file)");
            for (char& c : mine) if (c == '\r' || c == '\n') c = ' ';
            const std::string line = mine + "|" + runoverride::Name(say);
            if (line != logged) {
                logged = line;
                Log("settings: more_enemies.txt: the mod's own %s, the launcher's override for this run %s",
                    mine.c_str(), say == runoverride::Say::None ? "none" : runoverride::Name(say));
            }
            enemies::Set(on, enemies::ParseFile(on ? text.c_str() : ""));
        }
        // intro_horde.txt: "<enemies> <cap> <ratio> <min fps> <min allies> <wave> <gap> <most>
        // <ally harm> <keep>", each optional. In a story battle with samurai allies, such as
        // the intro's beach, the Mongol rosters get more members, in waves, out of view, and
        // the Mongols' hits on the allies do more damage: no ally is added (IntroHorde.h).
        {
            switches::Stream file(v.Dir(), L"intro_horde.txt");
            const bool on = static_cast<bool>(file);
            std::string text;
            if (on) {
                text.assign(std::istreambuf_iterator<char>(file), {});
            }
            enemies::SetHorde(on, horde::Parse(text.c_str()));
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::enemies
