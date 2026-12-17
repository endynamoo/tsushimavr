#include "game/SufferingGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/DeathProbe.h"  // kHealth, kLifeState
#include "game/KanashibariGame.h"
#include "game/Suffering.h"

namespace tsv::suffering {
namespace {

constexpr uintptr_t kHitFlags = 0x90, kHitAmount = 0x94;  // below 0 is damage
// The damage function's test, once his health is 0: mov eax, [r14+0x90]; shr eax, 0x16; test al, 1;
// jne (dead).
constexpr uintptr_t kTest = 0x694B0D;
constexpr uint8_t kTestBytes[] = {0x41, 0x8B, 0x86, 0x90, 0x00, 0x00, 0x00, 0xC1,
                                  0xE8, 0x16, 0xA8, 0x01, 0x0F, 0x85};

std::atomic<bool> g_ready{false};
std::mutex g_lock;
Notes g_notes;  // g_lock

// No C++ objects here: they must not need unwinding.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool WriteFlags(uintptr_t hit, uint32_t flags) {
    __try {
        std::memcpy(reinterpret_cast<void*>(hit + kHitFlags), &flags, sizeof(flags));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

}  // namespace

void Install(uintptr_t base) {
    uint8_t there[sizeof(kTestBytes)] = {};
    const bool same = Read(base + kTest, there, sizeof(there)) &&
                      std::memcmp(there, kTestBytes, sizeof(there)) == 0;
    g_ready.store(same, std::memory_order_relaxed);
    Log("%s: the damage function's choice of downed or dead (+0x%llX) is %s", kName,
        static_cast<unsigned long long>(kTest),
        same ? "as expected: the mod's kills in Mushin, its dashes and its chains kill for real"
             : "NOT as expected: nothing is asked, such a kill may only down him");
}

void NoteBlow(uintptr_t target, const char* who) {
    std::lock_guard guard(g_lock);
    g_notes.Add(target, who ? who : "a blow of the mod's", GetTickCount64());
}

const char* Asked(uintptr_t target) {
    std::lock_guard guard(g_lock);
    return g_notes.Find(target, GetTickCount64());
}

void OnDamage(uintptr_t target, uintptr_t hit, bool byJin) {
    if (!byJin || !target || !g_ready.load(std::memory_order_relaxed)) return;
    const char* who = Asked(target);
    const bool bound = kanashibari::IsBound(target);
    if (!who && !bound) return;
    uint32_t flags = 0;
    if (!Read(hit + kHitFlags, &flags, sizeof(flags))) return;
    const uint32_t out = FlagsFor(flags, byJin, who != nullptr, bound);
    if (out == flags || !WriteFlags(hit, out)) return;
    float amount = 0.0f, health = 0.0f;
    int32_t life = -1;
    if (!Read(hit + kHitAmount, &amount, sizeof(amount)) ||
        !Read(target + deathprobe::kHealth, &health, sizeof(health)) ||
        !Read(target + deathprobe::kLifeState, &life, sizeof(life)) || life == gamemove::kDead ||
        health + amount > 0.0f) {
        return;  // it does not kill: nothing to say
    }
    Log("%s: %llX: a TRUE death asked for %s (%.1f into %.1f health, life state %d): the game would "
        "have been free to leave him downed",
        kName, static_cast<unsigned long long>(target), who ? who : "a strike on a bound enemy", -amount,
        health, life);
}

}  // namespace tsv::suffering
