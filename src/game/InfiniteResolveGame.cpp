#include "game/InfiniteResolveGame.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <atomic>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/ChiHomuraGame.h"
#include "game/GadgetKiGame.h"
#include "game/InfiniteResolve.h"
#include "game/IntroHorde.h"
#include "game/KiGame.h"
#include "game/MushinGame.h"
#include "game/ResolveHud.h"
#include "xr/DebugPanelLayer.h"
#include "xr/HeadTracking.h"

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

// Resolve shown in real time (ResolveHud.h). What the setter last stored on Jin (its float's
// bits), seen by the hook (the game's thread); the mod's change is the difference.
constexpr uint32_t kSetter = 0x8FB680;  // the setter itself (docs/SIGNATURES.md ResolveSet)
constexpr uint8_t kSetterBytes[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48,
                                    0x89, 0x70, 0x18, 0x4C, 0x89, 0x70, 0x20};
using SetterFn = void(__fastcall*)(uintptr_t hero, float value, uint64_t reason, uint8_t flag,
                                   float delta);
SetterFn g_setter = nullptr;               // the bytes matched (Install)
std::atomic<uint32_t> g_storedBits{0};
std::atomic<uintptr_t> g_storedJin{0};     // the hero the stored value is of (0: none yet)
std::atomic<uint8_t> g_hudMode{static_cast<uint8_t>(resolvehud::Mode::Both)};
bool g_replaying = false;                  // the game's thread: our own setter call runs
std::atomic<bool> g_healAsked{false};      // NoteHealAsked: the gourd pressed at the mouth
// A heal paid with Ki (BeginPaidHeal to EndPaidHeal, one call on the game's thread).
struct PaidHeal {
    bool on = false;       // between the two
    bool spent = false;    // the game's spend came, and was not made
    bool lent = false;     // Resolve was raised to kHealNeeds
    float before = 0.0f;   // with `lent`: what there was
};
thread_local PaidHeal t_heal;
// A whole pip gained or spent: a soft tick in the off hand (ResolveHud.h WholePips).
constexpr float kPipTick = 0.35f;
constexpr unsigned kPipTickMs = 25;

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
    // The gourd paid with Ki (GadgetKi.h): the heal takes no Resolve on top.
    if (!g_replaying && reason == gadgetki::kHealReason && wanted < was &&
        (t_heal.on || gadgetki::PayHealSpend())) {
        const float before = gadgetki::ResolveKept(t_heal.on && t_heal.lent, t_heal.before, was);
        t_heal.spent = true;
        const float stored = on && keep > before ? keep : before;
        ctx.xmm1.f32[0] = stored;
        uint32_t bits = 0;
        std::memcpy(&bits, &stored, sizeof(bits));
        g_storedBits.store(bits, std::memory_order_relaxed);
        g_storedJin.store(jin, std::memory_order_relaxed);
        Log("resolve: a drink paid with Ki: Resolve stays %.2f (the game set %.2f from %.2f%s)", stored, wanted,
            was, t_heal.on && t_heal.lent ? ", raised to one for the ask" : "");
        return;
    }
    {
        const float stored = on ? keep : wanted;
        uint32_t bits = 0;
        std::memcpy(&bits, &stored, sizeof(bits));
        g_storedBits.store(bits, std::memory_order_relaxed);
        g_storedJin.store(jin, std::memory_order_relaxed);
    }
    if (g_replaying) {
        if (on) ctx.xmm1.f32[0] = keep;
        return;  // the mod's own change, played for the HUD: SyncHud logs it
    }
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

// The game's thread: the setter, as a game spend calls it (+0x8E2A97: hero, new, reason, flag,
// delta); false if it faulted.
bool CallSetter(uintptr_t jin, float value, float delta) {
    __try {
        g_setter(jin, value, 0, 0, delta);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's thread: put `old` back only if Jin's Resolve is still `current` (a pose job's spend
// in between is not lost), as one compare-and-swap of the float's bits.
bool PutBack(uintptr_t jin, float current, float old) {
    LONG want = 0, put = 0;
    std::memcpy(&want, &current, sizeof(want));
    std::memcpy(&put, &old, sizeof(put));
    __try {
        return InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(jin + kResolveAt), put,
                                          want) == want;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Jin's Resolve when he is the hero the setter knows (his vtable), else false.
bool HeroResolve(uintptr_t jin, float* now) {
    uintptr_t vtable = 0;
    return g_hook && jin && jin == Jin(g_base) && ReadValue(jin, &vtable) && vtable == g_base + kHeroVtable &&
           ReadValue(jin + kResolveAt, now) && Sane(*now);
}

void WriteResolve(uintptr_t jin, float value) {
    __try {
        *reinterpret_cast<volatile float*>(jin + kResolveAt) = value;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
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
        g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + kSetHook), TSV_PERF_MID(OnResolveSet, "InfiniteResolveGame: OnResolveSet"));
    }
    g_known.store(same, std::memory_order_relaxed);
    if (same && g_hook && Matches(kSetter, kSetterBytes, sizeof(kSetterBytes))) {
        g_setter = reinterpret_cast<SetterFn>(base + kSetter);
    }
    Log("%s: the game's Resolve setter (+0x%X) %s: the mod's Resolve changes %s", resolvehud::kName,
        kSetter, g_setter ? "matched" : "NOT matched",
        g_setter ? "can be played through it (the HUD's meter told at once)"
                 : "stay silent to the HUD's meter (the mod's pips still work)");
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

void SetHudMode(uint8_t mode, bool bad) {
    const uint8_t was = g_hudMode.exchange(mode, std::memory_order_relaxed);
    static bool said = false;
    if (said && was == mode && !bad) return;
    said = true;
    Log("%s: mushin.txt: resolve_hud %s%s", resolvehud::kName,
        resolvehud::ModeName(static_cast<resolvehud::Mode>(mode)),
        bad ? " (`resolve_hud` takes on, off, game or pips: the rest kept)" : "");
}

void SyncHud(uintptr_t jin) {
    static resolvehud::Readout readout;
    static uint64_t lastSync = 0;
    static uint64_t lastLog = 0;
    static int played = 0;       // since the last line
    static int playedAll = 0;
    static float firstFrom = 0.0f;
    const auto mode = static_cast<resolvehud::Mode>(g_hudMode.load(std::memory_order_relaxed));
    if (mode == resolvehud::Mode::Off || !g_base || !jin) return;
    uintptr_t vtable = 0;
    if (jin != Jin(g_base) || !ReadValue(jin, &vtable) || vtable != g_base + kHeroVtable) return;
    const uint64_t now = GetTickCount64();
    float current = 0.0f;
    const bool known = ReadValue(jin + kResolveAt, &current) && resolvehud::Sane(current);
    const bool storedKnown = g_storedJin.load(std::memory_order_relaxed) == jin;
    float stored = 0.0f;
    {
        const uint32_t bits = g_storedBits.load(std::memory_order_relaxed);
        std::memcpy(&stored, &bits, sizeof(stored));
    }
    const bool modChange =
        known && storedKnown && std::fabs(current - stored) > resolvehud::kSame;
    // The game's meter: the mod's change played through the game's own setter.
    if (g_setter && resolvehud::SyncOn(mode) && known &&
        resolvehud::SyncDue(now, current, stored, storedKnown, lastSync)) {
        lastSync = now;
        bool made = false;
        if (PutBack(jin, current, stored)) {
            g_replaying = true;
            made = CallSetter(jin, current, current - stored);
            g_replaying = false;
            if (!made) {
                // It faulted: the mod's value back, and no more calls this session.
                WriteResolve(jin, current);
                g_setter = nullptr;
                Log("%s: the game's Resolve setter FAULTED: Resolve %.2f kept, no more calls this "
                    "session (the pips still work)",
                    resolvehud::kName, current);
            }
        }
        if (made) {
            if (played == 0) firstFrom = stored;
            ++played;
            ++playedAll;
            if (now - lastLog >= 2000) {
                Log("%s: the mod's Resolve change played through the game's setter: %.2f -> %.2f "
                    "(the HUD's meter told; %d call(s) since the last line, %d this start)",
                    resolvehud::kName, firstFrom, current, played, playedAll);
                lastLog = now;
                played = 0;
            }
        }
    }
    // Every change of Resolve, the game's own too (a kill, a parry, a heal): the game's pips are
    // off the HUD with game_hud.txt health (docs/HUD-PERIPHERAL-CUES.md 5), so the mod's readout
    // and a tick in the off hand say it.
    static float lastSeen = -1.0f;
    static uintptr_t lastJin = 0;
    if (jin != lastJin) {
        lastJin = jin;
        lastSeen = -1.0f;  // a load or another hero: no change counted
    }
    const bool changed = known && lastSeen >= 0.0f && std::fabs(current - lastSeen) > resolvehud::kSame;
    const int pips = changed ? resolvehud::WholePips(lastSeen, current) : 0;
    const float before = lastSeen;
    if (known) lastSeen = current;
    // The gourd at the mouth with under one Resolve: the heal is refused (the game's own rule).
    static uint64_t secondTickAt = 0;
    const bool asked = g_healAsked.exchange(false, std::memory_order_relaxed);
    const bool refused = asked && known && current < 1.0f - resolvehud::kSame && !On();
    if (secondTickAt && now >= secondTickAt) {
        secondTickAt = 0;
        xr::CuePulse(0.3f, 40);  // the dry double tick's second (ki::Refuse's feel)
    }
    if (!resolvehud::PipsOn(mode)) return;
    if (pips != 0) {
        xr::OffHandTick(kPipTick, kPipTickMs);
        Log("%s: Resolve %.2f -> %.2f (%+d whole pip(s), %s): a soft tick in the left hand", resolvehud::kName,
            before, current, pips, modChange ? "the mod's" : "the game's");
    }
    if (refused) {
        xr::CuePulse(0.3f, 40);
        secondTickAt = now + 80;
        Log("%s: a heal asked with Resolve %.2f (under one): refused by the game; the readout says so, with "
            "the dry double tick", resolvehud::kName, current);
    }
    // The mod's own pips. With Ki on (KiGame.cpp shows the keys on the same strip, and the mod's
    // abilities spend Ki), they wait while Ki's readout is up, and Mushin or Chi-Homura running
    // does not show them.
    resolvehud::ReadoutIn in;
    in.now = now;
    in.running = !ki::On() && (mushin::Active() || chihomura::Active());
    in.modChange = modChange;
    in.gameChange = changed;
    in.refused = refused;
    in.yield = ki::On() && ki::ReadoutUp();
    in.known = known;
    in.resolve = current;
    in.most = MaxOf(jin);
    char text[64];
    const resolvehud::ReadoutOut out = readout.Update(in, text, sizeof(text));
    if (out.show && out.redraw) {
        xr::debugpanellayer::UpdateBanner(text, resolvehud::kBannerMs, resolvehud::kYawDeg,
                                          resolvehud::kPitchDeg);
    }
    if (out.began) {
        Log("%s: the pips up (%s): %s", resolvehud::kName,
            in.running ? "Mushin or Chi-Homura runs"
            : refused  ? "a heal refused"
            : changed  ? "Resolve changed"
                       : "the mod changed Resolve",
            text);
    } else if (out.ended) {
        Log("%s: the pips down", resolvehud::kName);
    }
}

void BeginPaidHeal(uintptr_t jin) {
    t_heal = PaidHeal{};
    t_heal.on = true;
    float now = 0.0f;
    if (HeroResolve(jin, &now) && gadgetki::LendsResolve(now) && PutBack(jin, now, gadgetki::kHealNeeds)) {
        t_heal.lent = true;
        t_heal.before = now;
    }
}

bool EndPaidHeal(uintptr_t jin) {
    const PaidHeal heal = t_heal;
    t_heal = PaidHeal{};
    if (heal.lent && !heal.spent) {
        PutBack(jin, gadgetki::kHealNeeds, heal.before);
    }
    return heal.spent;
}

void NoteHealAsked() { g_healAsked.store(true, std::memory_order_relaxed); }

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
    // The image's body block (game thread): Resolve shown in real time (ResolveHud.h).
    void OnBody(const feature::BodyCtx& c) override {
        infiniteresolve::SyncHud(c.jin);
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
