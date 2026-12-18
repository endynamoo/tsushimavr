#include "game/NoGlintsGame.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/GameSound.h"
#include "game/IntroHorde.h"
#include "game/NoGlints.h"
#include "xr/HeadTracking.h"

namespace tsv::noglints {
namespace {

constexpr int kMostGlintLines = 200;

uintptr_t g_base = 0;
SafetyHookMid g_hook;
bool g_canBlockKnown = false;
std::atomic<bool> g_noGlints{true};
std::atomic<bool> g_tellOn{true};
std::mutex g_tellLock;
TellSettings g_tell;  // under g_tellLock
std::atomic<int> g_glintLines{0};
std::atomic<uint32_t> g_refused{0};
std::atomic<uint64_t> g_refusedLogged{0};
std::atomic<uintptr_t> g_lastWindup{0};
std::atomic<uint64_t> g_lastWindupMs{0};

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Matches(uintptr_t offset, const uint8_t* bytes, size_t size) {
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + offset), bytes, size) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t Jin() {
    uintptr_t jin = 0;
    return ReadValue(g_base + horde::kLocalHero, &jin) && jin >= 0x10000 ? jin : 0;
}

uintptr_t OwnerOf(uintptr_t gadget) {
    uintptr_t holder = 0, owner = 0;
    if (!ReadValue(gadget + kGadgetHolder, &holder) || !ReadValue(holder + kHolderOwner, &owner)) {
        return 0;
    }
    return owner;
}

uintptr_t TargetOf(uintptr_t person) {
    uintptr_t comp = 0, spec = 0, target = 0;
    int kind = -1;
    if (!ReadValue(person + kPersonComp, &comp) || !ReadValue(comp + kCompTarget, &spec) ||
        !ReadValue(spec + kSpecKind, &kind) || (kind != 0 && kind != 1 && kind != 7) ||
        !ReadValue(spec + kSpecPerson, &target)) {
        return 0;
    }
    return target;
}

using CanBlockFn = int (*)(uintptr_t gadget, uint64_t key, uintptr_t defender);

// The game's "can he block it": -1, 0, 1; 99 when it could not be asked.
int CanBlockNow(uintptr_t gadget, uintptr_t defender) {
    if (!g_canBlockKnown) return 99;
    uintptr_t row = 0;
    uint64_t key = 0;
    if (!ReadValue(gadget + kGadgetAbility, &row) || !ReadValue(row, &key)) return 99;
    const auto fn = reinterpret_cast<CanBlockFn>(g_base + kCanBlock);
    __try {
        return fn(gadget, key, defender);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 99;
    }
}

void Buzz(Pattern p) {
    xr::CuePulse(p.strength, p.ms);
    if (p.count < 2) return;
    std::thread([p] {
        for (int i = 1; i < p.count; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(p.gapMs));
            xr::CuePulse(p.strength, p.ms);
        }
    }).detach();
}

// The game's thread, at SetState's entry: rcx the windup, edx the state, r8 the lead (float*).
void OnSetState(SafetyHookContext& ctx) {
    const int asked = static_cast<int>(static_cast<uint32_t>(ctx.rdx));
    if (asked != kFire) return;
    const uintptr_t windup = ctx.rcx;
    const bool refuse = g_noGlints.load(std::memory_order_relaxed);
    const int run = StateToRun(refuse, asked);

    uintptr_t gadget = 0;
    uint64_t effect = 0;
    int32_t thing = -1;
    float lead = -1.0f;
    ReadValue(windup + kWindupGadget, &gadget);
    ReadValue(windup + kWindupEffect, &effect);
    ReadValue(windup + kWindupThing, &thing);
    if (ctx.r8) ReadValue(ctx.r8, &lead);
    const uintptr_t jin = Jin();
    const uintptr_t attacker = gadget ? OwnerOf(gadget) : 0;
    const uintptr_t target = attacker ? TargetOf(attacker) : 0;

    if (run != asked) {
        ctx.rdx = static_cast<uint32_t>(run);  // the windup stops instead of firing
        const uint32_t since = g_refused.fetch_add(1, std::memory_order_relaxed) + 1;
        const uint64_t now = GetTickCount64();
        uint64_t last = g_refusedLogged.load(std::memory_order_relaxed);
        if (now - last >= 10000 && g_refusedLogged.compare_exchange_strong(last, now)) {
            g_refused.store(0, std::memory_order_relaxed);
            Log("glint: %u glint(s) refused since the last line (no_glints.txt)", since);
        }
    }

    // The tell and the line: once per attack (the same windup within kSameAttackMs is one).
    const uint64_t now = GetTickCount64();
    const uintptr_t lastWindup = g_lastWindup.exchange(windup, std::memory_order_relaxed);
    const uint64_t lastMs = g_lastWindupMs.exchange(now, std::memory_order_relaxed);
    if (lastWindup == windup && now - lastMs < kSameAttackMs) return;

    const bool atJin = ShouldTell(true, attacker, target, jin);
    const int canBlock = atJin ? CanBlockNow(gadget, jin) : 99;
    Kind kind = Kind::Blue;
    bool tell = false;
    {
        std::lock_guard lock(g_tellLock);
        kind = Classify(g_tell, effect, static_cast<uint32_t>(thing), canBlock);
        tell = ShouldTell(g_tell.on, attacker, target, jin);
    }
    if (tell) Buzz(PatternOf(kind));
    if (atJin) gamesound::MarkGlint();
    if (g_glintLines.fetch_add(1, std::memory_order_relaxed) < kMostGlintLines) {
        Log("glint: %s %llX winds up at %s: effect %016llX, thing %08X, lead %.2f s; can Jin "
            "block it: %d -> %s; %s%s",
            attacker == jin ? "JIN" : "someone", static_cast<unsigned long long>(attacker),
            target == jin ? "JIN" : (target ? "another" : "no one"),
            static_cast<unsigned long long>(effect), static_cast<uint32_t>(thing), lead,
            canBlock, atJin ? Name(kind) : "-", run != asked ? "REFUSED" : "shown",
            tell ? (kind == Kind::Red ? "; tell: two pulses" : "; tell: one pulse") : "");
    }
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    const bool same = Matches(kSetState, kSetStateBytes, sizeof(kSetStateBytes));
    g_canBlockKnown = Matches(kCanBlock, kCanBlockBytes, sizeof(kCanBlockBytes));
    if (same) {
        g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + kSetState), TSV_PERF_MID(OnSetState, "NoGlintsGame: OnSetState"));
    }
    if (g_hook) {
        Log("glint: the weapons' windup effects (the red and blue glints) watched at +0x%llX; "
            "no_glints.txt (on without it) refuses them, attack_tell.txt (on without it) buzzes "
            "for one aimed at Jin; the block check +0x%llX %s",
            static_cast<unsigned long long>(kSetState), static_cast<unsigned long long>(kCanBlock),
            g_canBlockKnown ? "found" : "NOT as expected (every tell is one pulse)");
    } else {
        Log("glint: the windup SetState NOT hooked (%s at +0x%llX): the glints stay, no tell",
            same ? "the hook failed" : "other bytes", static_cast<unsigned long long>(kSetState));
    }
}

void Remove() { g_hook = {}; }

int CanBlock(uintptr_t gadget, uintptr_t defender) {
    return gadget >= 0x10000 && defender >= 0x10000 ? CanBlockNow(gadget, defender) : 99;
}

void SetFiles(bool glintsExists, const std::string& glintsText, bool tellExists,
              const std::string& tellText) {
    const bool noGlints = ParseNoGlints(glintsExists, glintsText);
    if (g_noGlints.exchange(noGlints, std::memory_order_relaxed) != noGlints) {
        Log("glint: %s", noGlints ? "the glints are refused again (no_glints.txt)"
                                  : "the glints are shown (no_glints.txt says off)");
    }
    TellSettings tell = ParseTell(tellExists, tellText);
    bool changed = false;
    {
        std::lock_guard lock(g_tellLock);
        changed = tell.on != g_tell.on || tell.red != g_tell.red || tell.blue != g_tell.blue ||
                  tell.errors != g_tell.errors;
        g_tell = tell;
    }
    g_tellOn.store(tell.on, std::memory_order_relaxed);
    if (changed) {
        Log("glint: attack tell %s (attack_tell.txt): %zu effect(s) named red, %zu blue%s",
            tell.on ? "ON: two pulses for a red attack at Jin, one for a blue" : "off",
            tell.red.size(), tell.blue.size(), tell.errors ? "; some words not understood" : "");
    }
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "noglints"; }
    // The glints (no_glints.txt) and their haptic tell (attack_tell.txt).
    bool Install(const feature::InstallCtx& c) override {
        noglints::Install(c.base);
        return true;
    }
    void Remove() override {
        noglints::Remove();
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // no_glints.txt and attack_tell.txt, both on without their files (`off` in one turns
        // it off): the weapons' windups (the red and blue glints) are refused, and an attack
        // aimed at Jin buzzes both hands instead (NoGlints.h).
        {
            std::string glints, tell;
            switches::Stream glintsFile(v.Dir(), L"no_glints.txt");
            const bool glintsExists = static_cast<bool>(glintsFile);
            if (glintsExists) std::getline(glintsFile, glints, '\0');
            switches::Stream tellFile(v.Dir(), L"attack_tell.txt");
            const bool tellExists = static_cast<bool>(tellFile);
            if (tellExists) std::getline(tellFile, tell, '\0');
            noglints::SetFiles(glintsExists, glints, tellExists, tell);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::noglints
