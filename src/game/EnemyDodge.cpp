#include "game/EnemyDodge.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

#include "common/Log.h"

namespace tsv::enemydodge {
namespace {

struct Code {
    uintptr_t offset;
    uint8_t bytes[12];
};
// TestDodge(holder, attacker, kind): the game's question, as RealHit asks it.
constexpr Code kTestDodge{0xB211A0, {0x40, 0x53, 0x56, 0x57, 0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00, 0x48}};
// React(holder, reaction): plays a stored reaction.
constexpr Code kReact{0xB0C3E0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x81, 0xEC, 0xD0, 0x09, 0x00}};
// Position(entity, out): the entity's place (16 bytes), as +0xB14F11 stores it.
constexpr Code kPosition{0x93C070, {}};
constexpr uintptr_t kGameClock = 0x149EDF4;  // ms, int
constexpr int kNoTime = -14400;              // 0xFFFFC7C0, the game's "none"
constexpr uintptr_t kWhen = 0x564, kWhich = 0x56C, kPlace = 0x550, kHeading = 0x568;
constexpr uintptr_t kState = 0x500;
constexpr int kMostFoes = 64;

using TestDodgeFn = int (*)(uintptr_t holder, uintptr_t attacker, int kind);
using ReactFn = void (*)(uintptr_t holder, int reaction);
using PositionFn = const float* (*)(uintptr_t entity, float* out);
// Opponent(exchange): the person at the other end of his exchange (+0x510), as +0xB20F86 asks.
using OpponentFn = uintptr_t (*)(uintptr_t exchange);
constexpr uintptr_t kOpponent = 0x884B20;
constexpr uintptr_t kExchange = 0x510;

uintptr_t g_base = 0;
bool g_ready = false;
std::atomic<bool> g_on{false};
std::atomic<float> g_chance{0.6f};
std::atomic<int> g_cooldown{1500};
std::atomic<int> g_reaction{4};

std::mutex g_lock;
struct Foe {
    uintptr_t holder = 0;
    uint64_t last = 0;   // GetTickCount64 of his last evade (ours or the game's)
    uint64_t forced = 0; // of a reaction we stored, to clear it if he never plays it
};
Foe g_foes[kMostFoes];
uint32_t g_seed = 0x9E3779B9u;

float Roll() {
    g_seed ^= g_seed << 13;
    g_seed ^= g_seed >> 17;
    g_seed ^= g_seed << 5;
    return static_cast<float>(g_seed & 0x1012E9F) / static_cast<float>(0x1012EA0);
}

bool Read(uintptr_t address, void* out, size_t size) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}
bool WriteInt(uintptr_t address, int value) {
    __try {
        *reinterpret_cast<volatile int*>(address) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int TestDodge(uintptr_t holder, uintptr_t jin, int kind) {
    __try {
        return reinterpret_cast<TestDodgeFn>(g_base + kTestDodge.offset)(holder, jin, kind);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -2;
    }
}
// Whether he is in an exchange with Jin, as the game requires before any reaction (+0xB20F73:
// +0x510 set, its +0x30 0, its opponent the attacker). Bout 80 crashed in his update
// (+0xB1E1A0 from +0xB24841, an exchange whose person was gone) after forced reactions that
// skipped this.
bool InExchangeWith(uintptr_t holder, uintptr_t jin) {
    __try {
        const uintptr_t exchange = *reinterpret_cast<const uintptr_t*>(holder + kExchange);
        if (exchange < 0x10000 || *reinterpret_cast<const int*>(exchange + 0x30) != 0) {
            return false;
        }
        return reinterpret_cast<OpponentFn>(g_base + kOpponent)(exchange) == jin;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool React(uintptr_t holder, int reaction) {
    __try {
        reinterpret_cast<ReactFn>(g_base + kReact.offset)(holder, reaction);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// Stores the reaction as +0xB14EF3..+0xB14F3A does: the time, which, Jin's place and heading.
bool Store(uintptr_t holder, uintptr_t jin, int reaction, int now) {
    __try {
        alignas(16) float place[4] = {};
        const float* at = reinterpret_cast<PositionFn>(g_base + kPosition.offset)(jin, place);
        float forward[4] = {};
        std::memcpy(forward, reinterpret_cast<const void*>(jin + 0x150), sizeof(forward));
        *reinterpret_cast<volatile int*>(holder + kWhen) = now;
        std::memcpy(reinterpret_cast<void*>(holder + kPlace), at ? at : place, 16);
        *reinterpret_cast<volatile float*>(holder + kHeading) = std::atan2(forward[1], forward[0]);
        *reinterpret_cast<volatile int*>(holder + kWhich) = reaction;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

Foe* Slot(uintptr_t holder) {
    Foe* empty = nullptr;
    Foe* oldest = &g_foes[0];
    for (auto& f : g_foes) {
        if (f.holder == holder) {
            return &f;
        }
        if (!f.holder && !empty) {
            empty = &f;
        }
        if (f.last < oldest->last) {
            oldest = &f;
        }
    }
    Foe* slot = empty ? empty : oldest;
    *slot = Foe{};
    slot->holder = holder;
    return slot;
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    g_ready = std::memcmp(reinterpret_cast<const void*>(base + kTestDodge.offset), kTestDodge.bytes,
                          sizeof(kTestDodge.bytes)) == 0 &&
              std::memcmp(reinterpret_cast<const void*>(base + kReact.offset), kReact.bytes,
                          sizeof(kReact.bytes)) == 0;
    Log("dodge: the game's evade code %s", g_ready ? "found" : "NOT as expected: enemy_dodge.txt does nothing");
}

void Set(bool on, float chance, int cooldownMs, int reaction) {
    chance = chance < 0.0f ? 0.0f : (chance > 1.0f ? 1.0f : chance);
    cooldownMs = cooldownMs < 0 ? 0 : cooldownMs;
    reaction = reaction == 5 ? 5 : 4;
    const bool was = g_on.exchange(on);
    const bool changed = g_chance.exchange(chance) != chance ||
                         g_cooldown.exchange(cooldownMs) != cooldownMs ||
                         g_reaction.exchange(reaction) != reaction;
    if (was != on || (on && changed)) {
        Log("dodge: enemy_dodge.txt: %s (chance %.2f a swing when the game says no, cooldown %d ms "
            "an enemy, reaction %d)",
            on ? "ON" : "off", chance, cooldownMs, reaction);
    }
}

bool On() { return g_on.load(std::memory_order_relaxed) && g_ready; }

bool OnSwing(uintptr_t foe, uintptr_t holder, uintptr_t jin, int kind) {
    if (!On() || !holder || !jin) {
        return false;
    }
    std::lock_guard lock(g_lock);
    const uint64_t tick = GetTickCount64();
    Foe* f = Slot(holder);
    int which = -1, when = kNoTime, state = -1, now = 0;
    ReadValue(holder + kWhich, &which);
    ReadValue(holder + kWhen, &when);
    ReadValue(holder + kState, &state);
    ReadValue(g_base + kGameClock, &now);
    // A reaction we stored that his update never played: clear it, or he never reacts again.
    // Not while he is in his reaction (states 3 to 5): it is playing (bout 81 "cleared" one
    // that was in state 5).
    if (f->forced && tick - f->forced > 1500 && which == g_reaction.load() &&
        !(state >= 3 && state <= 5)) {
        WriteInt(holder + kWhich, -1);
        WriteInt(holder + kWhen, kNoTime);
        static int cleared = 0;
        if (cleared++ < 20) {
            Log("dodge: %llX never played the stored evade (state %d): cleared",
                static_cast<unsigned long long>(foe), state);
        }
        which = -1;
        f->forced = 0;
    }
    if (which != -1 || (state >= 3 && state <= 5)) {
        return false;  // already reacting
    }
    if (tick - f->last < static_cast<uint64_t>(g_cooldown.load())) {
        return false;
    }
    int reaction = TestDodge(holder, jin, kind);
    const bool game = reaction >= 0;
    // Forced only as the game would allow one: his state 0, 1 or 2 and an exchange with Jin
    // (bout 77: the reaction player failed for idle enemies; bout 80: a crash after forcing
    // from state 5 and outside an exchange).
    if (!game && (state < 0 || state > 2 || !InExchangeWith(holder, jin))) {
        return false;
    }
    if (!game) {
        if (Roll() >= g_chance.load()) {
            return false;
        }
        reaction = g_reaction.load();
    }
    if (!Store(holder, jin, reaction, now)) {
        return false;
    }
    // As +0xB14F42: played at once only in state 2; otherwise his own update plays the stored
    // reaction (+0xB26A8F).
    const bool played = state == 2 ? React(holder, reaction) : true;
    int after = -1, afterState = -1;
    ReadValue(holder + kWhich, &after);
    ReadValue(holder + kState, &afterState);
    f->last = tick;
    f->forced = game ? 0 : tick;
    static int logged = 0;
    if (logged++ < 80) {
        Log("dodge: %llX evades (reaction %d, %s; his state %d -> %d, stored %d after, %s)",
            static_cast<unsigned long long>(foe), reaction, game ? "the game's own" : "FORCED",
            state, afterState, after,
            !played ? "React FAILED" : state == 2 ? "played" : "stored for his update");
    }
    return true;
}

}  // namespace tsv::enemydodge
