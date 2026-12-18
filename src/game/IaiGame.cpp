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
#include "game/KiGame.h"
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
// The dash's line of sight (Iai.h Sight, 2026-12-18, bout 390), under g_lock: the answers, and the
// newest ask for RealHit's camera update.
Sight g_sight;
SightAsk g_sightAsk;
bool g_sightAsked = false;
std::atomic<int> g_flashes{0};
std::atomic<int> g_counters{0};
std::atomic<int> g_landed{0};
std::atomic<int> g_fallbacks{0};
std::atomic<int> g_owns{0};  // `strike own` cuts made (rework 2)
std::atomic<int> g_kills{0};
std::atomic<int> g_dashes{0};  // dash cuts landed (2026-12-10)
std::atomic<int> g_draws{0};   // draws from the scabbard decided this start (2026-12-15)
// 2026-12-18 second round: the pull in hand, the slow motion and its chain.
std::atomic<uint64_t> g_lastFlashAt{0};  // GetTickCount64 of the last flash (any trigger)
std::atomic<uint64_t> g_slowAt{0};       // the last paid kill's slow motion began (0: none)
std::atomic<uintptr_t> g_base{0};        // the game's image (Ki's Resolve path)
std::atomic<int> g_chainLinks{0};        // paid kills in this slow motion
std::atomic<int> g_chainFlashes{0};      // chain strokes that flashed in it
std::atomic<int> g_chainKills{0};        // kills this start that paid (or were free)

// The challenge's grant (ChallengeGrant): one more Ki slot, filled, until the chain that used it
// ends, or no kill within its window.
std::atomic<uint64_t> g_grantAt{0};
std::atomic<uint64_t> g_grantWindowMs{30000};

// The chain's slow motion is over (ChainTick): the challenge's slot back if this chain began after it.
void ChainEnded(uint64_t lastKillAt) {
    const uint64_t grant = g_grantAt.load(std::memory_order_relaxed);
    if (!grant || lastKillAt < grant) return;  // no kill of this chain used it: its window still runs
    g_grantAt.store(0, std::memory_order_relaxed);
    ki::EndGrant("the Iai Flash's chain is over");
}

// The slow motion after a paid kill is on now (and with it the chain).
bool ChainOn(uint64_t now, const Settings& s) {
    const uint64_t at = g_slowAt.load(std::memory_order_relaxed);
    return at && s.slowS > 0.0f && now >= at && now - at < static_cast<uint64_t>(s.slowS * 1000.0f);
}

// A kill by a flash (StrikeOver): its Ki (ki.txt `cost iai`, 1), and the slow motion started or
// begun again: the chain's link. With less than the cost: no charge, no slow motion.
void ChainKill(const Strike& strike) {
    const Settings s = Current();
    const uint64_t now = GetTickCount64();
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    const float cost = ki::Cost(ki::Ability::Iai, kChainCostDefault);
    const bool free = ki::Free();
    float have = 0.0f;
    const bool known = ki::Read(base, &have);
    const Link link = LinkFor(true, free, known ? have : 0.0f, cost, s.slowS);
    const bool running = ChainOn(now, s);
    if (link == Link::NoSlow) {
        Log("%s: a kill by the flash on %llX: `slow_time 0`: nothing charged, no slow motion", kName,
            static_cast<unsigned long long>(strike.target));
        return;
    }
    if (link == Link::NotEnough) {
        ki::Refuse(ki::Ability::Iai, ki::Refusal::NotEnough, have, cost);
        Log("%s: a kill by the flash on %llX, but %.2f %s of %.1f: nothing charged, no slow motion%s",
            kName, static_cast<unsigned long long>(strike.target), have, ki::Unit(), cost,
            running ? "; the chain's slow motion runs out as it is (not begun again)" : "");
        return;
    }
    if (link == Link::Paid && !ki::Pay(base, ki::Ability::Iai, cost)) {
        Log("%s: a kill by the flash on %llX: paying %.1f %s FAILED (%.2f): no slow motion", kName,
            static_cast<unsigned long long>(strike.target), cost, ki::Unit(), have);
        return;
    }
    if (!running) {
        g_chainLinks.store(0, std::memory_order_relaxed);
        g_chainFlashes.store(0, std::memory_order_relaxed);
    }
    const int links = g_chainLinks.fetch_add(1, std::memory_order_relaxed) + 1;
    g_chainKills.fetch_add(1, std::memory_order_relaxed);
    g_slowAt.store(now, std::memory_order_relaxed);
    float left = have;
    ki::Read(base, &left);
    char paid[96];
    if (link == Link::Free) {
        std::snprintf(paid, sizeof(paid), "free (%s)", free ? "ki.txt free" : "cost iai 0");
    } else {
        std::snprintf(paid, sizeof(paid), "%.1f %s paid (%.2f -> %.2f)", cost, ki::Unit(), have, left);
    }
    Log("%s: CHAIN link %d: a kill on %llX: %s; the slow motion %s (%.2f for %.1f s, the last %.1f s "
        "back to 1); %s",
        kName, links, static_cast<unsigned long long>(strike.target), paid,
        running ? "begun again" : "STARTS", s.slowDepth, s.slowS, kSlowReturnMs / 1000.0,
        s.chain ? "any fast stroke in it flashes again at the one looked at" : "`chain off`: only draws and pulls flash in it");
}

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

// The census's foes whose dash line was found blocked lately (Iai.h Sight): Choose passes them by.
void MarkWalled(Census* c, uint64_t now) {
    std::lock_guard lock(g_lock);
    for (int i = 0; i < c->n; ++i) c->foes[i].walled = g_sight.Of(c->who[i], now) == Line::Walled;
}

// Asks RealHit's camera update for the lines to the first dash candidates (Iai.h SightCandidates).
void PostSight(const Census& c, bool gazeKnown, float gaze, const Settings& s) {
    if (!s.dash) return;
    int picks[kMostTried];
    const int k = SightCandidates(c.foes, c.n, gazeKnown, gaze, s, picks);
    if (k <= 0) return;
    SightAsk ask;
    for (int i = 0; i < k; ++i) ask.who[ask.n++] = c.who[picks[i]];
    std::lock_guard lock(g_lock);
    g_sightAsk = ask;
    g_sightAsked = true;
}

Line SightOf(uintptr_t who, uint64_t now) {
    std::lock_guard lock(g_lock);
    return g_sight.Of(who, now);
}

// ", the line clear" / ", 1 behind a wall passed by, the line not checked yet": for a dash.
void SightWords(const Choice& c, Line line, char* out, size_t size) {
    out[0] = 0;
    if (c.reach != Reach::Dash && !c.walled) return;
    char passed[48] = "";
    if (c.walled) std::snprintf(passed, sizeof(passed), ", %d behind a wall passed by", c.walled);
    std::snprintf(out, size, "%s%s%s", passed, c.reach == Reach::Dash ? ", the line " : "",
                  c.reach == Reach::Dash ? (line == Line::Unknown ? "not checked yet" : LineName(line))
                                         : "");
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
    if (s.on) {
        char pullText[200] = "OFF (`pull off`: only a draw from the scabbard flashes)";
        if (s.pull && s.pullZone > 0.0f) {
            std::snprintf(pullText, sizeof(pullText),
                          "ON: with the katana in hand, a stroke out from within %.0f cm of the hilt's place at "
                          "the hip, at %.0f cm/s within %.2f s of leaving it, %.1f s after the last flash",
                          s.pullZone, s.speed, s.pullTimeMs / 1000.0, s.pullCooldownMs / 1000.0);
        } else if (s.pull) {
            std::snprintf(pullText, sizeof(pullText),
                          "ON, `pull_zone 0`: EVERY stroke at %.0f cm/s in hand, %.1f s after the last flash",
                          s.speed, s.pullCooldownMs / 1000.0);
        }
        Log("%s: iai.txt: the pull in hand %s; a kill pays %.1f %s (ki.txt `cost iai`) and slows the world to "
            "%.2f for %.1f s (`slow_time`), the samurai at real speed%s; less Ki: no charge, no slow motion; "
            "the impact frame %s",
            kName, pullText, ki::Cost(ki::Ability::Iai, kChainCostDefault), ki::Unit(), s.slowDepth, s.slowS,
            s.chain ? ", and in it ANY fast stroke flashes again (the chain)" : "", s.impact ? "ON" : "off");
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
    // The first choice's line not known since (Iai.h WaitForSight): once for each enemy chosen in
    // a grip, so a line that cannot be checked holds the tick back once, never again and again.
    static uint64_t unknownSince = 0;
    static uintptr_t waitWho = 0;
    static bool waitingLast = false;
    const bool on = s.on && s.readyTick && feed.known && feed.onHilt;
    if (!on) {
        cue.Update(now, false, false);
        ready = false;
        gripLogged = false;
        wasOn = false;
        unknownSince = 0;
        waitWho = 0;
        waitingLast = false;
        return;
    }
    const bool fresh = !wasOn;
    wasOn = true;
    // Waiting for a line's answer (the camera update's next image): looked at again sooner.
    constexpr uint64_t kWaitLookMs = 30;
    if (!fresh && now < lastLook + (waitingLast ? kWaitLookMs : kReadyEveryMs)) return;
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
        // 2026-12-18 (bout 390): the dash candidates behind a wall passed by, as the draw does, so
        // the tick names the enemy the draw would strike.
        MarkWalled(census, now);
        PostSight(*census, gazeKnown, gaze, s);
        choice = Choose(census->foes, census->n, gazeKnown, gaze, s);
    }
    const uintptr_t chosen = choice.pick >= 0 ? census->who[choice.pick] : 0;
    const Line line = chosen ? SightOf(chosen, now) : Line::Unknown;
    if (chosen != waitWho) {
        waitWho = chosen;
        unknownSince = 0;
    }
    const bool waiting = gate == Gate::Strike && WaitForSight(choice, line, unknownSince, now);
    if (waiting && !unknownSince) unknownSince = now;
    waitingLast = waiting;
    ready = gate == Gate::Strike && choice.reach != Reach::None && !waiting;
    if (cue.Update(now, true, ready)) {
        xr::TickPulse(kReadyTick);
        char where[96], sight[96];
        ChoiceWords(choice, gazeKnown, where, sizeof(where));
        SightWords(choice, line, sight, sizeof(sight));
        Log("%s: READY: the hand on the hilt, a draw now would %s %llX at %s%s: the tick", kName,
            choice.reach == Reach::Dash ? "dash to" : "cut",
            static_cast<unsigned long long>(census->who[choice.pick]), where, sight);
        gripLogged = true;
    } else if (!ready && !gripLogged && !waiting) {
        gripLogged = true;
        if (gate == Gate::Strike) {
            char nearest[96];
            NearestWords(*census, gazeKnown, gaze, nearest, sizeof(nearest));
            char walls[64] = "";
            if (choice.walled) {
                std::snprintf(walls, sizeof(walls), "; %d looked at behind a wall", choice.walled);
            }
            Log("%s: the hand on the hilt, no tick: nobody looked at within %.1f m (%s%s); a draw "
                "now is an empty flash",
                kName, (s.dash ? s.dashReach : s.reach) / 100.0f, nearest, walls);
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
    float v[3] = {};
    const bool moving = wrist.Add(feed.wrist, feed.dt, feed.known && feed.wristValid, v);
    // The draw's time: from the blade starting to slide out to it coming free. 2026-12-18 (bout
    // 390: draws at 492 and 344 cm/s refused, "out in" 4016 and 1312 ms, the hand resting on the
    // hilt first): the clock starts again while the hand rests (under kRestCmS), so only the
    // pull itself is timed.
    constexpr float kRestCmS = 80.0f;
    const bool sliding = feed.known && feed.sliding;
    const float handSpeed = moving ? std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) : 0.0f;
    if (sliding && (!wasSliding || handSpeed < kRestCmS)) slideAt = now;
    wasSliding = sliding;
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
    g_base.store(base, std::memory_order_relaxed);
    iaifx::ReadBlade();  // the arc's path (IaiFxGame.h), before the draw is decided
    // The hilt's place at the hip (2026-12-18): where the drawing wrist is while it holds the
    // sheathed hilt, the pull's start (Iai.h PullWatch).
    static float hip[3] = {};
    static bool hipKnown = false;
    static bool hipSaid = false;
    if (feed.known && feed.onHilt && feed.wristValid && std::isfinite(feed.wrist[0] + feed.wrist[1] + feed.wrist[2])) {
        std::memcpy(hip, feed.wrist, sizeof(hip));
        if (!hipKnown) {
            Log("%s: the hilt's place at the hip learned (%.0f, %.0f, %.0f cm against the body): a fast "
                "stroke out from within %.0f cm of it, the katana in the hand, is a PULL",
                kName, hip[0], hip[1], hip[2], s.pullZone);
        }
        hipKnown = true;
    }
    Exit exit = watch.Update(in, s);
    // The pull in hand (Iai.h PullWatch): the katana out, a fast stroke out from the hip, or any
    // fast stroke in the chain's slow motion.
    static PullWatch pulls;
    static int swings = 0, refusedPulls = 0;
    static uint64_t swingLogAt = 0;
    PullInput pin;
    pin.now = now;
    pin.held = feed.known && feed.held && !feed.freed;
    pin.drawOpen = watch.open() || exit.decided;
    pin.known = moving;
    pin.hipKnown = hipKnown;
    std::memcpy(pin.wrist, feed.wrist, sizeof(pin.wrist));
    std::memcpy(pin.hip, hip, sizeof(pin.hip));
    std::memcpy(pin.v, v, sizeof(pin.v));
    pin.lastFlashAt = g_lastFlashAt.load(std::memory_order_relaxed);
    pin.chain = ChainOn(now, s);
    const Pull pull = pulls.Update(pin, s);
    const char* trigger = "from the scabbard";
    char pullWords[96] = "";
    if (!exit.decided) {
        if (pull.swing) ++swings;
        if (pull.refused) {
            ++refusedPulls;
            Log("%s: %s by %s at %.0f cm/s (%.0f away from the hip): NOT a flash: %s (%.1f s since the "
                "last)",
                kName, pull.chain ? "a CHAIN stroke" : "a PULL in hand", HandName(feed.side, feed.reverse),
                pull.speed, pull.away, PullWhyName(pull.why), (now - pin.lastFlashAt) / 1000.0);
        }
        if (s.pull && !hipKnown && pull.swing && !hipSaid) {
            hipSaid = true;
            Log("%s: a fast stroke in hand, but the hilt's place at the hip is not known yet (hold the "
                "sheathed hilt once): no pull can start", kName);
        }
        if (now - swingLogAt >= 10000 && (swings || refusedPulls)) {
            swingLogAt = now;
            Log("%s: 10 s: %d fast stroke(s) in hand that were not pulls (not from within %.0f cm of the "
                "hip, or not away from it; plain cuts), %d pull(s) refused",
                kName, swings, s.pullZone, refusedPulls);
            swings = 0;
            refusedPulls = 0;
        }
        if (!pull.fired) {
            return;
        }
        exit.decided = true;
        exit.flash = true;
        exit.why = Why::None;
        exit.speed = pull.speed;
        exit.across = 0.0f;
        exit.pullMs = 0;
        trigger = pull.chain ? "a CHAIN stroke in the slow motion" : "a PULL in hand";
        if (pull.chain) {
            std::snprintf(pullWords, sizeof(pullWords), "%.0f cm/s", pull.speed);
        } else {
            std::snprintf(pullWords, sizeof(pullWords), "%.0f cm/s, %.0f away from the hip, %.0f cm from it %llu ms before",
                          pull.speed, pull.away, pull.fromHip, static_cast<unsigned long long>(pull.outMs));
        }
    }
    const int draw = g_draws.fetch_add(1, std::memory_order_relaxed) + 1;
    const char* hand = HandName(feed.side, feed.reverse);
    char words[192];
    {
        char speedWords[64];
        DescribeExit(exit.speed, exit.across, speedWords, sizeof(speedWords));
        if (pullWords[0]) {
            std::snprintf(words, sizeof(words), "%s: %s", trigger, pullWords);
        } else if (exit.pullMs) {
            std::snprintf(words, sizeof(words), "%s: %s, out in %llu ms", trigger, speedWords,
                          static_cast<unsigned long long>(exit.pullMs));
        } else {
            std::snprintf(words, sizeof(words), "%s: %s", trigger, speedWords);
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
    // 2026-12-18 (bout 390): a dash candidate behind a wall (Iai.h Sight) passed by, and the next
    // best fits given to the dash's start, which tries them in order when its own ray finds a wall.
    MarkWalled(&census, now);
    const Foe* foes = census.foes;
    const uintptr_t* who = census.who;
    const int n = census.n;
    Choice ranked[kMostTried];
    int walledCount = 0;
    const int rankedCount = Rank(foes, n, gazeKnown, gaze, s, ranked, kMostTried, true, &walledCount);
    Choice choice = rankedCount > 0 ? ranked[0] : Choice{};
    choice.walled = walledCount;
    const int pick = choice.pick;
    const float apart = choice.apart;
    if (choice.reach == Reach::None || pick < 0 || !who[pick]) {
        NearestWords(census, gazeKnown, gaze, nearest, sizeof(nearest));
        char dash[96] = "";
        if (s.dash) {
            std::snprintf(dash, sizeof(dash), ", nor within %.1f m and %.0f to %.0f deg (the dash)",
                          s.dashReach / 100.0f, s.dashCone, s.farCone);
        }
        // 2026-12-18 (bout 392: "2 hits get wasted and I can't even tell on what": two chain strokes
        // in the slow motion flashed empty at nobody): a CHAIN stroke with no one in reach is a
        // plain swing: no flash, no glint, no sound, nothing spent, the chain's gap not started.
        if (pull.chain && pullWords[0]) {
            Log("%s: draw #%d by %s: a chain stroke with nobody in reach (%d near, %d alive on the flat): a plain "
                "swing, no flash",
                kName, draw, hand, census.listed, n);
            return;
        }
        // Still a flash to see and feel (2026-12-11): a glint off the blade and a sharp pulse.
        realhit::EmptyFlash();
        xr::CuePulse(0.7f, 50u);
        iaifx::Flash(draw, feed.side, true);  // its ring, the arc and the edge pulse
        g_lastFlashAt.store(now, std::memory_order_relaxed);
        if (pull.chain && pullWords[0]) g_chainFlashes.fetch_add(1, std::memory_order_relaxed);
        Log("%s: draw #%d by %s: an EMPTY flash: %s: nobody looked at within %.1f m (%.0f deg)%s "
            "(%d near, %d alive on the flat, %d too high or low, %d not strikable now, %d looked at "
            "behind a wall%s); %s: the glint and the pulse only, no cooldown spent",
            kName, draw, hand, words, s.reach / 100.0f, s.cone, dash, census.listed, n,
            census.high, census.unstrikable, choice.walled,
            gazeKnown ? "" : "; the gaze not known: any way", nearest);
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
    for (int i = 1; i < rankedCount && strike.nexts < kMostTried - 1; ++i) {
        if (!who[ranked[i].pick]) continue;
        Strike::Next& x = strike.next[strike.nexts++];
        x.target = who[ranked[i].pick];
        x.apart = ranked[i].apart;
        x.aim = ranked[i].aim;
        x.dash = ranked[i].reach == Reach::Dash;
        x.attacking = foes[ranked[i].pick].attacking;
    }
    char sight[96];
    SightWords(choice, SightOf(strike.target, now), sight, sizeof(sight));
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
        "%.0f%s%s; %d more in line): %s; cooldown %.1f s, %s",
        kName, draw, hand, words, static_cast<unsigned long long>(strike.target), apart / 100.0f,
        strike.aim, gazeKnown ? "" : ", the gaze not known", choice.cone,
        strike.attacking ? ", his attack coming" : "", sight, strike.nexts,
        strike.dash ? ReachName(Reach::Dash) : StrikeKindName(s.strike), s.cooldownMs / 1000.0,
        cost);
    iaifx::Flash(draw, feed.side, false);  // its ring, the arc and the edge pulse (the cut's: RealHit)
    g_lastFlashAt.store(now, std::memory_order_relaxed);
    if (pull.chain && pullWords[0]) g_chainFlashes.fetch_add(1, std::memory_order_relaxed);
}

bool TakeStrike(Strike* out) {
    std::lock_guard lock(g_lock);
    if (!g_strikeWaiting) return false;
    g_strikeWaiting = false;
    *out = g_strike;
    return true;
}

bool TakeSightAsk(SightAsk* out) {
    std::lock_guard lock(g_lock);
    if (!g_sightAsked) return false;
    g_sightAsked = false;
    *out = g_sightAsk;
    return true;
}

void NoteSight(uintptr_t who, bool walled, float apart, float wallAt, uint64_t now) {
    // A change of an enemy's line is logged (at most every 500 ms; the rest counted), and every
    // 10 s while lines are checked, how many and how many were walled.
    static uint64_t lastChangeLog = 0, summaryAt = 0;
    static int checks = 0, walls = 0, unlogged = 0;
    Line was = Line::Unknown;
    bool logChange = false, logSummary = false;
    int sumChecks = 0, sumWalls = 0, sumUnlogged = 0;
    uint64_t sumMs = 0;
    {
        std::lock_guard lock(g_lock);
        was = g_sight.Note(who, walled, now);
        ++checks;
        if (walled) ++walls;
        const Line is = walled ? Line::Walled : Line::Clear;
        if (was != is && (walled || was == Line::Walled)) {
            if (now >= lastChangeLog + 500) {
                lastChangeLog = now;
                logChange = true;
            } else {
                ++unlogged;
            }
        }
        if (!summaryAt) summaryAt = now;
        if (now >= summaryAt + 10000) {
            logSummary = true;
            sumChecks = checks;
            sumWalls = walls;
            sumUnlogged = unlogged;
            sumMs = now - summaryAt;
            checks = walls = unlogged = 0;
            summaryAt = now;
        }
    }
    if (logChange) {
        if (walled) {
            Log("%s: the dash's line to %llX, %.1f m away: a WALL between (%.1f m out): passed by "
                "while it stays so",
                kName, static_cast<unsigned long long>(who), apart / 100.0f, wallAt / 100.0f);
        } else {
            Log("%s: the dash's line to %llX, %.1f m away: clear again", kName,
                static_cast<unsigned long long>(who), apart / 100.0f);
        }
    }
    if (logSummary) {
        Log("%s: %.0f s: %d dash line(s) checked, %d with a wall between (%d change(s) not logged)",
            kName, sumMs / 1000.0, sumChecks, sumWalls, sumUnlogged);
    }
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
    // 2026-12-18: a kill pays its Ki and slows the world (the chain); a cut that did not kill
    // costs nothing and slows nothing.
    if (landed && killed) {
        ChainKill(strike);
    } else if (landed) {
        Log("%s: the flash's cut on %llX did not kill: nothing charged, no slow motion", kName,
            static_cast<unsigned long long>(strike.target));
    }
    Log("%s: %s%s; %d flash(es) this start: %d own cut(s), %d dash cut(s), %d counter(s) "
        "started, %d landed, %d fallback hit(s), %d kill(s)",
        kName, RouteName(route), refunded ? " (the cooldown given back)" : "",
        g_flashes.load(std::memory_order_relaxed), g_owns.load(std::memory_order_relaxed),
        g_dashes.load(std::memory_order_relaxed),
        g_counters.load(std::memory_order_relaxed),
        g_landed.load(std::memory_order_relaxed), g_fallbacks.load(std::memory_order_relaxed),
        g_kills.load(std::memory_order_relaxed));
}

void ChallengeGrant(uint64_t windowMs) {
    if (ki::GrantSlot(1.0f, "the challenge, for the Iai Flash's chain")) {
        g_grantAt.store(GetTickCount64(), std::memory_order_relaxed);
        g_grantWindowMs.store(windowMs ? windowMs : 30000, std::memory_order_relaxed);
        Log("%s: the challenge's slot is out: draw or pull at the enemies coming; it goes back when the "
            "chain's slow motion is over, or with no kill by a flash within %.0f s",
            kName, g_grantWindowMs.load(std::memory_order_relaxed) / 1000.0);
    }
}

void ChainTick(uint64_t now) {
    static float was = 1.0f;
    static uint64_t slowedAt = 0;
    const uint64_t at = g_slowAt.load(std::memory_order_relaxed);
    // The challenge's slot unused: back after its window with no chain begun since.
    const uint64_t grant = g_grantAt.load(std::memory_order_relaxed);
    if (grant && at < grant && now > grant + g_grantWindowMs.load(std::memory_order_relaxed)) {
        g_grantAt.store(0, std::memory_order_relaxed);
        char why[64];
        std::snprintf(why, sizeof(why), "no kill by a flash within %.0f s",
                      g_grantWindowMs.load(std::memory_order_relaxed) / 1000.0);
        ki::EndGrant(why);
    }
    const Settings s = Current();
    const float scale = at && now >= at ? SlowScale(now - at, s.slowS, s.slowDepth) : 1.0f;
    if (scale == 1.0f && was == 1.0f) return;
    clockslot::WantIai(scale);
    if (was == 1.0f) {
        slowedAt = now;
        Log("%s: the slow motion: the world at %.2f, the samurai at real speed", kName, scale);
    } else if (scale == 1.0f) {
        g_slowAt.store(0, std::memory_order_relaxed);
        Log("%s: the slow motion ENDS after %llu ms: the chain had %d paid kill(s) and %d chain stroke "
            "flash(es); real time",
            kName, static_cast<unsigned long long>(now - slowedAt), g_chainLinks.load(std::memory_order_relaxed),
            g_chainFlashes.load(std::memory_order_relaxed));
        ChainEnded(at);
    }
    was = scale;
}

}  // namespace tsv::iai
