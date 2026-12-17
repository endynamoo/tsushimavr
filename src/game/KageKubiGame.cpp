#include "game/KageKubiGame.h"
#include "game/TrainingYardGame.h"
#include "game/PracticeYardGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "xr/IntentLayer.h"
#include "debug/AllFoes.h"
#include "debug/DebugTools.h"
#include "game/CameraProbe.h"
#include "game/CutsceneSkipGame.h"
#include "game/GameMove.h"
#include "game/GameSound.h"
#include "game/InfiniteResolveGame.h"
#include "game/KiGame.h"
#include "game/GadgetKiGame.h"
#include "game/MushinGame.h"
#include "game/R3Tap.h"
#include "game/RealHit.h"
#include "game/RoomMove.h"
#include "game/SmokeAtPoint.h"
#include "game/SmokeAtPointGame.h"
#include "game/ChallengeGame.h"
#include "xr/HeadTracking.h"

namespace tsv::kagekubi {
namespace {

constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin (StandoffWatch.h)
constexpr uintptr_t kHealth = 0x1974;        // RealHit.cpp kHealth (+0x1970 is the most)
constexpr int kMostFoes = 48;
// A click older than this when the pose job sees it is not taken (the job stalled).
constexpr uint64_t kClickFreshMs = 500;
// RealHit takes the target within this, or it is given up (real hits off, its code not found).
constexpr uint64_t kTakeMostMs = 600;
// A run never lasts longer than this, whatever happens (never stuck).
constexpr uint64_t kRunMostMs = kBlinkMostMs + kPairMostMs + 2000;
// The smoke's count is kept this long after the ask, and this long after the drop ended.
constexpr uint64_t kWindowAskMs = 5000;
constexpr uint64_t kWindowAfterMs = 1000;
constexpr uint64_t kLaunchMostMs = 1500;

std::mutex g_lock;  // g_settings, g_plan, g_gate, g_smokePlace
Settings g_settings;
smokeatpoint::Plan g_plan;  // where the smoke goes, and how (SmokeAtPoint.h)
Gate g_gate;
float g_smokePlace[3] = {};

std::atomic<bool> g_on{true};
std::atomic<uint64_t> g_fadeMs{kFadeDefaultMs};
std::atomic<uint64_t> g_click{0};       // TakeClick: when, 0 none
std::atomic<uintptr_t> g_target{0};     // for RealHit, once
std::atomic<uint64_t> g_startedAt{0};   // the run's start, 0 none
std::atomic<uint64_t> g_fadeAt{0};      // the black-out's start
std::atomic<bool> g_running{false};
std::atomic<bool> g_autoDraw{true};       // kage_kubi.txt `autodraw`
std::atomic<uint64_t> g_crouchBack{0};   // the pose job gave the tap back to the crouch: when
std::atomic<uint64_t> g_drawUntil{0};    // the tanto is snatched from the hip until then, 0 none
SmokeChain g_chain;                        // g_lock
std::atomic<uint64_t> g_slowAt{0};       // the slowdown's tap, 0 none
std::atomic<float> g_slowNow{1.0f};      // the world's scale it wants now
MoveSpeed g_speed;                         // Jin's speed on the flat (the pose job's only)

std::atomic<bool> g_smokeAsk{false};
std::atomic<uint64_t> g_windowUntil{0};
std::atomic<bool> g_toppedUp{false};
std::atomic<uint64_t> g_pressAt{0};
std::atomic<bool> g_launchTaken{false};
std::atomic<uint64_t> g_launchedAt{0};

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

uintptr_t Jin(uintptr_t base) {
    uintptr_t jin = 0;
    return base && ReadValue(base + kLocalHero, &jin) && jin >= 0x10000 ? jin : 0;
}

// Downed: his life state 2 (GameMove.h), or no health while not dead.
bool Downed(uintptr_t jin) {
    int32_t life = 0;
    float health = 1.0f;
    if (!jin) return false;
    const bool lifeRead = ReadValue(jin + gamemove::kLifeState, &life);
    const bool healthRead = ReadValue(jin + kHealth, &health);
    if (lifeRead && life == gamemove::kDowned) return true;
    return healthRead && !(health > 0.0f) && !(lifeRead && life == gamemove::kDead);
}

void EndRun(const char* why) {
    {
        std::lock_guard lock(g_lock);
        g_gate.Finished();
    }
    g_running.store(false, std::memory_order_relaxed);
    g_startedAt.store(0, std::memory_order_relaxed);
    g_target.store(0, std::memory_order_relaxed);
    gamesound::PlayFocusEnd();
    Log("%s: over (%s)", kName, why);
}

// The game's thread (RealHit's camera update): Kage-Kubi's smoke at `place`, the game's own
// smoke bomb made there and set off at once (SmokeAtPoint.h, no throw, nothing selected, no
// RB), and the chain opened there. Cannot: not that way (`smoke way throw`, the spawn or the
// fuse not found, or the game made nothing), and the caller may throw it.
enum class Smoked : uint8_t { Made, None, Cannot };
Smoked MakeSmoke(const float place[3], const char* where) {
    Settings s;
    smokeatpoint::Plan plan;
    {
        std::lock_guard lock(g_lock);
        s = g_settings;
        plan = g_plan;
    }
    s.smokeCost = s.smokeCost && !gadgetki::Active();  // the art's own Ki has paid (GadgetKi.h)
    bool fused = false;
    if (plan.way != smokeatpoint::Way::Spawn || !smokeatpoint::Ready(&fused) || !fused) {
        return Smoked::Cannot;
    }
    const int count = camera::SmokeBombCount();
    if (s.smokeCost && count < 1) {
        Log("%s: smoke %s: Jin has %d smoke bomb(s) and `smoke cost 1`: none made, no chain", kName,
            where, count);
        return Smoked::None;  // no throw either
    }
    if (!smokeatpoint::Spawn(smokeatpoint::kAmmoSmoke, place, plan.lift, plan.fuse, where)) {
        return Smoked::Cannot;
    }
    int left = count;
    const bool spent = s.smokeCost && camera::SpendSmokeBomb(&left);
    const uint64_t now = GetTickCount64();
    {
        std::lock_guard lock(g_lock);
        g_gate.SmokeDropped(now, place);
    }
    char paid[96];
    if (!s.smokeCost) {
        std::snprintf(paid, sizeof(paid), "Jin's smoke bombs %d, none spent (smoke cost 0)", count);
    } else {
        std::snprintf(paid, sizeof(paid), "Jin's smoke bombs %d -> %d (smoke cost 1%s)", count, left,
                      spent ? "" : ": the spend FAILED");
    }
    Log("%s: smoke %s: the game's smoke bomb MADE there, no throw, fuse %.2f s; %s; the chain is "
        "open for %.1f s within %.1f m (the next Kage-Kubi in %.1f s, the tanto assassinates in it)",
        kName, where, plan.fuse, paid, s.smokeMs / 1000.0, s.smokeRadius / 100.0f,
        (s.chainMs < s.cooldownMs ? s.chainMs : s.cooldownMs) / 1000.0);
    return Smoked::Made;
}

}  // namespace

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    const smokeatpoint::Plan plan = smokeatpoint::ParsePlan(text);
    Settings was;
    smokeatpoint::Plan planWas;
    {
        std::lock_guard lock(g_lock);
        was = g_settings;
        g_settings = s;
        planWas = g_plan;
        g_plan = plan;
    }
    static bool planTold = false;
    if (!planTold || planWas.at != plan.at || planWas.way != plan.way || planWas.fuse != plan.fuse) {
        planTold = true;
        bool fused = false;
        const bool ready = smokeatpoint::Ready(&fused) && fused;
        Log("%s: the smoke %s, %s, fuse %.2f s (kage_kubi.txt `smoke at start|target|both`, "
            "`smoke way spawn|throw`, `smoke fuse <s>`)",
            kName, smokeatpoint::AtName(plan.at),
            plan.way == smokeatpoint::Way::Throw
                ? "thrown the old way (the quick-fire tool and RB; at the target only)"
            : ready ? "the game's smoke bomb made there with no throw"
                    : "the game's smoke bomb made there NOT FOUND: thrown the old way (at the "
                      "target only)",
            plan.fuse);
    }
    g_on.store(s.on, std::memory_order_relaxed);
    g_autoDraw.store(s.autoDraw, std::memory_order_relaxed);
    g_fadeMs.store(s.fadeMs, std::memory_order_relaxed);
    static bool told = false;
    if (!told || was.on != s.on || was.range != s.range || was.cooldownMs != s.cooldownMs ||
        was.cost != s.cost || was.fadeMs != s.fadeMs || was.pair != s.pair ||
        was.smoke != s.smoke || was.smokeCost != s.smokeCost || was.chainMs != s.chainMs ||
        was.smokeMs != s.smokeMs || was.smokeRadius != s.smokeRadius ||
        was.autoDraw != s.autoDraw || was.smokeKill != s.smokeKill ||
        was.smokeKatana != s.smokeKatana || was.smokeNeck != s.smokeNeck ||
        was.smokeCone != s.smokeCone || was.blinkSpeed != s.blinkSpeed || was.slow != s.slow ||
        was.slowMs != s.slowMs) {
        told = true;
        Log("%s: kage_kubi.txt %s: %s; the tanto in the hand and a tap of the right stick click "
            "blink Jin to the nearest enemy in front within %.1f m (a %.2f s black-out) for the "
            "cut (%s) on him; cooldown %.1f s, costs %.1f Resolve (when mushin.txt's `resolve "
            "at` knows it); smoke %s%s, for %.1f s within %.1f m: the next in %.1f s",
            kName, exists ? "there" : "not there (off until it has its animation)", s.on ? "ON" : "off",
            s.range / 100.0f, s.fadeMs / 1000.0, PairName(s.pair), s.cooldownMs / 1000.0,
            s.cost, s.smoke ? "dropped on him" : "NOT dropped (smoke 0)",
            s.smoke ? (s.smokeCost ? ", one of Jin's smoke bombs" : ", free") : "",
            s.smokeMs / 1000.0, s.smokeRadius / 100.0f, s.chainMs / 1000.0);
        Log("%s: the tanto %s; in the smoke a stab of the tanto%s at %s (the neck within %.0f cm, "
            "the back within %.0f deg of its middle) kills at once (kage_kubi.txt `autodraw 0|1`, "
            "`smoke kill neck|back|both|off`, `smoke katana 0|1`, `smoke neck <cm>`, `smoke cone "
            "<deg>`)",
            kName,
            s.autoDraw ? "in the right hand or at the hip (snatched into the hand in the blink)"
                       : "in the right hand only (autodraw 0)",
            s.smokeKatana ? " or the katana" : "", SmokeKillName(s.smokeKill),
            static_cast<double>(s.smokeNeck), static_cast<double>(s.smokeCone));
        Log("%s: the blink at %.0f m/s from the image that decides the tap; %s (kage_kubi.txt "
            "`blink speed <m/s>`, `slow <x>`, `slow_time <s>`)",
            kName, s.blinkSpeed / 100.0f,
            Slows(s) ? "the world slowed for the aim, Jin at real speed" : "no slowdown");
        if (Slows(s)) {
            Log("%s: the slowdown: the world x%.2f for %.1f s, eased back over %.1f s",
                kName, static_cast<double>(s.slow), s.slowMs / 1000.0, kSlowEaseMs / 1000.0);
        }
    }
}

Settings Current() {
    std::lock_guard lock(g_lock);
    return g_settings;
}

r3tap::Owner TakeClick(r3tap::Why* why) {
    r3tap::PadIn in;
    in.kageOn = g_on.load(std::memory_order_relaxed);
    in.tantoInHand = realhit::TantoInHand();
    in.tantoAtHip = camera::TantoAtHip();
    in.autoDraw = g_autoDraw.load(std::memory_order_relaxed);
    const r3tap::Owner owner = r3tap::AtPad(in, why);
    if (owner == r3tap::Owner::Ask) {
        g_click.store(GetTickCount64(), std::memory_order_relaxed);
    }
    return owner;
}

bool TakeCrouchBack() { return g_crouchBack.exchange(0, std::memory_order_relaxed) != 0; }

bool AutoDrawWanted() {
    const uint64_t until = g_drawUntil.load(std::memory_order_relaxed);
    return until != 0 && GetTickCount64() < until;
}

void AutoDrawn(const char* how) {
    if (g_drawUntil.exchange(0, std::memory_order_relaxed) != 0) {
        Log("%s: the tanto %s", kName, how);
    }
}

int NoteSmokeKill() {
    std::lock_guard lock(g_lock);
    return g_chain.Note(g_gate.smoke().at);
}

// The slowdown (KageKubi.h SlowScale), each image: the world's scale wanted in the focus slot.
// Ended at once in a cutscene or a menu, when Jin dies, or when Mushin or a challenge takes over.
void DriveSlow(uint64_t now) {
    const uint64_t at = g_slowAt.load(std::memory_order_relaxed);
    float scale = 1.0f;
    if (at) {
        const Settings s = Current();
        const bool stop = clockslot::CutsceneNow(now) || clockslot::MenuNow(now) ||
                          realhit::JinIsDead() || mushin::Active() || challenge::Slowed();
        scale = stop ? 1.0f : SlowScale(now - at, s);
        if (stop || now - at >= SlowAllMs(s)) {
            g_slowAt.store(0, std::memory_order_relaxed);
            Log("%s: the slowdown is over after %.2f s%s", kName, (now - at) / 1000.0,
                stop ? " (ended early: a cutscene, a menu, Jin's death, Mushin or a challenge)" : "");
            scale = 1.0f;
        }
    }
    g_slowNow.store(scale, std::memory_order_relaxed);
    clockslot::WantKage(scale);
}

void Drive(uintptr_t base, bool riding) {
    smokeatpoint::Watch();  // what the made smoke bombs did, for the log
    const uint64_t now = GetTickCount64();
    DriveSlow(now);
    // Never stuck: a run RealHit never took, or that never ended.
    if (const uint64_t started = g_startedAt.load(std::memory_order_relaxed); started) {
        if (g_target.load(std::memory_order_relaxed) && now - started >= kTakeMostMs) {
            EndRun("the camera update never took the target: real hits off, or the game's code "
                   "not found");
        } else if (now - started >= kRunMostMs) {
            EndRun("the watchdog: it ran too long");
        }
    }
    // Jin's speed each image (KageKubi.h MoveSpeed): a moving Jin's reach leads (Reach).
    const uintptr_t jinNow = Jin(base);
    float feet[3] = {};
    const bool feetKnown = jinNow && ReadValue(jinNow + 0x180, &feet);
    if (feetKnown) {  // his feet (BlinkBegan reads the same)
        g_speed.Note(now, feet[0], feet[1]);
    }
    const uint64_t click = g_click.exchange(0, std::memory_order_relaxed);
    if (!click) {
        return;
    }
    if (now - click > kClickFreshMs) {
        g_crouchBack.store(now, std::memory_order_relaxed);
        Log("r3: crouch (the tap waited %llu ms for Kage-Kubi's checks: the pose job stalled)",
            static_cast<unsigned long long>(now - click));
        return;
    }
    const Settings s = Current();
    const uintptr_t jin = jinNow;
    Situation in;
    in.now = now;
    // The blink needs the room's mover (its bytes checked), and Jin.
    in.ready = base != 0 && jin != 0 && roommove::Ready();
    const bool inHand = realhit::TantoInHand();
    const bool atHip = camera::TantoAtHip();
    in.tantoHeld = inHand || (atHip && s.autoDraw);
    in.dead = realhit::JinIsDead();
    in.downed = !in.dead && (realhit::JinIsDowned() || Downed(jin));
    in.cutscene = clockslot::CutsceneNow(now);
    in.menu = clockslot::MenuNow(now);
    in.mounted = riding;
    in.standoff = challenge::Slowed() || mushin::Active();  // a challenge's slow beat
    // A game move, or the tanto's own assassination or impale, has Jin's body.
    in.busy = realhit::Finishing() || realhit::TantoAssassinationRunning() ||
              realhit::TantoImpaleRunning();
    float resolve = 0.0f;
    // infinite_resolve.txt keeps Resolve full: nothing is spent (bout 213 spent 6 -> 5 with it on).
    // Ki (KiGame.h): its keys and its cost while on (ki.txt `free` frees it); the game's
    // Resolve and infinite_resolve.txt with ki.txt `off`.
    const bool infinite = ki::Free();
    in.resolveKnown = !infinite && ki::Read(base, &resolve);
    in.resolve = resolve;
    Settings paying = s;
    paying.cost = ki::Cost(ki::Ability::KageKubi, s.cost);
    uint64_t left = 0;
    Refuse refused;
    bool chainWait = false;
    Smoke smoke;
    {
        std::lock_guard lock(g_lock);
        refused = g_gate.Check(in, paying, &left);
        chainWait = CooldownMs(g_gate.smoke(), now, s) < s.cooldownMs;
        smoke = g_gate.smoke();
    }
    uintptr_t target = 0;
    float apart = 0.0f;
    debugtools::FoeCount counted;
    int dashable = 0;
    bool gazeKnown = false;
    const float speed = g_speed.At(now);
    const float reach = Reach(s.range, speed);
    char seenText[640] = "";
    // The target is looked for unless Kage-Kubi can never go now (R3Tap.h): a wait (the
    // cooldown, a game move, Resolve) still looks, since a target keeps the tap Kage-Kubi's.
    if (refused == Refuse::None || r3tap::Waits(refused)) {
        static debugtools::NearFoe listed[kMostFoes];
        static Seen seen[kMostFoes];
        static Miss verdict[kMostFoes];
        static bool barred[kMostFoes];
        const int listedCount =
            debugtools::AllFoesNear(listed, kMostFoes, allfoes::kDefaultRadius, &counted);
        for (int i = 0; i < listedCount; ++i) {
            seen[i].dx = listed[i].dx;
            seen[i].dy = listed[i].dy;
            seen[i].dz = listed[i].dz;
            if (allfoes::Dashable(listed[i].dz)) ++dashable;  // for the log, as before
            // The proper conditions (KageKubi.h Eligible): unaware of Jin, or in the live smoke.
            const bool aware =
                listed[i].aware || (listed[i].who && debugtools::InFight(listed[i].who));
            bool inSmoke = false;
            if (aware && feetKnown) {
                const float at[3] = {feet[0] + listed[i].dx, feet[1] + listed[i].dy,
                                     feet[2] + listed[i].dz};
                inSmoke = InSmoke(smoke, now, s, at);
            }
            // The practice yard's dummies stay targets (its lesson: "Kage-Kubi a dummy").
            barred[i] = !Eligible(aware, inSmoke, s) &&
                        !(listed[i].who && practiceyard::IsDummy(listed[i].who));
        }
        float gaze = 0.0f;
        gazeKnown = realhit::Gaze(&gaze);
        // The nearest within the gaze's cone and the moving reach; a slope's height allowed.
        // The aware ones out of the smoke are never taken (Miss::Aware); the nearest eligible is.
        const int pick =
            Pick(seen, listedCount, gazeKnown, gaze, reach, verdict, &apart, barred);
        if (pick >= 0 && listed[pick].who) {
            target = listed[pick].who;
        } else {
            if (refused == Refuse::None) {
                refused = AnyAware(verdict, listedCount) ? Refuse::Seen : Refuse::NoEnemy;
            }
            // Each one's reason, as listed (at most 8), for the log.
            size_t used = 0;
            for (int i = 0; i < listedCount && i < 8 && used + 1 < sizeof(seenText); ++i) {
                float flat = 0.0f, off = 0.0f;
                Judge(seen[i], gazeKnown, gaze, reach, &flat, &off);
                char one[96];
                SeenText(one, sizeof(one), listed[i].who, flat, seen[i].dz, off, verdict[i]);
                const int wrote = std::snprintf(seenText + used, sizeof(seenText) - used, "%s%s",
                                                used ? "; " : ": ", one);
                if (wrote <= 0) break;
                used += static_cast<size_t>(wrote);
                if (used >= sizeof(seenText)) used = sizeof(seenText) - 1;
            }
        }
    }
    // The tap's owner (R3Tap.h): no target, or a state where Kage-Kubi never goes, and it is the
    // crouch's after all (the pad's thread toggles it on its next update).
    r3tap::Why why = r3tap::Why::Ask;
    // The tanto IN the hand and no target: the tap was meant for Kage-Kubi, refused, no crouch.
    const r3tap::Owner owner = r3tap::AtJob(refused, target != 0, &why, inHand);
    if (owner == r3tap::Owner::Crouch) {
        g_crouchBack.store(now, std::memory_order_relaxed);
        if (why == r3tap::Why::NoTarget) {
            Log("r3: crouch (the tanto at the hip; no target within %.1f m in front (%.1f m and "
                "%.1f m/s moving): %d near, %d on the flat; %d aware, %d unaware; %d in the "
                "world%s%s)",
                reach / 100.0f, s.range / 100.0f, speed / 100.0f, counted.listed, dashable,
                counted.aware, counted.unaware, counted.world,
                gazeKnown ? "" : "; the gaze not known: any way", seenText);
        } else if (why == r3tap::Why::Seen) {
            Log("r3: crouch (the tanto at the hip; %s: %s within %.1f m: %d aware, %d unaware%s)",
                kName, RefuseName(refused), reach / 100.0f, counted.aware, counted.unaware,
                seenText);
        } else {
            Log("r3: crouch (%s: %s)", r3tap::WhyText(why), RefuseName(refused));
        }
        return;
    }
    if (owner == r3tap::Owner::KageRefused && target) {
        Log("r3: the tap goes to %s (target %llX %.1f m), refused: no crouch", kName,
            static_cast<unsigned long long>(target), apart / 100.0f);
        xr::intentlayer::End(xr::intents::Intent::Crouch, xr::intents::Result::Taken,
                             "Kage-Kubi's tap (an enemy targeted, it waits): no crouch");
    }
    if (owner == r3tap::Owner::KageRefused && !target && refused == Refuse::Seen) {
        // The proper conditions (KageKubi.h Eligible): a weak tick and "they see you".
        ki::Refuse(ki::Ability::KageKubi, ki::Refusal::Seen, resolve, paying.cost);
        xr::intentlayer::End(xr::intents::Intent::Crouch, xr::intents::Result::Taken,
                             "Kage-Kubi's tap (the tanto in the hand, the enemies aware): no crouch");
        Log("%s: the click refused: %s (within %.1f m: %d aware, %d unaware; the smoke %s%s); "
            "no crouch",
            kName, RefuseName(refused), reach / 100.0f, counted.aware, counted.unaware,
            SmokeLive(smoke, now, s) ? "live" : "gone or never dropped", seenText);
        return;
    }
    if (owner == r3tap::Owner::KageRefused && !target) {
        // Never silent, never a crouch: the haptic and the banner (Ki.h Refusal::NoTarget).
        ki::Refuse(ki::Ability::KageKubi, ki::Refusal::NoTarget, resolve, paying.cost);
        xr::intentlayer::End(xr::intents::Intent::Crouch, xr::intents::Result::Taken,
                             "Kage-Kubi's tap (the tanto in the hand, no target in front): no crouch");
        Log("r3: the tap goes to %s (the tanto in the hand), refused: no target within %.1f m in "
            "front (%.1f m and %.1f m/s moving): %d near, %d on the flat; %d aware, %d unaware; "
            "%d in the world%s%s; no crouch",
            kName, reach / 100.0f, s.range / 100.0f, speed / 100.0f, counted.listed, dashable,
            counted.aware, counted.unaware, counted.world,
            gazeKnown ? "" : "; the gaze not known: any way", seenText);
        return;
    }
    if (refused != Refuse::None) {
        xr::intentlayer::End(xr::intents::Intent::Crouch, xr::intents::Result::Taken,
                             "Kage-Kubi's tap, refused for now: no crouch");
        // Never silent (Ki.h): a cost or a cooldown has its own feel and the banner.
        if (refused == Refuse::Resolve) {
            ki::Refuse(ki::Ability::KageKubi, ki::Refusal::NotEnough, resolve, paying.cost);
        } else if (refused == Refuse::Cooldown) {
            ki::Refuse(ki::Ability::KageKubi, ki::Refusal::Cooldown, resolve, paying.cost, left);
        } else {
            xr::CuePulse(0.25f, 60);  // a light buzz: not now
        }
        if (refused == Refuse::Cooldown) {
            Log("%s: the click refused: %s (%.1f s left%s)", kName, RefuseName(refused),
                left / 1000.0, chainWait ? ", the smoke's chain" : "");
        } else if (refused == Refuse::Resolve) {
            Log("%s: the click refused: %s (%.1f of %.1f %s)", kName, RefuseName(refused), resolve,
                paying.cost, ki::Unit());
        } else if (refused == Refuse::NoEnemy) {
            Log("%s: the click refused: %s (%.1f m; %d near, %d on the flat; %d aware, %d "
                "unaware; %d in the world%s%s)",
                kName, RefuseName(refused), reach / 100.0f, counted.listed, dashable,
                counted.aware, counted.unaware, counted.world,
                gazeKnown ? "" : "; the gaze not known: any way", seenText);
        } else {
            Log("%s: the click refused: %s", kName, RefuseName(refused));
        }
        return;
    }
    {
        std::lock_guard lock(g_lock);
        g_gate.Started(now);
    }
    // The tanto at the hip: snatched into the right hand during the blink (CameraProbe.cpp, the
    // tanto's draw), as soon as the right grip is down.
    const bool draw = !inHand;
    g_drawUntil.store(draw ? now + kAutoDrawMs : 0, std::memory_order_relaxed);
    // The blink starts on this image, the one that decided the tap (the owner, 2026-12-10: "The
    // blink should be instant"): the mover pulls Jin from its next step at the blink's speed;
    // RealHit's camera update takes the run over (TakeTarget) and sets the same.
    roommove::NoteFoe(target);
    roommove::SetDash(target, s.blinkSpeed, kBlinkPullTime);
    // The slowdown, from this image: Jin at real speed, the world at `slow`.
    if (Slows(s)) {
        g_slowAt.store(now, std::memory_order_relaxed);
        clockslot::WantKage(s.slow);
        g_slowNow.store(s.slow, std::memory_order_relaxed);
        Log("%s: the world slowed to x%.2f for %.1f s (then eased back over %.1f s), Jin at his "
            "real speed: aim the stab",
            kName, static_cast<double>(s.slow), s.slowMs / 1000.0, kSlowEaseMs / 1000.0);
    }
    xr::intentlayer::End(xr::intents::Intent::Crouch, xr::intents::Result::Taken,
                         "Kage-Kubi's blink to a target: no crouch");
    Log("r3: the tap goes to %s (target %llX %.1f m, %s)", kName,
        static_cast<unsigned long long>(target), apart / 100.0f,
        draw ? "the tanto drawn from the hip: close the right grip to hold it"
             : "the tanto in the right hand");
    char cost[96] = "free (Resolve not known: mushin.txt's `resolve at`)";
    if (infinite) {
        std::snprintf(cost, sizeof(cost), "free (%s)", ki::On() ? "ki.txt free" : "infinite_resolve.txt");
    } else if (in.resolveKnown && paying.cost > 0.0f) {
        const bool spent = ki::Pay(base, ki::Ability::KageKubi, paying.cost);
        std::snprintf(cost, sizeof(cost), spent ? "%.1f %s spent (%.1f -> %.1f)"
                                                : "spending %.1f %s FAILED (%.1f, %.1f)",
                      paying.cost, ki::Unit(), resolve,
                      resolve - paying.cost < 0.0f ? 0.0f : resolve - paying.cost);
    } else if (in.resolveKnown) {
        std::snprintf(cost, sizeof(cost), "free (cost 0)");
    }
    g_running.store(true, std::memory_order_relaxed);
    g_startedAt.store(now, std::memory_order_relaxed);
    g_fadeAt.store(s.fadeMs ? now : 0, std::memory_order_relaxed);
    g_target.store(target, std::memory_order_relaxed);
    xr::CuePulse(0.8f, 120);  // both hands: it begins
    gamesound::PlayFocusStart();
    Log("%s: BEGINS on %llX, %.1f m away in front (reach %.1f m, Jin at %.1f m/s; %d near, %d "
        "on the flat): %s; the black-out %.2f s, the blink, then the cut: %s",
        kName, static_cast<unsigned long long>(target), apart / 100.0f, reach / 100.0f,
        speed / 100.0f, counted.listed, dashable, cost, s.fadeMs / 1000.0, PairName(s.pair));
}

uintptr_t TakeTarget() { return g_target.exchange(0, std::memory_order_relaxed); }

void BlinkBegan(uintptr_t jin) {
    smokeatpoint::Plan plan;
    bool smoke = false;
    {
        std::lock_guard lock(g_lock);
        plan = g_plan;
        smoke = g_settings.smoke;
    }
    if (!smoke || !smokeatpoint::AtStart(plan)) {
        return;
    }
    float place[3] = {};
    if (!jin || !ReadValue(jin + 0x180, &place)) {  // his feet (RealHit.cpp reads the same)
        Log("%s: smoke at the blink's start: Jin's place not read: none", kName);
        return;
    }
    if (MakeSmoke(place, "at the blink's start (where Jin leaves)") == Smoked::Cannot) {
        Log("%s: smoke at the blink's start: not made (`smoke way throw`, or the made smoke bomb "
            "not found); the old throw is only for the target",
            kName);
    }
}

void Finished(uintptr_t target, bool killed, const float* place, const char* why) {
    if (killed) training::Note(training::Skill::KageKubi, practiceyard::IsDummy(target));
    const Settings s = Current();
    smokeatpoint::Plan plan;
    {
        std::lock_guard lock(g_lock);
        plan = g_plan;
    }
    const bool smoke = killed && s.smoke && place != nullptr && smokeatpoint::AtTarget(plan);
    // The game's smoke bomb made on him; else thrown the old way (the pad's DropKageSmoke).
    const Smoked smoked = smoke ? MakeSmoke(place, "at the target (where he died)") : Smoked::None;
    const bool made = smoked == Smoked::Made;
    if (smoke && smoked == Smoked::Cannot) {
        {
            std::lock_guard lock(g_lock);
            std::memcpy(g_smokePlace, place, sizeof(g_smokePlace));
        }
        g_smokeAsk.store(true, std::memory_order_relaxed);
    }
    char line[256];
    std::snprintf(line, sizeof(line), "%s on %llX: %s%s", why,
                  static_cast<unsigned long long>(target), killed ? "KILLED" : "not killed",
                  made    ? "; the smoke made on him"
                  : smoke && smoked == Smoked::Cannot ? "; the smoke thrown on him (the old way)"
                  : smoke ? "; none of Jin's smoke bombs left (smoke cost 1): no smoke"
                  : killed && !s.smoke ? "; smoke 0: none"
                  : killed && !smokeatpoint::AtTarget(plan) ? "; `smoke at start`: none on him"
                                                            : "");
    EndRun(line);
}

bool Running() { return g_running.load(std::memory_order_relaxed); }

bool Slowed() { return g_slowNow.load(std::memory_order_relaxed) < 1.0f; }

void EndSlow(const char* why) {
    const uint64_t at = g_slowAt.exchange(0, std::memory_order_relaxed);
    const bool was = g_slowNow.exchange(1.0f, std::memory_order_relaxed) < 1.0f;
    if (!at && !was) {
        return;
    }
    clockslot::WantKage(1.0f);
    Log("%s: the slowdown is over after %.2f s (ended early: %s)", kName,
        at ? (GetTickCount64() - at) / 1000.0 : 0.0, why);
}

bool StartSlow(const char* who) {
    const Settings s = Current();
    if (!Slows(s)) return false;
    g_slowAt.store(GetTickCount64(), std::memory_order_relaxed);
    clockslot::WantKage(s.slow);
    g_slowNow.store(s.slow, std::memory_order_relaxed);
    Log("%s: the world slowed to x%.2f for %.1f s for %s", kName, static_cast<double>(s.slow),
        s.slowMs / 1000.0, who ? who : "?");
    return true;
}

float FadeNow() {
    const uint64_t at = g_fadeAt.load(std::memory_order_relaxed);
    if (!at) {
        return 0.0f;
    }
    Settings s;
    s.fadeMs = g_fadeMs.load(std::memory_order_relaxed);
    const uint64_t now = GetTickCount64();
    const float fade = Fade(now >= at ? now - at : 0, s);
    if (fade <= 0.0f && now - at > kFadeOutMs) {
        g_fadeAt.store(0, std::memory_order_relaxed);
    }
    return fade;
}

bool FadeWanted() {
    return g_on.load(std::memory_order_relaxed) && g_fadeMs.load(std::memory_order_relaxed) > 0;
}

bool TakeSmokeAsk(float place[3]) {
    if (!g_smokeAsk.exchange(false, std::memory_order_relaxed)) {
        return false;
    }
    {
        std::lock_guard lock(g_lock);
        std::memcpy(place, g_smokePlace, sizeof(g_smokePlace));
    }
    g_windowUntil.store(GetTickCount64() + kWindowAskMs, std::memory_order_relaxed);
    g_toppedUp.store(false, std::memory_order_relaxed);
    g_pressAt.store(0, std::memory_order_relaxed);
    g_launchTaken.store(false, std::memory_order_relaxed);
    Log("%s: smoke: the game's smoke bomb asked for at (%.0f, %.0f, %.0f)", kName, place[0],
        place[1], place[2]);
    return true;
}

void SmokeDropEvent(DropEvent event, uint64_t now, int tool) {
    switch (event) {
        case DropEvent::Nothing: break;
        case DropEvent::Selected:
            g_pressAt.store(now, std::memory_order_relaxed);  // RB goes down now
            Log("%s: smoke: the game's tool is the smoke bomb (%d): RB", kName, tool);
            break;
        case DropEvent::NotTaken:
            Log("%s: smoke: the game did NOT take the smoke bomb in %llu ms (its tool %d): not "
                "learned yet, or it cannot be read; no smoke, no chain",
                kName, static_cast<unsigned long long>(kSelectMostMs), tool);
            g_windowUntil.store(now + kWindowAfterMs, std::memory_order_relaxed);
            break;
        case DropEvent::Pressed: {
            Settings s;
            {
                std::lock_guard lock(g_lock);
                g_gate.SmokeDropped(now, g_smokePlace);
                s = g_settings;
            }
            Log("%s: smoke: RB went to the game with the smoke bomb: the chain is open for %.1f s "
                "within %.1f m (the next Kage-Kubi in %.1f s, the tanto assassinates in it)",
                kName, s.smokeMs / 1000.0, s.smokeRadius / 100.0f,
                (s.chainMs < s.cooldownMs ? s.chainMs : s.cooldownMs) / 1000.0);
            break;
        }
        case DropEvent::Restored: {
            const uint64_t pressed = g_pressAt.load(std::memory_order_relaxed);
            const uint64_t launched = g_launchedAt.load(std::memory_order_relaxed);
            g_windowUntil.store(now + kWindowAfterMs, std::memory_order_relaxed);
            if (pressed) {
                Log("%s: smoke: done (%s)", kName,
                    launched >= pressed ? "its launch was seen"
                                        : "its launch was NOT seen in 1.5 s: the game may have "
                                          "thrown nothing");
            }
            break;
        }
    }
}

bool TakeSmokeLaunch(uint64_t now, float to[3]) {
    const uint64_t pressed = g_pressAt.load(std::memory_order_relaxed);
    if (!pressed || now < pressed || now - pressed > kLaunchMostMs ||
        g_launchTaken.exchange(true, std::memory_order_relaxed)) {
        return false;
    }
    std::lock_guard lock(g_lock);
    std::memcpy(to, g_smokePlace, sizeof(g_smokePlace));
    return true;
}

void NoteSmokeLaunched(uint64_t now, bool turned) {
    g_launchedAt.store(now, std::memory_order_relaxed);
    Log("%s: smoke: the smoke bomb launched %llu ms after RB, %s", kName,
        static_cast<unsigned long long>(now - g_pressAt.load(std::memory_order_relaxed)),
        turned ? "its flight turned onto him" : "left to the game's flight (at Jin's feet)");
}

bool SmokeLaunchedSince(uint64_t since) {
    const uint64_t at = g_launchedAt.load(std::memory_order_relaxed);
    return since != 0 && at >= since;
}

int KeepSmokeCount(int was, int wanted) {
    const uint64_t now = GetTickCount64();
    const bool window = now < g_windowUntil.load(std::memory_order_relaxed);
    if (!window) {
        return wanted;
    }
    bool cost = false;
    {
        std::lock_guard lock(g_lock);
        cost = g_settings.smokeCost && !gadgetki::Active();
    }
    const int keep = KeepCount(window, cost, g_toppedUp.load(std::memory_order_relaxed), was, wanted);
    if (keep != wanted || wanted < was) {
        Log("%s: smoke: the game sets the smoke bombs %d -> %d: %s", kName, was, wanted,
            keep != wanted ? "kept (smoke cost 0)" : "spent");
    }
    return keep;
}

void NoteToppedUp(bool toppedUp) { g_toppedUp.store(toppedUp, std::memory_order_relaxed); }

bool InSmoke(const float at[3]) {
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_lock);
    return kagekubi::InSmoke(g_gate.smoke(), now, g_settings, at);
}

}  // namespace tsv::kagekubi
