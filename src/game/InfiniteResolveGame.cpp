#include "game/InfiniteResolveGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/InfiniteResolve.h"
#include "game/IntroHorde.h"

namespace tsv::infiniteresolve {
namespace {

// Jin's vtable (RE-NOTES.md "Jin's skeleton"): the top-up writes only to this object.
constexpr uintptr_t kHeroVtable = 0x1214EF0;
constexpr int kMostChangeLines = 200;

uintptr_t g_base = 0;
SafetyHookMid g_hook;
std::atomic<bool> g_known{false};
std::atomic<bool> g_file{false};
std::atomic<int> g_changeLines{0};
std::atomic<uint32_t> g_keptSince{0};
std::atomic<uint64_t> g_keptLogged{0};

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    if (address < 0x10000) {
        return false;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Matches(uintptr_t offset, const uint8_t* bytes, size_t size) {
    return std::memcmp(reinterpret_cast<const void*>(g_base + offset), bytes, size) == 0;
}

uintptr_t Jin(uintptr_t base) {
    uintptr_t jin = 0;
    return ReadValue(base + horde::kLocalHero, &jin) && jin >= 0x10000 ? jin : 0;
}

float MaxOf(uintptr_t hero) {
    float more = 0.0f;
    return ReadValue(hero + kMoreAt, &more) ? Max(more) : -1.0f;
}

// The game's thread, inside the setter: rcx is the hero, xmm1 the new Resolve, xmm6 the old.
void OnResolveSet(SafetyHookContext& ctx) {
    const uintptr_t jin =
        *reinterpret_cast<const volatile uintptr_t*>(g_base + horde::kLocalHero);
    if (jin == 0 || ctx.rcx != jin) {
        return;  // not Jin (another hero, Legends)
    }
    const float was = ctx.xmm6.f32[0];
    const float wanted = ctx.xmm1.f32[0];
    const uint64_t reason = ctx.r8;
    const bool on = g_file.load(std::memory_order_relaxed);
    const float max = MaxOf(jin);
    const float keep = Keep(on, true, was, wanted, max);
    if (on && std::memcmp(&keep, &wanted, sizeof(keep)) != 0) {
        ctx.xmm1.f32[0] = keep;
        const uint32_t since = g_keptSince.fetch_add(1, std::memory_order_relaxed) + 1;
        const uint64_t now = GetTickCount64();
        uint64_t last = g_keptLogged.load(std::memory_order_relaxed);
        if (now - last >= 1000 && g_keptLogged.compare_exchange_strong(last, now)) {
            g_keptSince.store(0, std::memory_order_relaxed);
            Log("resolve: infinite Resolve: kept at %.2f (the game set %.2f from %.2f, reason "
                "%016llX); %u kept since the last line",
                keep, wanted, was, static_cast<unsigned long long>(reason), since);
        }
        return;
    }
    if (wanted != was && g_changeLines.fetch_add(1, std::memory_order_relaxed) < kMostChangeLines) {
        Log("resolve: Jin's Resolve %.2f -> %.2f of %.2f (reason %016llX, Jin +0x%X)", was, wanted,
            max, static_cast<unsigned long long>(reason), kResolveAt);
    }
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    float three = 0.0f;
    const bool same = Matches(kSetCheck, kSetBytes, sizeof(kSetBytes)) &&
                      Matches(kMaxGetter, kMaxBytes, sizeof(kMaxBytes)) &&
                      ReadValue(base + kBaseConst, &three) && three == kBase;
    if (same) {
        g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + kSetHook), &OnResolveSet);
    }
    g_known.store(same, std::memory_order_relaxed);
    if (g_hook) {
        Log("resolve: Jin's Resolve is +0x%X (most: %.0f + his +0x%X), its setter hooked "
            "(+0x%X); infinite_resolve.txt keeps it full",
            kResolveAt, kBase, kMoreAt, kSetHook);
    } else {
        Log("resolve: the game's Resolve setter NOT hooked (%s at +0x%X / +0x%X): "
            "infinite_resolve.txt does nothing, and Mushin is free",
            same ? "the hook failed" : "other bytes", kSetCheck, kMaxGetter);
    }
}

void Remove() { g_hook = {}; }

void SetFile(bool exists, const std::string& text) {
    const bool on = Parse(exists, text);
    if (g_file.exchange(on, std::memory_order_relaxed) != on) {
        if (on) {
            Log("resolve: infinite Resolve ON (Jin's Resolve stays at its maximum: the heal, the "
                "revive and the Ghost weapons spend none; the setter hook is %s)",
                g_hook ? "in" : "NOT INSTALLED");
        } else {
            Log("resolve: infinite Resolve off (Resolve is spent again)");
        }
    }
}

void TopUp(uintptr_t base) {
    static uint64_t loggedAt = 0;
    static bool saidOdd = false;
    if (!base || !g_hook || !g_file.load(std::memory_order_relaxed)) {
        return;
    }
    const uintptr_t jin = Jin(base);
    uintptr_t vtable = 0;
    if (!jin || !ReadValue(jin, &vtable) || vtable != base + kHeroVtable) {
        return;
    }
    float now = 0.0f;
    if (!ReadValue(jin + kResolveAt, &now)) {
        return;
    }
    const float max = MaxOf(jin);
    if (!TopUp(true, now, max)) {
        if (!Sane(now) && !saidOdd) {
            saidOdd = true;
            Log("resolve: Jin +0x%X reads %g, not a Resolve: not topped up", kResolveAt, now);
        }
        return;
    }
    __try {
        *reinterpret_cast<volatile float*>(jin + kResolveAt) = max;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    const uint64_t tick = GetTickCount64();
    if (tick - loggedAt >= 5000) {
        loggedAt = tick;
        Log("resolve: infinite Resolve: topped up %.2f -> %.2f (a load, or the switch just on; "
            "the HUD may show the old count until the next change)",
            now, max);
    }
}

bool On() { return g_file.load(std::memory_order_relaxed) && static_cast<bool>(g_hook); }

bool PlaceKnown() { return g_known.load(std::memory_order_relaxed); }

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "infiniteresolve"; }
    // Optional (infinite_resolve.txt): the game's Resolve setter.
    bool Install(const feature::InstallCtx& c) override {
        infiniteresolve::Install(c.base);
        base_ = c.base;
        return true;
    }
    void Remove() override {
        infiniteresolve::Remove();
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // infinite_resolve.txt: Jin's Resolve stays at its maximum (InfiniteResolve.h): the
        // setter's hook refuses every spend, and the top-up fills it after a load. Removed, it
        // is spent again.
        {
            switches::Stream file(v.Dir(), L"infinite_resolve.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                std::getline(file, text, '\0');
            }
            infiniteresolve::SetFile(exists, text);
            infiniteresolve::TopUp(base_);
        }
    }

private:
    uintptr_t base_ = 0;  // the game's base, for TopUp (the hub's g_mainImageBase)
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::infiniteresolve
