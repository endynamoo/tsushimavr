// Mushin's layers in the game (MushinLayers.h, docs/MUSHIN.md "Layers"): the hooks that give a
// system real time in Mushin's focus, the table from mushin_layers.txt, and the log.

#include <windows.h>

#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <utility>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/Mushin.h"
#include "game/MushinGame.h"
#include "game/MushinLayers.h"
#include "game/MoveSolveGame.h"
#include "game/RoomMove.h"

namespace tsv::mushin {
namespace {

using namespace mushinlayers;

std::mutex g_tableLock;
Table g_table;
std::atomic<bool> g_tableRead{false};
std::atomic<float> g_factor[kCount] = {};  // what each layer's dt is multiplied by now
std::atomic<uint64_t> g_factorTick{0};     // GetTickCount64 as LayersTime last set them
std::atomic<uint32_t> g_hits[kSiteCount] = {};
safetyhook::MidHook g_hooks[kSiteCount];
bool g_hooked[kSiteCount] = {};
std::atomic<bool> g_installed{false};
std::atomic<uintptr_t> g_base{0};
// Jin's travel (MushinLayers.h Travel): his real-speed factor for the move's hook, set by
// LayersTime; the momentum (its own state on the move's thread), and its settings.
std::atomic<float> g_jinTravel{1.0f};
std::atomic<float> g_momentum{1.0f};
std::atomic<uint64_t> g_momentumTick{0};
std::atomic<float> g_momentumCap{kMomentumCapDefault};
std::atomic<float> g_momentumSeconds{kMomentumSecondsDefault};
std::atomic<float> g_dashLift{kDashLiftDefault};
Momentum g_mom;  // the move's hook only (the game's thread)
// Jin's own cloth follows the jin layer: his time object ([Jin+0x2F8], the cloth's owner in
// rbx at +0x57E100) and his factor, set by LayersTime.
std::atomic<uintptr_t> g_jinTime{0};
std::atomic<float> g_jinCloth{1.0f};
constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin (StandoffWatch.h)
constexpr uintptr_t kEntityTime = 0x2F8;     // his time object (Mushin.cpp)

// No C++ objects here (__try): [[base+kLocalHero]+0x2F8], or 0.
uintptr_t ReadJinTime(uintptr_t base) {
    __try {
        const uintptr_t jin = *reinterpret_cast<const uintptr_t*>(base + kLocalHero);
        if (jin < 0x10000) return 0;
        const uintptr_t time = *reinterpret_cast<const uintptr_t*>(jin + kEntityTime);
        return time >= 0x10000 ? time : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool LayerHooked(int layer) {
    if (!g_installed.load(std::memory_order_acquire)) return false;
    bool any = false;
    for (int i = 0; i < kSiteCount; ++i) {
        if (kSites[i].layer == layer) {
            if (!g_hooked[i]) return false;  // every site of the layer, or it is not split
            any = true;
        }
    }
    return any;
}

Table CurrentTable() {
    std::lock_guard lock(g_tableLock);
    return g_table;
}

safetyhook::Xmm& Register(SafetyHookContext& ctx, int xmm) {
    switch (xmm) {
        case 0: return ctx.xmm0;
        case 1: return ctx.xmm1;
        case 2: return ctx.xmm2;
        case 3: return ctx.xmm3;
        case 4: return ctx.xmm4;
        case 5: return ctx.xmm5;
        case 6: return ctx.xmm6;
        case 7: return ctx.xmm7;
        case 8: return ctx.xmm8;
        case 9: return ctx.xmm9;
        case 10: return ctx.xmm10;
        case 11: return ctx.xmm11;
        case 12: return ctx.xmm12;
        case 13: return ctx.xmm13;
        case 14: return ctx.xmm14;
        default: return ctx.xmm15;
    }
}

template <int I>
void OnSite(SafetyHookContext& ctx) {
    g_hits[I].fetch_add(1, std::memory_order_relaxed);
    constexpr const Site& site = kSites[I];
    safetyhook::Xmm& r = Register(ctx, site.xmm);
    float f = g_factor[site.layer].load(std::memory_order_relaxed);
    if (site.kind == SiteKind::Join) {
        // The cloth: Jin's own follows the jin layer; a cloth on real time already is left.
        const uintptr_t base = g_base.load(std::memory_order_relaxed);
        const float realDt = *reinterpret_cast<const float*>(base + kClock + kRealDt);
        const uintptr_t jin = g_jinTime.load(std::memory_order_relaxed);
        f = ClothFactor(f, g_jinCloth.load(std::memory_order_relaxed), jin && ctx.rbx == jin,
                        r.f32[0], realDt);
    }
    // Only while the game's thread keeps the factors fresh (LayersTime each image): a stale
    // factor (a load, the thread stopped calling) leaves the game's time alone.
    if (f > 1.0f && GetTickCount64() - g_factorTick.load(std::memory_order_relaxed) < 500) {
        r.f32[0] = Scaled(r.f32[0], f);
    }
}

template <int... I>
constexpr auto MakeCallbacks(std::integer_sequence<int, I...>) {
    return std::array<void (*)(SafetyHookContext&), sizeof...(I)>{&OnSite<I>...};
}

}  // namespace

void InstallLayers(uintptr_t base) {
    if (g_installed.load(std::memory_order_acquire) || !base) return;
    g_base.store(base, std::memory_order_relaxed);
    static const auto callbacks = MakeCallbacks(std::make_integer_sequence<int, kSiteCount>{});
    for (int i = 0; i < kSiteCount; ++i) {
        const Site& s = kSites[i];
        const auto* at = reinterpret_cast<const uint8_t*>(base + s.check);
        if (std::memcmp(at, s.bytes, sizeof(s.bytes)) != 0) {
            Log("%s: layers: %s NOT hooked at +0x%X (other bytes): the %s layer stays slowed",
                kName, s.what, static_cast<unsigned>(s.hook), kNames[s.layer]);
            continue;
        }
        g_hooks[i] = safetyhook::create_mid(reinterpret_cast<void*>(base + s.hook), callbacks[i]);
        g_hooked[i] = static_cast<bool>(g_hooks[i]);
        Log("%s: layers: %s %s at +0x%X (the %s layer)", kName, s.what,
            g_hooked[i] ? "hooked" : "NOT hooked (the hook failed)", static_cast<unsigned>(s.hook),
            kNames[s.layer]);
    }
    g_installed.store(true, std::memory_order_release);
}

void SetLayers(bool exists, const std::string& text) {
    const Table t = mushinlayers::Parse(exists, text);
    Table was;
    static bool logged = false;
    {
        std::lock_guard lock(g_tableLock);
        was = g_table;
        g_table = t;
    }
    g_tableRead.store(true, std::memory_order_relaxed);
    g_momentumCap.store(t.momentumCap, std::memory_order_relaxed);
    g_momentumSeconds.store(t.momentumSeconds, std::memory_order_relaxed);
    g_dashLift.store(t.dashLift, std::memory_order_relaxed);
    movesolve::SetSolve(t.solve);
    bool same = logged && was.off == t.off && was.bad == t.bad &&
                was.momentumCap == t.momentumCap && was.momentumSeconds == t.momentumSeconds &&
                was.dashLift == t.dashLift && was.solve == t.solve;
    for (int i = 0; same && i < kCount; ++i) same = was.mode[i] == t.mode[i];
    if (same) return;
    logged = true;
    Log("%s: mushin_layers.txt%s: what keeps real time in Mushin's focus%s", kName,
        exists ? "" : " (none: the defaults)", t.off ? " (\"off\": nothing, Jin too)" : "");
    for (int i = 0; i < kCount; ++i) {
        const LayerInfo info = Info(i);
        const State state = Decide(t.mode[i], info.support, i == kJin || LayerHooked(i));
        Log("%s: layer %-11s %s: %s (%s)", kName, kNames[i], ModeName(t.mode[i]), StateName(state),
            info.how);
    }
    Log("%s: layer jin: his travel through the world too (the move's step x1/scale, on foot, "
        "out of pairs and pulls); momentum %s",
        kName,
        t.momentumCap > 1.0f ? "on" : "off (\"momentum 0\")");
    if (t.momentumCap > 1.0f) {
        Log("%s: momentum: advancing the same way, Jin's speed rises to x%.2f his real speed "
            "over %.1f s, and drops back in %.1f s when he stops or turns",
            kName, t.momentumCap, t.momentumSeconds, kMomentumDrop);
    }
    Log("%s: the strike's dash: Jin %s", kName,
        t.dashLift > 0.0f ? "follows the ground (the ground ray) a little over it"
                          : "on the game's height (\"dash lift 0\")");
    if (t.dashLift > 0.0f) {
        Log("%s: the strike's dash: %.0f cm over the ground, eased in and out over %.2f s", kName,
            t.dashLift, kLiftEase);
    }
    if (t.bad) {
        Log("%s: mushin_layers.txt: %d line(s) not understood, the first \"%s\" (a line is "
            "\"<layer> slow|real\", \"momentum <cap> <seconds>\" or \"solve on|off\")",
            kName, t.bad, t.firstBad.c_str());
    }
}

float DashLift() { return g_dashLift.load(std::memory_order_relaxed); }

float JinTravel() {
    if (GetTickCount64() - g_factorTick.load(std::memory_order_relaxed) >= 500) return 1.0f;
    return g_jinTravel.load(std::memory_order_relaxed);
}

float JinMomentum() {
    if (GetTickCount64() - g_momentumTick.load(std::memory_order_relaxed) >= 300) return 1.0f;
    return g_momentum.load(std::memory_order_relaxed);
}

void NoteJinMove(const float move[2], const float game[2], float dt, bool on, float used,
                 float velocity, float target, float factor, bool held) {
    const float cap = g_momentumCap.load(std::memory_order_relaxed);
    const float seconds = g_momentumSeconds.load(std::memory_order_relaxed);
    const Ramp before = g_mom.ramp();
    const float was = g_mom.factor();
    const float f = g_mom.Update(move, dt, on, cap, seconds);
    g_momentum.store(f, std::memory_order_relaxed);
    g_momentumTick.store(GetTickCount64(), std::memory_order_relaxed);
    // The ramp's log: building, full, and lost.
    static bool full = false;
    if (on && f >= cap - 1e-3f && !full) {
        full = true;
        Log("%s: momentum: FULL x%.2f after %.1f s of advance (%.0f cm/s)", kName, f,
            g_mom.advanced(), g_mom.speed());
    }
    if (before != Ramp::Building && g_mom.ramp() == Ramp::Building && was <= 1.0f) {
        Log("%s: momentum: building (Jin advancing at %.0f cm/s)", kName, g_mom.speed());
    }
    if (was > 1.05f && before != Ramp::Dropping && g_mom.ramp() == Ramp::Dropping) {
        full = false;
        Log("%s: momentum: dropping from x%.2f (%s)", kName, was,
            g_mom.speed() < kStopUnder ? "he stopped" : "he turned");
    }
    if (!on) full = false;
    // Once a second in the focus: what the game moved him, his own velocity, the stretch made
    // (MushinLayers.h TravelBlend: its range and its biggest change in one update, to show it
    // never jumps) and what he went.
    static float gameCm = 0.0f, movedCm = 0.0f, time = 0.0f, most = 1.0f, least = 1e9f;
    static float velocitySum = 0.0f, factorSum = 0.0f, lastFactor = 0.0f, jump = 0.0f;
    static float mostFactor = 1.0f;
    static int updates = 0, heldUpdates = 0;
    if (!on) {
        gameCm = movedCm = time = velocitySum = factorSum = jump = 0.0f;
        lastFactor = 0.0f;
        most = mostFactor = 1.0f;
        least = 1e9f;
        updates = heldUpdates = 0;
        return;
    }
    if (dt > 0.0f && dt <= 0.25f) {
        gameCm += std::sqrt(game[0] * game[0] + game[1] * game[1]);
        movedCm += std::sqrt(move[0] * move[0] + move[1] * move[1]);
        time += dt;
        velocitySum += std::isfinite(velocity) ? velocity * dt : 0.0f;
        factorSum += factor * dt;
        if (used > most) most = used;
        if (factor < least) least = factor;
        if (factor > mostFactor) mostFactor = factor;
        if (lastFactor > 0.0f && factor > 0.0f) {
            jump = std::fmax(jump, std::fabs(std::log(factor / lastFactor)));
        }
        lastFactor = factor;
        ++updates;
        heldUpdates += held ? 1 : 0;
    }
    const uint64_t now = GetTickCount64();
    static uint64_t last = 0;
    if (now - last >= 1000 && time > 0.0f) {
        last = now;
        if (movedCm > 1.0f) {
            Log("%s: Jin's travel: the game's steps %.0f cm/s (real time), his own velocity %.0f "
                "cm/s; stretched x%.2f on average (x%.2f to x%.2f, at most x%.2f in one update; "
                "target now x%.2f), held to his velocity in %d of %d updates, made up to x%.2f "
                "(his real speed x%.2f, momentum x%.2f): %.0f cm/s",
                kName, gameCm / time, velocitySum / time, factorSum / time,
                least < 1e8f ? least : 1.0f, mostFactor, std::exp(jump), target, heldUpdates,
                updates,
                most, JinTravel(), f, movedCm / time);
        }
        gameCm = movedCm = time = velocitySum = factorSum = jump = 0.0f;
        most = mostFactor = 1.0f;
        least = 1e9f;
        updates = heldUpdates = 0;
    }
}

bool LayerReal(int layer) {
    if (layer < 0 || layer >= kCount) return false;
    return CurrentTable().mode[layer] == Mode::Real;
}

void LayersTime(float focusScale) {
    static bool was = false;
    static uint32_t hitsAtStart[kSiteCount] = {};
    const bool focus = focusScale < 1.0f && focusScale > 0.0f;
    if (!focus && !was) return;  // the usual frame
    const Table t = CurrentTable();
    float factors[kCount] = {};
    for (int i = 0; i < kCount; ++i) {
        const bool real = i != kJin && Decide(t.mode[i], Info(i).support, LayerHooked(i)) ==
                                           State::Real;
        factors[i] = real && focus ? Factor(Mode::Real, focusScale) : 1.0f;
        g_factor[i].store(factors[i], std::memory_order_relaxed);
    }
    // Jin's cloth: with the jin layer, if the cloth's site is in.
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    const bool jinCloth = focus && base && t.mode[kJin] == Mode::Real && LayerHooked(kCloth);
    g_jinTime.store(jinCloth ? ReadJinTime(base) : 0, std::memory_order_relaxed);
    g_jinCloth.store(jinCloth ? Factor(Mode::Real, focusScale) : 1.0f, std::memory_order_relaxed);
    // His travel: the same factor as his dilation (the jin layer).
    g_jinTravel.store(focus && t.mode[kJin] == Mode::Real ? Factor(Mode::Real, focusScale) : 1.0f,
                      std::memory_order_relaxed);
    g_factorTick.store(GetTickCount64(), std::memory_order_relaxed);
    if (focus && !was) {
        for (int i = 0; i < kSiteCount; ++i) hitsAtStart[i] = g_hits[i].load();
        std::string real, slow, notYet;
        for (int i = 1; i < kCount; ++i) {
            const State s = Decide(t.mode[i], Info(i).support, LayerHooked(i));
            std::string& to = s == State::Real ? real : s == State::Slow ? slow : notYet;
            if (!to.empty()) to += ", ";
            to += kNames[i];
        }
        Log("%s: layers: the world x%.2f; at real time (x%.2f): %s%s; slowed: %s; real wanted "
            "but not split: %s",
            kName, focusScale, Factor(Mode::Real, focusScale), real.empty() ? "none" : real.c_str(),
            jinCloth ? (g_jinTime.load() ? " (and Jin's cloth)" : " (Jin's cloth: Jin not found)")
                     : "",
            slow.empty() ? "none" : slow.c_str(), notYet.empty() ? "none" : notYet.c_str());
        if (t.mode[kJin] == Mode::Real) {
            Log("%s: layers: Jin's travel: %s each step stretched from his own velocity over its "
                "rate, x1 (root motion) to x%.2f (a game-time step), eased, held to his velocity "
                "%s; momentum up to x%.2f",
                kName,
                movesolve::Ready() ? "the walk/run's moves on his clock in the move solve (no "
                                     "stretch); any other move has"
                                   : "",
                Factor(Mode::Real, focusScale),
                roommove::Ready() ? "(the move's hook)"
                                  : "NOT made (the move's hook is not in: his steps stay slowed)",
                g_momentumCap.load(std::memory_order_relaxed));
        }
    } else if (!focus && was) {
        std::string steps;
        for (int i = 0; i < kSiteCount; ++i) {
            if (!g_hooked[i]) continue;
            char line[96];
            std::snprintf(line, sizeof(line), "%s%s %u", steps.empty() ? "" : ", ",
                          kNames[kSites[i].layer], g_hits[i].load() - hitsAtStart[i]);
            steps += line;
        }
        Log("%s: layers: back to the world's time (the steps seen in the focus: %s)", kName,
            steps.empty() ? "no hooks" : steps.c_str());
    }
    was = focus;
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class LayersRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "mushinlayers"; }
    // Optional (MushinLayers.h): the systems' time steps that keep real time in Mushin's focus.
    // Each site's bytes are checked; they do nothing outside the focus.
    bool Install(const feature::InstallCtx& c) override {
        mushin::InstallLayers(c.base);
        return true;
    }
};
LayersRowFeature g_layersRow;

}  // namespace

feature::Feature& LayersRow() { return g_layersRow; }

}  // namespace tsv::mushin
