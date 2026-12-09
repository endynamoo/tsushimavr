#include "game/MoreEnemies.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/AnimalKind.h"
#include "game/RealHit.h"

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
std::atomic<float> g_often{1.0f};
std::atomic<float> g_many{1.0f};
std::atomic<float> g_groups{1.0f};
// Bigger groups (`size`, `garrison`, `cap`, `fps`; MoreEnemies.h groups): the game's thread
// reads them in GroupTick.
std::atomic<float> g_size{1.0f};
std::atomic<float> g_garrison{1.0f};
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

// A pool has spawned: its cooldown is shortened. At most one line a second in the log.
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
    Log("enemies: pool %p spawned (%llu): next in %.1f s, not %.1f (its cooldown %.1f..%.1f s; "
        "%d of %d live; %d pawns)",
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
    if (!g_on.load(std::memory_order_relaxed)) {
        return;
    }
    const int32_t game = static_cast<int32_t>(ctx.r9);
    const int32_t raised = Live(game, g_groups.load(std::memory_order_relaxed));
    if (raised == game) {
        return;
    }
    ctx.r9 = (ctx.r9 & ~uintptr_t{0xFFFFFFFF}) | static_cast<uint32_t>(raised);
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
using DefeatMemberFn = void (*)(uintptr_t member);

using MaySpawnFn = bool (*)(uintptr_t manager, uint64_t kind);
using MakeMemberFn = uintptr_t* (*)(uintptr_t manager, uintptr_t* member, uintptr_t roster,
                                    uintptr_t entry, int32_t index);
using AddToListFn = void (*)(uintptr_t list, const uintptr_t* item);
using ReleaseFn = void (*)(uintptr_t object);

constexpr int kMostMembersRead = 64;
constexpr int kMostEntriesRead = 256;
constexpr int kMostSpots = 512;
constexpr int kMostExtras = 64;
constexpr uint64_t kScanMs = 250;
constexpr uint64_t kCensusLogMs = 5000;
constexpr int kPedMale = 14, kPedFemale = 15;

struct Spot {
    uintptr_t member = 0;
    uintptr_t roster = 0;
    float at[3] = {};
};

struct Extra {
    uintptr_t member = 0;
    uintptr_t roster = 0;
    uint64_t madeMs = 0;
    bool appeared = false;
};

SafetyHookMid g_rosterStartHook;
SafetyHookMid g_rosterEndHook;
bool g_hordeReady = false;  // both hooks, and every byte above, as expected
std::atomic<bool> g_hordeOn{false};
std::recursive_mutex g_hordeLock;  // a call into the game may start or end a roster
horde::Settings g_horde;  // under g_hordeLock
// When full, the one seen longest ago goes (IntroHorde.h RosterList; bout 160 was full).
horde::RosterList g_rosterList;
uint64_t g_rostersEvicted = 0;
uint64_t g_rostersSeen = 0;
Spot g_spots[kMostSpots];
int g_nextSpot = 0;
Extra g_extras[kMostExtras];
// Bigger groups (more_enemies.txt `size` / `garrison`, GroupTick): the rosters multiplied, and
// the members the mod made for them. Under g_hordeLock.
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
struct Ours {
    uintptr_t member = 0;
    uintptr_t roster = 0;
    uint64_t madeMs = 0;
    bool appeared = false;
};
constexpr int kMostBigGroups = 128;
constexpr int kMostOurs = 256;
Group g_bigGroups[kMostBigGroups];
Ours g_groupOurs[kMostOurs];
// The game thread's own.
horde::FrameRate g_rate;
int32_t g_lastClock = 0;
LARGE_INTEGER g_lastFrame{};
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
    for (Extra& e : g_extras) {
        if (e.roster == roster) e = Extra{};
    }
    for (Group& g : g_bigGroups) {
        if (g.roster == roster) g = Group{};
    }
    for (Ours& o : g_groupOurs) {
        if (o.roster == roster) o = Ours{};
    }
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
}

void Forget(uintptr_t roster) {
    g_rosterList.Remove(roster);
    ForgetMembers(roster);
}

void OnRosterEnd(SafetyHookContext& ctx) {
    std::lock_guard lock(g_hordeLock);
    Forget(static_cast<uintptr_t>(ctx.rcx));
}

// Calls into the game, each guarded. No C++ objects here: they must not need unwinding.
bool CallMaySpawn(uintptr_t manager, uint64_t kind) {
    __try {
        return reinterpret_cast<MaySpawnFn>(g_base + horde::kMaySpawn)(manager, kind);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Makes a member of `roster` for `entry`, as the roster's start does, and puts it in the
// roster's list. 0 if it could not.
uintptr_t CallMake(uintptr_t manager, uintptr_t roster, uintptr_t entry, int32_t index) {
    __try {
        uintptr_t member = 0;
        reinterpret_cast<MakeMemberFn>(g_base + horde::kMakeMember)(manager, &member, roster,
                                                                    entry, index);
        if (!member) {
            return 0;
        }
        reinterpret_cast<AddToListFn>(g_base + horde::kAddToList)(roster + horde::kMembers,
                                                                  &member);
        // The maker's own reference goes, as in the start; the roster's list keeps one.
        int32_t* refs = reinterpret_cast<int32_t*>(member + horde::kRefs);
        if (--*refs == 0) {
            reinterpret_cast<ReleaseFn>(g_base + horde::kRelease)(member);
            return 0;
        }
        return member;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// Takes a member of ours out of its roster's list again, and lets it go. NOT for members the
// game's AI may hold (+0xA47070 keeps weak pointers to a fight's members, which the free sets
// to 0, and reads them unchecked: bout 241's crash); RetireUnspawned is for those.
bool CallTakeOut(uintptr_t roster, uintptr_t member) {
    __try {
        uintptr_t* list = *reinterpret_cast<uintptr_t**>(roster + horde::kMembers);
        int32_t* count = reinterpret_cast<int32_t*>(roster + horde::kMemberCount);
        const int32_t n = *count;
        int at = -1;
        for (int i = 0; list && i < n && i < 4096; ++i) {
            if (list[i] == member) {
                at = i;
                break;
            }
        }
        if (at < 0) {
            return false;
        }
        for (int i = at; i + 1 < n; ++i) {
            list[i] = list[i + 1];
        }
        list[n - 1] = 0;
        *count = n - 1;
        int32_t* refs = reinterpret_cast<int32_t*>(member + horde::kRefs);
        if (--*refs == 0) {
            reinterpret_cast<ReleaseFn>(g_base + horde::kRelease)(member);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The entry of `roster`'s data that `member` was made from: the same 0x28 bytes (its +0x28 is
// the member's own after it is made), or else the first of the same kind.
uintptr_t EntryOf(uintptr_t roster, uintptr_t member) {
    const uintptr_t data = Get<uintptr_t>(roster + horde::kRosterData, 0);
    const uintptr_t entries = Get<uintptr_t>(data + horde::kEntries, 0);
    const int32_t n = Get<int32_t>(data + horde::kEntryCount, 0);
    uint8_t mine[0x28];
    if (!data || !entries || n <= 0 || !Read(member + horde::kMemberKind, mine, sizeof(mine))) {
        return 0;
    }
    uintptr_t sameKind = 0;
    for (int i = 0; i < n && i < kMostEntriesRead; ++i) {
        const uintptr_t e = entries + static_cast<uintptr_t>(i) * horde::kEntryStride;
        uint8_t theirs[0x28];
        if (!Read(e, theirs, sizeof(theirs))) {
            return 0;
        }
        if (std::memcmp(mine, theirs, sizeof(mine)) == 0) {
            return e;
        }
        if (!sameKind && std::memcmp(mine, theirs, 8) == 0) {
            sameKind = e;
        }
    }
    return sameKind;
}

bool CallDefeat(uintptr_t member) {
    __try {
        reinterpret_cast<DefeatMemberFn>(g_base + kDefeatMemberAt)(member);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool InRosterList(uintptr_t roster, uintptr_t member) {
    const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
    const int32_t n = Get<int32_t>(roster + horde::kMemberCount, 0);
    for (int i = 0; list && member && i < n && i < 4096; ++i) {
        if (Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0) == member) return true;
    }
    return false;
}

// A member's fields that say how far its spawning came (the constructor +0x945020 sets them;
// +0x946490 sets the person and drops +0x98), for the log.
void MemberFields(uintptr_t member, char* out, size_t size) {
    std::snprintf(out, size,
                  "state %d, +0x78 %d, +0x88 %d, +0x90 %llX, +0x98 %llX, +0xA0 %u, +0xA1 %u, "
                  "+0xC4 %u, +0xC7 %u, +0xC8 %d",
                  Get<int32_t>(member + horde::kMemberState, -99), Get<int32_t>(member + 0x78, -99),
                  Get<int32_t>(member + 0x88, -99),
                  static_cast<unsigned long long>(Get<uint64_t>(member + 0x90, 0)),
                  static_cast<unsigned long long>(Get<uintptr_t>(member + 0x98, 0)),
                  Get<uint8_t>(member + 0xA0, 0xFF), Get<uint8_t>(member + 0xA1, 0xFF),
                  Get<uint8_t>(member + 0xC4, 0xFF), Get<uint8_t>(member + 0xC7, 0xFF),
                  Get<int32_t>(member + 0xC8, -99));
}

// Why a member of ours had no person after kAppearMs, as far as the game's fields tell: its
// own fields beside those of a member of the same roster that did appear, the roster's
// encounter (+0x250) and its mode (+0x708: 2 lets the AI take members with no person), and
// whether the spawn manager may spawn its kind now.
void LogWhyUnspawned(const char* who, uintptr_t roster, uintptr_t member) {
    char mine[200] = {}, theirs[200] = "none of its members has a person";
    MemberFields(member, mine, sizeof(mine));
    const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
    const int32_t n = Get<int32_t>(roster + horde::kMemberCount, 0);
    for (int i = 0; list && i < n && i < kMostMembersRead; ++i) {
        const uintptr_t other = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
        if (other && other != member && Get<uintptr_t>(other + horde::kMemberPerson, 0)) {
            MemberFields(other, theirs, sizeof(theirs));
            break;
        }
    }
    const uintptr_t encounter = Get<uintptr_t>(roster + 0x250, 0);
    const uintptr_t manager = Get<uintptr_t>(g_base + horde::kSpawnManager, 0);
    const uint64_t kind = Get<uint64_t>(member + horde::kMemberKind, 0);
    Log("%s: why member %p never appeared: its fields: %s; a member that appeared: %s; roster "
        "task word %u, %d members, encounter %p (mode %d); the spawn manager may spawn its kind "
        "%llX now: %s",
        who, reinterpret_cast<void*>(member), mine, theirs,
        static_cast<unsigned>(Get<uint16_t>(roster + 0xD8, 0xFFFF)), n,
        reinterpret_cast<void*>(encounter), encounter ? Get<int32_t>(encounter + 0x708, -99) : -99,
        static_cast<unsigned long long>(kind),
        manager && kind ? (CallMaySpawn(manager, kind) ? "yes" : "NO") : "unknown");
}

// A member of ours that never appeared: defeated by the game's own code (kDefeatMemberAt) and
// left in its roster's list, never taken out (IntroHorde.h kAppearMs: bout 241's crash). Its
// slot is the caller's to free; our counts skip it (it has no person). Returns what was done.
const char* RetireUnspawned(const char* who, uintptr_t roster, uintptr_t member) {
    if (!IsRoster(roster)) {
        return "its roster went";
    }
    const bool listed = InRosterList(roster, member);
    if (listed) LogWhyUnspawned(who, roster, member);
    const uintptr_t person = listed ? Get<uintptr_t>(member + horde::kMemberPerson, 0) : 0;
    const int32_t state = Get<int32_t>(member + horde::kMemberState, -99);
    if (horde::WhatOfUnspawned(listed, person != 0, state) == horde::Unspawned::Leave) {
        return !listed  ? "NOT found in its roster (left to the game)"
               : person ? "its person came after all (left to the game)"
                        : "already defeated (left in its roster)";
    }
    if (!CallDefeat(member)) {
        return "the game's defeat FAILED (left in its roster as it was)";
    }
    return Get<int32_t>(member + horde::kMemberState, -99) == horde::kMemberDefeated
               ? "defeated in its roster by the game's code (left in its list)"
               : "the game's defeat left its state as it was (left in its roster)";
}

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

Extra* ExtraOf(uintptr_t member) {
    for (Extra& e : g_extras) {
        if (e.member && e.member == member) return &e;
    }
    return nullptr;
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
            Extra* ours = ExtraOf(member);
            if (!ours) {
                RememberSpot(member, roster, p.at);  // where the game's own appeared
            }
            if (!ours && p.enemy && c->candidates < kMostSpots) {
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

// Ours that appeared, and ours that never did (defeated in their roster: RetireUnspawned).
void CheckExtras(uint64_t now, const float jinAt[3], const float eye[3], float yaw) {
    for (Extra& e : g_extras) {
        if (!e.member) continue;
        if (e.appeared) {
            // Ours, dead or gone: its slot is free again (the roster keeps the member).
            const uintptr_t who = Get<uintptr_t>(e.member + horde::kMemberPerson, 0);
            if (!who || Get<int32_t>(who + horde::kLife, 3) == 3) e = Extra{};
            continue;
        }
        const uintptr_t who = Get<uintptr_t>(e.member + horde::kMemberPerson, 0);
        if (who && IsPerson(who)) {
            e.appeared = true;
            float at[3] = {};
            Read(who + horde::kPlace, at, sizeof(at));
            const float score = horde::SpotScore(at, eye, yaw);
            Log("horde: enemy %p appeared %.1f s after it was made, %.1f m from Jin, %s",
                reinterpret_cast<void*>(who), static_cast<double>(now - e.madeMs) / 1000.0,
                Meters(at, jinAt),
                score >= 2.0f ? "out of view" : (score >= 1.0f ? "far, in view" : "near, in view"));
            continue;
        }
        if (now - e.madeMs < horde::kAppearMs) continue;
        const char* done = RetireUnspawned("horde", e.roster, e.member);
        ++g_failures;
        Log("horde: a member of roster %p did not appear in %.0f s: %s (%d of %d in this fight)",
            reinterpret_cast<void*>(e.roster), static_cast<double>(horde::kAppearMs) / 1000.0,
            done, g_failures, horde::kMostFailures);
        e = Extra{};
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
        Extra* slot = nullptr;
        for (Extra& e : g_extras) {
            if (!e.member) {
                slot = &e;
                break;
            }
        }
        if (!entry || !slot || !CallMaySpawn(manager, kind)) {
            continue;
        }
        const int32_t index = Get<int32_t>(roster + horde::kMemberCount, -1);
        const uintptr_t member = index >= 0 ? CallMake(manager, roster, entry, index) : 0;
        if (!member) {
            Log("horde: roster %p could not make a member (kind %016llX)",
                reinterpret_cast<void*>(roster), static_cast<unsigned long long>(kind));
            continue;
        }
        *slot = Extra{member, roster, now, false};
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
constexpr int kMostPoolsRead = 64, kMostSlotsRead = 128, kMostRises = 8, kMostGroupFoes = 160;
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
uint64_t g_nearWaits = 0;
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

bool IsOurs(uintptr_t member) {
    for (const Ours& o : g_groupOurs) {
        if (o.member && o.member == member) return true;
    }
    return false;
}

Ours* FreeOurs() {
    for (Ours& o : g_groupOurs) {
        if (!o.member) return &o;
    }
    return nullptr;
}

// Ours that appeared, died or never appeared (defeated in their roster). Returns how
// many count against the cap (alive, or waiting to appear); `alive` those alive.
int CheckOurs(uint64_t now, int* alive) {
    int ours = 0, up = 0;
    for (Ours& o : g_groupOurs) {
        if (!o.member) continue;
        if (!IsRoster(o.roster)) {
            o = Ours{};  // its roster went (and let its members go)
            continue;
        }
        const uintptr_t who = Get<uintptr_t>(o.member + horde::kMemberPerson, 0);
        if (o.appeared) {
            if (!who || Get<int32_t>(who + horde::kLife, 3) == 3) {
                o = Ours{};  // dead or gone: the roster keeps the member, the group its count
                continue;
            }
            ++ours;
            ++up;
            continue;
        }
        if (who && IsPerson(who)) {
            o.appeared = true;
            ++ours;
            ++up;
            continue;
        }
        if (now - o.madeMs < horde::kAppearMs) {
            ++ours;
            continue;
        }
        const char* done = RetireUnspawned("groups", o.roster, o.member);
        Group* g = FindGroup(o.roster);
        if (g) ++g->failures;
        ++g_groupsFailed;
        Log("groups: a member added to roster %p did not appear in %.0f s: %s (%d of %d for "
            "this group)",
            reinterpret_cast<void*>(o.roster), static_cast<double>(horde::kAppearMs) / 1000.0,
            done, g ? g->failures : 0, groups::kMostFailures);
        o = Ours{};
    }
    if (alive) *alive = up;
    return ours;
}

// Four times a second on the game's thread (HordeTick): every tracked roster with hostile
// members near Jin is a group; each gets <size> or <garrison> times its members, copies of its
// own hostile members' entries, a batch at a time while the frame rate has room and the cap
// is not reached, where Jin's head does not look (or far) where possible.
void GroupTick(const float eye[3], float yaw, bool playing) {
    const float size = g_size.load(std::memory_order_relaxed);
    const float garrison = g_garrison.load(std::memory_order_relaxed);
    if (!playing || !g_on.load(std::memory_order_relaxed) || !(size > 1.0f || garrison > 1.0f)) {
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
    const bool room = g_rate.Room(fps);

    std::lock_guard lock(g_hordeLock);
    int alive = 0;
    int ours = CheckOurs(now, &alive);
    const bool due = groups::Due(room, now, g_groupLastBatch);
    int batchLeft = groups::kBatch;
    int madeNow = 0, wanting = 0, nearCount = 0, systemic = 0;
    for (int r = 0; r < g_rosterList.count(); ++r) {
        const uintptr_t roster = g_rosterList.at(r);
        if (!IsRoster(roster)) continue;
        const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
        const int32_t n = Get<int32_t>(roster + horde::kMemberCount, 0);
        int hostile = 0, donors = 0;
        uintptr_t donor[kMostDonors] = {};
        float firstAt[3] = {};
        for (int i = 0; list && i < n && i < kMostMembersRead; ++i) {
            const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
            const uintptr_t who = member ? Get<uintptr_t>(member + horde::kMemberPerson, 0) : 0;
            if (!who || !std::binary_search(foes, foes + nf, who) || IsOurs(member)) continue;
            if (hostile == 0) Read(who + horde::kPlace, firstAt, sizeof(firstAt));
            ++hostile;
            if (donors < kMostDonors) donor[donors++] = member;
        }
        Group* g = FindGroup(roster);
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
            g->kind = bySlot || byRise ? groups::Kind::Systemic : groups::Kind::Garrison;
            g->base = hostile;
            const float mult = groups::Mult(g->kind, size, garrison);
            Log("groups: a %s group (roster %p, task word %u, %s): %d of the game's members, %.0f m "
                "from Jin; x%.2f: %d to add",
                groups::KindName(g->kind), reinterpret_cast<void*>(roster),
                static_cast<unsigned>(Get<uint16_t>(roster + 0xD8, 0xFFFF)),
                bySlot ? "near a live systemic slot" : (byRise ? "started as a pool spawned" : "no systemic spawn near"),
                hostile, Meters(firstAt, jinAt), static_cast<double>(mult),
                groups::Wanted(hostile, mult));
        }
        if (hostile > g->base) g->base = hostile;
        ++nearCount;
        if (g->kind == groups::Kind::Systemic) ++systemic;
        const float mult = groups::Mult(g->kind, size, garrison);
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
        // In view, or nearer than horde::kNearestCm (the place first seen; the game spawns the
        // copies at the entry's own spawn): waits kWaitInViewMs, too near twice that. Before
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
            const uintptr_t entry = EntryOf(roster, from);
            const uint64_t kind = Get<uint64_t>(entry, 0);
            Ours* slot = FreeOurs();
            if (!entry || !kind) {
                ++g_noEntry;
                ++g_groupsRefused;
                refused = "the member's roster entry was not found";
                continue;
            }
            if (!slot) {
                ++g_noSlot;
                ++g_groupsRefused;
                refused = "no room in the mod's list of its members";
                continue;
            }
            if (!CallMaySpawn(manager, kind)) {
                ++g_mayNo;
                ++g_groupsRefused;
                refused = "the game's spawn manager refused the kind (MaySpawn)";
                continue;
            }
            const int32_t index = Get<int32_t>(roster + horde::kMemberCount, -1);
            const uintptr_t member =
                index >= 0 && index < 4096 ? CallMake(manager, roster, entry, index) : 0;
            if (!member) {
                ++g_makeNo;
                ++g_groupsRefused;
                refused = "the game made no member (MakeMember)";
                continue;
            }
            *slot = Ours{member, roster, now, false};
            ++made;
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
                static_cast<double>(groups::kNearCm) / 100.0, g_rate.Fps());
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
        Log("groups: x%.2f systemic, x%.2f garrison; %d groups near Jin (%d systemic), %d wanting "
            "more; %llu added in all, %llu never appeared, %llu refused (%llu no entry, %llu no "
            "room, %llu MaySpawn, %llu MakeMember), %llu stops after failures, %llu with no "
            "manager; ours %d alive, %d waiting (cap %d); waits: %llu frame rate (under %.0f "
            "fps), %llu in view, %llu too near, %llu at the cap; %.0f fps; %d foes within %.0f "
            "m; %d rosters tracked (%llu evicted); %d live systemic slots",
            static_cast<double>(size), static_cast<double>(garrison), nearCount, systemic, wanting,
            u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7], u[8], alive, ours - alive, cap, u[9],
            static_cast<double>(fps), u[10], u[11], u[12], g_rate.Fps(), nf,
            static_cast<double>(groups::kNearCm) / 100.0, g_rosterList.count(),
            static_cast<unsigned long long>(g_rostersEvicted), g_slotCount);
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
            if (!member || !who || ExtraOf(member)) continue;
            const Person p = ReadPerson(who, heroTeam);
            if (!p.who) continue;
            const float cm = Meters(p.at, around) * 100.0f;
            if (best.member && cm >= bestCm) continue;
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

uintptr_t MakeClone(uintptr_t roster, uintptr_t member, const char** why) {
    const char* unused = nullptr;
    const char** reason = why ? why : &unused;
    if (!g_hordeReady) {
        *reason = "the roster code is not as expected";
        return 0;
    }
    const uintptr_t manager = Get<uintptr_t>(g_base + horde::kSpawnManager, 0);
    if (!manager) {
        *reason = "no spawn manager";
        return 0;
    }
    std::lock_guard lock(g_hordeLock);
    if (!IsRoster(roster)) {
        *reason = "the roster is gone";
        return 0;
    }
    const uintptr_t entry = EntryOf(roster, member);
    const uint64_t kind = Get<uint64_t>(entry, 0);
    if (!entry || !kind) {
        *reason = "its entry was not found";
        return 0;
    }
    if (!CallMaySpawn(manager, kind)) {
        *reason = "the spawn manager does not take its kind now";
        return 0;
    }
    const int32_t index = Get<int32_t>(roster + horde::kMemberCount, -1);
    const uintptr_t made = index >= 0 ? CallMake(manager, roster, entry, index) : 0;
    if (!made) {
        *reason = "the roster made no member";
        return 0;
    }
    *reason = "";
    return made;
}

uintptr_t ClonePerson(uintptr_t member) {
    const uintptr_t who = member ? Get<uintptr_t>(member + horde::kMemberPerson, 0) : 0;
    return who && IsPerson(who) ? who : 0;
}

bool ReleaseClone(uintptr_t roster, uintptr_t member) {
    if (!g_hordeReady || !member) {
        return false;
    }
    std::lock_guard lock(g_hordeLock);
    return IsRoster(roster) && CallTakeOut(roster, member);
}

// legends_enemies.txt `spawn`: the members made of a kind, kept to take back those that never
// appear (as the horde's own). The game's thread.
struct KindMade {
    uintptr_t member = 0;
    uintptr_t roster = 0;
    uint64_t madeMs = 0;
    uintptr_t person = 0;
};
constexpr int kMostKindMade = 16;
KindMade g_kindMade[kMostKindMade];
// The copied entries the members are made from (0x30 bytes each). The member copies them (its
// constructor, kMemberMadeCode), but they are kept for the run all the same.
alignas(16) uint8_t g_kindEntries[kMostKindMade][horde::kEntryStride] = {};
int g_nextKindEntry = 0;

uintptr_t MakeOfKind(uint64_t kind, const float jinAt[3], float nearCm, const char** why) {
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
    KindMade* slot = nullptr;
    for (KindMade& k : g_kindMade) {
        if (!k.member) {
            slot = &k;
            break;
        }
    }
    if (!slot) {
        reason = "too many made at once";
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
            if (!member || !who) continue;
            const Person p = ReadPerson(who, heroTeam);
            if (!p.who || !p.fighter || !p.enemy || !p.alive ||
                Meters(p.at, jinAt) * 100.0f > nearCm) {
                continue;
            }
            const uintptr_t entry = EntryOf(roster, member);
            const int at = g_nextKindEntry;
            uint8_t* copy = g_kindEntries[at];
            if (!entry || !Read(entry, copy, horde::kEntryStride)) continue;
            g_nextKindEntry = (g_nextKindEntry + 1) % kMostKindMade;
            std::memcpy(copy, &kind, sizeof(kind));
            const int32_t index = Get<int32_t>(roster + horde::kMemberCount, -1);
            const uintptr_t made =
                index >= 0 ? CallMake(manager, roster, reinterpret_cast<uintptr_t>(copy), index) : 0;
            if (!made) {
                reason = "the roster could not make the member";
                return 0;
            }
            *slot = KindMade{made, roster, GetTickCount64(), 0};
            return made;
        }
    }
    reason = "no roster with an enemy near Jin";
    return 0;
}

int CheckKindMade(uintptr_t* appeared, int most, int* alive) {
    int shown = 0, up = 0;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_hordeLock);
    for (KindMade& k : g_kindMade) {
        if (!k.member) continue;
        if (!IsRoster(k.roster)) {
            k = KindMade{};  // its roster went (and let its members go)
            continue;
        }
        const uintptr_t who = Get<uintptr_t>(k.member + horde::kMemberPerson, 0);
        if (k.person) {
            if (!who || Get<int32_t>(who + horde::kLife, 3) == 3) {
                k = KindMade{};  // dead or gone: the roster keeps the member
            } else {
                ++up;
            }
            continue;
        }
        if (who && IsPerson(who)) {
            k.person = who;
            ++up;
            if (appeared && shown < most) appeared[shown++] = who;
            continue;
        }
        if (now - k.madeMs < horde::kAppearMs) continue;
        const char* done = RetireUnspawned("legends", k.roster, k.member);
        Log("legends: a member made by `spawn` in roster %p did not appear in %.0f s: %s",
            reinterpret_cast<void*>(k.roster), static_cast<double>(horde::kAppearMs) / 1000.0,
            done);
        k = KindMade{};
    }
    if (alive) *alive = up;
    return shown;
}

bool MaySpawnKind(uint64_t kind, bool* answer) {
    const uintptr_t manager = g_hordeReady ? Get<uintptr_t>(g_base + horde::kSpawnManager, 0) : 0;
    if (!manager || !answer) {
        return false;
    }
    *answer = CallMaySpawn(manager, kind);
    return true;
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
        const int32_t index = Get<int32_t>(roster + horde::kMemberCount, -1);
        if (index < 0 || index >= 4096) {
            reason = "the roster's member count did not read";
            break;
        }
        if (CallMake(manager, roster, entry, index)) {
            ++made;
        } else {
            reason = "MakeMember made nothing";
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
    // The frame rate: one sample for each game frame (the clock moved).
    const int32_t clock = Get<int32_t>(g_base + horde::kClock, 0);
    if (clock != g_lastClock) {
        LARGE_INTEGER now{}, frequency{};
        QueryPerformanceCounter(&now);
        QueryPerformanceFrequency(&frequency);
        if (g_lastFrame.QuadPart && frequency.QuadPart) {
            g_rate.Add(static_cast<double>(now.QuadPart - g_lastFrame.QuadPart) * 1000.0 /
                       static_cast<double>(frequency.QuadPart));
        }
        g_lastFrame = now;
        g_lastClock = clock;
    }
    // more_enemies.txt `size` / `garrison`: bigger groups (needs only the roster hooks).
    GroupTick(eye, yaw, playing);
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
    if (want > 0 && c.enemyRosters > 0 && horde::WaveDue(s, g_rate, now, g_lastWave)) {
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
            g_harmed.load(std::memory_order_relaxed), g_rate.Fps(),
            g_rate.Room(s.minFps) ? "" : " (no room: no new enemies)", c.rosters,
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
            safetyhook::create_mid(reinterpret_cast<void*>(base + kCooldownAt), &OnCooldown);
    }
    // Both or neither: a raised new-systemics threshold with the old unspawn one would
    // spawn groups only to take them away again.
    if (Matches(kSuppressCodeAt, kSuppressCode, sizeof(kSuppressCode)) &&
        Matches(kUnspawnCodeAt, kUnspawnCode, sizeof(kUnspawnCode))) {
        g_suppressHook =
            safetyhook::create_mid(reinterpret_cast<void*>(base + kSuppressAt), &OnSuppress);
        g_unspawnHook =
            safetyhook::create_mid(reinterpret_cast<void*>(base + kUnspawnAt), &OnUnspawn);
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
            safetyhook::create_mid(reinterpret_cast<void*>(base + kPoolMadeAt), &OnPoolMade);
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
        }
    }
    Log("horde: story roster hooks %s (intro_horde.txt turns it on)",
        g_hordeReady ? "ready" : (code ? "NOT ready (hook failed)" : "NOT ready (code differs)"));
}

void Remove() {
    g_on.store(false);
    g_hordeOn.store(false);
    g_harmBig.store(false);
    g_hordeReady = false;
    g_cooldownHook = {};
    g_suppressHook = {};
    g_unspawnHook = {};
    g_poolHook = {};
    g_rosterStartHook = {};
    g_rosterEndHook = {};
}

void Set(bool on, const Settings& settings) {
    const float often = on ? settings.often : 1.0f;
    const float many = on ? settings.many : 1.0f;
    const float groups = on ? settings.groups : 1.0f;
    const float size = on ? settings.size : 1.0f;
    const float garrison = on ? settings.garrison : 1.0f;
    const bool was = g_on.exchange(on);
    const float oldOften = g_often.exchange(often);
    const float oldMany = g_many.exchange(many);
    const float oldGroups = g_groups.exchange(groups);
    const float oldSize = g_size.exchange(size);
    const float oldGarrison = g_garrison.exchange(garrison);
    const int oldCap = g_groupCap.exchange(settings.cap);
    const float oldFps = g_groupFps.exchange(settings.fps);
    if (was == on && oldOften == often && oldMany == many && oldGroups == groups &&
        oldSize == size && oldGarrison == garrison && oldCap == settings.cap &&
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
    if (!(size > 1.0f || garrison > 1.0f)) {
        Log("enemies: bigger groups off (size and garrison 1: the game's own members)");
    } else {
        Log("enemies: bigger groups: systemic groups and ambushes x%.2f, camps, garrisons and "
            "story rosters x%.2f (members copied from each group's own, at most %d a group); at "
            "most %d added alive at once, none while under %.0f fps%s",
            static_cast<double>(size), static_cast<double>(garrison), groups::kMostAddedPerGroup,
            settings.cap, static_cast<double>(settings.fps),
            g_hordeReady ? "" : " (NOT ready: the roster code is not as expected, nothing is added)");
    }
}

}  // namespace tsv::enemies
