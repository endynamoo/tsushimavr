#include "game/HitLog.h"
#include "core/PerfHook.h"  // perf/game-thread
#include "game/ThreatCues.h"
#include "game/SumigakureGame.h"
#include "game/UramiGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/BlockHit.h"
#include "game/DirectBlock.h"
#include "game/ChiHomuraGame.h"
#include "game/FollowerProbe.h"
#include "game/FollowersGame.h"
#include "game/HitsToKillGame.h"
#include "game/KanashibariGame.h"
#include "game/HurtReactGame.h"
#include "game/KnockDownGame.h"
#include "game/Broken.h"
#include "game/LegendsEnemiesGame.h"
#include "game/MoreEnemies.h"
#include "game/RealHit.h"
#include "game/SufferingGame.h"
#include "xr/HeadTracking.h"

namespace tsv::hitlog {
namespace {

// (target, hit): the damage function of people and Jin. See "Real hits" in RE-NOTES.md.
constexpr uintptr_t kDamage = 0x694180;
constexpr uint8_t kDamageBytes[12] = {0x40, 0x55, 0x53, 0x56, 0x57, 0x41,
                                      0x55, 0x41, 0x56, 0x48, 0x8D, 0x6C};
constexpr uintptr_t kHeroVtable = 0x1214EF0;
// Where the game's own melee hit adds its move's reaction tag (RE-NOTES.md "Tag ..."):
// at +0x871438 rdx is the tag (-1 none), rdi the hit (+0x48 attacker, +0x58 target, +0x80
// the key of the attacker's move-table row). melee_tags.txt logs each new one, to learn
// which tags the game's attacks carry and try them on the player's hits.
constexpr uintptr_t kMeleeTag = 0x871438;
constexpr uint8_t kMeleeTagBytes[12] = {0x48, 0x83, 0xFA, 0xFF, 0x74, 0x09,
                                        0x48, 0x8D, 0x4F, 0x30, 0xE8, 0x59};
constexpr uint32_t kEnemyVtable = 0x113FB70;
// +0x6A37A0(source, at): the game's only maker of blocked hits (a pooled hit, `Blocked` set
// with the point, submitted). Bout 35: a gamepad attack an enemy blocked made no hit at the
// damage step, so the block is decided before it; melee_tags.txt logs each call and caller.
constexpr uintptr_t kBlockedMaker = 0x6A37A0;
constexpr uint8_t kBlockedMakerBytes[12] = {0x48, 0x89, 0x5C, 0x24, 0x18, 0x57,
                                            0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B};
safetyhook::MidHook g_blockedHook;
// +0x850940(request, seen): where every queued melee request, the game's and the mod's
// (+0x85AA40 queues them), becomes a hit record and goes to the script (event 0x15), which
// decides hit or block (bouts 39-40). melee_tags.txt dumps Jin's first requests in full,
// to compare the game's attacks with the mod's.
constexpr uintptr_t kContact = 0x850940;
constexpr uint8_t kContactBytes[12] = {0x48, 0x89, 0x7C, 0x24, 0x18, 0x41,
                                       0x56, 0x48, 0x83, 0xEC, 0x20, 0x48};
safetyhook::MidHook g_contactHook;
// +0x846B70(component, a, b): fires event 0x15 (the script's hit event) with a and b.
constexpr uintptr_t kHitEvent = 0x846B70;
constexpr uint8_t kHitEventBytes[12] = {0x4C, 0x8B, 0xDC, 0x4D, 0x89, 0x43,
                                        0x18, 0x49, 0x89, 0x53, 0x10, 0x48};
constexpr uint32_t kRecordVtable = 0x1205B90;
safetyhook::MidHook g_eventHook;
// +0x84D100(pooled request): `mov byte [rcx+0x110], 1; ret`, cancels a request before it
// becomes a hit (static: how the game's blocks happen, +0x871150). The request body is at
// +0x30: target +0x48, attacker +0x58.
constexpr uintptr_t kCancel = 0x84D100;
constexpr uint8_t kCancelBytes[8] = {0xC6, 0x81, 0x10, 0x01, 0x00, 0x00, 0x01, 0xC3};
safetyhook::MidHook g_cancelHook;
// The incoming-attack path (static, bout 46): +0xB14F90(holder, kind) announces an attack,
// +0xB20F30(defender's holder, attacker, descriptor) asks whether he reacts, +0xB0C3E0(holder,
// reaction) starts the reaction.
struct Probe {
    uintptr_t offset;
    uint8_t bytes[12];
};
constexpr Probe kAnnounce{0xB14F90, {0x4C, 0x8B, 0xDC, 0x55, 0x41, 0x54, 0x41, 0x57, 0x49, 0x8D, 0x6B, 0xA1}};
constexpr Probe kAsk{0xB20F30, {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x56, 0x48, 0x8D, 0x6C, 0x24, 0xC9}};
constexpr Probe kReactStart{0xB0C3E0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x81, 0xEC, 0xD0, 0x09, 0x00}};
safetyhook::MidHook g_announceHook, g_askHook, g_reactHook;
// Moves (static, bout 49): +0xB1F620 SetMoveState(comp, state, params): state 0 starts a move,
// params +0 target spec, +8 weapon gadget, +0x10 key pointer, +0x20 clip. +0xB1EE70
// SetPairState(comp, state, pair) links two movers. +0xB164A0 RingPush(attacker, target,
// {weapon, key*}*, ring) adds an incoming attack to a defender's ring (comp+0x18B0).
constexpr Probe kMoveState{0xB1F620, {0x4C, 0x8B, 0xDC, 0x55, 0x56, 0x41, 0x54, 0x41, 0x55, 0x49, 0x8D, 0xAB}};
constexpr Probe kPairState{0xB1EE70, {0x4C, 0x8B, 0xDC, 0x55, 0x56, 0x41, 0x54, 0x41, 0x55, 0x48, 0x8D, 0x6C}};
constexpr Probe kRingPush{0xB164A0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}};
safetyhook::MidHook g_moveHook, g_pairHook, g_ringHook;
// pair_trace.txt: how one enemy's attack makes another enemy guard (infighting, bout 69).
// +0xB212F0 CommitPlan(comp, plan): a plan's rows started on `comp`'s owner; SetMoveState
// state 2 calls it on the TARGET's comp with params +0x988 (and sets the attacker's comp
// +0x1CC0 to it meanwhile); during it the comp's +0x1CB8 is the plan.
constexpr Probe kCommit{0xB212F0, {0x4C, 0x8B, 0xDC, 0x55, 0x57, 0x41, 0x54, 0x49, 0x8D, 0xAB, 0x88, 0xFC}};
safetyhook::MidHook g_commitHook;
std::atomic<bool> g_traceOn{false};
std::atomic<int> g_traceLines{0};  // CommitPlan lines
std::atomic<int> g_traceMoves{0};
std::atomic<int> g_tracePairs{0};
constexpr int kMostTraceLines = 70;
constexpr int kMostTraceMoves = 40;
constexpr int kMostTracePairs = 70;
// +0xB12630(comp, gadget, reason, {keys, n}*, 1, target spec*, -1): an ability request.
constexpr Probe kAbility{0xB12630, {0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x41}};
safetyhook::MidHook g_abilityHook;
std::atomic<int> g_moveLines{0};
std::atomic<int> g_incomingLines{0};

// +0x8E87A0(person, tag): does he have this behaviour tag (0 to 0x116; the names are the
// enum slice from name 2183, `BlockNone` 181 to `BlockBoth` 184). Watched on the last foe.
constexpr uintptr_t kHasTag = 0x8E87A0;
constexpr uint8_t kHasTagBytes[12] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57,
                                      0x48, 0x83, 0xEC, 0x20, 0x8B, 0xFA};
constexpr int kTags = 0x117;
using HasTagFn = bool (*)(uintptr_t person, int tag);
bool g_hasTagReady = false;
safetyhook::MidHook g_stateHook;
std::atomic<bool> g_stateOn{false};
std::atomic<int> g_stateLines{0};
constexpr size_t kSnapBytes = 0x2000;
// The enemy's state records go further: what says that he guards was not in his first
// 0x2000 bytes (20 blocked X presses against 248 other moments, 2026-12-02), and the game's
// damage code reads him up to +0x3EB8 (+0x3DFC, +0x3EB0, +0x3EB8). The header's size says
// how many bytes follow.
constexpr size_t kFoeBytes = 0x4000;
constexpr int kMostSnaps = 400;  // about 3.3 MB

#pragma pack(push, 1)
struct SnapHeader {
    char magic[4];       // "HIT1"
    uint32_t index;
    uint64_t tick;       // GetTickCount64
    uint64_t target;
    uint32_t targetVtable;  // offset in the image, or 0
    uint32_t flags;      // hit +0x90
    float amounts[5];    // hit +0x94 .. +0xA4
    uint32_t id;         // hit +0x2C
    uint32_t state;      // hit +0x28
    uint64_t attacker;   // hit +0x48
    uint32_t attackerVtable;
    uint32_t size;       // bytes that follow
};
#pragma pack(pop)

SafetyHookMid g_hook;
uintptr_t g_base = 0;
uintptr_t g_end = 0;
std::atomic<bool> g_on{false};
std::mutex g_lock;
FILE* g_file = nullptr;
uint32_t g_count = 0;
uint8_t g_snap[kFoeBytes];
std::atomic<bool> g_recording{false};
std::atomic<uintptr_t> g_foe{0};  // the last enemy Jin fought
std::atomic<bool> g_watch{false};  // WatchBlocks
constexpr uint32_t kBlockedFlags = 0x03800000;  // a hit on Jin that his guard stopped
FILE* g_states = nullptr;
uint32_t g_stateCount = 0;
constexpr uint32_t kMostStates = 12000;  // 10 minutes, about 100 MB

// No C++ objects in here: it must not need unwinding.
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

uint32_t VtableOf(uintptr_t object) {
    uintptr_t vtable = 0;
    if (!Read(object, &vtable, sizeof(vtable)) || vtable < g_base || vtable >= g_end) {
        return 0;
    }
    return static_cast<uint32_t>(vtable - g_base);
}

std::wstring GameDir() {
    wchar_t buffer[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(nullptr, buffer, ARRAYSIZE(buffer));
    std::wstring path(buffer, length);
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"" : path.substr(0, slash + 1);
}

// The exact callers of the damage step, by the unwind tables (the exe's and the mod's):
// "+X" the exe, "m+X" the mod, "?" no table.
void Route(const safetyhook::Context& ctx, char* text, size_t size) {
    CONTEXT c{};
    c.ContextFlags = CONTEXT_FULL;
    c.Rip = g_base + kDamage;
    c.Rsp = ctx.rsp;
    c.Rbp = ctx.rbp;
    c.Rbx = ctx.rbx;
    c.Rsi = ctx.rsi;
    c.Rdi = ctx.rdi;
    c.R12 = ctx.r12;
    c.R13 = ctx.r13;
    c.R14 = ctx.r14;
    c.R15 = ctx.r15;
    static const uintptr_t self = reinterpret_cast<uintptr_t>(&Route);
    HMODULE mod = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(self), &mod);
    const uintptr_t modBase = reinterpret_cast<uintptr_t>(mod);
    size_t used = 0;
    text[0] = 0;
    __try {
        for (int frame = 0; frame < 20 && c.Rip && used + 24 < size; ++frame) {
            DWORD64 imageBase = 0;
            PRUNTIME_FUNCTION entry = RtlLookupFunctionEntry(c.Rip, &imageBase, nullptr);
            if (c.Rip >= g_base && c.Rip < g_end) {
                used += std::snprintf(text + used, size - used, " +%llX",
                                      static_cast<unsigned long long>(c.Rip - g_base));
            } else if (imageBase && imageBase == modBase) {
                used += std::snprintf(text + used, size - used, " m+%llX",
                                      static_cast<unsigned long long>(c.Rip - modBase));
            } else {
                used += std::snprintf(text + used, size - used, " ?%llX",
                                      static_cast<unsigned long long>(c.Rip));
            }
            if (!entry) {
                c.Rip = *reinterpret_cast<DWORD64*>(c.Rsp);
                c.Rsp += 8;
                continue;
            }
            void* handlerData = nullptr;
            DWORD64 establisher = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, c.Rip, entry, &c, &handlerData,
                             &establisher, nullptr);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        std::snprintf(text + used, size - used, " (stopped)");
    }
}

void OnDamage(safetyhook::Context& ctx) {
    const uintptr_t target = ctx.rcx;
    const uintptr_t hit = ctx.rdx;
    // Shuradō: Kanashibari (KanashibariGame.h OnDamage): one strike kills a bound enemy, and a
    // bound enemy's hit (his arrow too) on the onryō does nothing. First, so the kill is seen by
    // legends' and the floors after it.
    {
        uintptr_t by = 0;
        Read(hit + 0x48, &by, 8);
        kanashibari::OnDamage(target, hit, VtableOf(by) == kEnemyVtable, VtableOf(target) == kHeroVtable);
    }
    // legends_enemies.txt: a killing blow on a swapped enemy gives him his own archetype back
    // first, so the game counts the story's kill (LegendsEnemiesGame.h).
    legends::OnDamage(target, hit);
    // damage.txt: the mod's strike lands at least its least (HitsToKillGame.h); a swapped Oni's
    // was already made good in legends' OnDamage.
    hitskill::OnDamage(target, hit);
    // Urami (UramiGame.h): a blade's cut that does damage marks him, or bursts the grudge on him (its
    // extra strike is mostly in the amount already, RealHit.cpp StrikeFloor).
    urami::OnDamage(target, hit);
    // Sumigakure (SumigakureGame.h): a strike of the onryō's own ends the ink.
    {
        uintptr_t by = 0;
        if (Read(hit + 0x48, &by, 8) && VtableOf(by) == kHeroVtable && VtableOf(target) == kEnemyVtable) {
            sumigakure::OnStrike(target, hit);
        }
    }
    // A kill of the mod's in Mushin, a dash or a chain kills for real, and never leaves him downed
    // and moaning (Suffering.h). After the amounts above, for its line.
    {
        uintptr_t by = 0;
        suffering::OnDamage(target, hit, Read(hit + 0x48, &by, 8) && VtableOf(by) == kHeroVtable);
    }
    // intro_horde.txt: in a big story battle the Mongols' hits on samurai allies do more
    // damage, so the allies fall over the fight (MoreEnemies.cpp HordeHit).
    enemies::HordeHit(target, hit);
    // The follower probe's person (FollowerProbe.h): who hits them and whom they hit, counted.
    followerprobe::OnDamage(target, hit);
    followers::OnDamage(target, hit);  // the same for the hired ones (FollowersGame.h)
    // chi_homura.txt: while Chi-Homura burns, a hit Jin lands gives him back a share of the
    // health it takes (ChiHomuraGame.h). Before the damage: the amount and his health now.
    chihomura::OnDamage(target, hit);
    // enemy_react.txt hurt_way (HurtReactGame.h): the mod's own hit on a man it watches gets its stun's
    // way (the way the blow drove him), before his stun skill reads it.
    hurtreact::OnDamage(target, hit);
    // The stun the game gave a person (KnockDownGame.h): `stun:` lines, read only.
    knockdown::OnDamage(target, hit);
    {
        // Every enemy Jin fights, for the aim of his VR swings (realhit::NoteFoe).
        uintptr_t by = 0;
        if (Read(hit + 0x48, &by, 8)) {
            const uintptr_t t = VtableOf(target), b = VtableOf(by);
            if (b == kHeroVtable && t == kEnemyVtable) {
                realhit::NoteFoe(target);
                // The game's own hit by Jin (not the mod's): a game's move landed (GameMove.h
                // GameOwnHit), whatever it did to his health.
                uint32_t flags = 0;
                if (Read(hit + 0x90, &flags, 4)) {
                    realhit::NoteGameHit(target, flags);
                }
            } else if (t == kHeroVtable && b == kEnemyVtable) {
                realhit::NoteFoe(by);
            }
        }
    }
    if (g_watch.load(std::memory_order_relaxed)) {
        uint32_t flags = 0;
        float amount = -1.0f;
        uintptr_t attacker = 0;
        if (VtableOf(target) == kHeroVtable && Read(hit + 0x90, &flags, 4) &&
            flags == kBlockedFlags && Read(hit + 0x94, &amount, 4) && amount == 0.0f &&
            Read(hit + 0x48, &attacker, 8) && attacker) {
            blockhit::BlockedOnJin(attacker);
        }
    }
    // The combat haptics (xr/Haptics.h): a hit on Jin. Its damage is a thud in both hands; a
    // hit his guard stopped has none, and its block damage makes the clash as heavy as it.
    if (VtableOf(target) == kHeroVtable) {
        uint32_t flags = 0;
        float amounts[2] = {};  // the damage, the block damage
        if (Read(hit + 0x90, &flags, 4) && Read(hit + 0x94, amounts, sizeof(amounts))) {
            if (flags == kBlockedFlags && amounts[0] == 0.0f) {
                xr::NoteBlockDamage(amounts[1]);
                // The attack cooldown after a block (BlockCooldown.h): the game's guard stopped it.
                uintptr_t by = 0;
                Read(hit + 0x48, &by, 8);
                blockhit::NoteAttackStopped("the game's block of a hit on Jin", by);
            } else if (amounts[0] > 0.0f) {
                float most = 0.0f;
                Read(target + 0x1970, &most, 4);
                xr::DamageTaken(amounts[0], most);
                // The peripheral cues' blood: the attacker's side (the health's drop starts it).
                uintptr_t by = 0;
                Read(hit + 0x48, &by, 8);
                threatcues::NoteHitOnJin(by);
            }
        }
    }
    // melee_tags.txt: the route of the game's own hits by Jin (not the mod's, which carry
    // 0x10000000): the code addresses on the stack, the first few times.
    if (g_stateOn.load(std::memory_order_relaxed)) {
        uint32_t f = 0;
        uintptr_t by = 0;
        static std::atomic<int> routes{0}, ours{0};
        if (Read(hit + 0x90, &f, 4) && Read(hit + 0x48, &by, 8) &&
            VtableOf(by) == kHeroVtable && VtableOf(target) == kEnemyVtable &&
            ((f & 0x10000000) ? ours.fetch_add(1) < 3 : routes.fetch_add(1) < 4)) {
            char text[600];
            Route(ctx, text, sizeof(text));
            Log("meleeroute: %s hit (flags %08X) on %llX:%s",
                (f & 0x10000000) ? "the mod's" : "Jin's game", f,
                static_cast<unsigned long long>(target), text);
        }
    }
    if (!g_on.load(std::memory_order_relaxed) && !g_recording.load(std::memory_order_relaxed)) {
        return;
    }
    SnapHeader h{};
    std::memcpy(h.magic, "HIT1", 4);
    h.tick = GetTickCount64();
    h.target = target;
    h.targetVtable = VtableOf(target);
    Read(hit + 0x90, &h.flags, 4);
    Read(hit + 0x94, h.amounts, sizeof(h.amounts));
    Read(hit + 0x2C, &h.id, 4);
    Read(hit + 0x28, &h.state, 4);
    Read(hit + 0x48, &h.attacker, 8);
    h.attackerVtable = VtableOf(h.attacker);
    if (h.attackerVtable == kHeroVtable && h.targetVtable != kHeroVtable) {
        g_foe.store(target, std::memory_order_relaxed);
    } else if (h.targetVtable == kHeroVtable && h.attacker &&
               h.attackerVtable != kHeroVtable) {
        g_foe.store(h.attacker, std::memory_order_relaxed);
    }
    float health[2] = {};  // max, current
    Read(target + 0x1970, health, sizeof(health));
    float blocks[4] = {};  // from +0x1974: health, ?, most block points, block points left
    Read(target + broken::kHealth, blocks, sizeof(blocks));

    std::lock_guard guard(g_lock);
    h.index = g_count++;
    const bool byJin = h.attackerVtable == kHeroVtable;
    const bool onJin = h.targetVtable == kHeroVtable;
    Log("hitlog: %u %s target %llX (vt +0x%X, health %.1f/%.1f) by %llX (vt +0x%X) id %u "
        "state %u flags %08X amounts %.2f %.2f %.2f %.2f %.2f block %.2f/%.2f",
        h.index, byJin ? "BY JIN" : (onJin ? "ON JIN" : "other"),
        static_cast<unsigned long long>(target), h.targetVtable, health[1], health[0],
        static_cast<unsigned long long>(h.attacker), h.attackerVtable, h.id, h.state, h.flags,
        h.amounts[0], h.amounts[1], h.amounts[2], h.amounts[3], h.amounts[4], blocks[3],
        blocks[2]);
    // What the damage step put on it for him (see "Guard breaks" in RE-NOTES.md): its status
    // entries (+0x1C8, +0x1D0; flag 0x100), each a type from the game's table (0 for 3 s is
    // what a guard break gives) and when it ends, and its pair move (flag 0x02000000, the id
    // at +0x1A0), which the game's own guard break had and the mod's has not.
    uintptr_t entries = 0;
    int32_t count = 0;
    uint32_t pair = 0;
    if ((h.flags & 0x100) && Read(hit + 0x1C8, &entries, sizeof(entries)) &&
        Read(hit + 0x1D0, &count, sizeof(count)) && count > 0) {
        for (int32_t i = 0; i < count && i < 4; ++i) {
            int32_t entry[4] = {};
            if (Read(entries + i * 0x18, entry, sizeof(entry))) {
                float values[2] = {};
                std::memcpy(values, entry + 2, sizeof(values));
                Log("hitlog: %u status %d of %d: type %d until %d (%.2f, %.2f)", h.index, i + 1,
                    count, entry[0], entry[1], values[0], values[1]);
            }
        }
    }
    if ((h.flags & 0x02000000) && Read(hit + 0x1A0, &pair, sizeof(pair))) {
        Log("hitlog: %u pair move %08X", h.index, pair);
    }
    if (!g_file || h.index >= kMostSnaps) {
        return;
    }
    std::memset(g_snap, 0, sizeof(g_snap));
    // Read page by page, so one unreadable page does not lose the rest.
    for (size_t at = 0; at < kSnapBytes; at += 0x200) {
        Read(target + at, g_snap + at, 0x200);
    }
    h.size = static_cast<uint32_t>(kSnapBytes);
    std::fwrite(&h, sizeof(h), 1, g_file);
    std::fwrite(g_snap, 1, kSnapBytes, g_file);
    std::fflush(g_file);
}

}  // namespace

const char* Who(uint32_t vt) {
    return vt == kHeroVtable ? "JIN" : vt == kEnemyVtable ? "enemy" : "other";
}

void OnMeleeTag(safetyhook::Context& ctx) {
    if (!g_stateOn.load(std::memory_order_relaxed) || g_stateLines.load() > 400) {
        return;
    }
    const uint64_t tag = ctx.rdx;
    const uintptr_t hit = ctx.rdi;
    uintptr_t attacker = 0, target = 0, key = 0;
    Read(hit + 0x48, &attacker, 8);
    Read(hit + 0x58, &target, 8);
    Read(hit + 0x80, &key, 8);
    const uint32_t av = VtableOf(attacker), tv = VtableOf(target);
    // Jin's first hits in full: the melee component (rbp) and the head of the hit before
    // its request (+0x30), to send the player's hits through this same door later.
    static std::atomic<int> dumps{0};
    if (av == kHeroVtable && dumps.fetch_add(1) < 6) {
        uint64_t head[6] = {}, tail[8] = {};
        Read(hit, head, sizeof(head));
        Read(hit + 0x30, tail, sizeof(tail));
        Log("meleetag: Jin's hit %llX by component %llX (vt +0x%X): head %llX %llX %llX %llX "
            "%llX %llX; request %llX %llX %llX %llX %llX %llX %llX %llX",
            static_cast<unsigned long long>(hit), static_cast<unsigned long long>(ctx.rbp),
            VtableOf(ctx.rbp), head[0], head[1], head[2], head[3], head[4], head[5], tail[0],
            tail[1], tail[2], tail[3], tail[4], tail[5], tail[6], tail[7]);
    }
    // Each attacker kind and tag once.
    static std::mutex lock;
    static uint64_t seen[256];
    static int count = 0;
    const uint64_t id = tag ^ (static_cast<uint64_t>(av) << 32);
    {
        std::lock_guard guard(lock);
        for (int i = 0; i < count; ++i) {
            if (seen[i] == id) {
                return;
            }
        }
        if (count < 256) {
            seen[count++] = id;
        }
    }
    g_stateLines.fetch_add(1);
    Log("meleetag: %016llX by %s %llX (vt +0x%X) on %s %llX (vt +0x%X), row key %llX (vt +0x%X)",
        static_cast<unsigned long long>(tag), Who(av), static_cast<unsigned long long>(attacker), av,
        Who(tv), static_cast<unsigned long long>(target), tv, static_cast<unsigned long long>(key),
        VtableOf(key));
}

bool TagsOf(uintptr_t person, uint64_t out[5]) {
    __try {
        const auto has = reinterpret_cast<HasTagFn>(g_base + kHasTag);
        for (int i = 0; i < kTags; ++i) {
            if (has(person, i)) {
                out[i / 64] |= uint64_t{1} << (i % 64);
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void List(char* text, size_t size, const uint64_t bits[5]) {
    size_t used = 0;
    text[0] = 0;
    for (int i = 0; i < kTags && used + 8 < size; ++i) {
        if (bits[i / 64] >> (i % 64) & 1) {
            used += std::snprintf(text + used, size - used, " %d", i);
        }
    }
}

// melee_tags.txt: where the game keeps "Jin attacks HIM". Ten times a second, every qword
// of Jin (0x6000 bytes) and of the objects he points at (0x800 bytes each) that holds the
// last foe, and every qword of the foe and his objects that holds Jin; each place is logged
// when it starts and stops holding him. The owner (bout 44): X casts a ray that anchors to
// the enemy, who then guards; VR swings cast none.
namespace aim {
constexpr size_t kPerson = 0x6000;
constexpr size_t kObject = 0x800;
constexpr int kMostObjects = 400;
constexpr int kMostPlaces = 256;

bool Copy(uintptr_t from, void* to, size_t size) {
    if (from < 0x10000) {
        return false;
    }
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct Place {
    uint32_t outer;  // offset in the person, or of the pointer to the object
    uint32_t inner;  // offset in that object, or 0xFFFFFFFF in the person itself
    bool operator==(const Place& o) const { return outer == o.outer && inner == o.inner; }
};

// The places in `person` (and one pointer deep) that hold `wanted`.
int Find(uintptr_t person, uintptr_t wanted, Place* out) {
    static uint64_t body[kPerson / 8];
    static uint64_t object[kObject / 8];
    if (!Copy(person, body, sizeof(body))) {
        return 0;
    }
    int count = 0;
    int objects = 0;
    for (uint32_t i = 0; i < kPerson / 8 && count < kMostPlaces; ++i) {
        const uint64_t v = body[i];
        if (v == wanted) {
            out[count++] = {i * 8, 0xFFFFFFFFu};
            continue;
        }
        // Heap objects with a vtable in the exe: look inside.
        if (v < 0x10000 || v == person || (v >= g_base && v < g_end) || objects >= kMostObjects) {
            continue;
        }
        uint64_t vt = 0;
        if (!Copy(v, &vt, 8) || vt < g_base || vt >= g_end) {
            continue;
        }
        ++objects;
        if (!Copy(v, object, sizeof(object))) {
            continue;
        }
        for (uint32_t j = 0; j < kObject / 8 && count < kMostPlaces; ++j) {
            if (object[j] == wanted) {
                out[count++] = {i * 8, j * 8};
            }
        }
    }
    return count;
}

void Diff(const char* who, const Place* was, int wasCount, const Place* now, int nowCount) {
    for (int i = 0; i < nowCount; ++i) {
        bool old = false;
        for (int k = 0; k < wasCount && !old; ++k) {
            old = was[k] == now[i];
        }
        if (!old && g_stateLines.fetch_add(1) < 3000) {
            if (now[i].inner == 0xFFFFFFFFu) {
                Log("aimscan: %s+0x%X now holds it", who, now[i].outer);
            } else {
                Log("aimscan: [%s+0x%X]+0x%X now holds it", who, now[i].outer, now[i].inner);
            }
        }
    }
    for (int k = 0; k < wasCount; ++k) {
        bool kept = false;
        for (int i = 0; i < nowCount && !kept; ++i) {
            kept = was[k] == now[i];
        }
        if (!kept && g_stateLines.fetch_add(1) < 3000) {
            if (was[k].inner == 0xFFFFFFFFu) {
                Log("aimscan: %s+0x%X no longer", who, was[k].outer);
            } else {
                Log("aimscan: [%s+0x%X]+0x%X no longer", who, was[k].outer, was[k].inner);
            }
        }
    }
}
}  // namespace aim

// melee_tags.txt: what X changes in Jin's melee component (+0x9C8) and in his target's.
// Each frame a copy of both is kept; when Jin's attack target (+0x530) goes from empty to an
// enemy, every qword that differs from the copy of ~0.3 s before is logged, for Jin's and for
// that enemy's component, and again 0.25 s later.
namespace holderdiff {
constexpr size_t kSize = 0x1800;
constexpr int kFrames = 64;
struct Frame {
    uint64_t tick;
    uint64_t jin[kSize / 8];
};
Frame g_frames[kFrames];
int g_next = 0;
uintptr_t g_wasTarget = 0;
uint64_t g_foeBefore[kSize / 8];
uint64_t g_foeBeforeTick = 0;
uintptr_t g_watchFoe = 0;
uint64_t g_again = 0;

void Log1(const char* who, const uint64_t* was, const uint64_t* now, int* budget) {
    for (size_t i = 0; i < kSize / 8 && *budget > 0; ++i) {
        if (was[i] != now[i]) {
            --*budget;
            Log("holderdiff: %s +0x%03zX: %016llX -> %016llX", who, i * 8,
                static_cast<unsigned long long>(was[i]), static_cast<unsigned long long>(now[i]));
        }
    }
}

void Step(uintptr_t jin) {
    uintptr_t holder = 0;
    if (!Read(jin + 0x9C8, &holder, 8) || holder < 0x10000) {
        return;
    }
    const uint64_t tick = GetTickCount64();
    Frame& f = g_frames[g_next];
    if (!aim::Copy(holder, f.jin, sizeof(f.jin))) {
        return;
    }
    f.tick = tick;
    g_next = (g_next + 1) % kFrames;
    const uintptr_t target = static_cast<uintptr_t>(f.jin[0x530 / 8]);
    static uint64_t foeNow[kSize / 8];
    if (target && !g_wasTarget && VtableOf(target) == kEnemyVtable) {
        const Frame* old = nullptr;
        for (int k = 0; k < kFrames; ++k) {
            const Frame& o = g_frames[k];
            if (o.tick && tick - o.tick >= 300 && (!old || o.tick > old->tick)) {
                old = &o;
            }
        }
        static int bursts = 0;
        if (old && bursts++ < 12) {
            int budget = 150;
            Log("holderdiff: X? Jin's target became %llX; Jin's component vs %llu ms ago:",
                static_cast<unsigned long long>(target), static_cast<unsigned long long>(tick - old->tick));
            Log1("JIN", old->jin, f.jin, &budget);
            uintptr_t foeHolder = 0;
            if (target == g_watchFoe && g_foeBeforeTick && Read(target + 0x9C8, &foeHolder, 8) &&
                aim::Copy(foeHolder, foeNow, sizeof(foeNow))) {
                budget = 150;
                Log("holderdiff: the enemy's component vs %llu ms ago:",
                    static_cast<unsigned long long>(tick - g_foeBeforeTick));
                Log1("FOE", g_foeBefore, foeNow, &budget);
            }
            g_again = tick + 250;
        }
    }
    g_wasTarget = target;
    // Keep a copy of the last foe's component, 0.3 s old at most.
    const uintptr_t foe = g_foe.load(std::memory_order_relaxed);
    uintptr_t foeHolder = 0;
    if (foe && VtableOf(foe) == kEnemyVtable && (foe != g_watchFoe || tick - g_foeBeforeTick > 300) &&
        !target && Read(foe + 0x9C8, &foeHolder, 8) &&
        aim::Copy(foeHolder, g_foeBefore, sizeof(g_foeBefore))) {
        g_watchFoe = foe;
        g_foeBeforeTick = tick;
    }
    if (g_again && tick >= g_again) {
        g_again = 0;
        uintptr_t th = 0;
        if (target && Read(target + 0x9C8, &th, 8) && target == g_watchFoe &&
            aim::Copy(th, foeNow, sizeof(foeNow))) {
            int budget = 150;
            Log("holderdiff: 0.25 s later, the enemy's component vs before:");
            Log1("FOE", g_foeBefore, foeNow, &budget);
        }
    }
}
}  // namespace holderdiff

void AimScan(uintptr_t jin) {
    if (!g_stateOn.load(std::memory_order_relaxed) || !jin) {
        return;
    }
    holderdiff::Step(jin);
    static uint64_t lastTick = 0;
    const uint64_t tick = GetTickCount64();
    if (tick - lastTick < 100) {
        return;
    }
    lastTick = tick;
    const uintptr_t foe = g_foe.load(std::memory_order_relaxed);
    static uintptr_t lastFoe = 0;
    static aim::Place jinWas[aim::kMostPlaces], foeWas[aim::kMostPlaces];
    static int jinWasCount = 0, foeWasCount = 0;
    if (!foe || VtableOf(foe) != kEnemyVtable) {
        return;
    }
    if (foe != lastFoe) {
        Log("aimscan: watching foe %llX and Jin %llX", static_cast<unsigned long long>(foe),
            static_cast<unsigned long long>(jin));
        lastFoe = foe;
        jinWasCount = 0;
        foeWasCount = 0;
    }
    static aim::Place jinNow[aim::kMostPlaces], foeNow[aim::kMostPlaces];
    const int jinCount = aim::Find(jin, foe, jinNow);
    const int foeCount = aim::Find(foe, jin, foeNow);
    aim::Diff("JIN (-> foe)", jinWas, jinWasCount, jinNow, jinCount);
    aim::Diff("FOE (-> Jin)", foeWas, foeWasCount, foeNow, foeCount);
    std::memcpy(jinWas, jinNow, sizeof(aim::Place) * jinCount);
    std::memcpy(foeWas, foeNow, sizeof(aim::Place) * foeCount);
    jinWasCount = jinCount;
    foeWasCount = foeCount;
}

void WatchTags() {
    if (!g_stateOn.load(std::memory_order_relaxed) || !g_hasTagReady) {
        return;
    }
    static uint64_t lastTick = 0;
    const uint64_t tick = GetTickCount64();
    if (tick - lastTick < 50) {
        return;
    }
    lastTick = tick;
    const uintptr_t foe = g_foe.load(std::memory_order_relaxed);
    if (!foe || VtableOf(foe) != kEnemyVtable) {
        return;
    }
    static uintptr_t lastFoe = 0;
    static uint64_t last[5] = {};
    uint64_t now[5] = {};
    if (!TagsOf(foe, now)) {
        Log("foetags: reading %llX's tags FAILED: off", static_cast<unsigned long long>(foe));
        g_hasTagReady = false;
        return;
    }
    char text[1200];
    if (foe != lastFoe) {
        List(text, sizeof(text), now);
        Log("foetags: foe %llX has:%s", static_cast<unsigned long long>(foe), text);
    } else {
        uint64_t on[5], off[5];
        bool changed = false;
        for (int i = 0; i < 5; ++i) {
            on[i] = now[i] & ~last[i];
            off[i] = last[i] & ~now[i];
            changed |= (on[i] | off[i]) != 0;
        }
        if (changed) {
            char gone[600];
            List(text, sizeof(text), on);
            List(gone, sizeof(gone), off);
            Log("foetags: %llX +[%s ] -[%s ]", static_cast<unsigned long long>(foe), text, gone);
        }
    }
    lastFoe = foe;
    std::memcpy(last, now, sizeof(last));
}

void OnBlockedMaker(safetyhook::Context& ctx) {
    if (!g_stateOn.load(std::memory_order_relaxed) || g_stateLines.load() > 400) {
        return;
    }
    uintptr_t back = 0;
    float at[3] = {};
    Read(ctx.rsp, &back, 8);
    Read(ctx.rdx, at, sizeof(at));
    // The source's first pointers, to see whose it is.
    uintptr_t p[4] = {};
    Read(ctx.rcx, p, sizeof(p));
    g_stateLines.fetch_add(1);
    Log("blockedhit: from +0x%llX, source %llX (vt +0x%X; %llX %llX %llX), at (%.1f %.1f %.1f)",
        static_cast<unsigned long long>(back >= g_base && back < g_end ? back - g_base : back),
        static_cast<unsigned long long>(ctx.rcx), VtableOf(ctx.rcx),
        static_cast<unsigned long long>(p[1]), static_cast<unsigned long long>(p[2]),
        static_cast<unsigned long long>(p[3]), at[0], at[1], at[2]);
}

const char* WhoIs(uintptr_t person) {
    const uint32_t vt = VtableOf(person);
    return vt == kHeroVtable ? "JIN" : vt == kEnemyVtable ? "enemy" : "other";
}

void OnAnnounce(safetyhook::Context& ctx) {
    uintptr_t owner = 0;
    if (!g_stateOn.load(std::memory_order_relaxed) || !Read(ctx.rcx + 0x28, &owner, 8) ||
        g_incomingLines.fetch_add(1) >= 400) {
        return;
    }
    Log("incoming: %s %llX announces an attack, kind %d", WhoIs(owner),
        static_cast<unsigned long long>(owner), static_cast<int>(ctx.rdx));
}

void OnAsk(safetyhook::Context& ctx) {
    uintptr_t defender = 0, target = 0;
    int kind = -1;
    if (!g_stateOn.load(std::memory_order_relaxed) || !Read(ctx.rcx + 0x28, &defender, 8) ||
        g_incomingLines.fetch_add(1) >= 400) {
        return;
    }
    Read(ctx.r8, &kind, 4);
    Read(ctx.r8 + 0x30, &target, 8);
    int state = -1;
    Read(ctx.rcx + 0x500, &state, 4);
    Log("incoming: is %s %llX (state %d) reacting to %s %llX? kind %d, aimed at %llX",
        WhoIs(defender), static_cast<unsigned long long>(defender), state, WhoIs(ctx.rdx),
        static_cast<unsigned long long>(ctx.rdx), kind, static_cast<unsigned long long>(target));
}

void OnReactStart(safetyhook::Context& ctx) {
    uintptr_t owner = 0;
    if (!g_stateOn.load(std::memory_order_relaxed) || !Read(ctx.rcx + 0x28, &owner, 8) ||
        g_incomingLines.fetch_add(1) >= 400) {
        return;
    }
    Log("incoming: %s %llX starts reaction %d", WhoIs(owner), static_cast<unsigned long long>(owner),
        static_cast<int>(ctx.rdx));
}

// The person a target spec points at (+0x884B20: +0x38 when the kind at +0x30 is 0, 1 or 7).
uintptr_t SpecTarget(uintptr_t spec) {
    int kind = -1;
    uintptr_t person = 0;
    if (!Read(spec + 0x30, &kind, 4) || (kind != 0 && kind != 1 && kind != 7) ||
        !Read(spec + 0x38, &person, 8)) {
        return 0;
    }
    return person;
}

// --- pair_trace.txt --------------------------------------------------------------------------
bool TraceLine(std::atomic<int>& counter = g_traceLines, int most = kMostTraceLines) {
    return g_traceOn.load(std::memory_order_relaxed) &&
           counter.fetch_add(1, std::memory_order_relaxed) < most;
}

// Does the plan start a pair (a type-1 row, subtype 0, flag 8)? Then it is worth a trace.
bool StartsPair(uintptr_t plan) {
    int32_t count = -1;
    if (!plan || !Read(plan + 0x1D18, &count, 4) || count <= 0 || count > 32) {
        return false;
    }
    for (int32_t i = 0; i < count; ++i) {
        const uintptr_t r = plan + 0x18 + static_cast<uintptr_t>(i) * 0xE8;
        int32_t type = -1, subtype = -1;
        uint32_t flags = 0;
        if (Read(r, &type, 4) && type == 1 && Read(r + 0x10, &subtype, 4) && subtype == 0 &&
            Read(r + 0x18, &flags, 4) && (flags & 8)) {
            return true;
        }
    }
    return false;
}

// The first return addresses on the stack (at a function's first instruction, [rsp] is its
// caller), as module offsets. Values that only look like code addresses can be among them.
void Callers(uintptr_t rsp, unsigned long long out[5]) {
    int n = 0;
    for (uintptr_t off = 0; off < 0x800 && n < 5; off += 8) {
        uintptr_t v = 0;
        if (Read(rsp + off, &v, 8) && v > g_base + 0x1000 && v < g_base + 0x10FC000) {
            out[n++] = static_cast<unsigned long long>(v - g_base);
        }
    }
    for (; n < 5; ++n) {
        out[n] = 0;
    }
}

// A plan's rows (0xE8 each from +0x18, count at +0x1D18), marking the rows on `defenderComp`.
void TraceRows(uintptr_t plan, uintptr_t defenderComp, std::atomic<int>& counter = g_traceLines,
               int most = kMostTraceLines) {
    int32_t count = -1;
    if (!plan || !Read(plan + 0x1D18, &count, 4) || count <= 0 || count > 32) {
        return;
    }
    for (int32_t i = 0; i < count && i < 12; ++i) {
        const uintptr_t r = plan + 0x18 + static_cast<uintptr_t>(i) * 0xE8;
        int32_t type = -1, subtype = -1, id = 0;
        uint32_t flags = 0;
        uintptr_t object = 0, attacker = 0;
        Read(r, &type, 4);
        Read(r + 8, &object, 8);
        Read(r + 0x10, &subtype, 4);
        Read(r + 0x18, &flags, 4);
        Read(r + 0x30, &id, 4);
        Read(r + 0x70, &attacker, 8);
        if (!TraceLine(counter, most)) {
            return;
        }
        Log("pairtrace:   row %d: type %d on %llX%s, subtype %d, flags %X, id %d, attacker %llX", i, type,
            static_cast<unsigned long long>(object), object == defenderComp ? " (THE DEFENDER)" : "",
            subtype, flags, id, static_cast<unsigned long long>(attacker));
    }
}

// DirectBlock.h's probe: the plan of Jin's last LB yes, committed by the button dispatcher
// (+0xB228EF): the guard (or whatever LB made) starts now. The first 40, then one a second.
void NoteLbCommit(uintptr_t plan) {
    namespace db = directblock;
    if (!plan || db::g_lbPlan.load(std::memory_order_relaxed) != plan) {
        return;
    }
    db::g_lbPlan.store(0, std::memory_order_relaxed);
    static db::Pace pace;
    if (pace.Take(GetTickCount64())) {
        Log("block probe: the game COMMITTED Jin's %s plan (ability %016llX): it starts now",
            db::ReasonName(db::g_lbReason.load(std::memory_order_relaxed)),
            static_cast<unsigned long long>(db::g_lbAbility.load(std::memory_order_relaxed)));
    }
}

void OnCommit(safetyhook::Context& ctx) {
    NoteLbCommit(ctx.rdx);
    uintptr_t owner = 0;
    if (!g_traceOn.load(std::memory_order_relaxed) || !Read(ctx.rcx + 0x28, &owner, 8)) {
        return;
    }
    int32_t count = -1;
    Read(ctx.rdx + 0x1D18, &count, 4);
    // Bout 70: plans that only end pairs (type 1, subtype 3) came in dozens at spawn; only
    // plans that start a pair are traced, Jin's (an enemy's attack he blocks) included.
    if (count <= 0 || !StartsPair(ctx.rdx) || !TraceLine()) {
        return;
    }
    unsigned long long from[5];
    Callers(ctx.rsp, from);
    Log("pairtrace: CommitPlan on %s %llX's comp, plan %llX (%d rows), from +%llX +%llX +%llX +%llX +%llX",
        WhoIs(owner), static_cast<unsigned long long>(owner), static_cast<unsigned long long>(ctx.rdx),
        count, from[0], from[1], from[2], from[3], from[4]);
    TraceRows(ctx.rdx, ctx.rcx);
}

// SetMoveState of a non-Jin mover: state 0 (params +0x980 outcome, +0x988 the target's plan)
// and state 2 (when the target's plan is committed).
void TraceMove(safetyhook::Context& ctx, uintptr_t owner, int state) {
    if (!g_traceOn.load(std::memory_order_relaxed) || VtableOf(owner) == kHeroVtable ||
        (state != 0 && state != 2) || !ctx.r8) {
        return;
    }
    uintptr_t outcome = 0, plan = 0, spec = 0, target = 0;
    int32_t result = -99, rows = -1, kind = -1;
    Read(ctx.r8 + 0x980, &outcome, 8);
    Read(ctx.r8 + 0x988, &plan, 8);
    Read(outcome + 0x28, &result, 4);
    Read(plan + 0x1D18, &rows, 4);
    Read(ctx.r8, &spec, 8);
    if (state == 2) {
        Read(ctx.rcx + 0x510, &spec, 8);
    }
    Read(spec + 0x30, &kind, 4);
    if (kind == 0 || kind == 1 || kind == 7) {
        Read(spec + 0x38, &target, 8);
    }
    // Moves at Jin are many; those at other people (infighting) are what we trace.
    // Bout 70: an enemy's move at JIN is the same structure (Jin's block is that move's row).
    if ((state == 0 && rows <= 0) || !TraceLine(g_traceMoves, kMostTraceMoves)) {
        return;
    }
    unsigned long long from[5];
    Callers(ctx.rsp, from);
    Log("pairtrace: %s %llX move state %d at %s %llX: params %llX, outcome %d, target's plan %llX (%d rows), "
        "from +%llX +%llX +%llX +%llX +%llX",
        WhoIs(owner), static_cast<unsigned long long>(owner), state, WhoIs(target),
        static_cast<unsigned long long>(target), static_cast<unsigned long long>(ctx.r8), result,
        static_cast<unsigned long long>(plan), rows, from[0], from[1], from[2], from[3], from[4]);
    if (state == 0) {
        uintptr_t targetComp = 0;
        Read(target + 0x9C8, &targetComp, 8);
        TraceRows(plan, targetComp, g_traceMoves, kMostTraceMoves);
    }
}

// SetPairState(comp, 0, info) of a pair whose attacker is not Jin.
void TracePair(safetyhook::Context& ctx) {
    uintptr_t info[15] = {};
    if (!g_traceOn.load(std::memory_order_relaxed) || !Read(ctx.r8, info, sizeof(info)) ||
        VtableOf(info[0]) == kHeroVtable || !info[0] || !TraceLine(g_tracePairs, kMostTracePairs)) {
        return;
    }
    uintptr_t defender = 0, attackerComp = 0, weapon = 0, outcome = 0, plan1 = 0, plan2 = 0;
    int32_t state = -99, result = -99;
    Read(ctx.rcx + 0x28, &defender, 8);
    Read(info[0] + 0x9C8, &attackerComp, 8);
    Read(attackerComp + 0x500, &state, 4);
    Read(attackerComp + 0x570, &weapon, 8);
    Read(weapon + 0x678, &outcome, 8);
    Read(outcome + 0x28, &result, 4);
    Read(attackerComp + 0x1CC0, &plan1, 8);
    Read(ctx.rcx + 0x1CB8, &plan2, 8);
    unsigned long long from[5];
    Callers(ctx.rsp, from);
    Log("pairtrace: PAIR %s %llX meets %s %llX: attacker's move state %d, his weapon %llX outcome %d, "
        "attacker comp +0x1CC0 plan %llX, defender comp +0x1CB8 plan %llX, from +%llX +%llX +%llX +%llX +%llX",
        WhoIs(defender), static_cast<unsigned long long>(defender), WhoIs(info[0]),
        static_cast<unsigned long long>(info[0]), state, static_cast<unsigned long long>(weapon), result,
        static_cast<unsigned long long>(plan1), static_cast<unsigned long long>(plan2), from[0], from[1],
        from[2], from[3], from[4]);
    if (TraceLine(g_tracePairs, kMostTracePairs)) {
        Log("pairtrace:   info %llX %llX %llX %llX %llX %llX %llX %llX %llX %llX %llX %llX %llX %llX %llX",
            static_cast<unsigned long long>(info[0]), static_cast<unsigned long long>(info[1]),
            static_cast<unsigned long long>(info[2]), static_cast<unsigned long long>(info[3]),
            static_cast<unsigned long long>(info[4]), static_cast<unsigned long long>(info[5]),
            static_cast<unsigned long long>(info[6]), static_cast<unsigned long long>(info[7]),
            static_cast<unsigned long long>(info[8]), static_cast<unsigned long long>(info[9]),
            static_cast<unsigned long long>(info[10]), static_cast<unsigned long long>(info[11]),
            static_cast<unsigned long long>(info[12]), static_cast<unsigned long long>(info[13]),
            static_cast<unsigned long long>(info[14]));
    }
    TraceRows(plan2 ? plan2 : plan1, ctx.rcx, g_tracePairs, kMostTracePairs);
}

// PersonOf(spec) (+0x884B20, old +0x8846B0), or 0.
uintptr_t PersonOfSpec(uintptr_t spec) {
    using Fn = uintptr_t (*)(uintptr_t);
    __try {
        return reinterpret_cast<Fn>(g_base + 0x884B20)(spec);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool ClearPair(uintptr_t comp) {
    __try {
        *reinterpret_cast<volatile uintptr_t*>(comp + 0xEA8) = 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Bout 90 crashed at +0xB205B8 (reading 0x9C8): an enemy's plan reset Jin's move
// (SetMoveState(comp, -1) from +0x87B3DE, in CommitPlan) while his comp was still marked paired
// (+0xEA8) and his target spec (+0x510, the one a fake attack lends him) had no person: the
// pair branch reads [PersonOf(spec)+0x9C8] (+0xB1FC10 .. +0xB205B8). With no person there is
// nobody to unpair, so the stale mark is cleared first and the game skips that branch.
void GuardPairReset(uintptr_t comp, int state) {
    uintptr_t pair = 0, spec = 0;
    if (state != -1 || !Read(comp + 0xEA8, &pair, 8) || !pair || !Read(comp + 0x510, &spec, 8)) {
        return;
    }
    if (spec && PersonOfSpec(spec)) {
        return;
    }
    if (ClearPair(comp)) {
        static int logged = 0;
        if (logged++ < 20) {
            Log("guard: a move reset on %llX with a pair but no target person: the pair mark "
                "cleared (it would crash, +0xB205B8)",
                static_cast<unsigned long long>(comp));
        }
    }
}

void OnMoveState(safetyhook::Context& ctx) {
    GuardPairReset(ctx.rcx, static_cast<int>(ctx.rdx));
    uintptr_t owner = 0;
    // Every move Jin starts (state 0), for Mushin's dive: did its ask start it (realhit)?
    if (static_cast<int>(ctx.rdx) == 0 && ctx.r8 && Read(ctx.rcx + 0x28, &owner, 8) &&
        VtableOf(owner) == kHeroVtable) {
        uintptr_t spec = 0, keyAt = 0;
        uint64_t key = 0;
        Read(ctx.r8, &spec, 8);
        Read(ctx.r8 + 0x10, &keyAt, 8);
        Read(keyAt, &key, 8);
        realhit::NoteJinMoveStart(key, SpecTarget(spec));
    }
    if (g_traceOn.load(std::memory_order_relaxed) && Read(ctx.rcx + 0x28, &owner, 8)) {
        TraceMove(ctx, owner, static_cast<int>(ctx.rdx));
    }
    if (!g_stateOn.load(std::memory_order_relaxed) || !Read(ctx.rcx + 0x28, &owner, 8)) {
        return;
    }
    const int state = static_cast<int>(ctx.rdx);
    const bool jin = VtableOf(owner) == kHeroVtable;
    uintptr_t spec = 0, weapon = 0, keyAt = 0, clip = 0;
    uint64_t key = 0;
    uintptr_t target = 0;
    if (state == 0 && ctx.r8) {
        Read(ctx.r8, &spec, 8);
        Read(ctx.r8 + 8, &weapon, 8);
        Read(ctx.r8 + 0x10, &keyAt, 8);
        Read(ctx.r8 + 0x20, &clip, 8);
        Read(keyAt, &key, 8);
        target = SpecTarget(spec);
    }
    int was = -2;
    Read(ctx.rcx + 0x500, &was, 4);
    const bool aboutJin = jin || VtableOf(target) == kHeroVtable;
    if (!aboutJin && state != 0) {
        // An enemy's later phases: only while his move is aimed at Jin.
        uintptr_t s = 0;
        if (!Read(ctx.rcx + 0x510, &s, 8) || VtableOf(SpecTarget(s)) != kHeroVtable) {
            return;
        }
    } else if (!aboutJin) {
        return;
    }
    if (g_moveLines.fetch_add(1) >= 1500) {
        return;
    }
    if (state == 0) {
        Log("move: %s %llX starts move key %016llX at %s %llX (weapon %llX, clip %llX)", WhoIs(owner),
            static_cast<unsigned long long>(owner), static_cast<unsigned long long>(key),
            WhoIs(target), static_cast<unsigned long long>(target),
            static_cast<unsigned long long>(weapon), static_cast<unsigned long long>(clip));
    } else {
        Log("move: %s %llX state %d -> %d", WhoIs(owner), static_cast<unsigned long long>(owner), was,
            state);
    }
}

void OnPairState(safetyhook::Context& ctx) {
    if (static_cast<int>(ctx.rdx) == 0) {
        realhit::OnPairStart(ctx.rcx, ctx.r8);
        TracePair(ctx);
    }
    uintptr_t owner = 0;
    if (!g_stateOn.load(std::memory_order_relaxed) || !Read(ctx.rcx + 0x28, &owner, 8) ||
        g_moveLines.fetch_add(1) >= 1500) {
        return;
    }
    uint64_t pair[6] = {};
    Read(ctx.r8, pair, sizeof(pair));
    Log("pair: %s %llX pair state %d, data %llX %llX %llX %llX %llX %llX", WhoIs(owner),
        static_cast<unsigned long long>(owner), static_cast<int>(ctx.rdx),
        static_cast<unsigned long long>(pair[0]), static_cast<unsigned long long>(pair[1]),
        static_cast<unsigned long long>(pair[2]), static_cast<unsigned long long>(pair[3]),
        static_cast<unsigned long long>(pair[4]), static_cast<unsigned long long>(pair[5]));
}

void OnRingPush(safetyhook::Context& ctx) {
    if (!g_stateOn.load(std::memory_order_relaxed) ||
        (VtableOf(ctx.rcx) != kHeroVtable && VtableOf(ctx.rdx) != kHeroVtable) ||
        g_moveLines.fetch_add(1) >= 1500) {
        return;
    }
    uintptr_t weapon = 0, keyAt = 0, ability = 0;
    uint64_t key = 0, abilityKey = 0;
    int outcome = -1;
    Read(ctx.r8, &weapon, 8);
    Read(ctx.r8 + 8, &keyAt, 8);
    Read(keyAt, &key, 8);
    Read(weapon + 0x678, &ability, 8);
    Read(ability + 0x28, &outcome, 4);
    uintptr_t current = 0;
    Read(weapon + 0x5E8, &current, 8);
    Read(current, &abilityKey, 8);
    Log("ring: %s %llX attacks %s %llX: weapon %llX key %016llX ability %llX (outcome %d, key "
        "%016llX), ring %llX",
        WhoIs(ctx.rcx), static_cast<unsigned long long>(ctx.rcx), WhoIs(ctx.rdx),
        static_cast<unsigned long long>(ctx.rdx), static_cast<unsigned long long>(weapon),
        static_cast<unsigned long long>(key), static_cast<unsigned long long>(ability), outcome,
        static_cast<unsigned long long>(abilityKey), static_cast<unsigned long long>(ctx.r9));
}

void OnAbility(safetyhook::Context& ctx) {
    uintptr_t owner = 0;
    if (!g_stateOn.load(std::memory_order_relaxed) || !Read(ctx.rcx + 0x28, &owner, 8) ||
        VtableOf(owner) != kHeroVtable || g_moveLines.fetch_add(1) >= 1500) {
        return;
    }
    uintptr_t keys = 0, spec = 0;
    int64_t n = 0, fifth = 0, seventh = 0;
    uint64_t key = 0;
    Read(ctx.r9, &keys, 8);
    Read(ctx.r9 + 8, &n, 8);
    Read(keys, &key, 8);
    Read(ctx.rsp + 0x28, &fifth, 8);
    Read(ctx.rsp + 0x30, &spec, 8);
    Read(ctx.rsp + 0x38, &seventh, 8);
    uint64_t body[10] = {};
    Read(spec, body, sizeof(body));
    Log("ability: JIN asks %016llX (of %lld) on gadget %llX, reason %d, arg5 %lld, arg7 %lld, spec "
        "%llX (vt +%llX): %llX %llX %llX %llX %llX %llX %llX %llX -> %s %llX",
        static_cast<unsigned long long>(key), static_cast<long long>(n),
        static_cast<unsigned long long>(ctx.rdx), static_cast<int>(ctx.r8),
        static_cast<long long>(fifth), static_cast<long long>(seventh),
        static_cast<unsigned long long>(spec),
        static_cast<unsigned long long>(body[0] >= g_base && body[0] < g_end ? body[0] - g_base : 0),
        static_cast<unsigned long long>(body[1]), static_cast<unsigned long long>(body[2]),
        static_cast<unsigned long long>(body[3]), static_cast<unsigned long long>(body[4]),
        static_cast<unsigned long long>(body[5]), static_cast<unsigned long long>(body[6]),
        static_cast<unsigned long long>(body[7]), static_cast<unsigned long long>(body[8]),
        WhoIs(SpecTarget(spec)), static_cast<unsigned long long>(SpecTarget(spec)));
}

void OnCancel(safetyhook::Context& ctx) {
    if (!g_stateOn.load(std::memory_order_relaxed)) {
        return;
    }
    uintptr_t target = 0, by = 0, from = 0;
    Read(ctx.rcx + 0x48, &target, 8);
    Read(ctx.rcx + 0x58, &by, 8);
    Read(ctx.rsp, &from, 8);
    const bool jinHits = VtableOf(by) == kHeroVtable, jinHit = VtableOf(target) == kHeroVtable;
    static std::atomic<int> lines{0};
    if ((jinHits || jinHit) && lines.fetch_add(1) < 200) {
        Log("cancel: a request %s %llX was cancelled by +%llX (attacker %llX)",
            jinHits ? "BY JIN on" : "ON JIN by", static_cast<unsigned long long>(jinHits ? target : by),
            static_cast<unsigned long long>(from - g_base), static_cast<unsigned long long>(by));
    }
}

void OnHitEvent(safetyhook::Context& ctx) {
    if (!g_stateOn.load(std::memory_order_relaxed)) {
        return;
    }
    for (const uintptr_t record : {ctx.rdx, ctx.r8}) {
        uint32_t flags = 0;
        uintptr_t by = 0, target = 0;
        if (VtableOf(record) != kRecordVtable || !Read(record + 0x90, &flags, 4) ||
            !Read(record + 0x48, &by, 8) || VtableOf(by) != kHeroVtable) {
            continue;
        }
        Read(record + 0x58, &target, 8);
        static std::atomic<int> mods{0}, games{0};
        if ((flags & 0x10000000) ? mods.fetch_add(1) < 6 : games.fetch_add(1) < 6) {
            Log("hitevent: %s hit (flags %08X) on %llX goes to the script",
                (flags & 0x10000000) ? "the mod's" : "Jin's game", flags,
                static_cast<unsigned long long>(target));
        }
        return;
    }
}

void OnContact(safetyhook::Context& ctx) {
    if (!g_stateOn.load(std::memory_order_relaxed)) {
        return;
    }
    const uintptr_t request = ctx.rcx;
    uintptr_t attacker = 0, target = 0;
    if (!Read(request + 0x48, &attacker, 8) || VtableOf(attacker) != kHeroVtable ||
        !Read(request + 0x58, &target, 8) || VtableOf(target) != kEnemyVtable) {
        return;
    }
    static std::atomic<int> dumps{0};
    if (dumps.fetch_add(1) >= 24) {
        return;
    }
    uint64_t q[36] = {};
    Read(request, q, sizeof(q));
    char text[900];
    size_t used = 0;
    for (int i = 0; i < 36; ++i) {
        used += std::snprintf(text + used, sizeof(text) - used, " %02X:%llX", i * 8,
                              static_cast<unsigned long long>(q[i]));
    }
    Log("contact: request %llX (vt +0x%X) on %llX:%s", static_cast<unsigned long long>(request),
        VtableOf(request), static_cast<unsigned long long>(target), text);
}

void Install(uintptr_t base) {
    g_base = base;
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    g_end = base + nt->OptionalHeader.SizeOfImage;
    if (std::memcmp(reinterpret_cast<const void*>(base + kDamage), kDamageBytes,
                    sizeof(kDamageBytes)) != 0) {
        Log("hitlog: NOT ready, +0x%llX is not as expected",
            static_cast<unsigned long long>(kDamage));
        return;
    }
    if (std::memcmp(reinterpret_cast<const void*>(base + kMeleeTag), kMeleeTagBytes,
                    sizeof(kMeleeTagBytes)) == 0) {
        g_stateHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kMeleeTag), TSV_PERF_MID(OnMeleeTag, "HitLog: OnMeleeTag"));
    }
    Log("meleetag: %s", g_stateHook ? "ready (melee_tags.txt turns it on)" : "NOT ready");
    if (std::memcmp(reinterpret_cast<const void*>(base + kBlockedMaker), kBlockedMakerBytes,
                    sizeof(kBlockedMakerBytes)) == 0) {
        g_blockedHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kBlockedMaker),
                                               &OnBlockedMaker);
    }
    Log("blockedhit: %s", g_blockedHook ? "ready (melee_tags.txt turns it on)" : "NOT ready");
    if (std::memcmp(reinterpret_cast<const void*>(base + kContact), kContactBytes,
                    sizeof(kContactBytes)) == 0) {
        g_contactHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kContact), TSV_PERF_MID(OnContact, "HitLog: OnContact"));
    }
    Log("contact: %s", g_contactHook ? "ready (melee_tags.txt turns it on)" : "NOT ready");
    if (std::memcmp(reinterpret_cast<const void*>(base + kHitEvent), kHitEventBytes,
                    sizeof(kHitEventBytes)) == 0) {
        g_eventHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kHitEvent), TSV_PERF_MID(OnHitEvent, "HitLog: OnHitEvent"));
    }
    Log("hitevent: %s", g_eventHook ? "ready (melee_tags.txt turns it on)" : "NOT ready");
    if (std::memcmp(reinterpret_cast<const void*>(base + kCancel), kCancelBytes,
                    sizeof(kCancelBytes)) == 0) {
        g_cancelHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kCancel), TSV_PERF_MID(OnCancel, "HitLog: OnCancel"));
    }
    Log("cancel: %s", g_cancelHook ? "ready (melee_tags.txt turns it on)" : "NOT ready");
    {
        struct Want {
            const Probe* probe;
            safetyhook::MidHook* hook;
            safetyhook::MidHookFn fn;
        };
        const Want wants[] = {{&kAnnounce, &g_announceHook, &OnAnnounce},
                              {&kAsk, &g_askHook, &OnAsk},
                              {&kReactStart, &g_reactHook, &OnReactStart},
                              {&kMoveState, &g_moveHook, &OnMoveState},
                              {&kPairState, &g_pairHook, &OnPairState},
                              {&kRingPush, &g_ringHook, &OnRingPush},
                              {&kAbility, &g_abilityHook, &OnAbility}};
        int ready = 0;
        for (const Want& w : wants) {
            if (std::memcmp(reinterpret_cast<const void*>(base + w.probe->offset), w.probe->bytes,
                            sizeof(w.probe->bytes)) == 0) {
                *w.hook = safetyhook::create_mid(reinterpret_cast<void*>(base + w.probe->offset), w.fn);
                ready += static_cast<bool>(*w.hook);
            }
        }
        Log("incoming: %d of 7 probes ready (melee_tags.txt turns them on)", ready);
        if (std::memcmp(reinterpret_cast<const void*>(base + kCommit.offset), kCommit.bytes,
                        sizeof(kCommit.bytes)) == 0) {
            g_commitHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kCommit.offset), TSV_PERF_MID(OnCommit, "HitLog: OnCommit"));
        }
        Log("pairtrace: %s (pair_trace.txt turns it on)",
            g_commitHook && g_pairHook && g_moveHook ? "ready" : "NOT ready");
    }
    g_hasTagReady = std::memcmp(reinterpret_cast<const void*>(base + kHasTag), kHasTagBytes,
                                sizeof(kHasTagBytes)) == 0;
    Log("foetags: %s", g_hasTagReady ? "ready (melee_tags.txt turns it on too)" : "NOT ready");
    g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + kDamage), TSV_PERF_MID(OnDamage, "HitLog: OnDamage"));
    Log("hitlog: %s", g_hook ? "ready (hit_log.txt turns it on)" : "NOT ready");
    suffering::Install(base);
}

void Remove() {
    g_on.store(false);
    g_stateOn.store(false);
    g_stateHook = {};
    g_blockedHook = {};
    g_contactHook = {};
    g_eventHook = {};
    g_cancelHook = {};
    g_announceHook = {};
    g_askHook = {};
    g_reactHook = {};
    g_moveHook = {};
    g_pairHook = {};
    g_commitHook = {};
    g_ringHook = {};
    g_abilityHook = {};
    g_hook = {};
    g_recording.store(false);
    std::lock_guard guard(g_lock);
    if (g_file) {
        std::fclose(g_file);
        g_file = nullptr;
    }
    if (g_states) {
        std::fclose(g_states);
        g_states = nullptr;
    }
}

namespace {
void WriteState(const char* magic, uintptr_t object, uint64_t tick, size_t bytes) {
    SnapHeader h{};
    std::memcpy(h.magic, magic, 4);
    h.index = g_stateCount;
    h.tick = tick;
    h.target = object;
    h.targetVtable = VtableOf(object);
    std::memset(g_snap, 0, sizeof(g_snap));
    for (size_t at = 0; at < bytes; at += 0x200) {
        Read(object + at, g_snap + at, 0x200);
    }
    h.size = static_cast<uint32_t>(bytes);
    std::fwrite(&h, sizeof(h), 1, g_states);
    std::fwrite(g_snap, 1, bytes, g_states);
}

// Whether his drawn weapon's attack can hit now (weapon +0x778, as RealHit reads it): a
// moment when he attacks, and so does not guard. For finding his guard state in the
// records. -1 if it cannot be read.
int Attacking(uintptr_t person) {
    uintptr_t holder = 0, drawn = 0;
    uint8_t attack = 0;
    return Read(person + 0x9C8, &holder, sizeof(holder)) &&
                   Read(holder + 0x2B8, &drawn, sizeof(drawn)) &&
                   Read(drawn + 0x778, &attack, sizeof(attack))
               ? (attack != 0 ? 1 : 0)
               : -1;
}
}  // namespace

void SetRecording(bool on) {
    if (g_recording.load() == on) {
        return;
    }
    std::lock_guard guard(g_lock);
    if (on && !g_states) {
        g_states = _wfopen((GameDir() + L"state_snaps.bin").c_str(), L"ab");
    }
    g_recording.store(on && g_states != nullptr);
    Log("hitlog: Jin and the last enemy are recorded 20 times a second: %s",
        g_recording.load() ? "ON" : "off");
}

void Sample(uintptr_t jin) {
    if (!g_recording.load(std::memory_order_relaxed) || !jin) {
        return;
    }
    static uint64_t last = 0;
    const uint64_t tick = GetTickCount64();
    if (tick - last < 50) {
        return;
    }
    last = tick;
    std::lock_guard guard(g_lock);
    if (!g_states || g_stateCount >= kMostStates) {
        return;
    }
    WriteState("JIN1", jin, tick, kSnapBytes);
    const uintptr_t foe = g_foe.load(std::memory_order_relaxed);
    if (foe) {
        WriteState("FOE1", foe, tick, kFoeBytes);
        static uintptr_t attackFoe = 0;
        static int lastAttack = -2;
        const int attack = Attacking(foe);
        // His holder's active weapon and its move, and the pair move he is in (the game's
        // melee hit +0x871150 reads these; a block may be one of them), as they change.
        static uintptr_t moveFoe = 0;
        static uint64_t lastMove = ~0ULL;
        uintptr_t holder = 0, active = 0, move = 0, with = 0;
        int32_t slot = -1, type = -1, pair = -1;
        if (Read(foe + 0x9C8, &holder, sizeof(holder)) && holder) {
            Read(holder + 0x500, &slot, sizeof(slot));
            Read(holder + 0x10B0, &pair, sizeof(pair));
            Read(holder + 0x10B8, &with, sizeof(with));
            if (Read(holder + 0x570, &active, sizeof(active)) && active &&
                Read(active + 0x678, &move, sizeof(move)) && move) {
                Read(move + 0x28, &type, sizeof(type));
            }
        }
        const uint64_t now = (static_cast<uint64_t>(static_cast<uint32_t>(type)) << 32) ^
                             (static_cast<uint64_t>(static_cast<uint32_t>(pair)) << 16) ^ move;
        if (foe != moveFoe || now != lastMove) {
            if (foe == moveFoe) {
                Log("hitlog: enemy %llX move: slot %d, weapon %llX, move %llX of type %d; pair "
                    "%d with %llX",
                    static_cast<unsigned long long>(foe), slot,
                    static_cast<unsigned long long>(active), static_cast<unsigned long long>(move),
                    type, pair, static_cast<unsigned long long>(with));
            }
            moveFoe = foe;
            lastMove = now;
        }
        if (foe != attackFoe || attack != lastAttack) {
            if (foe == attackFoe) {
                Log("hitlog: enemy %llX attacks: %s", static_cast<unsigned long long>(foe),
                    attack > 0 ? "yes" : (attack == 0 ? "no" : "unknown"));
            }
            attackFoe = foe;
            lastAttack = attack;
        }
        // His block points as they change, and when his guard is broken (Broken.h): how
        // long it stays broken, and what breaks it, were seen only once.
        static uintptr_t lastFoe = 0;
        static float lastLeft = 0.0f;
        static bool lastBroken = false;
        float fields[4] = {};
        if (Read(foe + broken::kHealth, fields, sizeof(fields)) && std::isfinite(fields[3])) {
            const broken::Guard guard = broken::FromBytes(fields);
            const bool isBroken = broken::IsBroken(guard);
            if (foe != lastFoe || guard.left != lastLeft || isBroken != lastBroken) {
                if (foe == lastFoe) {
                    Log("hitlog: enemy %llX block points %.2f -> %.2f of %.2f, %.2f health%s",
                        static_cast<unsigned long long>(foe), lastLeft, guard.left, guard.most,
                        guard.health,
                        isBroken              ? ": his guard is BROKEN"
                        : !lastBroken         ? ""
                        : guard.health > 0.0f ? ": his guard is no longer broken"
                                              : ": he is dead");
                }
                lastFoe = foe;
                lastLeft = guard.left;
                lastBroken = isBroken;
            }
        }
    }
    ++g_stateCount;
    if (g_stateCount % 20 == 0) {
        std::fflush(g_states);
    }
}

void SetStateLog(bool on) {
    if (g_stateOn.exchange(on) != on) {
        Log("meleetag: the tags of the game's melee hits are logged: %s", on ? "ON" : "off");
    }
}

void SetPairTrace(bool on) {
    if (g_traceOn.exchange(on) != on) {
        g_traceLines.store(0);
        g_traceMoves.store(0);
        g_tracePairs.store(0);
        Log("pairtrace: pair_trace.txt: trace pairs, plans and moves of other attackers: %s",
            on ? "ON" : "off");
    }
}

void WatchBlocks(bool on) { g_watch.store(on, std::memory_order_relaxed); }

void SetOn(bool on) {
    if (g_on.load() == on || !g_hook) {
        return;
    }
    std::lock_guard guard(g_lock);
    if (on && !g_file) {
        g_file = _wfopen((GameDir() + L"hit_snaps.bin").c_str(), L"ab");
    }
    g_on.store(on);
    Log("hitlog: hits are logged: %s", on ? "ON" : "off");
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "hitlog"; }
    bool Install(const feature::InstallCtx& c) override {
        hitlog::Install(c.base);
        return true;
    }
    void Remove() override {
        hitlog::Remove();
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // hit_log.txt: a diagnostic that logs every hit (HitLog.h).
        hitlog::SetOn(switches::SwitchOn(v.Dir(), L"hit_log.txt"));
        hitlog::SetPairTrace(switches::SwitchOn(v.Dir(), L"pair_trace.txt"));
        hitlog::SetStateLog(switches::SwitchOn(v.Dir(), L"melee_tags.txt"));
        // record_states.txt: Jin and the last enemy, 20 times a second (HitLog.h).
        hitlog::SetRecording(switches::SwitchOn(v.Dir(), L"record_states.txt"));
    }
};
TableRowFeature g_tableRow;

// The body row (P5): the hub's three calls, unchanged, before the arbiter and realhit.
class SampleRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "hitlogsample"; }
    void OnBody(const feature::BodyCtx& c) override {
        hitlog::Sample(c.jin);
        hitlog::WatchTags();
        hitlog::AimScan(c.jin);
    }
};
SampleRowFeature g_sampleRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }
feature::Feature& SampleRow() { return g_sampleRow; }

}  // namespace tsv::hitlog
