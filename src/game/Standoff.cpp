#include "game/Standoff.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/CutsceneSkipGame.h"
#include "game/GameMove.h"
#include "game/GameSound.h"
#include "game/RealHit.h"
#include "game/SlowMotion.h"
#include "game/StandoffChain.h"
#include "game/StandoffDash.h"
#include "game/StandoffGhost.h"
#include "game/StandoffInput.h"
#include "game/StandoffKick.h"
#include "game/StandoffWatch.h"
#include "debug/AllFoes.h"
#include "debug/DebugTools.h"
#include "xr/HeadTracking.h"
#include "xr/ViGEmGamepad.h"

namespace tsv::standoff {
namespace {

// Y is held this long from each image that asks for it. The pose job renews it at 72 images
// a second or more; if it stops (a menu, a load), Y goes up on its own a moment later rather
// than staying down for good.
constexpr unsigned kLeaseMs = 250;
// Flags older than this are not believed: the pose job stopped calling Drive.
constexpr uint64_t kStaleMs = 200;
// If the helper's phase can be read but has never been -1 after this long, the reading of
// it is in doubt (a TODO for the bout: docs/STANDOFF-STATUS.md).
constexpr uint64_t kNeverIdleMs = 30000;

std::atomic<bool> g_on{false};
std::atomic<uint32_t> g_phases{kAllPhases};
std::atomic<bool> g_freeze{false};
std::atomic<bool> g_body{false};
std::atomic<uint64_t> g_tick{0};
std::atomic<bool> g_firstPerson{true};
std::atomic<bool> g_anyStart{false};
std::atomic<bool> g_view{false};  // KeepView, for the camera's thread
std::atomic<bool> g_stickStart{false};
std::atomic<bool> g_chainTap{true};
std::atomic<int> g_chainMost{kChainMostDefault};
std::atomic<bool> g_slowOnly{false};
std::atomic<bool> g_chainDash{true};
std::atomic<float> g_dismember{kDismemberDefault};
std::atomic<bool> g_dashOn{false};  // DashChainOn
std::atomic<bool> g_ghostOn{true};    // standoffs.txt without "noghost"
std::atomic<bool> g_ghostLive{false}; // GhostOn
std::atomic<bool> g_ghostStruck{false};  // the ghost's kick or draw-cut came (OwnRules)
std::atomic<float> g_ghostRange{kGhostRangeDefault};  // standoffs.txt "ghost range", cm
// standoffs.txt "strike own|game" (own by default since 2026-12-06): the draw-cut and every
// chained strike are the mod's own dash and hit (OwnRules), or the game's standoff strike.
std::atomic<bool> g_strikeOwn{true};
// The thumb's start found that the game would refuse (StandoffGhost.h RefusedAtStart): the
// ghost begins on Drive's next image. The pose job's own (ThumbRest and Drive, one lock).
GhostWhy g_ghostBegin = GhostWhy::None;
// TakeChainStrike: the pose job's strike, for RealHit's camera update.
std::mutex g_strikeLock;
ChainStrike g_strike;
bool g_strikePending = false;
std::atomic<uint64_t> g_kickWindow{kKickWindowDefaultMs};
std::atomic<float> g_slowScale{kSlowDefault};
std::atomic<uint64_t> g_cutWait{kCutWaitDefaultMs};
std::atomic<bool> g_kickGraded{false};
constexpr bool kTelegraphHaptics = false;  // the standoff's step and attack buzzes
// The view's turn to the first enemy during the walk-up, and the hold once settled (StandoffInput.h).
std::atomic<float> g_turnLeft{0.0f};
std::atomic<bool> g_walkUp{false};
std::atomic<bool> g_settled{false};
// The opponent: the first enemy found at the thumb's start (its place from Jin then, and the
// gaze then), for the turn and the tell. The pose job's own.
uintptr_t g_opponent = 0;
float g_opponentAt[2] = {};
float g_opponentGaze = 0.0f;
bool g_opponentGazeKnown = false;
uint64_t g_startTick = 0;
constexpr uintptr_t kMeleeComp = 0x9C8;  // person: his melee component
constexpr uintptr_t kMoveState = 0x500;  // in it: his move's phase, -1 none (GameMove.h)
std::atomic<bool> g_kickPush{false};   // TakeKickPush, for the next image's draw by hand
std::atomic<bool> g_kickArmed{false};  // KickTakesL3, for the pad's thread
// The pose job's own (ThumbRest and Drive both run in DriveDraw, under its lock).
Starter g_starter;
RestBeat g_beat;
bool g_running = false;
std::atomic<bool> g_runningAny{false};  // Running, for any thread
// The cue's attackers are counted this often while a standoff runs (the roster is not free).
constexpr uint64_t kCueEveryMs = 100;
constexpr int kMostFoes = 48;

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

int Clock(uintptr_t base) {
    int now = 0;
    ReadValue(base + kGameClock, &now);
    return now;
}

long long JinAction(uintptr_t base) {
    uintptr_t jin = 0;
    uint32_t action = 0;
    return ReadValue(base + kLocalHero, &jin) && jin &&
                   ReadValue(jin + gamemove::kJinAction, &action)
               ? static_cast<long long>(action)
               : -1LL;
}

bool Fresh() {
    const uint64_t at = g_tick.load(std::memory_order_relaxed);
    return at != 0 && GetTickCount64() - at <= kStaleMs;
}

// Every living enemy near Jin, aware or not (debugtools::AllFoesNear, AllFoes.h), as the dash
// chain's targets: those not too far above or below for a dash on the flat.
int DashFoes(DashFoe* foes, int most, debugtools::FoeCount* count) {
    static debugtools::NearFoe listed[kMostFoes];
    const int n = debugtools::AllFoesNear(listed, kMostFoes, allfoes::kDefaultRadius, count);
    int k = 0;
    for (int i = 0; i < n && k < most; ++i) {
        if (allfoes::Dashable(listed[i].dz)) {
            foes[k].who = listed[i].who;
            foes[k].dx = listed[i].dx;
            foes[k].dy = listed[i].dy;
            ++k;
        }
    }
    return k;
}

// "3 near (1 aware, 2 unaware; 47 in the world)" for the log.
void FoeWords(int dashable, const debugtools::FoeCount& c, char* out, size_t size) {
    if (c.hooked) {
        std::snprintf(out, size, "%d near, %d of them for a dash (%d aware, %d unaware; %d characters "
                      "in the world, %d in the census)",
                      c.listed, dashable, c.aware, c.unaware, c.world, c.roster);
    } else {
        std::snprintf(out, size, "%d near, %d of them for a dash (the census only: %d in it; the "
                      "world's hooks are not in)",
                      c.listed, dashable, c.roster);
    }
}

}  // namespace

void SetVr(bool exists, const std::string& text) {
    const Config c = ParseConfig(exists, text);
    const bool was = g_on.exchange(c.on, std::memory_order_relaxed);
    const uint32_t phasesWas = g_phases.exchange(c.phases, std::memory_order_relaxed);
    const bool firstWas = g_firstPerson.exchange(c.firstPerson, std::memory_order_relaxed);
    const bool anyWas = g_anyStart.exchange(c.anyStart, std::memory_order_relaxed);
    const bool stickWas = g_stickStart.exchange(c.stickStart, std::memory_order_relaxed);
    const bool tapWas = g_chainTap.exchange(c.chainTap, std::memory_order_relaxed);
    const int mostWas = g_chainMost.exchange(c.chainMost, std::memory_order_relaxed);
    const bool slowWas = g_slowOnly.exchange(c.slowOnly, std::memory_order_relaxed);
    const bool dashWas = g_chainDash.exchange(c.chainDash, std::memory_order_relaxed);
    const float dismemberWas = g_dismember.exchange(c.dismember, std::memory_order_relaxed);
    const bool ghostWas = g_ghostOn.exchange(c.ghost, std::memory_order_relaxed);
    const float rangeWas = g_ghostRange.exchange(c.ghostRangeCm, std::memory_order_relaxed);
    const uint64_t windowWas = g_kickWindow.exchange(c.kickWindowMs, std::memory_order_relaxed);
    const float scaleWas = g_slowScale.exchange(c.slow, std::memory_order_relaxed);
    const uint64_t cutWaitWas = g_cutWait.exchange(c.cutWaitMs, std::memory_order_relaxed);
    const bool ownWas = g_strikeOwn.exchange(c.strikeOwn, std::memory_order_relaxed);
    g_kickGraded.store(c.graded, std::memory_order_relaxed);
    if (was != c.on ||
        (c.on && (phasesWas != c.phases || firstWas != c.firstPerson || anyWas != c.anyStart ||
                  stickWas != c.stickStart || tapWas != c.chainTap || mostWas != c.chainMost ||
                  slowWas != c.slowOnly || windowWas != c.kickWindowMs || scaleWas != c.slow ||
                  cutWaitWas != c.cutWaitMs || dashWas != c.chainDash ||
                  dismemberWas != c.dismember || ghostWas != c.ghost || ownWas != c.strikeOwn ||
                  rangeWas != c.ghostRangeCm))) {
        char list[32];
        PhaseList(c.phases, list, sizeof(list));
        Log("standoff: standoffs.txt: start with the thumb on the thumb rest, hold the hilt, "
            "release with a draw-cut, then chain with swings: %s (the wait is phase %s of "
            "CStandoffHelper +0x%llX; the view %s; the start %s, by %s; the chain: up to %d, %s%s)",
            c.on ? "ON" : "off", list, static_cast<unsigned long long>(kHelper),
            c.firstPerson ? "in Jin's eyes" : "on the screen",
            c.anyStart ? "on any thumb beat (any)" : "facing enemies who allow it",
            c.stickStart ? "the left stick's touch (stick)" : "the thumb rest (the stick's touch without one)",
            c.chainMost,
            c.chainDash || c.strikeOwn
                ? "each hard swing a dash strike to the next nearest enemy (the dash chain)"
            : c.chainTap ? "a swing taps Y (gamechain)" : "hold and release Y (gamechain hold)",
            c.slowOnly ? ", only in the game's slow motion (slowonly)" : "");
        Log("standoff: standoffs.txt: the kick (L3 or the left stick pushed up, the scabbard "
            "held): perfect within %llu ms of the enemy's attack (kick window), then time x%.2f "
            "(slow) for the draw-cut, up to %.1f s (cut wait); the chain only after a perfect kill",
            static_cast<unsigned long long>(c.kickWindowMs), c.slow, c.cutWaitMs / 1000.0);
        Log("standoff: the strike is %s",
            c.strikeOwn
                ? "the mod's own (strike own): the draw-cut keeps Y held and is the mod's own dash "
                  "and hit, Jin keeps his body, as every chained strike after it; no game move, "
                  "finisher, pair or LB for the game while a standoff or its chain runs (the "
                  "game's slow time, kick and cut wait stay; strike game brings the game's strike "
                  "back)"
                : "the game's (strike game): the draw-cut lets Y go for the game's standoff "
                  "strike, which has Jin's body");
        if (c.chainDash || c.strikeOwn) {
            Log("standoff chain: up to %d dash strikes after a perfect kill (chain), each to the "
                "next nearest living enemy within %.0f m in front (+-90 deg), %.0f ms each, the "
                "chain closing %.0f s after its last strike; dismember chance %.2f (dismember)",
                c.chainMost, kDashReach / 100.0f, static_cast<double>(kDashStrikeMs),
                kDashIdleMs / 1000.0, c.dismember);
        }
        Log("standoff: the GHOST standoff %s (when the game refuses: no standoff %llu ms after "
            "D-pad up, or enemies in front who do not allow one, archers and the alerted, or a "
            "fight): the kick (L3) slows time x%.2f free of Resolve, the draw-cut and each hard "
            "swing after it dash-strike the nearest, then the next, enemy, aware or not, up to "
            "%d%s; only on an opponent within %.0f m (ghost range); the game's block and LB stay "
            "Jin's until the kick or the draw-cut; over if the opponent attacks first or after "
            "%.0f s with no kick",
            c.ghost ? "ON" : "off (noghost)", static_cast<unsigned long long>(kGhostAfterMs),
            c.slow, c.chainMost < 1 ? 1 : c.chainMost, c.ghost ? " (noghost turns it off)" : "",
            c.ghostRangeCm / 100.0f, kGhostWaitMs / 1000.0);
    }
}

bool VrOn() { return g_on.load(std::memory_order_relaxed); }

bool FreezeDraw() { return g_freeze.load(std::memory_order_relaxed) && Fresh(); }

bool StrikeHasBody() { return g_body.load(std::memory_order_relaxed) && Fresh(); }

bool TakeKickPush() { return g_kickPush.exchange(false, std::memory_order_relaxed); }

bool KickTakesL3() { return g_kickArmed.load(std::memory_order_relaxed) && Fresh(); }

bool KeepView() { return g_view.load(std::memory_order_relaxed) && Fresh(); }

float TakeViewTurn() {
    static uint64_t last = 0;
    const uint64_t now = GetTickCount64();
    const float dt = last && now > last ? static_cast<float>(now - last) / 1000.0f : 0.0f;
    last = now;
    if (!g_walkUp.load(std::memory_order_relaxed) || !Fresh()) {
        return 0.0f;
    }
    const float left = g_turnLeft.load(std::memory_order_relaxed);
    const float step = TurnStep(left, dt);
    if (step != 0.0f) {
        g_turnLeft.store(left - step, std::memory_order_relaxed);
    }
    return step;
}

bool Settled() { return g_settled.load(std::memory_order_relaxed) && Fresh(); }

namespace {

// The opponent from a list of foes near (AllFoesNear): the nearest in the view's cone within
// kFindFar. Logs what it found, and why not.
bool PickOpponent(const char* when) {
    static debugtools::NearFoe listed[kMostFoes];
    static Foe foes[kMostFoes];
    debugtools::FoeCount counted;
    const int n = debugtools::AllFoesNear(listed, kMostFoes, kFindFar, &counted);
    for (int i = 0; i < n; ++i) {
        foes[i].dx = listed[i].dx;
        foes[i].dy = listed[i].dy;
    }
    float gaze = 0.0f;
    const bool gazeKnown = realhit::Gaze(&gaze);
    const int pick = Opponent(foes, n, gazeKnown, gaze, kFindFar, kFindCone);
    if (pick < 0) {
        Log("standoff: %s: no enemy within %.0f m and %.0f deg of the view (%d near: %d aware, %d "
            "unaware; %d in the census, %d characters in the world%s)",
            when, kFindFar / 100.0f, kFindCone * 57.29578f, n, counted.aware, counted.unaware,
            counted.roster, counted.world, gazeKnown ? "" : "; the gaze not known");
        return false;
    }
    g_opponent = listed[pick].who;
    g_opponentAt[0] = foes[pick].dx;
    g_opponentAt[1] = foes[pick].dy;
    g_opponentGaze = gaze;
    g_opponentGazeKnown = gazeKnown;
    const float cm = std::sqrt(foes[pick].dx * foes[pick].dx + foes[pick].dy * foes[pick].dy);
    Log("standoff: %s: the opponent %llX, %.1f m away, %.0f deg off the view (%s; %d near)", when,
        static_cast<unsigned long long>(g_opponent), cm / 100.0f,
        gazeKnown ? WrapPi(std::atan2(foes[pick].dy, foes[pick].dx) - gaze) * 57.29578f : 0.0f,
        listed[pick].aware ? "in the census" : "not in the census", n);
    return true;
}

}  // namespace

std::atomic<bool> g_everStarted{false};
bool EverStarted() { return g_everStarted.load(std::memory_order_relaxed); }

bool Running() { return g_runningAny.load(std::memory_order_relaxed) && Fresh(); }

bool DashChainOn() { return g_dashOn.load(std::memory_order_relaxed) && Fresh(); }

bool GhostOn() { return g_ghostLive.load(std::memory_order_relaxed) && Fresh(); }

bool OwnRules() {
    // The ghost's rules only from its kick or draw-cut on: before it, the game's block and LB
    // are Jin's (bout 229: a ghost waiting for a kick banned LB while the enemy hit him).
    return OwnRulesHold(g_strikeOwn.load(std::memory_order_relaxed), Running(), DashChainOn(),
                        GhostOn() && g_ghostStruck.load(std::memory_order_relaxed));
}

bool TakeChainStrike(ChainStrike* out) {
    std::lock_guard lock(g_strikeLock);
    if (!g_strikePending) {
        return false;
    }
    g_strikePending = false;
    *out = g_strike;
    return true;
}

bool ThumbRest(bool scabbard, bool stored, bool click) {
    if (!g_on.load(std::memory_order_relaxed)) {
        g_beat = RestBeat();
        return false;
    }
    RestInput rest;
    rest.now = GetTickCount64();
    rest.scabbard = scabbard;
    rest.stored = stored;
    rest.click = click;
    rest.stickOnly = g_stickStart.load(std::memory_order_relaxed);
    xr::LeftThumbSensors(&rest.rest, &rest.stickTouch, &rest.stick);
    const RestOutput beat = g_beat.Update(rest);
    {
        static int byWas = -1;
        if (beat.resting && static_cast<int>(beat.by) != byWas) {
            byWas = static_cast<int>(beat.by);
            Log("standoff: the start reads %s (thumb rest %d, stick touch %d; -1 is not there)",
                ThumbByName(beat.by), rest.rest, rest.stickTouch);
        }
    }
    if (beat.clicked) {
        Log("standoff: the left stick click while the thumb rested: no start for %llu ms (L3 is "
            "the test marker)",
            static_cast<unsigned long long>(kClickBlockMs));
    }
    if (!beat.fire) {
        return false;
    }
    StartInput in;
    in.now = rest.now;
    in.gesture = true;
    in.scabbard = scabbard;
    in.stored = stored;
    in.running = g_running;
    in.anyStart = g_anyStart.load(std::memory_order_relaxed);
    const bool ghostOn = g_ghostOn.load(std::memory_order_relaxed);
    in.ghostAfterMs = ghostOn ? kGhostAfterMs : 0;
    float gaze = 0.0f;
    const bool gazeKnown = realhit::Gaze(&gaze);
    static debugtools::NearFoe listed[kMostFoes];
    static Foe foes[kMostFoes];
    debugtools::FoeCount counted;
    int n = 0;
    // Every enemy near, aware of Jin or not (AllFoes.h): the census alone had nobody in bout
    // 156 with two archers and a brute in front.
    if (scabbard && stored && !g_running && !g_starter.starting() && !g_ghostLive.load()) {
        n = debugtools::AllFoesNear(listed, kMostFoes, allfoes::kDefaultRadius, &counted);
        for (int i = 0; i < n; ++i) {
            foes[i].dx = listed[i].dx;
            foes[i].dy = listed[i].dy;
            foes[i].flagsKnown = listed[i].flagsKnown;
            foes[i].flags = listed[i].flags;
            foes[i].attacking = listed[i].attacking;
        }
        if (gazeKnown) {
            in.ahead = FoesAhead(foes, n, gaze);
        }
    }
    // The ghost's own standoff runs: as a game's would, it answers "a standoff already runs".
    in.running = in.running || g_ghostLive.load(std::memory_order_relaxed);
    const StartOutput out = g_starter.Update(in);
    if (out.pressUp) {
        input::PressDpadUp(kStartPressMs);
        g_beat.Spend();  // one D-pad up a hold: the thumb is lifted before the next
    }
    // The game would refuse (archers, the alerted, a fight): the ghost standoff, no D-pad up.
    const GhostWhy refused = RefusedAtStart(ghostOn, out.why, in.ahead);
    if (refused != GhostWhy::None) {
        g_ghostBegin = refused;
        g_beat.Spend();
    }
    // A repeat of this hold's beat (the player turned with the thumb down) is logged only
    // when its answer changes.
    static StartWhy whyWas = StartWhy::None;
    if (!beat.retry || out.why != whyWas) {
        // The list is every enemy near, aware or not (AllFoes.h, since bout 156); "any" stays
        // for when it is not (the world's hooks not in: the census only).
        char foesSaid[200];
        FoeWords(n, counted, foesSaid, sizeof(foesSaid));
        Log("standoff: thumb rest (%s): %s%s (%d in front, nearest %.0f m, %d without "
            "AllowStandOff; %s%s)",
            ThumbByName(beat.by), StartWhyName(out.why),
            refused != GhostWhy::None ? ": the GHOST standoff instead" : "", in.ahead.count,
            in.ahead.nearest / 100.0f, in.ahead.refused, foesSaid,
            gazeKnown ? "" : ", the gaze not known");
    }
    whyWas = out.why;
    if (out.pressUp || refused != GhostWhy::None) {
        // Who the standoff is with: the view turns to him in the walk-up, and his tell buzzes.
        g_opponent = 0;
        PickOpponent("the start");
    }
    return out.pressUp || refused != GhostWhy::None;
}

void Drive(uintptr_t base, const Hands& hands) {
    static Watch watch;
    static Hold hold;
    static Kick kick;
    static Chain chain;
    static DashChain dash;
    static Ghost ghost;
    static DismemberRoll roll;
    static SwingWatch swings;
    static bool struck = false;  // the first strike's Y went up in this standoff
    static uint64_t firstRead = 0;
    static bool everIdle = false;
    static bool toldNeverIdle = false;
    const uint64_t now = GetTickCount64();
    g_tick.store(now, std::memory_order_relaxed);
    const bool own = g_strikeOwn.load(std::memory_order_relaxed);
    if (!g_on.load(std::memory_order_relaxed) || !base) {
        // Off: nothing of ours may be left held.
        if (hold.step() == Step::Hold || hold.step() == Step::Own) {
            input::ReleaseY(0);
            Log("standoff: standoffs.txt removed while Y was held: Y let go");
        }
        if (kick.slowed()) {
            Log("standoff: time restored (standoffs.txt removed)");
        }
        clockslot::WantStandoff(1.0f);
        kick = Kick();
        g_kickArmed.store(false, std::memory_order_relaxed);
        hold = Hold();
        chain = Chain();
        if (dash.active()) {
            Log("standoff chain: over after %d strike(s): standoffs.txt removed", dash.count());
        }
        dash = DashChain();
        g_dashOn.store(false, std::memory_order_relaxed);
        if (ghost.active()) {
            Log("standoff: the GHOST standoff is over: standoffs.txt removed");
        }
        ghost = Ghost();
        g_ghostLive.store(false, std::memory_order_relaxed);
        g_ghostStruck.store(false, std::memory_order_relaxed);
        g_ghostBegin = GhostWhy::None;
        {
            std::lock_guard lock(g_strikeLock);
            g_strikePending = false;
        }
        swings = SwingWatch();
        struck = false;
        g_starter = Starter();
        g_running = false;
        g_runningAny.store(false, std::memory_order_relaxed);
        g_freeze.store(false, std::memory_order_relaxed);
        g_body.store(false, std::memory_order_relaxed);
        g_view.store(false, std::memory_order_relaxed);
        return;
    }
    int32_t phase = kUnread;
    if (!ReadValue(base + kHelper + kPhase, &phase)) {
        phase = kUnread;
    }
    const uint32_t mask = g_phases.load(std::memory_order_relaxed);
    const Watch::State w = watch.Update(phase, now, mask);
    g_running = w.running;
    g_runningAny.store(w.running, std::memory_order_relaxed);
    {
        StartInput start;
        start.now = now;
        start.running = w.running;
        start.ghostAfterMs = g_ghostOn.load(std::memory_order_relaxed) ? kGhostAfterMs : 0;
        const StartOutput s = g_starter.Update(start);
        if (s.started) {
            Log("standoff: the thumb push started the game's standoff (phase %d)", phase);
        } else if (s.ghost) {
            g_ghostBegin = GhostWhy::NoStart;
        } else if (s.refused) {
            Log("standoff: the game did not start a standoff in %llu ms after D-pad up (phase %d)",
                static_cast<unsigned long long>(kStartWaitMs), phase);
        }
    }

    // TODO (bout): the static reading says the phase is -1 between standoffs. If it is never
    // -1, nothing here ever runs, and the log says so once.
    if (phase != kUnread && firstRead == 0) {
        firstRead = now;
    }
    everIdle = everIdle || phase == kNoStandoff;
    if (!everIdle && !toldNeverIdle && firstRead != 0 && now - firstRead >= kNeverIdleMs) {
        toldNeverIdle = true;
        Log("standoff: TODO the helper's phase has not been -1 in %llu s (now %d): standoffs "
            "cannot start until it is. Check +0x%llX+0x%llX with standoff_probe.txt",
            static_cast<unsigned long long>(kNeverIdleMs / 1000), phase,
            static_cast<unsigned long long>(kHelper), static_cast<unsigned long long>(kPhase));
    }

    const int clock = Clock(base);
    if (w.started) {
        g_everStarted.store(true, std::memory_order_relaxed);
        Log("standoff: START, phase %d, clock %d, Jin's action %lld, sword %s%s", phase, clock,
            JinAction(base),
            !hands.known ? "not known" : hands.held ? "in his hand" : hands.stored ? "in the scabbard" : "elsewhere",
            hands.handle ? ", the right hand on the hilt" : "");
    } else if (w.phaseChanged && w.running) {
        Log("standoff: phase %d (%s), clock %d, Jin's action %lld, %s", phase,
            w.waiting ? "the wait" : "not the wait", clock, JinAction(base), StepName(hold.step()));
    }
    if (w.stuck) {
        Log("standoff: TODO the phase stayed %d for %llu s: taken as stuck, not a standoff, until "
            "it is -1 again",
            phase, static_cast<unsigned long long>(kLongestMs / 1000));
    }
    if (w.ended) {
        Log("standoff: END (phase %d), clock %d, Jin's action %lld", phase, clock, JinAction(base));
    }

    // The view (StandoffInput.h, bout 227): turned to the opponent during the walk-up only;
    // once settled, held (no auto-centre, the eye anchor held: CameraProbe.cpp).
    {
        static int retries = 0;
        static bool turned = false;
        if (w.started) {
            g_startTick = now;
            g_walkUp.store(true, std::memory_order_relaxed);
            g_turnLeft.store(0.0f, std::memory_order_relaxed);
            retries = 0;
            turned = false;
        }
        const bool settled = Settled(w.running, phase, now - g_startTick);
        if (w.running && !settled && !turned) {
            if (!g_opponent && retries < 4 && (w.started || (now - g_startTick) / 400 >= static_cast<uint64_t>(retries))) {
                ++retries;
                PickOpponent("the walk-up");
            }
            if (g_opponent) {
                turned = true;
                const float turn =
                    g_opponentGazeKnown ? TurnToward(g_opponentGaze, g_opponentAt[0], g_opponentAt[1])
                                        : 0.0f;
                g_turnLeft.store(turn, std::memory_order_relaxed);
                Log("standoff: the walk-up: the view turns %.0f deg to the opponent %llX (at most "
                    "%.0f deg a second)%s",
                    turn * 57.29578f, static_cast<unsigned long long>(g_opponent),
                    kTurnRate * 57.29578f,
                    g_opponentGazeKnown ? (turn == 0.0f ? ": already in front" : "")
                                        : ": the gaze was not known, no turn");
            }
        }
        const bool wasSettled = g_settled.exchange(settled, std::memory_order_relaxed);
        if (settled && !wasSettled) {
            const float left = g_turnLeft.exchange(0.0f, std::memory_order_relaxed);
            g_walkUp.store(false, std::memory_order_relaxed);
            Log("standoff: settled (phase %d, %llu ms after the start): the view holds (no "
                "auto-centre, the eye anchor held) until the strike or the end%s",
                phase, static_cast<unsigned long long>(now - g_startTick),
                std::fabs(left) > 0.01f ? "; the rest of the walk-up's turn dropped" : "");
        }
        if (!w.running) {
            g_walkUp.store(false, std::memory_order_relaxed);
            g_turnLeft.store(0.0f, std::memory_order_relaxed);
            if (w.ended) {
                g_opponent = 0;
            }
        }
    }

    // The chain's swings are watched all the time, so their speed is known when it opens.
    float forward[2] = {0.0f, 0.0f};
    {
        float gaze = 0.0f;
        if (realhit::Gaze(&gaze)) {
            forward[0] = std::cos(gaze);
            forward[1] = std::sin(gaze);
        }
    }
    const SwingSeen swing = swings.Update(now, hands.at, hands.tracked, forward);
    const bool chainTap = g_chainTap.load(std::memory_order_relaxed);

    Input in;
    in.now = now;
    in.running = w.running;
    // With the chain by swings, the first strike is Hold's only: after it, Y is not held again
    // in this standoff (a held Y then would be a press the game never asked for). With "hold",
    // Y is held again only after a perfect kick's kill: the chain follows only that one.
    // With `strike own` Y is never held again after the draw-cut, but the mod's own strike keeps
    // it held while the game's wait lasts (Hold's Own: a Y up then is the game's strike).
    const bool holdAgain = !own && !chainTap && kick.perfect();
    in.waiting = w.waiting && (!struck || holdAgain || hold.step() == Step::Own);
    in.own = own;
    // The kick's design: Y is held from the start of the wait, whatever the right hand does,
    // and the hilt stays seated (no push of the thumb) until the kick.
    in.fromStart = true;
    in.stored = hands.known && hands.stored;
    in.handle = hands.known && hands.stored && hands.handle;
    in.held = hands.known && hands.held;
    in.pull = hands.pull;
    in.handSpeed = hands.handSpeed;
    in.tipSpeed = in.held ? realhit::TipSpeed() : -1.0f;
    // The right hand at the hilt with no grip, then drawn away (StandoffInput.h TouchDraw).
    {
        static TouchDraw touch;
        static bool readyWas = false;
        const bool watch = w.running && hands.known && hands.stored && !hands.handle;
        in.touchDraw = touch.Update(now, watch ? hands.reach : -1.0f, hands.handSpeed,
                                    watch && hands.tracked);
        in.touchSpeed = touch.rate();
        in.touchTravel = touch.travel();
        if (touch.ready() && !readyWas) {
            Log("standoff: the right hand rests at the hilt (%.0f cm, no grip): a draw away from it "
                "is the draw-cut",
                hands.reach);
        }
        readyWas = touch.ready();
        if (in.touchDraw) {
            Log("standoff: the right hand drew away from the hilt at %.0f cm/s, %.0f cm (no grip): "
                "the draw-cut",
                in.touchSpeed, in.touchTravel);
        }
    }
    const Output out = hold.Update(in);
    if (out.holdY) {
        input::HoldY(kLeaseMs);
    }
    if (out.letGoY) {
        input::ReleaseY(static_cast<unsigned>(kReleaseUpMs));
    }
    const bool released = out.event == Event::Release;
    const bool ownRelease = released && out.own;  // the mod's own strike, Y still held
    if (released) {
        struck = true;
        swings.Disarm();  // the draw-cut itself is not the chain's first swing
    }

    // The cues: the attackers in Jin's ring, counted 10 times a second while it runs. The hard
    // pulse is also the kick's clock: the enemy's attack began.
    bool attackNow = false;
    int attackers = 0;
    {
        static Cue cue;
        static int counted = 0;
        static uint64_t countedAt = 0;
        if (!w.running) {
            counted = 0;
        } else if (now - countedAt >= kCueEveryMs) {
            countedAt = now;
            static debugtools::NearFoe listed[kMostFoes];
            int everyone = 0;
            const int n = debugtools::NearFoes(listed, kMostFoes, &everyone);
            counted = 0;
            for (int i = 0; i < n; ++i) {
                counted += listed[i].attacking ? 1 : 0;
            }
        }
        attackers = counted;
        const CueOut c = cue.Update(w.running, w.phaseChanged, attackers);
        // The opponent's attack tell (bout 227: the census had nobody, so no cue came, and the
        // enemy struck first): his melee move starting, or the census's attackers. A buzz in
        // the standoff's wait (the owner, 2026-12-07), though telegraphs are off elsewhere.
        static TellWatch tell;
        if (!w.running) {
            tell.Reset();
        } else {
            int32_t move = -1;
            uintptr_t comp = 0;
            const bool read = g_opponent && ReadValue(g_opponent + kMeleeComp, &comp) &&
                              comp >= 0x10000 && ReadValue(comp + kMoveState, &move);
            const bool byMove = read && tell.Update(now, move);
            const bool byCensus = !byMove && c.attack && tell.Fire(now);
            if ((byMove || byCensus) && hold.step() == Step::Hold) {
                xr::CuePulse(0.8f, 140);
                Log("standoff: TELL: %s: a buzz (phase %d for %llu ms, clock %d)",
                    byMove ? "the opponent's attack begins (his move starts)"
                           : "an enemy in Jin's ring attacks",
                    phase, static_cast<unsigned long long>(w.sincePhase), clock);
            }
        }
        if (c.strength > 0.0f) {
            // No telegraphs in VR (the owner, 2026-12-04: "take all telegraphs out ... guess where
            // the enemy's going to swing from"): the attack is still noted, but never buzzed.
            if (kTelegraphHaptics) xr::CuePulse(c.strength, c.ms, haptics::Category::Telegraph);
            if (c.attack) {
                attackNow = true;
                Log("standoff: cue: an enemy attacks (%d in Jin's ring), phase %d for %llu ms, %s, "
                    "clock %d",
                    attackers, phase, static_cast<unsigned long long>(w.sincePhase),
                    StepName(hold.step()), clock);
            }
        }
    }

    // The kick (StandoffKick.h): L3 or a firm push up, the scabbard held, in the wait.
    KickInput ki;
    ki.now = now;
    ki.running = w.running;
    ki.waiting = hold.step() == Step::Hold && !struck;
    ki.scabbard = hands.scabbard && hands.known && hands.stored;
    ki.click = hands.click;
    ki.stickUp = hands.stickUp;
    ki.attack = attackNow;
    ki.attackers = attackers;
    ki.released = released;
    ki.strikeOver = out.event == Event::StrikeEnd;
    ki.windowMs = g_kickWindow.load(std::memory_order_relaxed);
    ki.slow = g_slowScale.load(std::memory_order_relaxed);
    ki.cutWaitMs = g_cutWait.load(std::memory_order_relaxed);
    ki.graded = g_kickGraded.load(std::memory_order_relaxed);
    g_kickArmed.store(kick.armed(ki), std::memory_order_relaxed);
    const KickOutput ko = kick.Update(ki);
    if (ko.kicked) {
        g_kickPush.store(true, std::memory_order_relaxed);  // the hilt comes up
        char since[48] = "no attack yet";
        if (ko.sinceAttack) {
            std::snprintf(since, sizeof(since), "%llu ms after the attack began",
                          static_cast<unsigned long long>(ko.sinceAttack));
        }
        Log("standoff: KICK (%s) by %s, %s (window %llu ms, %d in Jin's ring), phase %d, "
            "clock %d%s",
            KickGradeName(ko.grade), ko.byStick ? "the left stick pushed up" : "L3", since,
            static_cast<unsigned long long>(ki.windowMs), attackers, phase, clock,
            !ko.letGoY ? ""
            : own      ? ": no slow time, Y stays held (strike own: the game judges nothing; the "
                         "draw-cut is a plain strike, no chain)"
                       : ": Y released at once, the game judges it");
    }
    if (ko.letGoY && !own) {
        const uint64_t heldMs = hold.LetGo(now);
        input::ReleaseY(static_cast<unsigned>(kReleaseUpMs));
        struck = true;
        swings.Disarm();
        Log("standoff: Y up after %llu ms held: the %s kick's strike",
            static_cast<unsigned long long>(heldMs), KickGradeName(ko.grade));
    }
    if (ko.slowOn) {
        Log("standoff: slow time x%.2f (the kick), Y stays held: draw-cut within %.1f s",
            ki.slow, ki.cutWaitMs / 1000.0);
    }
    if (ko.cut) {
        Log("standoff: DRAW-CUT, %s after %llu ms held, phase %d, clock %d",
            own ? "the mod's own dash and hit (Y stays held)" : "Y released",
            static_cast<unsigned long long>(out.heldMs), phase, clock);
    }
    if (ko.restored != Restore::None) {
        Log("standoff: time restored (%s), phase %d, clock %d", RestoreName(ko.restored), phase,
            clock);
    }
    // The ghost standoff (StandoffGhost.h): the game refused (or would), so the mod's own runs.
    const bool aborting =
        clockslot::CutsceneNow(now) || clockslot::MenuNow(now) || realhit::JinIsDead();
    GhostOutput go;
    {
        static TellWatch ghostTell;  // the opponent's attack while the ghost waits for the kick
        GhostInput gi;
        gi.now = now;
        gi.begin = g_ghostBegin;
        g_ghostBegin = GhostWhy::None;
        gi.on = g_ghostOn.load(std::memory_order_relaxed);
        gi.stored = hands.known && hands.stored;
        gi.scabbard = hands.scabbard;
        gi.held = hands.known && hands.held;
        gi.handSpeed = hands.handSpeed;
        gi.click = hands.click;
        gi.abort = aborting;
        gi.gameStandoff = w.running;
        gi.chainActive = dash.active();
        gi.slow = ki.slow;
        gi.cutWaitMs = ki.cutWaitMs;
        gi.rangeCm = g_ghostRange.load(std::memory_order_relaxed);
        if (gi.begin != GhostWhy::None && g_opponent) {
            gi.opponentCm = std::sqrt(g_opponentAt[0] * g_opponentAt[0] +
                                      g_opponentAt[1] * g_opponentAt[1]);
        }
        if (ghost.kickArmed() && g_opponent) {
            int32_t move = -1;
            uintptr_t comp = 0;
            const bool read = ReadValue(g_opponent + kMeleeComp, &comp) && comp >= 0x10000 &&
                              ReadValue(comp + kMoveState, &move);
            gi.opponentAttacks = read && ghostTell.Update(now, move);
        } else {
            ghostTell.Reset();
        }
        go = ghost.Update(gi);
        const int most = g_chainMost.load(std::memory_order_relaxed);
        switch (go.event) {
            case GhostEvent::Began:
                xr::CuePulse(0.6f, 120);
                Log("standoff: the game refused (%s): the GHOST standoff begins: kick (L3, the "
                    "scabbard held) for the focus, x%.2f free of Resolve, then draw-cut: a dash "
                    "strike to the nearest enemy in front, and each hard swing after it the next, "
                    "up to %d (noghost in standoffs.txt turns it off), clock %d",
                    GhostWhyName(go.why), gi.slow, most < 1 ? 1 : most, clock);
                break;
            case GhostEvent::Kicked:
                g_kickPush.store(true, std::memory_order_relaxed);  // the hilt comes up
                xr::CuePulse(1.0f, 220);
                gamesound::PlayFocusStart();
                Log("standoff: GHOST KICK by L3: time x%.2f (the standoff's slot, free), draw-cut "
                    "within %.1f s",
                    gi.slow, gi.cutWaitMs / 1000.0);
                break;
            case GhostEvent::DrawCut:
                Log("standoff: GHOST DRAW-CUT at %.0f cm/s%s: the first dash strike", gi.handSpeed,
                    go.kickByDrawCut ? " before any kick (time slowed from now)" : "");
                break;
            case GhostEvent::Refused:
                // Distinct from the begin's single 0.6 pulse: a long, weak buzz (no standoff).
                xr::CuePulse(0.25f, 400);
                Log("standoff: the GHOST standoff REFUSED (%s): %s (%.1f m away, ghost range "
                    "%.0f m in standoffs.txt); the game's block and LB stay Jin's, clock %d",
                    GhostWhyName(go.why), GhostRefuseName(go.refused),
                    gi.opponentCm < 0.0f ? -1.0f : gi.opponentCm / 100.0f, gi.rangeCm / 100.0f,
                    clock);
                break;
            case GhostEvent::Ended:
                Log("standoff: the GHOST standoff is over (%s) after %.1f s, clock %d",
                    GhostEndName(go.end), (now - ghost.beganAt()) / 1000.0, clock);
                gamesound::PlayFocusEnd();
                break;
            case GhostEvent::None:
                break;
        }
        g_ghostLive.store(ghost.active(), std::memory_order_relaxed);
        g_ghostStruck.store(ghost.struck(), std::memory_order_relaxed);
        if (ghost.kickArmed()) {
            g_kickArmed.store(true, std::memory_order_relaxed);  // L3 is the ghost's kick
        }
    }

    // The dash chain (StandoffDash.h): after the perfect kick's kill, each hard swing dashes to
    // the next nearest enemy. It outlives the game's standoff, and keeps the time slowed. The
    // ghost's draw-cut opens it at once and is its first strike.
    // With `strike own` the game's standoff's draw-cut opens it the same way (Y stays held): its
    // first strike is the draw-cut's own dash and hit, the chain after a perfect kick only.
    const bool chainDash = g_chainDash.load(std::memory_order_relaxed) || own;
    {
        static int ownMost = 0;  // `strike own`: the draw-cut's strikes in all, while they run
        DashInput di;
        di.now = now;
        di.released = released && !own && chainDash && kick.perfect();
        di.gameBody = out.gameBody;
        di.abort = aborting;
        di.most = g_chainMost.load(std::memory_order_relaxed);
        di.swing = swing;
        di.open = go.strike || ownRelease;
        di.force = go.strike || ownRelease;
        if (ownRelease) {
            ownMost = OwnStrikesMost(kick.perfect(), di.most);
        } else if (!dash.active()) {
            ownMost = 0;
        }
        if (ownMost > 0) {
            di.most = ownMost;
        }
        if (go.strike && di.most < 1) {
            di.most = 1;  // "chain 0": the ghost's draw-cut alone
        }
        // One hit kills on a perfect standoff: the kick, then the draw-cut (the game's standoff
        // or the ghost's); a draw-cut before any kick is a plain strike.
        const bool oneHitNow = (ownRelease && kick.perfect()) || (go.strike && !go.kickByDrawCut);
        const char* drawCutName = ownRelease ? "the draw-cut" : "the ghost's draw-cut";
        static DashFoe foes[kMostFoes];
        int living = 0;
        debugtools::FoeCount counted;
        float heading = 0.0f;
        const bool headingKnown = realhit::Gaze(&heading);
        if (dash.WantsTarget(now, swing, di.most, di.force)) {
            // Every enemy near, aware of Jin or not (AllFoes.h), archers too.
            living = DashFoes(foes, kMostFoes, &counted);
            float apart = 0.0f;
            const bool fresh = !dash.active();  // a new chain: nobody struck yet
            const int pick = PickNext(foes, living, headingKnown, heading, kDashReach,
                                      fresh ? nullptr : dash.struck(),
                                      fresh ? 0 : dash.struckCount(), &apart);
            if (pick >= 0) {
                di.target = foes[pick].who;
                di.apart = apart;
            }
        }
        char foesSaid[200];
        FoeWords(living, counted, foesSaid, sizeof(foesSaid));
        const DashOutput dout = dash.Update(di);
        switch (dout.event) {
        case DashEvent::Armed: {
            const uint32_t seed = static_cast<uint32_t>(now * 2654435761ULL) | 1u;
            roll.Seed(seed);
            Log("standoff chain: ARMED by the perfect kick's kill: up to %d dash strikes (the "
                "game's one-by-one chain is not asked for: no Y taps), the time stays x%.2f; "
                "dismember roll seeded %08X",
                di.most, ki.slow, seed);
            break;
        }
        case DashEvent::Opened:
            Log("standoff chain: OPEN: each hard swing (%.0f cm/s, a cut) dashes to the next "
                "nearest enemy within %.0f m in front, phase %d, clock %d",
                kChainHand, kDashReach / 100.0f, phase, clock);
            break;
        case DashEvent::Strike: {
            ChainStrike strike;
            strike.target = dout.target;
            strike.number = dout.count;
            strike.most = di.most;
            strike.apart = dout.apart;
            strike.chance = g_dismember.load(std::memory_order_relaxed);
            strike.dismember = roll.Roll(strike.chance, &strike.drawn);
            strike.drawCut = di.force;
            strike.oneHit = di.force && oneHitNow;
            {
                std::lock_guard lock(g_strikeLock);
                g_strike = strike;
                g_strikePending = true;
            }
            if (di.force) {
                Log("standoff: STRIKE (%s) on %llX, %.1f m away: %s%s (%.0f cm/s; up to %d "
                    "strike(s) in all; %s, %s), phase %d, clock %d",
                    drawCutName, static_cast<unsigned long long>(dout.target),
                    dout.apart / 100.0f,
                    mushin::StrikeRouteName(mushin::StrikeRoute::OwnDash),
                    strike.oneHit ? ", one hit kills (a perfect standoff)" : "",
                    hands.handSpeed, di.most, foesSaid,
                    headingKnown ? "in front of the head" : "the gaze not known", phase, clock);
            } else {
                Log("standoff chain: STRIKE %d of %d on %llX, %.1f m away: %s (a swing %s at "
                    "%.0f cm/s; %s, %s), phase %d, clock %d",
                    dout.count, di.most, static_cast<unsigned long long>(dout.target),
                    dout.apart / 100.0f, mushin::StrikeRouteName(mushin::StrikeRoute::OwnDash),
                    swingaim::Name(swing.way), swing.speed, foesSaid,
                    headingKnown ? "in front of the head" : "the gaze not known", phase, clock);
            }
            break;
        }
        case DashEvent::NoTarget:
            Log("standoff chain: %s at %.0f cm/s, but no living enemy not yet struck within %.0f "
                "m in front (%s): no strike",
                di.force ? drawCutName : "a swing",
                di.force ? hands.handSpeed : swing.speed, kDashReach / 100.0f, foesSaid);
            break;
        case DashEvent::Thrust:
            Log("standoff chain: a fast %s at %.0f cm/s is not a cut: no strike",
                swingaim::Name(swing.way), swing.speed);
            break;
        case DashEvent::Closed:
            Log("standoff chain: over after %d strike(s): %s, clock %d", dout.count,
                DashEndName(dout.end), clock);
            break;
        case DashEvent::None:
            break;
        }
        g_dashOn.store(dash.active(), std::memory_order_relaxed);
        // The kick's slow motion ends with its strike; the chain keeps it while it lives.
        float scale = ko.scale;
        if (dout.slow && ki.slow < scale) {
            scale = ki.slow;
        }
        if (go.scale < scale) {
            scale = go.scale;  // the ghost's kick
        }
        static bool heldWas = false;
        const bool held = dout.slow && !(ko.scale < 1.0f);
        if (held != heldWas) {
            Log("standoff chain: %s", held ? "the chain keeps the time slowed"
                                           : "the chain lets the time go");
        }
        heldWas = held;
        clockslot::WantStandoff(scale);
    }

    // The game's time scale (SlowMotion.h), read only: the mod has no slow motion of its own.
    float scale = NAN;
    const bool scaleKnown = ReadValue(base + slowmotion::kTimeScale, &scale) && std::isfinite(scale);
    const bool slow = scaleKnown && scale > 0.0f && scale < slowmotion::kSlow;
    {
        static bool slowWas = false;
        if (w.running && slow != slowWas) {
            Log("standoff: the game's time is %s (scale %.2f), %s, chain %s, clock %d",
                slow ? "SLOWED" : "back at full speed", scale, StepName(hold.step()),
                ChainStepName(chain.step()), Clock(base));
        }
        slowWas = w.running && slow;
    }

    ChainInput ci;
    ci.now = now;
    ci.running = w.running;
    // The chain follows only a perfect kick's kill (the owner's design, StandoffKick.h).
    ci.released = released && !own && chainTap && !chainDash && kick.perfect();
    ci.swing = swing;
    ci.slow = slow;
    ci.most = g_chainMost.load(std::memory_order_relaxed);
    ci.slowOnly = g_slowOnly.load(std::memory_order_relaxed);
    const ChainOutput co = chain.Update(ci);
    if (co.tapY) {
        input::HoldY(kChainTapMs);  // a lease that is never renewed: a tap
    }
    if (!w.running && !chain.active() && !dash.active() && hold.step() == Step::Off) {
        struck = false;
    }

    // The standoff's own rules (`strike own`): as Mushin's focus, no LB for the game while they
    // hold (its block is a paired animation): a held one is let go as they begin.
    {
        static bool rulesWas = false;
        const bool rules = OwnRulesHold(own, w.running, dash.active(), ghost.struck());
        if (rules && !rulesWas) {
            const unsigned long long held = input::LeftShoulderHoldLeft();
            if (held > 0) {
                input::ReleaseThenHoldLeftShoulder(40, 0);
            }
            Log("standoff: its own rules hold (strike own): no game move, finisher, pair or LB "
                "for the game until it and its chain are over%s",
                held > 0 ? "; the mod's LB for the game let go" : "");
        } else if (!rules && rulesWas) {
            Log("standoff: its own rules are over (the standoff and its chain ended)");
        }
        rulesWas = rules;
    }

    const bool starting = g_starter.starting();
    g_freeze.store(out.freezeDraw || co.gameBody || starting, std::memory_order_relaxed);
    g_body.store(out.gameBody || co.gameBody, std::memory_order_relaxed);
    {
        Config c;
        c.on = true;
        c.firstPerson = g_firstPerson.load(std::memory_order_relaxed);
        const bool view = KeepView(c, w.running, starting, out.gameBody);
        if (view != g_view.exchange(view, std::memory_order_relaxed)) {
            Log("standoff: the view %s",
                view ? "stays in Jin's eyes through the game's standoff cameras" : "is the game's again");
        }
    }
    switch (out.event) {
    case Event::Holding:
        Log("standoff: Y HELD for the player from the start of the wait (the hilt stays seated "
            "until the kick; the right hand %s), phase %d for %llu ms, clock %d",
            in.held ? "holds the drawn blade" : in.handle ? "on the hilt" : "free", phase,
            static_cast<unsigned long long>(w.sincePhase), clock);
        break;
    case Event::Release:
        // The numbers for the window: how long Y was held, and how long the phase had run.
    {
        char pulled[32] = "";
        if (out.way == Way::DrawCut) {
            std::snprintf(pulled, sizeof(pulled), ", pulled %.0f cm", out.travel);
        }
        Log("standoff: %s: %s at %.0f cm/s (%s)%s, Y held %llu ms, phase %d for %llu "
            "ms, clock %d, Jin's action %lld",
            out.own ? "RELEASE by the draw-cut, Y stays held (strike own: the mod's own dash and "
                      "hit, no game strike)"
                    : "RELEASE, Y up",
            WayName(out.way), out.speed, Grade(out.way, out.speed), pulled,
            static_cast<unsigned long long>(out.heldMs), phase,
            static_cast<unsigned long long>(w.sincePhase), clock, JinAction(base));
        break;
    }
    case Event::TooEarly:
        Log("standoff: a %s at %.0f cm/s only %llu ms after Y went down (under %llu): ignored, "
            "Y stays held",
            WayName(out.way), out.speed, static_cast<unsigned long long>(out.heldMs),
            static_cast<unsigned long long>(kMinHoldMs));
        break;
    case Event::Left:
        Log("standoff: the wait ended with Y held %llu ms (phase %d): Y let go, no strike",
            static_cast<unsigned long long>(out.heldMs), phase);
        break;
    case Event::StrikeEnd:
        Log("standoff: the strike gives his body back (phase %d), clock %d, Jin's action %lld",
            phase, clock, JinAction(base));
        break;
    case Event::OwnEnd:
        if (out.capped) {
            Log("standoff: TODO the game's standoff still waits %llu ms after the mod's own "
                "strike (phase %d): Y let go after %llu ms held; a game strike now is tagged in "
                "'finisher: START'",
                static_cast<unsigned long long>(kOwnHoldMs), phase,
                static_cast<unsigned long long>(out.heldMs));
        } else {
            Log("standoff: the game's wait is over after the mod's own strike (phase %d): Y let "
                "go after %llu ms held, clock %d",
                phase, static_cast<unsigned long long>(out.heldMs), clock);
        }
        break;
    case Event::None:
        break;
    }

    // The chain: every step with the numbers to tune it (the swing's speed and way, the game's
    // time scale, the phase).
    switch (co.event) {
    case ChainEvent::Armed:
        Log("standoff: chain: armed by the first strike (up to %d, %s), phase %d, clock %d",
            ci.most, ci.slowOnly ? "only in slow motion" : "any time", phase, clock);
        break;
    case ChainEvent::Opened:
        Log("standoff: chain: OPEN, swings cut from now, phase %d, time scale %.2f, clock %d",
            phase, scaleKnown ? scale : -1.0f, clock);
        break;
    case ChainEvent::Cut:
        Log("standoff: chain: CUT %d, Y tapped: a swing %s at %.0f cm/s over %.0f cm (%.0f "
            "deg), phase %d, time scale %.2f, clock %d, Jin's action %lld",
            co.count, swingaim::Name(swing.way), swing.speed, swing.travel, swing.degrees, phase,
            scaleKnown ? scale : -1.0f, clock, JinAction(base));
        break;
    case ChainEvent::Thrust:
        Log("standoff: chain: a fast %s at %.0f cm/s is not a cut: ignored",
            swingaim::Name(swing.way), swing.speed);
        break;
    case ChainEvent::NotSlow:
        Log("standoff: chain: a swing at %.0f cm/s with the game's time not slowed (scale %.2f): "
            "ignored (slowonly)",
            swing.speed, scaleKnown ? scale : -1.0f);
        break;
    case ChainEvent::Closed:
        Log("standoff: chain: over after %d cut(s): %s (phase %d), clock %d", co.count,
            ChainEndName(co.end), phase, clock);
        break;
    case ChainEvent::None:
        break;
    }
}

}  // namespace tsv::standoff
