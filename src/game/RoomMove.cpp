#include "game/RoomMove.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/CombatPace.h"
#include "game/RoomFollow.h"

namespace tsv::roommove {
namespace {

// In +0x93FA80, after it has checked the next position and before it copies it. rbx is
// the object.
constexpr uintptr_t kOffset = 0x93FBE5;
constexpr uint8_t kBytes[7] = {0x0F, 0x10, 0x83, 0x20, 0x02, 0x00, 0x00};  // movups xmm0, [rbx+220h]
constexpr uintptr_t kCurrent = 0x120;
constexpr uintptr_t kNext = 0x220;
constexpr ULONGLONG kFreshMs = 100;

SafetyHookMid g_hook;
std::atomic<bool> g_ready{false};
std::atomic<uintptr_t> g_jin{0};

// Combat pace and the finisher pull (CombatPace.h).
constexpr uintptr_t kCombatFlags = 0x5AC;  // in Jin: 0x20 while the game is in a fight [live]
constexpr uint8_t kInCombat = 0x20;
std::atomic<bool> g_paceOn{false};
std::atomic<float> g_stick{0.0f};
std::atomic<ULONGLONG> g_stickTick{0};
std::atomic<bool> g_free{false};
std::atomic<uintptr_t> g_foe{0};          // in a finisher, the enemy
std::atomic<ULONGLONG> g_foeSeenTick{0};  // the enemy goes through this hook too
std::atomic<float> g_foeAdd[2] = {};      // his share of the pull, for his next turn
std::atomic<uintptr_t> g_fighter{0};      // the last enemy who attacked or was hit
std::atomic<ULONGLONG> g_fighterTick{0};

std::mutex g_lock;  // everything below
roomfollow::Mover g_mover;
float g_left[2] = {};
ULONGLONG g_askTick = 0;
uintptr_t g_object = 0;
DWORD g_thread = 0;
LARGE_INTEGER g_last{};

bool ReadPlace(uintptr_t object, float out[2]) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(object + kCurrent), 2 * sizeof(float));
        return std::isfinite(out[0]) && std::isfinite(out[1]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uint8_t ReadByte(uintptr_t address) {
    __try {
        return *reinterpret_cast<const uint8_t*>(address);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

combatpace::Pace g_pace;  // under g_lock

// What the pace saw in the last second, for its log line (under g_lock).
struct PaceSeen {
    int updates = 0;
    int twice = 0;     // a second update within kShortest
    int flag = 0;      // the game's fight flag set
    int foe = 0;       // an enemy near who attacked or was hit
    int free = 0;
    int pushed = 0;    // the stick at least kLeastStick
    int stretched = 0;
    int fast = 0;      // the game's own speed at kFastest or more
    int still = 0;     // under kSlowest
    float stick = 0.0f;
    float game = 0.0f;  // cm, the game's own moves
    float moved = 0.0f; // cm, after the stretch
    float time = 0.0f;  // s
    float most = 1.0f;  // the largest scale
    uint8_t flags = 0;  // the flag's byte, last
};
PaceSeen g_seen;
ULONGLONG g_seenTick = 0;

void LogPace(ULONGLONG tick) {
    if (g_seenTick == 0) {
        g_seenTick = tick;
    }
    if (tick - g_seenTick < 1000) {
        return;
    }
    g_seenTick = tick;
    const PaceSeen s = g_seen;
    g_seen = {};
    if (s.pushed == 0 || s.free == 0 || s.updates == 0 || !(s.time > 0.0f)) {
        return;  // only while the player walks him on foot
    }
    Log("pace: %d updates (%d twice in a frame); fight flag in %d (byte %02X), enemy near "
        "in %d, on foot in %d, stick in %d (%.2f on average); the game %.0f cm/s (%d "
        "standing, %d fast), stretched in %d, up to %.1f times; so %.0f cm/s",
        s.updates, s.twice, s.flag, s.flags, s.foe, s.free, s.pushed,
        s.stick / static_cast<float>(s.updates), s.game / s.time, s.still, s.fast,
        s.stretched, s.most, s.moved / s.time);
}

void OnFoe(SafetyHookContext& ctx) {
    g_foeSeenTick.store(GetTickCount64(), std::memory_order_relaxed);
    const float add[2] = {g_foeAdd[0].exchange(0.0f), g_foeAdd[1].exchange(0.0f)};
    if (add[0] == 0.0f && add[1] == 0.0f) {
        return;
    }
    float next[2];
    std::memcpy(next, reinterpret_cast<const void*>(ctx.rbx + kNext), sizeof(next));
    next[0] += add[0];
    next[1] += add[1];
    std::memcpy(reinterpret_cast<void*>(ctx.rbx + kNext), next, sizeof(next));
}

void OnCopy(SafetyHookContext& ctx) {
    const uintptr_t foe = g_foe.load(std::memory_order_relaxed);
    if (ctx.rbx && foe && ctx.rbx == foe) {
        OnFoe(ctx);
        return;
    }
    if (!ctx.rbx || ctx.rbx != g_jin.load(std::memory_order_relaxed)) {
        return;
    }
    // The game has just read the next position, and is about to write the current one.
    float now[2], next[2], add[2];
    std::memcpy(now, reinterpret_cast<const void*>(ctx.rbx + kCurrent), sizeof(now));
    std::memcpy(next, reinterpret_cast<const void*>(ctx.rbx + kNext), sizeof(next));
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);

    std::lock_guard guard(g_lock);
    float dt = static_cast<float>(static_cast<double>(time.QuadPart - g_last.QuadPart) /
                                  static_cast<double>(frequency.QuadPart));
    g_last = time;
    if (ctx.rbx != g_object) {  // a new Jin, such as after a load
        g_object = ctx.rbx;
        dt = 0.0f;
    }
    g_thread = GetCurrentThreadId();
    const ULONGLONG tick = GetTickCount64();
    const bool fresh = g_askTick != 0 && tick - g_askTick <= kFreshMs;
    const float none[2] = {0.0f, 0.0f};
    // The game's own step this frame, before the room's: in a fight, at the player's pace.
    float step[2] = {next[0] - now[0], next[1] - now[1]};
    const float game[2] = {step[0], step[1]};
    if (g_paceOn.load(std::memory_order_relaxed)) {
        const bool stickFresh = tick - g_stickTick.load(std::memory_order_relaxed) <= kFreshMs;
        const float stick = stickFresh ? g_stick.load(std::memory_order_relaxed) : 0.0f;
        const uint8_t flags = ReadByte(ctx.rbx + kCombatFlags);
        const bool flag = (flags & kInCombat) != 0;
        bool foeNear = false;
        const uintptr_t fighter = g_fighter.load(std::memory_order_relaxed);
        float fighterPlace[2];
        if (!flag && fighter && ReadPlace(fighter, fighterPlace)) {
            const ULONGLONG at = g_fighterTick.load(std::memory_order_relaxed);
            foeNear = combatpace::FoeNear(static_cast<float>(tick - at) / 1000.0f, now,
                                          fighterPlace);
        }
        const bool free = g_free.load(std::memory_order_relaxed);
        const float scale = g_pace.Update(step, dt, stick, flag || foeNear, free);
        const float gameLength = std::sqrt(game[0] * game[0] + game[1] * game[1]);
        PaceSeen& s = g_seen;
        ++s.updates;
        s.twice += dt > 0.0f && dt < combatpace::kShortest ? 1 : 0;
        s.flag += flag ? 1 : 0;
        s.foe += foeNear ? 1 : 0;
        s.free += free ? 1 : 0;
        s.pushed += stick >= combatpace::kLeastStick ? 1 : 0;
        s.stretched += scale > 1.05f ? 1 : 0;
        s.fast += g_pace.speed() >= combatpace::kFastest ? 1 : 0;
        s.still += g_pace.speed() < combatpace::kSlowest ? 1 : 0;
        s.stick += std::isfinite(stick) ? stick : 0.0f;
        if (dt > 0.0f && dt <= 0.25f && std::isfinite(gameLength)) {
            s.game += gameLength;
            s.moved += gameLength * scale;
            s.time += dt;
        }
        s.most = std::fmax(s.most, scale);
        s.flags = flags;
        LogPace(tick);
    }
    g_mover.Update(now, next, fresh ? g_left : none, dt, add);
    add[0] += step[0] - game[0];
    add[1] += step[1] - game[1];
    // In a finisher: toward the enemy, and he toward Jin (CombatPace.h).
    float foePlace[2];
    if (foe && ReadPlace(foe, foePlace)) {
        const bool both = tick - g_foeSeenTick.load(std::memory_order_relaxed) <= kFreshMs;
        float jinMove[2], foeMove[2];
        combatpace::Pull(now, foePlace, dt, both, jinMove, foeMove);
        add[0] += jinMove[0];
        add[1] += jinMove[1];
        g_foeAdd[0].store(foeMove[0], std::memory_order_relaxed);
        g_foeAdd[1].store(foeMove[1], std::memory_order_relaxed);
    }
    if (add[0] != 0.0f || add[1] != 0.0f) {
        next[0] += add[0];
        next[1] += add[1];
        std::memcpy(reinterpret_cast<void*>(ctx.rbx + kNext), next, sizeof(next));
    }
}

}  // namespace

void Install(uintptr_t base) {
    if (std::memcmp(reinterpret_cast<const void*>(base + kOffset), kBytes, sizeof(kBytes)) ==
        0) {
        g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + kOffset), &OnCopy);
    }
    g_ready.store(static_cast<bool>(g_hook));
    Log("room: %s", g_hook ? "ready (room_scale.txt turns it on)" : "NOT ready");
}

void Remove() {
    g_ready.store(false);
    g_hook = {};
}

bool Ready() { return g_ready.load(std::memory_order_relaxed); }

void SetJin(uintptr_t pawn) { g_jin.store(pawn, std::memory_order_relaxed); }

void SetPace(bool on) {
    if (g_paceOn.exchange(on) != on) {
        Log("pace: Jin keeps his pace in a fight: %s", on ? "ON" : "off");
    }
}

void SetStick(float amount) {
    g_stick.store(amount, std::memory_order_relaxed);
    g_stickTick.store(GetTickCount64(), std::memory_order_relaxed);
}

void NoteFoe(uintptr_t person) {
    if (person && person != g_jin.load(std::memory_order_relaxed)) {
        g_fighter.store(person, std::memory_order_relaxed);
        g_fighterTick.store(GetTickCount64(), std::memory_order_relaxed);
    }
}

void SetScene(bool free, uintptr_t finishing) {
    g_free.store(free, std::memory_order_relaxed);
    if (g_foe.exchange(finishing, std::memory_order_relaxed) != finishing) {
        g_foeAdd[0].store(0.0f);
        g_foeAdd[1].store(0.0f);
        if (finishing) {
            Log("pull: Jin and %llX float together for the finisher",
                static_cast<unsigned long long>(finishing));
        }
    }
}

void Ask(const float left[2]) {
    std::lock_guard guard(g_lock);
    g_left[0] = left[0];
    g_left[1] = left[1];
    g_askTick = GetTickCount64();
}

State Read() {
    std::lock_guard guard(g_lock);
    return {{g_mover.total()[0], g_mover.total()[1]},
            g_mover.added(),
            g_mover.pushed(),
            g_mover.blocked(),
            g_thread};
}

}  // namespace tsv::roommove
