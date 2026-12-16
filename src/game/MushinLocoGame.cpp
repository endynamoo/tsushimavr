// Mushin's native locomotion in the game (MushinLoco.h, MushinLocoGame.h; docs/MUSHIN.md "Native
// locomotion"; build/housekeeping/captures/MUSHIN-LOCOMOTION-RESEARCH-2026-12-08.md).
//
// Two inline hooks give a thread-local scope while Jin's own skill manager runs (its think and
// move walks); mid hooks on the walk/run skill's game-dt loads multiply the register by his clock
// inside that scope, only while native is on. The skills may run on job threads: the hooks read
// thread-locals and atomics only, and the two walks read their owner under SEH (a fault trips
// native off for the session; the game's own code is then left exactly as it is).

#include "game/MushinLocoGame.h"

#include <windows.h>

#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <string>
#include <utility>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/MushinLoco.h"

namespace tsv::mushinloco {
namespace {

std::atomic<uintptr_t> g_base{0};
std::atomic<uintptr_t> g_jin{0};        // Jin as the game's thread last saw him
std::atomic<bool> g_wanted{false};      // mushin.txt "locomotion native"
std::atomic<bool> g_on{false};          // the machine's state is On
std::atomic<bool> g_fault{false};       // a hook caught an exception
std::atomic<float> g_clock{1.0f};       // his clock for the scope's dt reads
std::atomic<bool> g_installed{false};
// His walk/run skill's run and sprint speeds (cm/s; 0: not read), for Mushin's speed
// (MushinSpeed.h), read twice a second in the focus.
std::atomic<float> g_runSpeed{0.0f};
std::atomic<bool> g_gaitWanted{false};  // the arm-swing sprint reads the speeds outside the focus
std::atomic<float> g_sprintSpeed{0.0f};

SafetyHookInline g_thinkHook;
SafetyHookInline g_moveHook;
bool g_thinkIn = false;
bool g_moveIn = false;
SafetyHookMid g_siteHooks[kSiteCount];
bool g_siteIn[kSiteCount] = {};
int g_sitesIn = 0;

// Counts (any thread), for the per-second log.
std::atomic<uint32_t> g_thinks{0};
std::atomic<uint32_t> g_moves{0};
std::atomic<uint32_t> g_reads[kSiteCount] = {};

thread_local int t_scope = 0;  // > 0: inside Jin's skill manager

Machine g_machine;  // the game's thread only

// --- Reads (no C++ objects in the functions with __try) ------------------------------------------

uintptr_t ReadPtr(uintptr_t at) {
    if (at < 0x10000) return 0;
    __try {
        return *reinterpret_cast<const uintptr_t*>(at);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

float ReadFloat(uintptr_t at) {
    if (at < 0x10000) return NAN;
    __try {
        return *reinterpret_cast<const float*>(at);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return NAN;
    }
}

int32_t ReadInt(uintptr_t at, int32_t otherwise) {
    if (at < 0x10000) return otherwise;
    __try {
        return *reinterpret_cast<const int32_t*>(at);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return otherwise;
    }
}

// The walk's owner, `this` + `offset`; 0 and a fault noted if it cannot be read.
uintptr_t OwnerOf(uintptr_t self, uintptr_t offset) {
    if (self < 0x10000) return 0;
    __try {
        return *reinterpret_cast<const uintptr_t*>(self + offset);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_fault.store(true, std::memory_order_relaxed);
        return 0;
    }
}

bool JinsOwner(uintptr_t self, uintptr_t offset) {
    if (!g_on.load(std::memory_order_relaxed)) return false;
    return JinsWalk(OwnerOf(self, offset), g_jin.load(std::memory_order_relaxed));
}

// --- The scope: Jin's skill manager -----------------------------------------------------------------

uintptr_t __fastcall ThinkDetour(uintptr_t self, uintptr_t a2, uintptr_t a3, uintptr_t a4) {
    const int was = t_scope;
    if (JinsOwner(self, kThinkWalk.ownerOffset)) {
        t_scope = was + 1;
        g_thinks.fetch_add(1, std::memory_order_relaxed);
    }
    const uintptr_t r = g_thinkHook.unsafe_call<uintptr_t>(self, a2, a3, a4);
    t_scope = was;
    return r;
}

int __fastcall MoveDetour(uintptr_t self, uintptr_t a2, uintptr_t a3, uintptr_t a4) {
    const int was = t_scope;
    if (JinsOwner(self, kMoveWalk.ownerOffset)) {
        t_scope = was + 1;
        g_moves.fetch_add(1, std::memory_order_relaxed);
    }
    const int r = g_moveHook.unsafe_call<int>(self, a2, a3, a4);
    t_scope = was;
    return r;
}

// --- The dt sites ---------------------------------------------------------------------------------

safetyhook::Xmm& RegOf(SafetyHookContext& ctx, Reg r) {
    switch (r) {
        case Reg::Xmm0: return ctx.xmm0;
        case Reg::Xmm1: return ctx.xmm1;
        case Reg::Xmm2: return ctx.xmm2;
        case Reg::Xmm3: return ctx.xmm3;
        case Reg::Xmm4: return ctx.xmm4;
        case Reg::Xmm7: return ctx.xmm7;
        case Reg::Xmm10: return ctx.xmm10;
    }
    return ctx.xmm0;
}

template <int I>
void OnSite(SafetyHookContext& ctx) {
    if (t_scope <= 0 || !g_on.load(std::memory_order_relaxed)) return;
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    safetyhook::Xmm& reg = RegOf(ctx, kSites[I].reg);
    const float dt = reg.f32[0];
    // The clock's channels are the exe's own static data: always readable.
    const float gameDt = *reinterpret_cast<const volatile float*>(base + kGameDt);
    const float realDt = *reinterpret_cast<const volatile float*>(base + kRealDt);
    const float out =
        ScopeDt(true, true, g_clock.load(std::memory_order_relaxed), dt, gameDt, realDt);
    if (out != dt) {
        reg.f32[0] = out;
        g_reads[I].fetch_add(1, std::memory_order_relaxed);
    }
}

template <int... I>
constexpr auto MakeCallbacks(std::integer_sequence<int, I...>) {
    using Fn = void (*)(SafetyHookContext&);
    return std::array<Fn, sizeof...(I)>{&OnSite<I>...};
}
constexpr auto kCallbacks = MakeCallbacks(std::make_integer_sequence<int, kSiteCount>{});

bool Ready() { return g_thinkIn && g_moveIn && g_sitesIn > 0; }

// --- The snapshot ----------------------------------------------------------------------------------

Snapshot Read(uintptr_t base, uintptr_t jin) {
    Snapshot s;
    const uintptr_t manager = ReadPtr(jin + kSkillManager);
    uintptr_t skill = manager ? ReadPtr(manager + kSkillNext) : 0;
    uintptr_t walk = 0, hero = 0;
    for (int i = 0; i < 128 && skill; ++i) {
        const uintptr_t vt = ReadPtr(skill);
        if (vt == base + kWalkSkillVtable && !walk) walk = skill;
        if (vt == base + kHeroSkillVtable && !hero) hero = skill;
        skill = ReadPtr(skill + kSkillNext);
    }
    if (!walk) return s;
    s.valid = true;
    s.skill = walk;
    s.data = ReadPtr(walk + 0x80);
    s.accel = s.data ? ReadFloat(s.data + 0x18) : NAN;
    for (int i = 0; i < 4; ++i) s.turn[i] = s.data ? ReadFloat(s.data + 0x20 + 4 * i) : NAN;
    for (int i = 0; i < 3; ++i) s.speed[i] = ReadFloat(walk + 0x8C + 4 * i);
    s.subMode = ReadInt(walk + 0x60, -1);
    s.ctlMode = hero ? ReadInt(hero + 0x658, -1) : -1;
    return s;
}

}  // namespace

void Install(uintptr_t base) {
    if (g_installed.load(std::memory_order_acquire) || !base) return;
    g_base.store(base, std::memory_order_relaxed);
    const auto same = [&](uintptr_t at, const uint8_t* bytes) {
        return std::memcmp(reinterpret_cast<const void*>(base + at), bytes, 16) == 0;
    };
    if (same(kThinkWalk.at, kThinkWalk.bytes)) {
        g_thinkHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kThinkWalk.at),
                                                reinterpret_cast<void*>(&ThinkDetour));
        g_thinkIn = static_cast<bool>(g_thinkHook);
    }
    if (same(kMoveWalk.at, kMoveWalk.bytes)) {
        g_moveHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kMoveWalk.at),
                                               reinterpret_cast<void*>(&MoveDetour));
        g_moveIn = static_cast<bool>(g_moveHook);
    }
    Log("Mushin: locomotion: %s %s, %s %s", kThinkWalk.what,
        g_thinkIn ? "hooked" : "NOT hooked (other bytes)", kMoveWalk.what,
        g_moveIn ? "hooked" : "NOT hooked (other bytes)");
    std::string missing;
    for (int i = 0; i < kSiteCount; ++i) {
        const Site& s = kSites[i];
        if (!same(s.check, s.bytes)) {
            if (!missing.empty()) missing += ", ";
            missing += s.what;
            continue;
        }
        g_siteHooks[i] =
            safetyhook::create_mid(reinterpret_cast<void*>(base + s.hook), kCallbacks[i]);
        g_siteIn[i] = static_cast<bool>(g_siteHooks[i]);
        if (g_siteIn[i]) {
            ++g_sitesIn;
        } else {
            if (!missing.empty()) missing += ", ";
            missing += s.what;
            missing += " (the hook failed)";
        }
    }
    Log("Mushin: locomotion: %d of %d of the walk/run skill's dt reads hooked (steer, clip, input, "
        "helpers)%s%s; native %s",
        g_sitesIn, kSiteCount, missing.empty() ? "" : "; NOT: ", missing.c_str(),
        Ready() ? "READY (mushin.txt \"locomotion native\" turns it on)"
                : "NOT possible: Jin's locomotion stays the layered path");
    g_installed.store(true, std::memory_order_release);
}

void SetWanted(bool native) { g_wanted.store(native, std::memory_order_relaxed); }

bool Native() { return g_on.load(std::memory_order_relaxed); }

void WantGait(bool want) { g_gaitWanted.store(want, std::memory_order_relaxed); }

bool GaitSpeeds(float* run, float* sprint) {
    *run = g_runSpeed.load(std::memory_order_relaxed);
    *sprint = g_sprintSpeed.load(std::memory_order_relaxed);
    return *run > 0.0f && *sprint > 0.0f;
}

bool StanceNow(Stance* out) {
    if (!out) return false;
    *out = Stance{};
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (!g_installed.load(std::memory_order_acquire) || !base) return false;
    const uintptr_t jin = ReadPtr(base + kLocalHero);
    if (!jin) return false;
    const Snapshot s = Read(base, jin);
    if (!s.valid) return false;
    out->set = s.data;
    for (int i = 0; i < 3; ++i) out->speed[i] = s.speed[i];
    out->subMode = s.subMode;
    out->ctlMode = s.ctlMode;
    // The hero skill again, for its movement-set key (Read keeps only its mode).
    const uintptr_t manager = ReadPtr(jin + kSkillManager);
    uintptr_t skill = manager ? ReadPtr(manager + kSkillNext) : 0;
    for (int i = 0; i < 128 && skill; ++i) {
        if (ReadPtr(skill) == base + kHeroSkillVtable) {
            out->setKey = static_cast<uint64_t>(ReadPtr(skill + 0x670));
            // Its stance (+0x660), as the game's stealthy check reads it with controller mode 1
            // (+0x8ED760; Sneak.h GameStance).
            out->stance = static_cast<int32_t>(ReadPtr(skill + 0x660) & 0xFFFFFFFFull);
            break;
        }
        skill = ReadPtr(skill + kSkillNext);
    }
    return true;
}

bool InJinsScope() { return t_scope > 0 && g_on.load(std::memory_order_relaxed); }

void Frame(bool focus, float real) {
    static Snapshot before;
    static uint64_t beganMs = 0, lastLog = 0;
    static uintptr_t beganJin = 0;
    static uint32_t thinks0 = 0, moves0 = 0, reads0[kSiteCount] = {};
    static bool trippedLogged = false;
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (!g_installed.load(std::memory_order_acquire) || !base) return;
    const uintptr_t jin = ReadPtr(base + kLocalHero);
    g_jin.store(jin, std::memory_order_relaxed);
    {
        static uint64_t gaitAt = 0;
        const uint64_t at = GetTickCount64();
        if (!(focus || g_gaitWanted.load(std::memory_order_relaxed)) || !jin) {
            gaitAt = 0;
        } else if (gaitAt == 0 || at - gaitAt >= 500) {
            gaitAt = at;
            const Snapshot g = Read(base, jin);
            const bool ok = g.valid && std::isfinite(g.speed[0]) && std::isfinite(g.speed[2]);
            g_runSpeed.store(ok ? g.speed[0] : 0.0f, std::memory_order_relaxed);
            g_sprintSpeed.store(ok ? g.speed[2] : 0.0f, std::memory_order_relaxed);
        }
    }
    g_clock.store(std::isfinite(real) && real > 1.0f ? real : 1.0f, std::memory_order_relaxed);
    Inputs in;
    in.focus = focus && real > 1.0f;
    in.wanted = g_wanted.load(std::memory_order_relaxed);
    in.ready = Ready();
    in.fault = g_fault.exchange(false, std::memory_order_relaxed);
    in.jin = jin;
    const Step step = g_machine.Update(in);
    const uint64_t now = GetTickCount64();
    const auto snapshotCounts = [&] {
        thinks0 = g_thinks.load(std::memory_order_relaxed);
        moves0 = g_moves.load(std::memory_order_relaxed);
        for (int i = 0; i < kSiteCount; ++i) reads0[i] = g_reads[i].load(std::memory_order_relaxed);
        lastLog = now;
    };
    if (step.end) {
        // Off first: from here no dt read is scaled and the layers are the mushin.txt ones.
        g_on.store(false, std::memory_order_relaxed);
        // After a load the old Jin is not read (his memory may be gone).
        const Snapshot after = step.why == Why::NewJin ? Snapshot{} : Read(base, beganJin);
        const uint32_t d = Compare(before, after);
        Log("Mushin: locomotion: back to the game's own clock (%s) after %.1f s: after: %s",
            WhyName(step.why), (now - beganMs) / 1000.0, Describe(after).c_str());
        if (step.why == Why::NewJin) {
            Log("Mushin: locomotion: restore: another Jin, nothing of his to compare; the scope "
                "and the dt reads are back to the game's");
        } else if (RestoredExactly(before, after)) {
            Log("Mushin: locomotion: restored exactly: nothing of the game's was written (the dt "
                "reads were scaled in flight only, his dilation is taken away with the focus); "
                "changed by the game itself meanwhile: %s",
                DiffNames(d).c_str());
        } else {
            Log("Mushin: locomotion: restore: %s differ from the start (%s): the game changed "
                "them, never the mod (native writes no parameter); left as the game has them",
                DiffNames(d & kDiffMustMatch).c_str(), DiffNames(d).c_str());
        }
    }
    if (step.state == State::Tripped && !trippedLogged) {
        trippedLogged = true;
        g_on.store(false, std::memory_order_relaxed);
        Log("Mushin: locomotion: a FAULT in a hook: native is off until the game restarts; Jin's "
            "locomotion is the game's own (and mushin.txt's layers)");
    }
    if (step.begin) {
        before = Read(base, jin);
        beganJin = jin;
        beganMs = now;
        snapshotCounts();
        g_on.store(true, std::memory_order_relaxed);
        Log("Mushin: locomotion NATIVE: Jin's walk/run on his own clock x%.2f (the world x%.2f): "
            "the move solve and %d of the walk/run skill's dt reads (steer, clip, input) inside "
            "his skill manager only; the mod's grip, extra turn, stop, top speed and momentum off; "
            "the combat pace as outside the focus. Before: %s",
            g_clock.load(std::memory_order_relaxed), 1.0f / g_clock.load(std::memory_order_relaxed),
            g_sitesIn, Describe(before).c_str());
    }
    if (g_machine.state() == State::On && now - lastLog >= 1000) {
        uint32_t parts[kPartCount] = {}, all = 0;
        for (int i = 0; i < kSiteCount; ++i) {
            const uint32_t n = g_reads[i].load(std::memory_order_relaxed) - reads0[i];
            parts[static_cast<int>(kSites[i].part)] += n;
            all += n;
        }
        Log("Mushin: locomotion: native x%.2f: his skill manager's think %u and move %u times; %u "
            "dt reads on his clock (steer %u, clip %u, input %u, helpers %u)",
            g_clock.load(std::memory_order_relaxed),
            g_thinks.load(std::memory_order_relaxed) - thinks0,
            g_moves.load(std::memory_order_relaxed) - moves0, all, parts[0], parts[1], parts[2],
            parts[3]);
        snapshotCounts();
    }
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "mushinloco"; }
    // Optional (MushinLoco.h): Jin's whole walk/run on his own clock in Mushin's focus
    // (mushin.txt "locomotion native"); every site checked by its bytes.
    bool Install(const feature::InstallCtx& c) override {
        mushinloco::Install(c.base);
        return true;
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::mushinloco
