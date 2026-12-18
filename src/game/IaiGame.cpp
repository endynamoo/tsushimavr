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
#include "game/BlockHit.h"
#include "game/CutsceneSkipGame.h"
#include "game/IaiFxGame.h"
#include "game/InfiniteResolveGame.h"
#include "game/KageKubiGame.h"
#include "game/MushinGame.h"
#include "game/RealHit.h"
#include "game/ChallengeGame.h"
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
Cooldown g_cooldown;      // under g_lock: Drive spends it, StrikeOver may give it back
std::atomic<int> g_flashes{0};
std::atomic<int> g_counters{0};
std::atomic<int> g_landed{0};
std::atomic<int> g_fallbacks{0};
std::atomic<int> g_owns{0};  // `strike own` cuts made (rework 2)
std::atomic<int> g_kills{0};
std::atomic<int> g_dashes{0};  // dash cuts landed (2026-12-10)
std::atomic<int> g_draws{0};   // draws from the scabbard decided this start (2026-12-15)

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

// The living enemies on the flat (Mushin's census), up to the dash's reach or the census's own
// 20 m: alive and up, not a tower's archer.
struct Census {
    Foe foes[kMostFoes];
    uintptr_t who[kMostFoes] = {};
    int n = 0;
    int listed = 0;
    int high = 0;         // listed, but more than allfoes::kDashHeight above or below Jin
    int unstrikable = 0;  // listed, but not strikable now (an ally, or his life state not 0)
    float radius = 0.0f;
};

void TakeCensus(const Settings& s, Census* c) {
    static debugtools::NearFoe listed[kMostFoes];
    debugtools::FoeCount counted;
    c->radius = s.dashReach > allfoes::kDefaultRadius ? s.dashReach : allfoes::kDefaultRadius;
    const int listedCount = debugtools::AllFoesNear(listed, kMostFoes, c->radius, &counted);
    c->n = 0;
    c->listed = counted.listed;
    c->high = 0;
    c->unstrikable = 0;
    for (int i = 0; i < listedCount; ++i) {
        // A tower's archer: not on the flat. Below Jin (in the air, a jump or a fall) he may be
        // far down (2026-12-11, "even in the air").
        if (!DashableFromJin(listed[i].dz, allfoes::kDashHeight)) {
            ++c->high;
            continue;
        }
        if (!realhit::StrikableNow(listed[i].who)) {
            ++c->unstrikable;
            continue;
        }
        c->foes[c->n].dx = listed[i].dx;
        c->foes[c->n].dy = listed[i].dy;
        c->foes[c->n].attacking = listed[i].attacking;
        c->who[c->n++] = listed[i].who;
    }
}

// "the nearest alive: 4.2 m, 35 deg off the gaze", for a draw that is not a flash.
void NearestWords(const Census& c, bool gazeKnown, float gaze, char* out, size_t size) {
    float apart = 0.0f, aim = 0.0f;
    const int closest = Nearest(c.foes, c.n, gazeKnown, gaze, &apart, &aim);
    DescribeNearest(closest, apart, aim, gazeKnown, c.radius, out, size);
}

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
    if (s.strike == StrikeKind::Own) {
        Log("%s: iai.txt%s: Iai Flash ON: a draw whose hand leaves the scabbard at %.0f cm/s or "
            "more and %.0f deg or more across the draw line makes the mod's own cut (%.1fx the "
            "weapon's, through his guard, no game move: `strike own`) on the enemy looked at "
            "within %.1f m (%.0f deg either side of the gaze); cooldown %.1f s (given back if the "
            "cut could not be made), %s%s",
            kName, exists ? "" : " (none: the defaults)", s.speed, s.across, s.damage,
            s.reach / 100.0f, s.cone, s.cooldownMs / 1000.0, cost, s.probe ? "; `probe` on" : "");
    } else {
        char fallback[96];
        if (s.fallback == Fallback::Own) {
            std::snprintf(fallback, sizeof(fallback),
                          "the mod's own cut (%.1fx the weapon's) if he is within %.1f m",
                          s.damage, (s.reach + kReachSlack) / 100.0f);
        } else {
            std::snprintf(fallback, sizeof(fallback), "nothing (fallback none)");
        }
        Log("%s: iai.txt%s: Iai Flash ON: a draw whose hand leaves the scabbard at %.0f cm/s or "
            "more and %.0f deg or more across the draw line asks %s (%016llX, reasons 123 then "
            "117) at the nearest enemy in front within %.1f m%s; if the game starts nothing: %s; "
            "cooldown %.1f s (given back if nothing happened), %s%s",
            kName, exists ? "" : " (none: the defaults)", s.speed, s.across,
            StrikeKindName(s.strike), static_cast<unsigned long long>(AskKey(s)),
            s.reach / 100.0f,
            s.kill ? "; `kill`: his health lowered so that it kills, unless he is a brute" : "",
            fallback, s.cooldownMs / 1000.0, cost, s.probe ? "; `probe` on" : "");
    }
    char drawTime[48] = "any time";
    if (s.drawMs) std::snprintf(drawTime, sizeof(drawTime), "%.2f s", s.drawMs / 1000.0);
    Log("%s: iai.txt: the gesture: the hilt taken at the scabbard, the blade out in %s at most and "
        "the hand at %.0f cm/s or more as it comes free; the ready tick %s, the miss pulse %s",
        kName, drawTime, s.speed, s.readyTick ? "ON (the hand on the hilt, a flash would strike)"
                                              : "off",
        s.missPulse ? "ON" : "off");
    if (s.dash) {
        Log("%s: iai.txt: the dash ON: beyond %.1f m, an enemy within %.1f m gets Mushin's own "
            "dash and cut (real time, %.1fx the weapon's, through his guard) if he is looked at: "
            "%.0f deg either side of the gaze at %.1f m, narrowing to %.0f deg at %.1f m",
            kName, s.reach / 100.0f, s.dashReach / 100.0f, s.damage, s.dashCone,
            s.reach / 100.0f, s.farCone, s.dashReach / 100.0f);
    } else {
        Log("%s: iai.txt: `dash off`: only enemies within %.1f m in front are cut", kName,
            s.reach / 100.0f);
    }
    if (s.badKey) {
        Log("%s: iai.txt: `key` needs a hex number that is not 0: the default %016llX kept", kName,
            static_cast<unsigned long long>(kCounterAsk));
    }
    if (s.on) {
        char look[192] = "off (`fx off`)";
        char sound[160] = "off (`sound off`)";
        if (s.fx) {
            std::snprintf(look, sizeof(look),
                          "ON (fx_strength %.1f: a bright arc along the blade's path, the dash's line, a "
                          "slash and a glint where the cut lands, a pale pulse at the view's edges)",
                          s.fxStrength);
        }
        if (s.sound) {
            std::snprintf(sound, sizeof(sound),
                          "ON (sound_volume %.2f: the draw's steel ring, the cut's deep shing; the mod's "
                          "own, synthesized)",
                          s.soundVolume);
        }
        Log("%s: iai.txt: the flash's own look %s; its sound %s", kName, look, sound);
    }
    if (s.removed) {
        char words[96];
        DescribeRemoved(s.removed, words, sizeof(words));
        Log("%s: iai.txt: ignored (words of the first Iai Flash, which had a dash and a hitch): %s",
            kName, words);
    }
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
    iaifx::Configure(s);
}

Settings Current() {
    std::lock_guard lock(g_lock);
    return g_settings;
}

namespace {

// The gates of a flash now (Iai.h Cooldown::Check), from the game's state.
Gate GateNow(uintptr_t base, const Settings& s, uint64_t now, bool riding, GateInput* g,
             float* resolve, uint64_t* left) {
    g->now = now;
    g->mushin = mushin::Active();
    g->standoff = challenge::Active();
    g->dead = realhit::JinIsDead() || realhit::JinIsDowned();
    g->scene = clockslot::CutsceneNow(now) || clockslot::MenuNow(now);
    g->riding = riding;
    // 2026-12-11 (the owner: "Iai Flash should always trigger when you draw fast no matter
    // what"): a dash already out no longer refuses the draw (IaiDashStart says so and gives the
    // cooldown back), and the game's counter window neither: a fast draw there is the dash-kill
    // (ParryCounter.h spends the game's window, so its X never doubles it). Only a game move that
    // holds Jin's body (a finisher, Kage-Kubi) still does.
    g->busy = realhit::Finishing() || kagekubi::Running();
    g->window = false;
    *resolve = 0.0f;
    g->resolveKnown = !infiniteresolve::On() && s.cost > 0.0f && mushin::ReadJinResolve(base, resolve);
    g->resolve = *resolve;
    std::lock_guard lock(g_lock);
    return g_cooldown.Check(*g, s, left);
}

// "3.2 m, 8 deg off the gaze" of a choice.
void ChoiceWords(const Choice& c, bool gazeKnown, char* out, size_t size) {
    if (gazeKnown) {
        std::snprintf(out, size, "%.1f m, %.0f deg off the gaze (the cone there %.0f)",
                      c.apart / 100.0f, c.aim, c.cone);
    } else {
        std::snprintf(out, size, "%.1f m (the gaze not known)", c.apart / 100.0f);
    }
}

// The ready tick (2026-12-15): while the hand is on the hilt of the sheathed katana, every
// kReadyEveryMs: would a draw now strike someone? A subtle tick in the right hand as it becomes so
// (Iai.h ReadyCue), and one log line for each grip that is not ready, saying why.
void DriveReady(uintptr_t base, const DrawFeed& feed, const Settings& s, uint64_t now,
                Census* census) {
    static ReadyCue cue;
    static uint64_t lastLook = 0;
    static bool ready = false;
    static bool gripLogged = false;
    static bool wasOn = false;
    const bool on = s.on && s.readyTick && feed.known && feed.onHilt;
    if (!on) {
        cue.Update(now, false, false);
        ready = false;
        gripLogged = false;
        wasOn = false;
        return;
    }
    const bool fresh = !wasOn;
    wasOn = true;
    if (!fresh && now < lastLook + kReadyEveryMs) return;
    lastLook = now;
    GateInput g;
    float resolve = 0.0f;
    uint64_t left = 0;
    const Gate gate = GateNow(base, s, now, feed.riding, &g, &resolve, &left);
    Choice choice;
    bool gazeKnown = false;
    float gaze = 0.0f;
    if (gate == Gate::Strike) {
        TakeCensus(s, census);
        gazeKnown = realhit::Gaze(&gaze);
        choice = Choose(census->foes, census->n, gazeKnown, gaze, s);
    }
    ready = gate == Gate::Strike && choice.reach != Reach::None;
    if (cue.Update(now, true, ready)) {
        xr::TickPulse(kReadyTick);
        char where[96];
        ChoiceWords(choice, gazeKnown, where, sizeof(where));
        Log("%s: READY: the hand on the hilt, a draw now would %s %llX at %s: the tick", kName,
            choice.reach == Reach::Dash ? "dash to" : "cut",
            static_cast<unsigned long long>(census->who[choice.pick]), where);
        gripLogged = true;
    } else if (!ready && !gripLogged) {
        gripLogged = true;
        if (gate == Gate::Strike) {
            char nearest[96];
            NearestWords(*census, gazeKnown, gaze, nearest, sizeof(nearest));
            Log("%s: the hand on the hilt, no tick: nobody looked at within %.1f m (%s); a draw "
                "now is an empty flash",
                kName, (s.dash ? s.dashReach : s.reach) / 100.0f, nearest);
        } else if (gate == Gate::Cooldown) {
            Log("%s: the hand on the hilt, no tick: %s (%.1f s left)", kName, GateName(gate),
                left / 1000.0);
        } else {
            Log("%s: the hand on the hilt, no tick: %s", kName, GateName(gate));
        }
    }
}

}  // namespace

void Drive(uintptr_t base, const DrawFeed& feed) {
    static ExitWatch watch;
    static WristSpeed wrist;
    static int lastSide = -1;
    static bool wasSliding = false;
    static uint64_t slideAt = 0;
    static Census census;
    const uint64_t now = GetTickCount64();
    const Settings s = Current();
    if (feed.side != lastSide) {
        wrist = WristSpeed();  // another hand: its own speed
        lastSide = feed.side;
    }
    // The draw's time: from the blade starting to slide out to it coming free.
    const bool sliding = feed.known && feed.sliding;
    if (sliding && !wasSliding) slideAt = now;
    wasSliding = sliding;
    float v[3] = {};
    const bool moving = wrist.Add(feed.wrist, feed.dt, feed.known && feed.wristValid, v);
    ExitInput in;
    in.now = now;
    in.freed = feed.known && feed.freed;
    in.held = feed.known && feed.held;
    in.known = moving && feed.axisValid;
    in.speed = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    in.across = in.known ? AcrossDeg(v, feed.axis) : 0.0f;
    in.pullMs = in.freed && slideAt && now >= slideAt ? now - slideAt : 0;
    DriveReady(base, feed, s, now, &census);
    if (!s.on) {
        return;
    }
    iaifx::ReadBlade();  // the arc's path (IaiFxGame.h), before the draw is decided
    const Exit exit = watch.Update(in, s);
    if (!exit.decided) {
        return;
    }
    const int draw = g_draws.fetch_add(1, std::memory_order_relaxed) + 1;
    const char* hand = HandName(feed.side, feed.reverse);
    char words[96];
    {
        char speedWords[64];
        DescribeExit(exit.speed, exit.across, speedWords, sizeof(speedWords));
        if (exit.pullMs) {
            std::snprintf(words, sizeof(words), "%s, out in %llu ms", speedWords,
                          static_cast<unsigned long long>(exit.pullMs));
        } else {
            std::snprintf(words, sizeof(words), "%s", speedWords);
        }
    }
    float gaze = 0.0f;
    bool gazeKnown = false;
    char nearest[96];
    if (!exit.flash) {
        // Every miss says where the nearest enemy was (2026-12-10).
        TakeCensus(s, &census);
        gazeKnown = realhit::Gaze(&gaze);
        NearestWords(census, gazeKnown, gaze, nearest, sizeof(nearest));
        if (s.missPulse) xr::TickPulse(kMissTick);
        if (exit.why == Why::Straight) {
            Log("%s: draw #%d by %s: NOT a flash: %s: %s (the most across at %.0f cm/s or more: "
                "%.0f deg; needs %.0f); %s",
                kName, draw, hand, words, WhyName(exit.why), s.speed, exit.bestAcross, s.across,
                nearest);
        } else {
            Log("%s: draw #%d by %s: NOT a flash: %s: %s (needs %.0f cm/s, out in %.2f s at most, "
                "%.0f deg across); %s",
                kName, draw, hand, words, WhyName(exit.why), s.speed, s.drawMs / 1000.0, s.across,
                nearest);
        }
        return;
    }
    // A flash by the hand: may it strike?
    GateInput g;
    float resolve = 0.0f;
    uint64_t left = 0;
    const Gate gate = GateNow(base, s, now, feed.riding, &g, &resolve, &left);
    const bool infinite = infiniteresolve::On();
    if (gate == Gate::Mushin || gate == Gate::Standoff) {
        Log("%s: draw #%d by %s (%s) is a flash's, but %s", kName, draw, hand, words,
            GateName(gate));
        return;
    }
    if (gate == Gate::Cooldown) {
        xr::TickPulse(0.15f);
        Log("%s: draw #%d by %s: NOT a flash: %s, but %s (%.1f s left)", kName, draw, hand, words,
            GateName(gate), left / 1000.0);
        return;
    }
    if (gate == Gate::Resolve) {
        xr::TickPulse(0.15f);
        Log("%s: draw #%d by %s: NOT a flash: %s, but %s (%.1f of %.1f)", kName, draw, hand, words,
            GateName(gate), resolve, s.cost);
        return;
    }
    if (gate != Gate::Strike) {
        Log("%s: draw #%d by %s: NOT a flash: %s, but %s", kName, draw, hand, words,
            GateName(gate));
        return;
    }
    // The enemy looked at (Iai.h Choose): within `reach` the cut where he stands, beyond it (with
    // `dash`) the dash, inside a cone round the gaze that narrows with distance; alive and up, on
    // the flat (Mushin's census).
    TakeCensus(s, &census);
    gazeKnown = realhit::Gaze(&gaze);
    const Foe* foes = census.foes;
    const uintptr_t* who = census.who;
    const int n = census.n;
    const Choice choice = Choose(foes, n, gazeKnown, gaze, s);
    const int pick = choice.pick;
    const float apart = choice.apart;
    if (choice.reach == Reach::None || pick < 0 || !who[pick]) {
        NearestWords(census, gazeKnown, gaze, nearest, sizeof(nearest));
        char dash[96] = "";
        if (s.dash) {
            std::snprintf(dash, sizeof(dash), ", nor within %.1f m and %.0f to %.0f deg (the dash)",
                          s.dashReach / 100.0f, s.dashCone, s.farCone);
        }
        // Still a flash to see and feel (2026-12-11): a glint off the blade and a sharp pulse.
        realhit::EmptyFlash();
        xr::CuePulse(0.7f, 50u);
        iaifx::Flash(draw, feed.side, true);  // its ring, the arc and the edge pulse
        Log("%s: draw #%d by %s: an EMPTY flash: %s: nobody looked at within %.1f m (%.0f deg)%s "
            "(%d near, %d alive on the flat, %d too high or low, %d not strikable now%s); %s: the "
            "glint and the pulse only, no cooldown spent",
            kName, draw, hand, words, s.reach / 100.0f, s.cone, dash, census.listed, n,
            census.high, census.unstrikable, gazeKnown ? "" : "; the gaze not known: any way",
            nearest);
        return;
    }
    Strike strike;
    strike.target = who[pick];
    strike.at = now;
    strike.side = feed.side;
    strike.reverse = feed.reverse;
    strike.attacking = foes[pick].attacking;
    strike.speed = exit.speed;
    strike.across = exit.across;
    strike.aim = choice.aim;
    strike.apart = apart;
    strike.settings = s;
    strike.dash = choice.reach == Reach::Dash;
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
        g_cooldown.Struck(now);
        g_strike = strike;
        g_strikeWaiting = true;
    }
    xr::CuePulse(1.0f, 70u);  // sharp, both hands: the flash
    g_flashes.fetch_add(1, std::memory_order_relaxed);
    Log("%s: draw #%d by %s: FLASH: %s, on %llX %.1f m (%.0f deg off the gaze%s, the cone there "
        "%.0f%s): %s; cooldown %.1f s, %s",
        kName, draw, hand, words, static_cast<unsigned long long>(strike.target), apart / 100.0f,
        strike.aim, gazeKnown ? "" : ", the gaze not known", choice.cone,
        strike.attacking ? ", his attack coming" : "",
        strike.dash ? ReachName(Reach::Dash) : StrikeKindName(s.strike), s.cooldownMs / 1000.0,
        cost);
    iaifx::Flash(draw, feed.side, false);  // its ring, the arc and the edge pulse (the cut's: RealHit)
}

bool TakeStrike(Strike* out) {
    std::lock_guard lock(g_lock);
    if (!g_strikeWaiting) return false;
    g_strikeWaiting = false;
    *out = g_strike;
    return true;
}

void SendChallengeStrike(const Strike& strike) {
    std::lock_guard lock(g_lock);
    g_strike = strike;
    g_strike.challenge = true;
    g_strikeWaiting = true;
}

void StrikeOver(const Strike& strike, Route route, bool landed, bool killed) {
    if (strike.challenge) {
        challenge::CutOver(strike.target, landed, killed);
        return;
    }
    const uint64_t at = strike.at;
    bool refunded = false;
    if (!KeepsCooldown(route)) {
        std::lock_guard lock(g_lock);
        refunded = g_cooldown.Refund(at);
    }
    if (route == Route::Counter) g_counters.fetch_add(1, std::memory_order_relaxed);
    if (route == Route::Counter && landed) g_landed.fetch_add(1, std::memory_order_relaxed);
    if (route == Route::Fallback) g_fallbacks.fetch_add(1, std::memory_order_relaxed);
    if (route == Route::Own) g_owns.fetch_add(1, std::memory_order_relaxed);
    if (route == Route::Dash) g_dashes.fetch_add(1, std::memory_order_relaxed);
    if (landed && killed) g_kills.fetch_add(1, std::memory_order_relaxed);
    Log("%s: %s%s; %d flash(es) this start: %d own cut(s), %d dash cut(s), %d counter(s) "
        "started, %d landed, %d fallback hit(s), %d kill(s)",
        kName, RouteName(route), refunded ? " (the cooldown given back)" : "",
        g_flashes.load(std::memory_order_relaxed), g_owns.load(std::memory_order_relaxed),
        g_dashes.load(std::memory_order_relaxed),
        g_counters.load(std::memory_order_relaxed),
        g_landed.load(std::memory_order_relaxed), g_fallbacks.load(std::memory_order_relaxed),
        g_kills.load(std::memory_order_relaxed));
}

}  // namespace tsv::iai
