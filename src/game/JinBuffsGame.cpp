#include "game/JinBuffsGame.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/GamePiecesGame.h"
#include "game/IntroHorde.h"
#include "game/JinBuffs.h"

namespace tsv::jinbuffs {
namespace {

constexpr const char* kTag = "jin buffs";
constexpr int kMostFirstLines = 20;   // of each kind, without "log"
constexpr int kMostLogAllLines = 3000;
constexpr uint64_t kSummaryMs = 10000;

uintptr_t g_base = 0;
pieces::Found g_found[kPieceCount];
safetyhook::MidHook g_damageHook, g_statHook, g_resolveHook;
std::mutex g_installMutex;
bool g_installTried = false;  // g_installMutex
std::atomic<bool> g_safe{false};  // safe mode: never hooked

// The live settings: immutable copies, the old ones kept (a handful per launch).
const Settings kOff{};
std::atomic<const Settings*> g_live{&kOff};
std::vector<std::unique_ptr<Settings>> g_kept;  // control thread

// Another part's buffs on top of the file's (SetExtra: the war table's upgrades and loadout).
std::mutex g_extraMutex;
Settings g_extra;                 // g_extraMutex: every part's combined
std::string g_extraWho;           // g_extraMutex: their names
// equip-loot: each part's own (the war table's, your gear's), combined in the order first set.
constexpr int kMostExtras = 4;
struct Extra {
    std::string who;
    Settings s;
};
std::vector<Extra> g_extras;      // g_extraMutex
std::atomic<uint32_t> g_extraGen{0};

std::atomic<int> g_damageLines{0}, g_resolveLines{0}, g_statLines{0}, g_allLines{0};
std::atomic<uint32_t> g_damageHits{0}, g_resolveHits{0}, g_statHits{0};
std::atomic<uint64_t> g_statSaid[(kMostStatId + 64) / 64] = {};  // stats logged since the change
std::atomic<float> g_damageWas{0.0f}, g_damageNow{0.0f}, g_resolveWas{0.0f}, g_resolveNow{0.0f};

uintptr_t Jin() {
    const uintptr_t jin = *reinterpret_cast<const volatile uintptr_t*>(g_base + horde::kLocalHero);
    return jin >= 0x10000 ? jin : 0;
}

void Add(std::atomic<float>& sum, float v) {
    float was = sum.load(std::memory_order_relaxed);
    while (!sum.compare_exchange_weak(was, was + v, std::memory_order_relaxed)) {
    }
}

bool Say(std::atomic<int>& firstLines, const Settings& s) {
    if (s.logAll) return g_allLines.fetch_add(1, std::memory_order_relaxed) < kMostLogAllLines;
    return firstLines.fetch_add(1, std::memory_order_relaxed) < kMostFirstLines;
}

// The lethal guards, a chain (SetLethalGuard): Genjutsu's and the training yard's, in the order
// they were set; each gets the damage the one before it left. Empty slots are nullptr.
constexpr int kMostGuards = 6;  // ki_levels.txt (KiLevelGame.cpp) takes one more (2026-12-18)
std::atomic<LethalGuard> g_guards[kMostGuards] = {};
std::atomic<int> g_guardOrder[kMostGuards] = {};  // SetLethalGuard's `order` (JinBuffs.h GuardOrder)
std::atomic<bool> g_anyGuard{false};
std::atomic<LethalGuard> g_harm{nullptr};   // Kanashibari's (SetHarmGuard)

DamageStep g_step;  // the step the guards are asked about (the game's thread: StepNow)

// The step's request and caller (JinBuffs.h "What one damage step is").
DamageStep ReadStep(const safetyhook::Context& ctx, uintptr_t jin) {
    DamageStep s;
    __try {
        const uintptr_t after = *reinterpret_cast<const uintptr_t*>(ctx.rsp + kStepReturn);
        uint8_t code[7] = {};
        if (after > g_base + 0x1000 && after < g_base + 0x4000000) {
            std::memcpy(code, reinterpret_cast<const void*>(after), sizeof(code));
            s.kind = StepKindOf(code);
        }
        const uintptr_t request = *reinterpret_cast<const uintptr_t*>(ctx.rbp - kStepRequest);
        if (request >= 0x10000 && *reinterpret_cast<const uintptr_t*>(request + kStepStruck) == jin) {
            s.striker = *reinterpret_cast<const uintptr_t*>(request + kStepStriker);
            s.weapon = *reinterpret_cast<const uintptr_t*>(request + kStepWeapon);
            s.move = *reinterpret_cast<const uint64_t*>(request + kStepMove);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return s;
}

// The damage step's join (+0x854533): r12 the target, r13 it again when it is a hero, xmm7 the
// health damage, xmm9 the block damage. jin_buffs.txt's scaling first, then the lethal guard.
void OnDamage(safetyhook::Context& ctx) {
    const Settings* s = g_live.load(std::memory_order_acquire);
    const bool guarded = g_anyGuard.load(std::memory_order_acquire);
    const LethalGuard harm = g_harm.load(std::memory_order_acquire);
    const bool scales = s->on && (s->damageTaken != 1.0f || s->guardTaken != 1.0f);
    if (!scales && !guarded && !harm) return;
    const uintptr_t jin = Jin();
    if (!jin || ctx.r12 != jin || ctx.r13 != jin) return;
    if (scales) {
        const float hp = ctx.xmm7.f32[0], block = ctx.xmm9.f32[0];
        const float hpNow = ScaleDamage(hp, s->damageTaken);
        const float blockNow = ScaleDamage(block, s->guardTaken);
        if (hpNow != hp || blockNow != block) {
            ctx.xmm7.f32[0] = hpNow;
            ctx.xmm9.f32[0] = blockNow;
            g_damageHits.fetch_add(1, std::memory_order_relaxed);
            Add(g_damageWas, hp > 0.0f ? hp : 0.0f);
            Add(g_damageNow, hpNow > 0.0f ? hpNow : 0.0f);
            if (Say(g_damageLines, *s)) {
                Log("%s: a hit on Jin: health damage %.1f -> %.1f (x%.2f), guard %.1f -> %.1f (x%.2f)",
                    kTag, hp, hpNow, s->damageTaken, block, blockNow, s->guardTaken);
            }
        }
    }
    if (harm) {
        const float hp = ctx.xmm7.f32[0];
        const float now = harm(jin, hp);
        if (now != hp && std::isfinite(now)) ctx.xmm7.f32[0] = now;
    }
    if (guarded) {
        // Lower order first (Gofu's ward before Genjutsu's swap); each gets what the one before left.
        g_step = ReadStep(ctx, jin);
        LethalGuard guards[kMostGuards] = {};
        bool used[kMostGuards] = {};
        int order[kMostGuards] = {};
        for (int i = 0; i < kMostGuards; ++i) {
            guards[i] = g_guards[i].load(std::memory_order_acquire);
            used[i] = guards[i] != nullptr;
            order[i] = g_guardOrder[i].load(std::memory_order_relaxed);
        }
        int calls[kMostGuards] = {};
        const int n = GuardOrder(used, order, kMostGuards, calls);
        for (int k = 0; k < n; ++k) {
            const float hp = ctx.xmm7.f32[0];
            const float spared = guards[calls[k]](jin, hp);
            if (spared != hp && std::isfinite(spared)) ctx.xmm7.f32[0] = spared;
        }
    }
}

// The stat getter after its read (+0x8EB23E): rdi the person, rbx the stat, xmm0 its value.
void OnStat(safetyhook::Context& ctx) {
    const Settings* s = g_live.load(std::memory_order_acquire);
    if (!s->on || !s->statCount) return;
    if (ctx.rdi != Jin()) return;
    const int id = static_cast<int>(static_cast<int64_t>(ctx.rbx));
    const StatRule* r = RuleFor(*s, id);
    if (!r) return;
    const float was = ctx.xmm0.f32[0];
    const float now = ApplyStat(*r, was);
    if (!std::isfinite(now)) return;
    ctx.xmm0.f32[0] = now;
    g_statHits.fetch_add(1, std::memory_order_relaxed);
    const uint64_t bit = 1ull << (id & 63);
    const bool first = id >= 0 && id <= kMostStatId &&
                       !(g_statSaid[id >> 6].fetch_or(bit, std::memory_order_relaxed) & bit);
    if ((first || s->logAll) && Say(g_statLines, *s)) {
        const char* name = NameOfStat(id);
        Log("%s: Jin's stat 0x%X%s%s%s read: %.3f -> %.3f (%c %.3f)", kTag, id, name ? " (" : "",
            name ? name : "", name ? ")" : "", was, now, r->op, r->value);
    }
}

// AddResolve's join (+0x8E2A41): rbx the hero, xmm6 the change.
void OnResolve(safetyhook::Context& ctx) {
    const Settings* s = g_live.load(std::memory_order_acquire);
    if (!s->on || s->resolveGain == 1.0f) return;
    if (ctx.rbx != Jin()) return;
    const float was = ctx.xmm6.f32[0];
    const float now = ScaleGain(was, s->resolveGain);
    if (now == was) return;
    ctx.xmm6.f32[0] = now;
    g_resolveHits.fetch_add(1, std::memory_order_relaxed);
    Add(g_resolveWas, was);
    Add(g_resolveNow, now);
    if (Say(g_resolveLines, *s)) {
        Log("%s: a Resolve gain for Jin: %.3f -> %.3f (x%.2f)", kTag, was, now, s->resolveGain);
    }
}

bool g_looked = false;  // g_installMutex: the pieces looked for

// The pieces, once (g_installMutex held).
void LookOnce() {
    if (g_looked) return;
    g_looked = true;
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    pieces::FindAll(kTag, kPieces, kPieceCount, g_found);
}

uint32_t DamageJoin() { return g_found[kDamageJoin].at + kDamageHookFrom; }

bool DamageFound() {
    const auto ok = [](PieceId id) { return g_found[id].ok(kPieces[id]); };
    return ok(kDamageTarget) && ok(kDamageJoin) &&
           DamageJoin() - g_found[kDamageTarget].at == kDamageTargetFrom;
}

// The damage hook, if it is not in yet (g_installMutex held, LookOnce done).
void HookDamage() {
    if (g_damageHook || !DamageFound()) return;
    g_damageHook = safetyhook::create_mid(reinterpret_cast<void*>(g_base + DamageJoin()), &OnDamage);
}

void Install() {
    std::lock_guard lock(g_installMutex);
    if (g_installTried) return;
    g_installTried = true;
    LookOnce();
    const auto ok = [](PieceId id) { return g_found[id].ok(kPieces[id]); };
    const uint32_t join = DamageJoin();
    const bool damage = DamageFound();
    const bool stat = ok(kStatGetter);
    const bool resolve = ok(kResolveAdd) && ok(kResolveJoin) &&
                         g_found[kResolveJoin].at - g_found[kResolveAdd].at == kResolveJoinFrom;
    HookDamage();
    if (stat && !g_statHook) {
        g_statHook = safetyhook::create_mid(
            reinterpret_cast<void*>(g_base + g_found[kStatGetter].at + kStatHookFrom), &OnStat);
    }
    if (resolve && !g_resolveHook) {
        g_resolveHook = safetyhook::create_mid(
            reinterpret_cast<void*>(g_base + g_found[kResolveJoin].at), &OnResolve);
    }
    const auto said = [](bool found, const safetyhook::MidHook& h) {
        return !found ? "NOT found" : (h ? "hooked" : "the hook FAILED");
    };
    Log("%s: the damage step's join (+0x%X) %s, the stat getter (+0x%X) %s, AddResolve's join "
        "(+0x%X) %s",
        kTag, join, said(damage, g_damageHook), g_found[kStatGetter].at + kStatHookFrom,
        said(stat, g_statHook), g_found[kResolveJoin].at, said(resolve, g_resolveHook));
}

std::string ReadText(const std::wstring& path, bool* present) {
    switches::Stream file(path, std::ios::binary);
    *present = static_cast<bool>(file);
    if (!file) return {};
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

}  // namespace

void Start(const std::wstring& dir, bool safeMode) {
    // Safe mode is kept with no file too: SetExtra's buffs never hook then either.
    if (safeMode) g_safe.store(true, std::memory_order_relaxed);
    if (!switches::SwitchOn(dir, L"jin_buffs.txt")) return;
    if (safeMode) {
        Log("%s: off (safe mode)", kTag);
        return;
    }
    Install();
}

void SetExtra(const Settings& extra, const std::string& who) {
    std::lock_guard lock(g_extraMutex);
    // equip-loot: kept per part, so the war table's and your gear's both count.
    bool found = false;
    for (size_t i = 0; i < g_extras.size(); ++i) {
        if (g_extras[i].who != who) continue;
        found = true;
        if (extra.on) {
            g_extras[i].s = extra;
        } else {
            g_extras.erase(g_extras.begin() + static_cast<std::ptrdiff_t>(i));
        }
        break;
    }
    if (!found && extra.on) {
        if (static_cast<int>(g_extras.size()) >= kMostExtras) {
            Log("%s: %s's buffs NOT kept: %d parts already give buffs", kTag, who.c_str(), kMostExtras);
            return;
        }
        g_extras.push_back({who, extra});
    }
    Settings all;
    std::string names;
    for (const Extra& e : g_extras) {
        all = Combine(e.s, all);  // all.on false at first: e's alone
        names += (names.empty() ? "" : " and ") + e.who;
    }
    g_extra = all;
    g_extraWho = names;
    g_extraGen.fetch_add(1, std::memory_order_relaxed);
}

void ReadSwitch(const std::wstring& dir) {
    static std::string lastText = "?";
    static bool lastPresent = false;
    static uint32_t lastGen = 0;
    bool present = false;
    const std::string text = ReadText(dir + L"jin_buffs.txt", &present);
    const uint32_t gen = g_extraGen.load(std::memory_order_relaxed);
    if (text != lastText || present != lastPresent || gen != lastGen) {
        const bool fileChanged = text != lastText || present != lastPresent;
        lastText = text;
        lastPresent = present;
        lastGen = gen;
        int bad = 0;
        Settings extra;
        std::string who;
        {
            std::lock_guard lock(g_extraMutex);
            extra = g_extra;
            who = g_extraWho;
        }
        const Settings file = Parse(text, present, &bad);
        auto s = std::make_unique<Settings>(Combine(file, extra));
        if (g_safe.load(std::memory_order_relaxed)) s->on = false;
        if (s->on && (file.on || s->Changes())) Install();
        const bool any = g_damageHook || g_statHook || g_resolveHook;
        if (fileChanged && (present || g_live.load(std::memory_order_relaxed) != &kOff)) {
            Log("%s: jin_buffs.txt %s (%d lines not understood)%s", kTag, Describe(file).c_str(), bad,
                s->on && !any ? "; NO hook is in: nothing changes" : "");
        }
        if (extra.on || !fileChanged) {
            Log("%s: with %s's: %s%s", kTag, who.empty() ? "another part" : who.c_str(), Describe(*s).c_str(),
                s->on && s->Changes() && !any ? "; NO hook is in: nothing changes" : "");
        }
        for (auto& word : g_statSaid) word.store(0, std::memory_order_relaxed);
        g_damageLines.store(0, std::memory_order_relaxed);
        g_resolveLines.store(0, std::memory_order_relaxed);
        g_statLines.store(0, std::memory_order_relaxed);
        g_live.store(s.get(), std::memory_order_release);
        g_kept.push_back(std::move(s));
    }
    // A count every 10 s while something changed.
    static uint64_t lastSummary = 0;
    const uint64_t now = GetTickCount64();
    if (now - lastSummary < kSummaryMs) return;
    lastSummary = now;
    const uint32_t hits = g_damageHits.exchange(0, std::memory_order_relaxed);
    const uint32_t gains = g_resolveHits.exchange(0, std::memory_order_relaxed);
    const uint32_t stats = g_statHits.exchange(0, std::memory_order_relaxed);
    const float dWas = g_damageWas.exchange(0.0f), dNow = g_damageNow.exchange(0.0f);
    const float rWas = g_resolveWas.exchange(0.0f), rNow = g_resolveNow.exchange(0.0f);
    if (hits || gains || stats) {
        Log("%s: in the last 10 s: %u hits on Jin scaled (health damage %.0f -> %.0f), %u "
            "Resolve gains (%.2f -> %.2f), %u stat reads changed",
            kTag, hits, dWas, dNow, gains, rWas, rNow, stats);
    }
}

void ClearGuards() {
    for (auto& slot : g_guards) slot.store(nullptr, std::memory_order_release);
    g_anyGuard.store(false, std::memory_order_release);
}

// Puts the damage step's hook in if it is not (the guards' shared part). False: not in.
static bool HookForGuard(const char* who) {
    if (g_safe.load(std::memory_order_relaxed)) return false;
    std::lock_guard lock(g_installMutex);
    LookOnce();
    const bool was = static_cast<bool>(g_damageHook);
    HookDamage();
    if (!was) {
        Log("%s: the damage step's join (+0x%X) %s for %s", kTag, DamageJoin(),
            !DamageFound() ? "NOT found" : g_damageHook ? "hooked" : "the hook FAILED", who);
    }
    return static_cast<bool>(g_damageHook);
}

bool SetHarmGuard(LethalGuard guard) {
    if (!guard) {
        g_harm.store(nullptr, std::memory_order_release);
        return true;
    }
    if (!HookForGuard("the harm guard (Kanashibari)")) return false;
    g_harm.store(guard, std::memory_order_release);
    return true;
}

const DamageStep& StepNow() { return g_step; }

bool SetLethalGuard(LethalGuard guard, int order) {
    if (!guard) {
        ClearGuards();
        return true;
    }
    if (g_safe.load(std::memory_order_relaxed)) return false;
    {
        std::lock_guard lock(g_installMutex);
        LookOnce();
        const bool was = static_cast<bool>(g_damageHook);
        HookDamage();
        if (!was) {
            Log("%s: the damage step's join (+0x%X) %s for the lethal guards (Genjutsu, the training yard)", kTag,
                DamageJoin(),
                !DamageFound() ? "NOT found" : g_damageHook ? "hooked" : "the hook FAILED");
        }
        if (!g_damageHook) return false;
    }
    {
        std::lock_guard lock(g_installMutex);
        int free = -1;
        for (int i = 0; i < kMostGuards; ++i) {
            const LethalGuard there = g_guards[i].load(std::memory_order_acquire);
            if (there == guard) return true;  // already in the chain
            if (!there && free < 0) free = i;
        }
        if (free < 0) {
            Log("%s: the lethal guard chain is full (%d): NOT added", kTag, kMostGuards);
            return false;
        }
        g_guardOrder[free].store(order, std::memory_order_relaxed);
        g_guards[free].store(guard, std::memory_order_release);
        g_anyGuard.store(true, std::memory_order_release);
        Log("%s: a lethal guard added to the chain (slot %d of %d, order %d: lower first)", kTag, free + 1, kMostGuards,
            order);
    }
    return true;
}

void Remove() {
    ClearGuards();
    g_harm.store(nullptr, std::memory_order_release);
    g_damageHook = {};
    g_statHook = {};
    g_resolveHook = {};
}

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "jinbuffs"; }
    std::wstring_view Switch() const override { return L"jin_buffs.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        jinbuffs::ReadSwitch(v.Dir());
    }
    void Remove() override {
        jinbuffs::Remove();
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::jinbuffs
