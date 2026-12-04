#include "game/MushinGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "debug/AllFoes.h"
#include "debug/DebugTools.h"
#include "game/CutsceneSkipGame.h"
#include "game/GameSound.h"
#include "game/Mushin.h"
#include "game/RealHit.h"
#include "game/Standoff.h"
#include "xr/HeadTracking.h"
#include "xr/ViGEmGamepad.h"

namespace tsv::mushin {
namespace {

constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin (StandoffWatch.h)
// Flags older than this are not believed: the pose job stopped calling Drive.
constexpr uint64_t kStaleMs = 200;
constexpr int kMostFoes = 48;
// The Resolve probe: Jin's first bytes, before a heal (D-pad down) and this long after.
constexpr size_t kProbeBytes = 0x4000;
constexpr uint64_t kProbeAfterMs = 1500;

std::mutex g_settingsLock;
Settings g_settings;
std::atomic<bool> g_guardCut{true};
std::atomic<bool> g_active{false};
std::atomic<bool> g_armed{false};
std::atomic<float> g_damage{kDamageDefault};
std::atomic<uint64_t> g_tag{0};
std::atomic<bool> g_dash{true};
std::atomic<bool> g_push{false};
std::atomic<bool> g_kickCounts{false};
std::atomic<uint64_t> g_tick{0};
std::atomic<bool> g_struck{false};       // NoteStrike, for the next Drive
std::atomic<uintptr_t> g_dashTarget{0};  // TakeDashTarget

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

bool ReadBytes(uintptr_t address, void* out, size_t size) {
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

bool Fresh() {
    const uint64_t at = g_tick.load(std::memory_order_relaxed);
    return at != 0 && GetTickCount64() - at <= kStaleMs;
}

Settings Current() {
    std::lock_guard lock(g_settingsLock);
    return g_settings;
}

uintptr_t Jin(uintptr_t base) {
    uintptr_t jin = 0;
    return ReadValue(base + kLocalHero, &jin) && jin >= 0x10000 ? jin : 0;
}

// Resolve at Jin + `at` (mushin.txt "resolve at"), a float or an int32. False if not known.
bool ReadResolve(uintptr_t jin, const Settings& s, float* value) {
    if (!jin || !s.resolveAt) {
        return false;
    }
    if (s.resolveInt) {
        int32_t v = 0;
        if (!ReadValue(jin + s.resolveAt, &v) || v < 0 || v > 1000) return false;
        *value = static_cast<float>(v);
        return true;
    }
    float v = 0.0f;
    if (!ReadValue(jin + s.resolveAt, &v) || !std::isfinite(v) || v < 0.0f || v > 10000.0f) {
        return false;
    }
    *value = v;
    return true;
}

bool SpendResolve(uintptr_t jin, const Settings& s, float amount) {
    float have = 0.0f;
    if (!(amount > 0.0f) || !ReadResolve(jin, s, &have)) {
        return false;
    }
    const float left = have - amount < 0.0f ? 0.0f : have - amount;
    __try {
        if (s.resolveInt) {
            *reinterpret_cast<int32_t*>(jin + s.resolveAt) = static_cast<int32_t>(left + 0.5f);
        } else {
            *reinterpret_cast<float*>(jin + s.resolveAt) = left;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

// mushin.txt "resolve probe": what a heal (D-pad down: it spends Resolve) changed in Jin's first
// 0x4000 bytes, kProbeAfterMs later. Floats that fell by 0.5 to 3.5 (a unit or a few) or by 50
// to 300 (a unit in hundredths), and int32s that fell by 1 to 3, are the candidates.
void ProbeResolve(uintptr_t jin, uint64_t now) {
    static uint8_t before[kProbeBytes];
    static uint8_t after[kProbeBytes];
    static uint64_t pressSeen = 0;
    static uint64_t takenAt = 0;
    static uintptr_t takenFrom = 0;
    const uint64_t press = input::LastDpadDownPress();
    if (press && press != pressSeen && jin) {
        // The snapshot from just before the press is gone: the one taken now is the nearest
        // (the heal's spend comes with its animation, a moment after the press).
        pressSeen = press;
        if (ReadBytes(jin, before, sizeof(before))) {
            takenAt = now;
            takenFrom = jin;
            Log("%s: resolve probe: D-pad down (the heal): Jin's 0x%zX bytes kept, compared in "
                "%llu ms", kName, sizeof(before), static_cast<unsigned long long>(kProbeAfterMs));
        }
        return;
    }
    if (!takenAt || now - takenAt < kProbeAfterMs) {
        return;
    }
    takenAt = 0;
    if (jin != takenFrom || !ReadBytes(jin, after, sizeof(after))) {
        Log("%s: resolve probe: Jin changed or could not be read: nothing compared", kName);
        return;
    }
    int found = 0;
    for (size_t at = 0; at + 4 <= sizeof(before) && found < 24; at += 4) {
        float f0 = 0.0f, f1 = 0.0f;
        int32_t i0 = 0, i1 = 0;
        std::memcpy(&f0, before + at, 4);
        std::memcpy(&f1, after + at, 4);
        std::memcpy(&i0, before + at, 4);
        std::memcpy(&i1, after + at, 4);
        const float fell = f0 - f1;
        const bool asFloat = std::isfinite(f0) && std::isfinite(f1) && f0 > 0.0f && f0 < 10000.0f &&
                             ((fell >= 0.5f && fell <= 3.5f) || (fell >= 50.0f && fell <= 300.0f));
        const bool asInt = i0 > 0 && i0 <= 100 && i0 - i1 >= 1 && i0 - i1 <= 3 && i1 >= 0;
        if (asFloat || asInt) {
            ++found;
            Log("%s: resolve probe: Jin +0x%zX fell: float %.3f -> %.3f, int %d -> %d (try "
                "\"resolve at %zX%s\" in mushin.txt)",
                kName, at, f0, f1, i0, i1, at, asInt && !asFloat ? " resolve int" : "");
        }
    }
    Log("%s: resolve probe: %d candidate(s) in Jin's first 0x%zX bytes after the heal", kName,
        found, sizeof(before));
}

}  // namespace

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    Settings was;
    {
        std::lock_guard lock(g_settingsLock);
        was = g_settings;
        g_settings = s;
    }
    g_damage.store(s.damage, std::memory_order_relaxed);
    g_tag.store(s.tag, std::memory_order_relaxed);
    g_dash.store(s.dash, std::memory_order_relaxed);
    if (was.on != s.on ||
        (s.on && (was.slow != s.slow || was.timeMs != s.timeMs || was.cooldownMs != s.cooldownMs ||
                  was.damage != s.damage || was.resolve != s.resolve ||
                  was.resolveAt != s.resolveAt || was.resolveInt != s.resolveInt ||
                  was.resolveProbe != s.resolveProbe || was.reach != s.reach ||
                  was.dash != s.dash || was.tag != s.tag))) {
        char resolve[96];
        if (s.resolveAt) {
            std::snprintf(resolve, sizeof(resolve), "%.1f Resolve (Jin +0x%X, %s)", s.resolve,
                          s.resolveAt, s.resolveInt ? "int" : "float");
        } else {
            std::snprintf(resolve, sizeof(resolve),
                          "free (Resolve not known yet: \"resolve at <hex>\" sets it)");
        }
        Log("%s: mushin.txt: %s; the kick (L3 or the left stick pushed up, the scabbard held, the "
            "sword in it) slows the world x%.2f for %.1f s, cooldown %.1f s, costs %s; the strike "
            "%s, %.1f times the weapon's, reach %.1f m%s%s",
            kName, s.on ? "ON" : "off", s.slow, s.timeMs / 1000.0, s.cooldownMs / 1000.0, resolve,
            s.dash ? "dashes to the nearest enemy in front" : "is the player's own hit (nodash)",
            s.damage, s.reach / 100.0f, s.tag ? ", an extra tag on its hit" : "",
            s.resolveProbe ? "; the Resolve probe logs each heal (D-pad down)" : "");
    }
}

void SetGuardCut(bool on) {
    if (g_guardCut.exchange(on, std::memory_order_relaxed) != on) {
        Log("guard cut: real hits %s enemies' guards%s", on ? "CUT THROUGH" : "are stopped by",
            on ? " (no_guard_cut.txt turns it off)" : " (no_guard_cut.txt; still cut in Mushin)");
    }
}

bool GuardCutOn() { return g_guardCut.load(std::memory_order_relaxed); }

void Drive(uintptr_t base, const Hands& hands) {
    static Focus focus;
    static uint64_t loggedNoTarget = 0;
    const uint64_t now = GetTickCount64();
    g_tick.store(now, std::memory_order_relaxed);
    const Settings s = Current();
    const uintptr_t jin = base ? Jin(base) : 0;

    if (s.resolveProbe) {
        ProbeResolve(jin, now);
    }

    // The standoff's dash chain outlives the game's standoff: its kick is still the focus then.
    // The ghost standoff (the game refused one) has its own kick and focus too.
    const bool standoff = standoff::Running() || standoff::DashChainOn() || standoff::GhostOn();

    FocusInput in;
    in.now = now;
    in.on = s.on && base != 0;
    in.scabbard = hands.scabbard && hands.known;
    in.stored = hands.known && hands.stored;
    in.held = hands.known && hands.held;
    in.handSpeed = hands.handSpeed;
    in.click = hands.click;
    in.stickUp = hands.stickUp;
    in.cutscene = clockslot::CutsceneNow(now);
    in.menu = clockslot::MenuNow(now);
    in.dead = realhit::JinIsDead();
    in.standoff = standoff;
    float resolve = 0.0f;
    // In a standoff the kick is free (its own path); elsewhere it costs Resolve when known.
    in.resolveKnown = !standoff && ReadResolve(jin, s, &resolve);
    in.resolve = resolve;
    in.struck = g_struck.exchange(false, std::memory_order_relaxed);
    g_kickCounts.store(focus.kickWouldCount(in), std::memory_order_relaxed);
    const FocusOutput out = focus.Update(in, s);

    if (out.started) {
        g_push.store(true, std::memory_order_relaxed);  // the hilt comes up
        const bool spent = out.spend > 0.0f && SpendResolve(jin, s, out.spend);
        xr::CuePulse(1.0f, 220);  // deep, both hands
        char cost[80] = "free (Resolve not known)";
        if (spent) {
            std::snprintf(cost, sizeof(cost), "%.1f Resolve spent (%.1f -> %.1f)", out.spend,
                          resolve, resolve - out.spend < 0.0f ? 0.0f : resolve - out.spend);
        } else if (out.spend > 0.0f) {
            std::snprintf(cost, sizeof(cost), "spending %.1f Resolve FAILED", out.spend);
        } else if (s.resolveAt) {
            std::snprintf(cost, sizeof(cost), "free (Resolve %.1f could not be read)", resolve);
        }
        Log("%s: BEGINS by %s: the world x%.2f for %.1f s (the focus slot), %s; draw and cut: "
            "the strike%s",
            kName, out.byStick ? "the left stick pushed up" : "L3", s.slow, s.timeMs / 1000.0,
            cost, s.dash ? " dashes to the nearest enemy in front" : "");
        gamesound::PlayFocusStart();  // the perfect parry's slowed sound (GameSound.h)
    }
    if (out.refused != Refuse::None) {
        xr::CuePulse(0.25f, 60);  // a light buzz: not now
        if (out.refused == Refuse::Cooldown) {
            Log("%s: the kick refused: %s (%.1f s left)", kName, RefuseName(out.refused),
                out.cooldownLeft / 1000.0);
        } else {
            Log("%s: the kick refused: %s (%.1f of %.1f, Jin +0x%X)", kName,
                RefuseName(out.refused), resolve, s.resolve, s.resolveAt);
        }
    }
    if (out.drawCut && s.dash && !realhit::Finishing()) {
        // The draw-cut: the nearest enemy in front within reach is the dash's target. The camera
        // update takes it (realhit), aims X at him and hands Jin to the game's move.
        // Every enemy near, aware of Jin or not (debugtools::AllFoesNear, AllFoes.h): bout 156's
        // archers and brute were not in the census, and every draw-cut found nobody.
        static debugtools::NearFoe listed[kMostFoes];
        static Foe foes[kMostFoes];
        static uintptr_t who[kMostFoes];
        debugtools::FoeCount counted;
        const int listedCount =
            debugtools::AllFoesNear(listed, kMostFoes, allfoes::kDefaultRadius, &counted);
        int n = 0;
        for (int i = 0; i < listedCount; ++i) {
            if (!allfoes::Dashable(listed[i].dz)) continue;  // a tower's archer: no dash on the flat
            foes[n].dx = listed[i].dx;
            foes[n].dy = listed[i].dy;
            who[n++] = listed[i].who;
        }
        float gaze = 0.0f;
        const bool gazeKnown = realhit::Gaze(&gaze);
        float apart = 0.0f;
        const int pick = PickDashTarget(foes, n, gazeKnown, gaze, s.reach, &apart);
        if (pick >= 0 && who[pick]) {
            if (g_dashTarget.exchange(who[pick], std::memory_order_relaxed) == 0) {
                Log("%s: DRAW-CUT at %.0f cm/s: the dash strike on %llX, %.1f m away (%d near, %d "
                    "for a dash: %d aware, %d unaware; %d in the world; %s)",
                    kName, hands.handSpeed, static_cast<unsigned long long>(who[pick]),
                    apart / 100.0f, counted.listed, n, counted.aware, counted.unaware,
                    counted.world, gazeKnown ? "in front of the head" : "the gaze not known");
            }
        } else if (now - loggedNoTarget >= 1000) {
            loggedNoTarget = now;
            Log("%s: a draw-cut at %.0f cm/s, but no enemy within %.1f m in front (%d near, %d "
                "for a dash: %d aware, %d unaware; %d in the world, %d in the census%s): the "
                "blade's own hit is the strike when it lands",
                kName, hands.handSpeed, s.reach / 100.0f, counted.listed, n, counted.aware,
                counted.unaware, counted.world, counted.roster,
                counted.hooked ? "" : "; the world's hooks are not in");
        }
    }
    if (out.ended != End::None) {
        xr::TickPulse(0.35f);  // a light tick
        gamesound::PlayFocusEnd();
        g_dashTarget.store(0, std::memory_order_relaxed);
        Log("%s: ENDS (%s) after %.1f s: time restored; next in %.1f s", kName,
            EndName(out.ended), (now - focus.startedAt()) / 1000.0, s.cooldownMs / 1000.0);
    }
    g_active.store(focus.active(), std::memory_order_relaxed);
    g_armed.store(focus.strikeArmed(), std::memory_order_relaxed);
    clockslot::WantFocus(Owner::Mushin, out.scale);
}

bool TakeKickPush() { return g_push.exchange(false, std::memory_order_relaxed); }

bool KickTakesL3() { return g_kickCounts.load(std::memory_order_relaxed) && Fresh(); }

bool Active() { return g_active.load(std::memory_order_relaxed) && Fresh(); }

float Damage() { return g_damage.load(std::memory_order_relaxed); }

uint64_t StrikeTag() { return g_tag.load(std::memory_order_relaxed); }

bool DashOn() { return g_dash.load(std::memory_order_relaxed); }

bool StrikeArmed() { return g_armed.load(std::memory_order_relaxed) && Fresh(); }

void NoteStrike(uintptr_t target) {
    g_armed.store(false, std::memory_order_relaxed);
    g_struck.store(true, std::memory_order_relaxed);
    g_dashTarget.store(0, std::memory_order_relaxed);
    Log("%s: the strike goes to the game on %llX: time stays slowed until it is over", kName,
        static_cast<unsigned long long>(target));
}

uintptr_t TakeDashTarget() {
    if (!StrikeArmed()) {
        g_dashTarget.store(0, std::memory_order_relaxed);
        return 0;
    }
    return g_dashTarget.exchange(0, std::memory_order_relaxed);
}

}  // namespace tsv::mushin
