#include "game/IaiGame.h"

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
#include "game/InfiniteResolveGame.h"
#include "game/KageKubiGame.h"
#include "game/MushinGame.h"
#include "game/RealHit.h"
#include "game/Standoff.h"
#include "xr/HeadTracking.h"

namespace tsv::iai {
namespace {

constexpr int kMostFoes = 48;
// The hand's speed: smoothed over about this long (s), and a step longer than kJump cm in one
// image is the tracking jumping, not the hand (StandoffInput.h kJump): the speed starts again.
constexpr float kSmoothS = 0.025f;
constexpr float kJump = 25.0f;

std::mutex g_lock;
Settings g_settings;
bool g_logged = false;
Strike g_strike;          // under g_lock
bool g_strikeWaiting = false;
std::atomic<int> g_flashes{0};
std::atomic<int> g_kills{0};

// The drawing wrist's speed against Jin (model space), from the pose job's images.
class WristSpeed {
public:
    // False while it is not known (a gap, a jump, the first image).
    bool Add(const float at[3], float dt, bool valid, float v[3]) {
        if (!valid || !(dt > 0.0f && dt <= 0.1f) || !std::isfinite(at[0]) || !std::isfinite(at[1]) ||
            !std::isfinite(at[2])) {
            known_ = false;
            return false;
        }
        if (!known_) {
            std::memcpy(last_, at, sizeof(last_));
            std::memset(v_, 0, sizeof(v_));
            known_ = true;
            images_ = 0;
            return false;
        }
        const float step[3] = {at[0] - last_[0], at[1] - last_[1], at[2] - last_[2]};
        std::memcpy(last_, at, sizeof(last_));
        if (std::sqrt(step[0] * step[0] + step[1] * step[1] + step[2] * step[2]) > kJump) {
            std::memset(v_, 0, sizeof(v_));
            images_ = 0;
            return false;
        }
        const float share = 1.0f - std::exp(-dt / kSmoothS);
        for (int k = 0; k < 3; ++k) v_[k] += (step[k] / dt - v_[k]) * share;
        ++images_;
        std::memcpy(v, v_, sizeof(v_));
        return images_ >= 2;
    }

private:
    bool known_ = false;
    int images_ = 0;
    float last_[3] = {};
    float v_[3] = {};
};

void LogSettings(const Settings& s, bool exists) {
    if (!s.on) {
        Log("%s: iai.txt: OFF: a fast draw is a plain draw", kName);
        return;
    }
    char cost[64];
    if (s.cost > 0.0f) {
        std::snprintf(cost, sizeof(cost), "%.1f Resolve (none with infinite_resolve.txt)", s.cost);
    } else {
        std::snprintf(cost, sizeof(cost), "no Resolve");
    }
    Log("%s: iai.txt%s: Iai Flash ON: a draw whose hand leaves the scabbard at %.0f cm/s or more "
        "and %.0f deg or more across the draw line strikes the nearest enemy in front within "
        "%.1f m (%.1f m from %.0f cm/s: the mod's own dash) at %.1fx the weapon's (PERFECT: "
        "%.0f cm/s, %.0f deg across, within %.0f deg of the gaze: %.1fx); the world x%.2f for "
        "%.2f s; cooldown %.1f s, %s; inside Mushin or a standoff it is their draw-cut",
        kName, exists ? "" : " (none: the defaults)", s.speed, s.across, s.reach / 100.0f,
        s.dash / 100.0f, s.strong, s.damage, s.strong, kPerfectAcross, s.aim, s.perfect, s.slow,
        s.hitchMs / 1000.0, s.cooldownMs / 1000.0, cost);
}

}  // namespace

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    bool changed = false;
    {
        std::lock_guard lock(g_lock);
        changed = !g_logged || !(g_settings == s);
        g_settings = s;
        g_logged = true;
    }
    if (changed) {
        LogSettings(s, exists);
    }
}

Settings Current() {
    std::lock_guard lock(g_lock);
    return g_settings;
}

void Drive(uintptr_t base, const DrawFeed& feed) {
    static ExitWatch watch;
    static WristSpeed wrist;
    static Cooldown cooldown;
    static int lastSide = -1;
    const uint64_t now = GetTickCount64();
    const Settings s = Current();
    if (feed.side != lastSide) {
        wrist = WristSpeed();  // another hand: its own speed
        lastSide = feed.side;
    }
    float v[3] = {};
    const bool moving = wrist.Add(feed.wrist, feed.dt, feed.known && feed.wristValid, v);
    ExitInput in;
    in.now = now;
    in.freed = feed.known && feed.freed;
    in.held = feed.known && feed.held;
    in.known = moving && feed.axisValid;
    in.speed = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    in.across = in.known ? AcrossDeg(v, feed.axis) : 0.0f;
    if (!s.on) {
        return;
    }
    const Exit exit = watch.Update(in, s);
    if (!exit.decided) {
        return;
    }
    const char* hand = HandName(feed.side, feed.reverse);
    char words[64];
    DescribeExit(exit.speed, exit.across, words, sizeof(words));
    if (!exit.flash) {
        if (exit.why == Why::Straight) {
            Log("%s: not a flash by %s: %s: %s (the most across at %.0f cm/s or more: %.0f deg; "
                "needs %.0f)",
                kName, hand, words, WhyName(exit.why), s.speed, exit.bestAcross, s.across);
        } else {
            Log("%s: not a flash by %s: %s: %s (needs %.0f cm/s and %.0f deg across)", kName, hand,
                words, WhyName(exit.why), s.speed, s.across);
        }
        return;
    }
    // A flash by the hand: may it strike?
    GateInput g;
    g.now = now;
    g.mushin = mushin::Active();
    g.standoff = standoff::Running() || standoff::DashChainOn() || standoff::GhostOn();
    g.dead = realhit::JinIsDead() || realhit::JinIsDowned();
    g.scene = clockslot::CutsceneNow(now) || clockslot::MenuNow(now);
    g.riding = feed.riding;
    g.busy = realhit::Finishing() || kagekubi::Running() || realhit::MushinStrikeBusy();
    float resolve = 0.0f;
    const bool infinite = infiniteresolve::On();
    g.resolveKnown = !infinite && s.cost > 0.0f && mushin::ReadJinResolve(base, &resolve);
    g.resolve = resolve;
    uint64_t left = 0;
    const Gate gate = cooldown.Check(g, s, &left);
    if (gate == Gate::Mushin || gate == Gate::Standoff) {
        Log("%s: the draw by %s (%s) is a flash's, but %s", kName, hand, words, GateName(gate));
        return;
    }
    if (gate == Gate::Cooldown) {
        xr::TickPulse(0.15f);
        Log("%s: not a flash by %s: %s, but %s (%.1f s left)", kName, hand, words,
            GateName(gate), left / 1000.0);
        return;
    }
    if (gate == Gate::Resolve) {
        xr::TickPulse(0.15f);
        Log("%s: not a flash by %s: %s, but %s (%.1f of %.1f)", kName, hand, words,
            GateName(gate), resolve, s.cost);
        return;
    }
    if (gate != Gate::Strike) {
        Log("%s: not a flash by %s: %s, but %s", kName, hand, words, GateName(gate));
        return;
    }
    // The nearest enemy in front within its reach: alive and up, on the flat (Mushin's census).
    const float reach = ReachOf(exit.speed, s);
    static debugtools::NearFoe listed[kMostFoes];
    static mushin::Foe foes[kMostFoes];
    static uintptr_t who[kMostFoes];
    debugtools::FoeCount counted;
    const int listedCount =
        debugtools::AllFoesNear(listed, kMostFoes, allfoes::kDefaultRadius, &counted);
    int n = 0;
    for (int i = 0; i < listedCount; ++i) {
        if (!allfoes::Dashable(listed[i].dz)) continue;  // a tower's archer: not on the flat
        if (!realhit::StrikableNow(listed[i].who)) continue;
        foes[n].dx = listed[i].dx;
        foes[n].dy = listed[i].dy;
        who[n++] = listed[i].who;
    }
    float gaze = 0.0f;
    const bool gazeKnown = realhit::Gaze(&gaze);
    float apart = 0.0f;
    const int pick = mushin::PickDashTarget(foes, n, gazeKnown, gaze, reach, &apart);
    if (pick < 0 || !who[pick]) {
        Log("%s: not a flash by %s: %s: no enemy within %.1f m in front (%d near, %d alive on "
            "the flat%s): a plain draw",
            kName, hand, words, reach / 100.0f, counted.listed, n,
            gazeKnown ? "" : "; the gaze not known: any way");
        return;
    }
    const float aim = AimDeg(foes[pick].dx, foes[pick].dy, gazeKnown, gaze);
    const bool perfect = Perfect(exit.speed, exit.across, aim, s);
    Strike strike;
    strike.target = who[pick];
    strike.at = now;
    strike.side = feed.side;
    strike.reverse = feed.reverse;
    strike.perfect = perfect;
    strike.speed = exit.speed;
    strike.across = exit.across;
    strike.aim = aim;
    strike.apart = apart;
    strike.times = TimesOf(perfect, s);
    cooldown.Struck(now);
    char cost[96] = "free (cost 0)";
    if (infinite && s.cost > 0.0f) {
        std::snprintf(cost, sizeof(cost), "free (infinite_resolve.txt)");
    } else if (s.cost > 0.0f && g.resolveKnown) {
        const bool spent = mushin::SpendJinResolve(base, s.cost);
        std::snprintf(cost, sizeof(cost),
                      spent ? "%.1f Resolve spent (%.1f -> %.1f)"
                            : "spending %.1f Resolve FAILED (%.1f, %.1f)",
                      s.cost, resolve, resolve - s.cost < 0.0f ? 0.0f : resolve - s.cost);
    } else if (s.cost > 0.0f) {
        std::snprintf(cost, sizeof(cost), "free (Resolve not known: mushin.txt's `resolve at`)");
    }
    {
        std::lock_guard lock(g_lock);
        g_strike = strike;
        g_strikeWaiting = true;
    }
    clockslot::WantHitch(now, s.hitchMs, s.slow);
    xr::CuePulse(1.0f, perfect ? 110u : 70u);  // sharp, both hands: the flash
    g_flashes.fetch_add(1, std::memory_order_relaxed);
    Log("%s: FLASH by %s: %s, on %llX %.1f m (%.0f deg off the gaze%s): %s%.1fx the weapon's; "
        "the world x%.2f for %.2f s; the mod's own %s; cooldown %.1f s, %s",
        kName, hand, words, static_cast<unsigned long long>(strike.target), apart / 100.0f, aim,
        gazeKnown ? "" : ", the gaze not known", perfect ? "PERFECT, " : "", strike.times, s.slow,
        s.hitchMs / 1000.0, apart > mushin::kOwnDashArrive ? "dash and hit" : "hit (in reach)",
        s.cooldownMs / 1000.0, cost);
}

bool TakeStrike(Strike* out) {
    std::lock_guard lock(g_lock);
    if (!g_strikeWaiting) return false;
    g_strikeWaiting = false;
    *out = g_strike;
    return true;
}

void StrikeOver(bool hit, bool killed) {
    if (hit && killed) g_kills.fetch_add(1, std::memory_order_relaxed);
    Log("%s: %d flash(es) this start, %d kill(s)", kName, g_flashes.load(std::memory_order_relaxed),
        g_kills.load(std::memory_order_relaxed));
}

}  // namespace tsv::iai
