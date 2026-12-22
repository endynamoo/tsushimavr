#include "game/KanashibariGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/AnimalKind.h"
#include "game/ArrowDeflect.h"
#include "game/HitsToKill.h"
#include "game/CutsceneSkipGame.h"
#include "game/DeathProbe.h"
#include "game/Dismember.h"
#include "game/EnemyReaction.h"
#include "game/EnemyReactionGame.h"
#include "game/GameMove.h"
#include "game/IntroHorde.h"
#include "game/JinBuffsGame.h"
#include "game/JutsuGame.h"
#include "game/KiGame.h"
#include "game/MushinGame.h"
#include "game/PlaceJinGame.h"
#include "game/RealHit.h"
#include "game/SteadyRender.h"
#include "xr/DebugPanelLayer.h"
#include "xr/HeadTracking.h"
#include "render/RealmMath.h"

namespace tsv::kanashibari {
namespace {

constexpr uintptr_t kHealth = 0x1974;  // RealHit.cpp kHealth
constexpr uintptr_t kPlace = 0x180;    // a person's feet, the world (cm)
constexpr uint32_t kJobCount = 0xF8;   // CameraProbe.cpp kJobCount: the job's joints
constexpr int kMostJoints = 1024;      // a rig with more is left alone
constexpr int kStun = 3;               // EnemyReaction.h: the game's Stun outcome
constexpr int kMostPlaceFailures = 45; // half a second of failed pins: he is let go
constexpr uint64_t kBannerMs = 2500;

std::mutex g_settingsLock;
Settings g_settings;
std::atomic<bool> g_enabled{false};

// The asks, from the XR thread to the camera update.
std::atomic<bool> g_askOpen{false};
std::atomic<bool> g_askClose{false};
std::atomic<bool> g_open{false};  // open, or its opening asked
std::atomic<uint64_t> g_stepAt{0};  // the camera update's last run while the realm is open (PoseFresh)
uint64_t g_lastStep = 0;            // the camera update's last run (Stale)
uint64_t g_jinSeenAt = 0;           // the onryo last found by the camera update

// The realm (the camera update's; g_lock for the readers on other threads).
struct Bound {
    uintptr_t person = 0;
    float from[3] = {};
    Spot spot;
    int failures = 0;
    bool placed = false;  // the first pin went
    int timeId = -1;      // the game's time dilation on him (frozen in time), -1 none
    uint64_t timeAt = 0;
    bool timeSaid = false;
};
std::mutex g_lock;
Bound g_bound[kMostBound];
int g_count = 0;
bool g_realm = false;     // open (the camera update's own)
float g_center[3] = {};
uint64_t g_openedAt = 0;
uintptr_t g_jinAt = 0;    // the Jin it was opened on
int g_kills = 0;
float g_kiPaid = 0.0f;
uint64_t g_lastStatus = 0;
Settings g_now;           // the settings it was opened with

// The pose: one slot a bound enemy, keyed by his job's output (palette + 0x40).
struct PoseSlot {
    std::atomic<uintptr_t> output{0};
    std::atomic<uint64_t> snapAfter{0};
    std::atomic<int> taken{0};      // joints taken (0: not yet)
    std::atomic<uint32_t> writes{0};
    std::atomic<bool> tooBig{false};
    std::mutex lock;
    float buf[kMostJoints * 16];
};
PoseSlot g_pose[kMostBound];
std::atomic<int> g_posing{0};  // slots in use (the pose hook's quick look)

// The last attacker of the onryō (the harm guard).
std::atomic<uintptr_t> g_attacker{0};
std::atomic<uint64_t> g_attackerAt{0};
std::atomic<uint32_t> g_spared{0};

// The realm's look (render/RealmMath.h): its fade's times (the camera update writes, the render
// thread's RealmScene reads), the killed whose red fades (g_lock), and the 10 s line's counts.
std::atomic<uint64_t> g_realmOpenAt{0};
std::atomic<uint64_t> g_realmCloseAt{0};
std::atomic<bool> g_realmCut{false};
struct Dying {
    uintptr_t person = 0;
    uint64_t at = 0;
};
Dying g_dying[kMostBound];
std::atomic<uint32_t> g_realmScenes{0};
std::atomic<int> g_realmBodies{0}, g_realmLimbless{0}, g_realmCaps{0}, g_realmSprites{0}, g_realmDims{0};
std::atomic<bool> g_realmSaid{false};  // the first scene's line, once an opening

// One strike (Kanashibari.h StrikeAmount): the bosses' strikes taken in this realm (g_lock).
struct BossStrikes {
    uintptr_t person = 0;
    int strikes = 0;
};
BossStrikes g_bossStrikes[kMostBound];
std::atomic<uint32_t> g_arrowsSpared{0};
constexpr uint64_t kLaunchMs = 6000;    // an arrow loosed this recently: its archer is in the fight
constexpr uintptr_t kHitAttacker = 0x48;  // the damage function's hit (HitLog.cpp)
constexpr uintptr_t kHitAmount = 0x94;  // below 0 is damage

// The look (the blend's own, the game's thread).
Ease g_ease;
std::atomic<bool> g_cut{false};  // a hard close: the red goes at once
int g_names = 0;                 // 0 not checked, 1 every name matches the exe's table, -1 not
bool g_writing = false;

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CopyIn(void* to, uintptr_t from, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CopyOut(uintptr_t to, const void* from, size_t bytes) {
    if (to < 0x10000) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(to), from, bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t OutputOf(uintptr_t person) {
    uintptr_t palette = 0;
    return ReadValue(person + deathprobe::kPalette, &palette) && palette >= 0x10000
               ? palette + deathprobe::kPaletteFirst
               : 0;
}

// Alive (health over 0 and life state 0); `read` false when he can not be read (gone).
bool Alive(uintptr_t person, bool* read) {
    float health = 0.0f;
    int32_t life = -1;
    *read = ReadValue(person + kHealth, &health) && ReadValue(person + gamemove::kLifeState, &life);
    return *read && health > 0.0f && life == 0;
}

void Banner(const char* text) {
    xr::debugpanellayer::ShowBanner(text, kBannerMs, ki::kYawDeg, ki::kPitchDeg);
}

// The pose slot of `person` taken (the freeze from `snapAfter`), or none with `freeze no`.
void Freeze(int i, uintptr_t person, uint64_t snapAfter) {
    PoseSlot& s = g_pose[i];
    std::lock_guard guard(s.lock);
    s.taken.store(0, std::memory_order_relaxed);
    s.writes.store(0, std::memory_order_relaxed);
    s.tooBig.store(false, std::memory_order_relaxed);
    s.snapAfter.store(snapAfter, std::memory_order_relaxed);
    const uintptr_t output = OutputOf(person);
    s.output.store(output, std::memory_order_release);
    if (output) g_posing.fetch_add(1, std::memory_order_relaxed);
}

void Unfreeze(int i) {
    PoseSlot& s = g_pose[i];
    std::lock_guard guard(s.lock);
    if (s.output.exchange(0, std::memory_order_acq_rel)) g_posing.fetch_sub(1, std::memory_order_relaxed);
    s.taken.store(0, std::memory_order_relaxed);
}

// Bound `i` taken out of the realm (killed, gone, let go): the last one moved into its place.
void Drop(int i) {
    std::lock_guard lock(g_lock);
    Unfreeze(i);
    // His own time back (a killed one's death plays at his speed).
    if (g_bound[i].timeId >= 0) {
        mushin::ReleaseTime(g_bound[i].timeId);
        g_bound[i].timeId = -1;
    }
    const int last = g_count - 1;
    if (i != last) {
        g_bound[i] = g_bound[last];
        // The pose slot follows its person.
        PoseSlot& from = g_pose[last];
        PoseSlot& to = g_pose[i];
        std::scoped_lock both(from.lock, to.lock);
        const uintptr_t output = from.output.exchange(0, std::memory_order_acq_rel);
        const int taken = from.taken.load(std::memory_order_relaxed);
        if (taken > 0) std::memcpy(to.buf, from.buf, static_cast<size_t>(taken) * 64);
        to.taken.store(taken, std::memory_order_relaxed);
        to.writes.store(from.writes.load(std::memory_order_relaxed), std::memory_order_relaxed);
        to.tooBig.store(from.tooBig.load(std::memory_order_relaxed), std::memory_order_relaxed);
        to.snapAfter.store(from.snapAfter.load(std::memory_order_relaxed), std::memory_order_relaxed);
        to.output.store(output, std::memory_order_release);
        from.taken.store(0, std::memory_order_relaxed);
    }
    g_bound[last] = Bound();
    g_count = last;
}

// `person`'s red fades over realm::kDyingMs (RealmScene) from `now`: killed in the realm, or let go
// as it closes (the realm's own fade is shorter), not cut at once. The oldest slot is taken.
void Fade(uintptr_t person, uint64_t now) {
    std::lock_guard lock(g_lock);
    Dying* slot = &g_dying[0];
    for (Dying& d : g_dying) {
        if (!d.person) {
            slot = &d;
            break;
        }
        if (d.at < slot->at) slot = &d;
    }
    slot->person = person;
    slot->at = now ? now : 1;
}

void CloseRealm(uintptr_t jin, Close why, uint64_t now) {
    if (!g_realm) return;
    int released = 0, staggered = 0;
    while (g_count > 0) {
        const uintptr_t person = g_bound[g_count - 1].person;
        bool read = false;
        if (Alive(person, &read)) {
            ++released;
            if (enemyreaction::OnAsked(person, jin, kStun, "kanashibari")) ++staggered;
        }
        if (read && !HardClose(why)) Fade(person, now);
        Drop(g_count - 1);
    }
    g_realm = false;
    g_open.store(false, std::memory_order_relaxed);
    if (HardClose(why)) g_cut.store(true, std::memory_order_relaxed);
    g_realmCut.store(HardClose(why), std::memory_order_relaxed);
    g_realmCloseAt.store(now ? now : 1, std::memory_order_release);
    float have = 0.0f;
    const bool known = ki::Read(jutsu::Base(), &have);
    xr::CuePulse(0.5f, 250);
    Banner("Shurado: the Shura kekkai closes");
    Log("%s: CLOSED (%s) after %.1f s: %d kill(s), %.1f %s paid, %.2f left%s; %d let go, %d of them staggered",
        kName, CloseName(why), g_openedAt ? (now - g_openedAt) / 1000.0 : 0.0, g_kills, g_kiPaid, ki::Unit(),
        known ? have : -1.0f, known ? "" : " (not known)", released, staggered);
}

void OpenRealm(uintptr_t jin, bool dead, uint64_t now) {
    if (g_realm) return;
    const char* refuse = nullptr;
    float me[3] = {};
    if (!jin || dead) {
        refuse = !jin ? "the onryo is not found" : "the onryo is down";
    } else if (!ReadValue(jin + kPlace, &me) || !std::isfinite(me[0] + me[1] + me[2])) {
        refuse = "the onryo's place is not read";
    }
    // Who it takes (Kanashibari.h SelectTargets): looked for a little past the reach, so the ones
    // just out of it are named in the log too.
    constexpr int kLooked = 48;
    debugtools::NearFoe foes[kLooked];
    debugtools::FoeCount count;
    Candidate cands[kLooked];
    Skip why[kLooked];
    int picked[kLooked] = {};
    int n = 0;
    const float reach = TargetReachCm(g_now);
    // An archer who shot at the onryo in the last kLaunchMs is in the fight even when the census
    // does not have him (2026-12-16 12:20: "archers came out of nowhere").
    float launches[8][3] = {};
    const int launched = arrows::RecentLaunches(launches, 8, kLaunchMs);
    int shooters = 0;
    if (!refuse) {
        n = debugtools::AllFoesNear(foes, kLooked, std::fmin(reach * 1.5f, 6000.0f), &count);
        for (int i = 0; i < n; ++i) {
            Candidate& c = cands[i];
            c.who = foes[i].who;
            c.flatCm = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
            c.aware = foes[i].aware;
            const float at[3] = {me[0] + foes[i].dx, me[1] + foes[i].dy, me[2] + foes[i].dz};
            if (!c.aware && NearLaunch(at, launches, launched)) {
                c.aware = true;
                ++shooters;
            }
            c.alive = c.who && Alive(c.who, &c.read);
        }
    }
    const int chosen = SelectTargets(cands, n, g_now.engaged, reach, g_now.most, why, picked);
    uintptr_t who[kMostBound] = {};
    float places[kMostBound][3] = {};
    int take = 0, skipped = 0;
    int skips[static_cast<int>(Skip::Count)] = {};
    for (int k = 0; k < chosen && take < kMostBound; ++k) {
        const int i = picked[k];
        if (!ReadValue(cands[i].who + kPlace, &places[take])) {
            why[i] = Skip::NotRead;
            ++skipped;
            continue;
        }
        who[take++] = cands[i].who;
    }
    for (int i = 0; i < n; ++i) ++skips[static_cast<int>(why[i])];
    if (!refuse && take == 0) {
        refuse = g_now.engaged ? "no enemy in the fight within reach" : "no living enemy within reach";
    }
    if (refuse) {
        g_open.store(false, std::memory_order_relaxed);
        Log("%s: NOT opened: %s (%s within %.0f m; %d listed: %d unaware, %d too far, %d down, %d not read)", kName,
            refuse, g_now.engaged ? "engaged" : "near", reach / 100.0f, n, skips[static_cast<int>(Skip::NotEngaged)],
            skips[static_cast<int>(Skip::TooFar)], skips[static_cast<int>(Skip::Down)],
            skips[static_cast<int>(Skip::NotRead)] + skipped);
        jutsu::Refund(jutsu::Spell::Kanashibari, refuse);
        xr::CuePulse(0.2f, 40);
        Banner("Shurado: no enemy to take");
        return;
    }
    Spot spots[kMostBound];
    PlanRing(me, places, take, g_now.ringCm, spots);
    int parried = 0;
    bool played[kMostBound] = {};
    {
        std::lock_guard lock(g_lock);
        g_count = 0;
        for (int i = 0; i < take; ++i) {
            Bound& b = g_bound[g_count];
            b = Bound();
            b.person = who[i];
            std::memcpy(b.from, places[i], sizeof(b.from));
            b.spot = spots[i];
            ++g_count;
        }
    }
    for (int i = 0; i < take; ++i) {
        // The parry pose: his own Blocked reaction, then his pose taken a moment later.
        played[i] = enemyreaction::OnAsked(who[i], jin, enemyreaction::kBlocked, "kanashibari");
        if (played[i]) ++parried;
        if (g_now.freeze) Freeze(i, who[i], now + g_now.poseMs);
    }
    std::memcpy(g_center, me, sizeof(g_center));
    g_realm = true;
    g_openedAt = now;
    g_lastStatus = now;
    g_jinAt = jin;
    g_jinSeenAt = now;
    g_kills = 0;
    g_kiPaid = 0.0f;
    g_cut.store(false, std::memory_order_relaxed);
    g_realmCut.store(false, std::memory_order_relaxed);
    g_realmCloseAt.store(0, std::memory_order_relaxed);
    g_realmOpenAt.store(now ? now : 1, std::memory_order_release);
    g_realmSaid.store(false, std::memory_order_relaxed);
    {
        std::lock_guard lock(g_lock);
        for (Dying& d : g_dying) d = Dying();
        for (BossStrikes& b : g_bossStrikes) b = BossStrikes();
    }
    g_arrowsSpared.store(0, std::memory_order_relaxed);
    xr::CuePulse(1.0f, 400);
    Banner("Shurado: the Shura kekkai opens");
    float have = 0.0f;
    const bool known = ki::Read(jutsu::Base(), &have);
    Log("%s: OPENED: the Shura kekkai at (%.0f, %.0f, %.0f): %d enemy(ies) bound (%s within %.0f m; %d listed: "
        "%d in the fight, %d unaware, %d of them shot at the onryo (%d arrows in %llu s); left: %d unaware, %d too "
        "far, %d over the cap of %d, %d down, %d not read), pulled to a %.1f m ring over %.2f s; %d play the parry "
        "pose; %s; %.2f %s, %.1f a kill; the realm's look %s; one strike kills (a boss two), no guard or dodge%s",
        kName, me[0], me[1], me[2], take, g_now.engaged ? "engaged" : "near", reach / 100.0f, n, count.aware,
        count.unaware, shooters, launched, static_cast<unsigned long long>(kLaunchMs / 1000), skips[static_cast<int>(Skip::NotEngaged)], skips[static_cast<int>(Skip::TooFar)],
        skips[static_cast<int>(Skip::OverCap)], g_now.most, skips[static_cast<int>(Skip::Down)],
        skips[static_cast<int>(Skip::NotRead)], g_now.ringCm / 100.0f, g_now.pullMs / 1000.0, parried,
        g_now.freeze ? "frozen as statues" : "not frozen (freeze no)", known ? have : -1.0f, ki::Unit(),
        ki::Cost(ki::Ability::Kanashibari, 1.0f), g_now.realm ? "drawn (kana_realm on)" : "not drawn (kana_realm off)",
        g_now.parry ? "; the frontal parry (parry yes)" : "");
    for (int i = 0; i < take; ++i) {
        int32_t archetype = -1;
        ReadValue(who[i] + animal::kArchetype, &archetype);
        Log("%s: bound %llX (%s): from (%.0f, %.0f) to (%.0f, %.0f), facing %.0f deg; his attack %s; %s", kName,
            static_cast<unsigned long long>(who[i]), animal::Name(archetype), places[i][0], places[i][1],
            spots[i].at[0], spots[i].at[1], spots[i].yaw,
            played[i] ? "cut by the parry pose (the game's Blocked reaction)" : "NOT cut (the Blocked reaction refused)",
            !g_now.freeze                  ? "not frozen (freeze no)"
            : mushin::TimeDilationReady() ? "his own time to be held still after the pose"
                                          : "NOT frozen in time (the game's time dilation not found in this exe)");
    }
    // Who was left, and why (at most 16 lines).
    for (int i = 0, said = 0; i < n && said < 16; ++i) {
        if (why[i] == Skip::Taken) continue;
        ++said;
        Log("%s: left %llX (%s) at %.1f m: %s", kName, static_cast<unsigned long long>(cands[i].who),
            animal::Name(foes[i].archetype), cands[i].flatCm / 100.0f, SkipName(why[i]));
    }
}

// One bound enemy this update: killed (true: paid, taken out), or pinned on his slide or spot.
bool StepBound(int i, uintptr_t jin, uint64_t now, Close* why) {
    Bound& b = g_bound[i];
    bool read = false;
    const bool alive = Alive(b.person, &read);
    if (!read) {
        Log("%s: %llX is gone (not read): let go", kName, static_cast<unsigned long long>(b.person));
        Drop(i);
        return true;
    }
    if (!alive) {
        const uintptr_t base = jutsu::Base();
        float have = 0.0f;
        const bool known = ki::Read(base, &have);
        const KillCost k = OnKill(have, ki::Cost(ki::Ability::Kanashibari, 1.0f), ki::Free() || !known);
        const bool paid = k.pay > 0.0f && ki::Pay(base, ki::Ability::Kanashibari, k.pay);
        if (paid) g_kiPaid += k.pay;
        ++g_kills;
        Log("%s: KILL %d in the realm: %llX; %.2f %s %s (%.2f before)%s", kName, g_kills,
            static_cast<unsigned long long>(b.person), k.pay, ki::Unit(),
            k.pay > 0.0f ? (paid ? "paid" : "NOT paid (the spend failed)") : "(free)", known ? have : -1.0f,
            k.close ? ": Ki is out" : "");
        xr::CuePulse(0.6f, 120);
        Fade(b.person, now);  // his red fades, not cut at once
        Drop(i);
        if (k.close) *why = Close::KiOut;
        return true;
    }
    // Frozen in time once the parry pose is taken (Kanashibari.h PlanTime).
    {
        const bool want = g_now.freeze && g_now.frozenTime < 1.0f && now >= g_openedAt + g_now.poseMs;
        const bool present = b.timeId >= 0 && mushin::TimeHeld(b.person, b.timeId);
        const TimePlan plan = PlanTime(want, b.timeId, present, b.timeAt, now);
        int id = -1;
        if (plan.hold) id = mushin::HoldTime(b.person, g_now.frozenTime, kTimeHoldS);
        if (plan.release && b.timeId >= 0) mushin::ReleaseTime(b.timeId);
        if (plan.release || plan.hold) b.timeId = id;
        if (plan.hold && id >= 0) {
            b.timeAt = now;
            if (!b.timeSaid) {
                b.timeSaid = true;
                Log("%s: %llX frozen in time: the game's time dilation %d holds his own time at x%.3f (his "
                    "animation, moves and attacks), %.2f s after the bind",
                    kName, static_cast<unsigned long long>(b.person), id, g_now.frozenTime,
                    (now - g_openedAt) / 1000.0);
            }
        } else if (plan.hold && !b.timeSaid) {
            b.timeSaid = true;
            Log("%s: %llX could NOT be frozen in time (the game's time dilation refused): he is pinned and "
                "harmless, his pose held",
                kName, static_cast<unsigned long long>(b.person));
        }
    }
    float at[3];
    Slide(b.from, b.spot.at, PullShare(now - g_openedAt, g_now.pullMs), at);
    char said[160] = "";
    if (placejin::PlaceNow(b.person, at, b.spot.yaw, said, sizeof(said))) {
        b.failures = 0;
        if (!b.placed) b.placed = true;
    } else if (++b.failures >= kMostPlaceFailures) {
        Log("%s: %llX could not be pinned (%s): let go", kName, static_cast<unsigned long long>(b.person), said);
        enemyreaction::OnAsked(b.person, jin, kStun, "kanashibari");
        Drop(i);
        return true;
    }
    return false;
}

void Status(uint64_t now) {
    if (now - g_lastStatus < kStatusEveryMs) return;
    g_lastStatus = now;
    int frozen = 0, joints = 0;
    uint32_t writes = 0;
    for (int i = 0; i < g_count; ++i) {
        const int t = g_pose[i].taken.load(std::memory_order_relaxed);
        if (t > 0) {
            ++frozen;
            joints = t;
        }
        writes += g_pose[i].writes.exchange(0, std::memory_order_relaxed);
    }
    float have = 0.0f;
    const bool known = ki::Read(jutsu::Base(), &have);
    Log("%s: open %.0f s: %d bound (%d frozen, %d joints, %u pose writes in 10 s), %d kill(s), %.2f %s%s, "
        "%u hit(s) of the bound on the onryo spared",
        kName, (now - g_openedAt) / 1000.0, g_count, frozen, joints, writes, g_kills, known ? have : -1.0f, ki::Unit(),
        known ? "" : " (not known)", g_spared.exchange(0, std::memory_order_relaxed));
    Log("%s: realm: %u scene(s) in 10 s; %d bodies drawn (%d by their feet and hips only), %d capsules, %d of the "
        "onryo's own dimmed, %d sprites",
        kName, g_realmScenes.exchange(0, std::memory_order_relaxed), g_realmBodies.load(std::memory_order_relaxed),
        g_realmLimbless.load(std::memory_order_relaxed), g_realmCaps.load(std::memory_order_relaxed),
        g_realmDims.load(std::memory_order_relaxed), g_realmSprites.load(std::memory_order_relaxed));
}

// The damage step (JinBuffsGame.h SetHarmGuard, the game's thread): a hit of a bound enemy does
// nothing.
float HarmGuard(uintptr_t jin, float damage) {
    (void)jin;
    if (!g_open.load(std::memory_order_relaxed)) return damage;
    const uint64_t now = GetTickCount64();
    const uintptr_t attacker = g_attacker.load(std::memory_order_relaxed);
    if (!attacker || now - g_attackerAt.load(std::memory_order_relaxed) > kAttackerFreshMs) return damage;
    if (!IsBound(attacker)) return damage;
    const uint32_t n = g_spared.fetch_add(1, std::memory_order_relaxed) + 1;
    if (n <= 4) {
        Log("%s: a hit of %.1f by the bound %llX on the onryo does nothing (kanashibari)", kName, damage,
            static_cast<unsigned long long>(attacker));
    }
    return 0.0f;
}

bool NamesMatch() {
    __try {
        const auto* table = reinterpret_cast<const char* const*>(
            reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + steady::kNamesTable);
        for (const legendsworld::Red& r : kShuraLook) {
            const char* want = legendsworld::NameOf(r.id);
            const char* got = table[r.id];
            if (!*want || !got || std::strcmp(got, want) != 0) {
                Log("%s: sky: parameter %d is not %s in this exe: the red stays away", kName, r.id, want);
                return false;
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("%s: sky: the exe's name table could not be read: the red stays away", kName);
        return false;
    }
}

// --- The realm's look: the bodies' joints (render/RealmMath.h) --------------------------------------
//
// Each body's joints are found by the names of Jin's own (realm::kJinJoint; BodyViewGame.cpp's way:
// a rig's joint names are hashes, [[[def+0x190]+0x18]+0x20], `count` at +0x18) and read from his
// world palette ([person+0x278], joint i at entry i + 1, its place at +0x30). Once per rig.

struct RigRoles {
    uintptr_t def = 0;
    int32_t count = 0;
    int joint[realm::kJoints];
};
RigRoles g_rigs[24];
int g_rigNext = 0;
uintptr_t g_namesOf = 0;                  // the Jin whose names these are
uint64_t g_roleNames[realm::kJoints] = {};    // Jin's joints' name hashes, by role
std::mutex g_rigLock;                     // the render thread's (RealmScene), one pair at a time

bool RigOf(uintptr_t def, int32_t* count, uintptr_t* hashes) {
    uintptr_t skeleton = 0, rig = 0;
    return def >= 0x10000 && ReadValue(def + dismember::kSkeletonAt, &skeleton) && skeleton >= 0x10000 &&
           ReadValue(skeleton + 0x18, &rig) && rig >= 0x10000 && ReadValue(rig + 0x18, count) && *count > 0 &&
           *count <= dismember::kMostJoints && ReadValue(rig + 0x20, hashes) && *hashes >= 0x10000;
}

// Jin's names by role, once per Jin.
bool JinNames(uintptr_t jin) {
    if (jin && jin == g_namesOf) return true;
    g_namesOf = 0;
    for (RigRoles& r : g_rigs) r = RigRoles();
    uintptr_t def = 0, hashes = 0;
    int32_t count = 0;
    if (!jin || !ReadValue(jin + dismember::kDefAt, &def) || !RigOf(def, &count, &hashes)) return false;
    for (int r = 0; r < realm::kJoints; ++r) {
        g_roleNames[r] = 0;
        if (realm::kJinJoint[r] < count) ReadValue(hashes + static_cast<uintptr_t>(realm::kJinJoint[r]) * 8, &g_roleNames[r]);
    }
    if (!g_roleNames[realm::Hips] || !g_roleNames[realm::Neck]) return false;
    g_namesOf = jin;
    return true;
}

// A rig's joints by role (-1: not in it), once per definition.
const RigRoles* RolesOf(uintptr_t def) {
    for (const RigRoles& r : g_rigs) {
        if (r.def == def) return &r;
    }
    RigRoles r;
    r.def = def;
    for (int& j : r.joint) j = -1;
    uintptr_t hashes = 0;
    if (RigOf(def, &r.count, &hashes)) {
        int found = 0;
        for (int j = 0; j < r.count && found < realm::kJoints; ++j) {
            uint64_t h = 0;
            if (!ReadValue(hashes + static_cast<uintptr_t>(j) * 8, &h) || !h) break;
            for (int k = 0; k < realm::kJoints; ++k) {
                if (r.joint[k] < 0 && h == g_roleNames[k]) {
                    r.joint[k] = j;
                    ++found;
                }
            }
        }
    }
    g_rigs[g_rigNext] = r;
    const RigRoles* out = &g_rigs[g_rigNext];
    g_rigNext = (g_rigNext + 1) % static_cast<int>(sizeof(g_rigs) / sizeof(g_rigs[0]));
    return out;
}

// `who`'s joints into `body` (false: no hips and neck read: not drawn).
bool BodyOf(uintptr_t who, realm::Body* body) {
    *body = realm::Body();
    body->feetKnown = ReadValue(who + kPlace, &body->feet) && realm::Finite3(body->feet);
    uintptr_t def = 0, palette = 0;
    if (!ReadValue(who + dismember::kDefAt, &def) || def < 0x10000) return false;
    const RigRoles* roles = RolesOf(def);
    if (!roles || !ReadValue(who + dismember::kJointsAt, &palette) || palette < 0x10000) return false;
    for (int k = 0; k < realm::kJoints; ++k) {
        const int j = roles->joint[k];
        body->known[k] = j >= 0 && j < roles->count &&
                         CopyIn(body->joint[k], palette + static_cast<uintptr_t>(j + 1) * 0x40 + 0x30, 12) &&
                         realm::Finite3(body->joint[k]);
    }
    if (!body->known[realm::Hips] || !body->known[realm::Neck]) return false;
    // A torn or unposed palette (the joints at one place, or far apart) is not a body.
    const float* h = body->joint[realm::Hips];
    const float* n = body->joint[realm::Neck];
    const float len = std::sqrt((n[0] - h[0]) * (n[0] - h[0]) + (n[1] - h[1]) * (n[1] - h[1]) +
                                (n[2] - h[2]) * (n[2] - h[2]));
    return len > 10.0f && len < 120.0f;
}

}  // namespace

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    {
        std::lock_guard lock(g_settingsLock);
        g_settings = s;
    }
    g_enabled.store(s.on, std::memory_order_relaxed);
    if (!s.on) {
        Log("%s: %s: the secret jutsu does nothing (its sign is refused)", kName,
            exists ? "kanashibari.txt says off" : "no kanashibari.txt");
        if (g_open.load(std::memory_order_relaxed)) g_askClose.store(true, std::memory_order_relaxed);
    } else {
        Log("%s: kanashibari.txt: reach %.0f m, ring %.1f m, pull %.2f s, at most %d, leave %.0f m, pose after %.2f s, "
            "freeze %s, frontal parry %s, sky %s (strength %.2f); kana_targets %s, kana_radius %.0f m; kana_realm %s "
            "(dark %.2f, red %.2f %.2f %.2f, %d crows, %d leaves, smoke %s); the bound's own time x%.3f",
            kName, s.reachCm / 100.0f, s.ringCm / 100.0f, s.pullMs / 1000.0, s.most, s.leaveCm / 100.0f,
            s.poseMs / 1000.0, s.freeze ? "yes" : "no", s.parry ? "yes" : "no", s.sky ? "red" : "none",
            s.skyStrength, s.engaged ? "engaged" : "near", s.radiusCm / 100.0f, s.realm ? "on" : "off", s.realmDark,
            s.enemyRed[0], s.enemyRed[1], s.enemyRed[2], s.crows, s.leaves, s.smoke ? "on" : "off", s.frozenTime);
    }
    if (s.badLines > 0) {
        Log("%s: %d line(s) of kanashibari.txt not understood, the first: \"%s\"", kName, s.badLines,
            s.firstBad.c_str());
    }
}

bool Enabled() { return g_enabled.load(std::memory_order_relaxed); }

bool Open() { return g_open.load(std::memory_order_relaxed); }

bool AskOpen() {
    if (!Enabled()) {
        jutsu::Say(jutsu::Spell::Kanashibari, "turned off in its settings file");
        return false;
    }
    if (!jinbuffs::SetHarmGuard(&HarmGuard)) {
        Log("%s: the damage step could not be hooked (safe mode, or its code not found): the bound may still "
            "hurt the onryo",
            kName);
    }
    g_open.store(true, std::memory_order_relaxed);
    g_askClose.store(false, std::memory_order_relaxed);
    g_askOpen.store(true, std::memory_order_release);
    Log("%s: the sign is made: the Shura kekkai opens on the next update", kName);
    return true;
}

void AskClose() {
    g_askClose.store(true, std::memory_order_release);
    Log("%s: the sign again: the Shura kekkai closes on the next update", kName);
}

void GameStep(uintptr_t jin, bool dead, uint64_t now) {
    const bool stale = Stale(g_lastStep, now);
    const uint64_t gap = g_lastStep && now > g_lastStep ? now - g_lastStep : 0;
    g_lastStep = now;
    if (g_askOpen.exchange(false, std::memory_order_acquire)) {
        if (!g_realm) {
            Settings s;
            {
                std::lock_guard lock(g_settingsLock);
                s = g_settings;
            }
            {
                std::lock_guard lock(g_lock);
                g_now = s;
            }
            OpenRealm(jin, dead, now);
        }
    }
    if (!g_realm) {
        g_askClose.store(false, std::memory_order_relaxed);
        g_stepAt.store(0, std::memory_order_relaxed);
        return;
    }
    g_stepAt.store(now, std::memory_order_relaxed);
    Watch w;
    // The onryo not found for kPoseFreshMs (one frame's miss is not a load), or no update for kStaleMs.
    if (jin) g_jinSeenAt = now;
    const bool noJin = !jin && g_jinSeenAt && now - g_jinSeenAt > kPoseFreshMs;
    w.lost = noJin || stale;
    if (w.lost) {
        Log("%s: %s while the realm is open (%llu ms since the last update)", kName,
            noJin ? "the onryo is not found" : "the camera update stopped", static_cast<unsigned long long>(gap));
    }
    w.sign = g_askClose.exchange(false, std::memory_order_acquire);
    w.off = !Enabled();
    w.down = dead;
    w.cutscene = clockslot::CutsceneNow(now) || clockslot::MenuNow(now);
    w.load = jin && g_jinAt && jin != g_jinAt;
    w.leaveCm = g_now.leaveCm;
    float me[3] = {};
    if (jin && ReadValue(jin + kPlace, &me)) {
        w.apartCm = std::sqrt((me[0] - g_center[0]) * (me[0] - g_center[0]) +
                              (me[1] - g_center[1]) * (me[1] - g_center[1]));
    }
    float have = 0.0f;
    const bool known = ki::Read(jutsu::Base(), &have);
    w.kiOut = KiOut(have, known, ki::Free());
    w.bound = g_count;
    Close why = WhyClose(w);
    if (why == Close::None) {
        for (int i = g_count - 1; i >= 0; --i) {
            Close kill = Close::None;
            StepBound(i, jin, now, &kill);
            if (kill != Close::None) {
                why = kill;
                break;
            }
        }
        if (why == Close::None && g_count <= 0) why = Close::Empty;
    }
    if (why != Close::None) {
        CloseRealm(jin, why, now);
        return;
    }
    Status(now);
}

void OnBlend(uint8_t* set, bool cutscene) {
    Settings s;
    {
        std::lock_guard lock(g_settingsLock);
        s = g_settings;
    }
    const bool cut = cutscene || g_cut.exchange(false, std::memory_order_relaxed) || !s.sky;
    const float w = g_ease.Step(g_open.load(std::memory_order_relaxed) && s.sky, cut, GetTickCount64(), s.easeMs,
                                s.backMs) *
                    s.skyStrength;
    if (!set || !(w > 0.0f)) {
        if (g_writing) Log("%s: sky: the game's own again", kName);
        g_writing = false;
        return;
    }
    if (g_names == 0) g_names = NamesMatch() ? 1 : -1;
    if (g_names < 0 || !steady::LooksLikeSet(set)) return;
    const int wrote = ApplyLook(set, w, s.radiusScale);
    if (!g_writing) {
        g_writing = true;
        Log("%s: sky: the Shura realm's red, %d of %d parameters of the blended set", kName, wrote, kShuraLookCount);
    }
}

void OnPoseJob(uintptr_t job, uintptr_t joints, uintptr_t output) {
    if (g_posing.load(std::memory_order_relaxed) <= 0 || !joints || !output) return;
    // The camera update stopped (a load, a pause): no statue is kept (PoseFresh).
    if (!PoseFresh(g_stepAt.load(std::memory_order_relaxed), GetTickCount64())) return;
    for (PoseSlot& s : g_pose) {
        if (s.output.load(std::memory_order_acquire) != output) continue;
        std::lock_guard guard(s.lock);
        if (s.output.load(std::memory_order_relaxed) != output) return;
        const int taken = s.taken.load(std::memory_order_relaxed);
        if (taken == 0) {
            if (GetTickCount64() < s.snapAfter.load(std::memory_order_relaxed) || s.tooBig.load()) return;
            uint64_t countField = 0;
            if (!ReadValue(job + kJobCount, &countField)) return;
            const int count = static_cast<int>(static_cast<uint32_t>(countField));
            if (count <= 0 || count > kMostJoints) {
                s.tooBig.store(true, std::memory_order_relaxed);
                return;
            }
            if (CopyIn(s.buf, joints, static_cast<size_t>(count) * 64)) {
                s.taken.store(count, std::memory_order_relaxed);
            }
            return;
        }
        uint64_t countField = 0;
        if (!ReadValue(job + kJobCount, &countField) || static_cast<int>(static_cast<uint32_t>(countField)) != taken) {
            return;  // another rig's job on his palette: left alone
        }
        if (CopyOut(joints, s.buf, static_cast<size_t>(taken) * 64)) s.writes.fetch_add(1, std::memory_order_relaxed);
        return;
    }
}

bool Parries(uintptr_t target, const float from[3]) {
    if (!target || !g_open.load(std::memory_order_relaxed)) return false;
    std::lock_guard lock(g_lock);
    if (!g_now.parry) return false;
    for (int i = 0; i < g_count; ++i) {
        if (g_bound[i].person != target) continue;
        float place[3] = {};
        if (!ReadValue(target + kPlace, &place)) std::memcpy(place, g_bound[i].spot.at, sizeof(place));
        return FromFront(g_bound[i].spot.yaw, place, from);
    }
    return false;
}

bool IsBound(uintptr_t person) {
    if (!person || !g_open.load(std::memory_order_relaxed)) return false;
    std::lock_guard lock(g_lock);
    for (int i = 0; i < g_count; ++i) {
        if (g_bound[i].person == person) return true;
    }
    return false;
}

void OnDamage(uintptr_t target, uintptr_t hit, bool byEnemy, bool onJin) {
    if (!g_open.load(std::memory_order_relaxed) || !target || hit < 0x10000) return;
    uintptr_t attacker = 0;
    float amount = 0.0f;
    if (!ReadValue(hit + kHitAttacker, &attacker) || !ReadValue(hit + kHitAmount, &amount)) return;
    if (!(amount < 0.0f)) return;
    if (onJin) {
        // A bound enemy's hit (his arrow too: loosed where he stands or stood) does nothing.
        bool bound = attacker && IsBound(attacker);
        const char* how = "his hit";
        if (!bound) {
            float launches[4][3] = {};
            const int n = arrows::RecentLaunches(launches, 4, 1500);
            std::lock_guard lock(g_lock);
            for (int i = 0; i < g_count && !bound && n > 0; ++i) {
                // Anywhere along his slide to the ring (he may shoot while pulled).
                for (int k = 0; k <= 4 && !bound; ++k) {
                    float along[3];
                    Slide(g_bound[i].from, g_bound[i].spot.at, static_cast<float>(k) / 4.0f, along);
                    bound = NearLaunch(along, launches, n);
                }
                if (bound) {
                    attacker = g_bound[i].person;
                    how = "his arrow";
                }
            }
        }
        if (!bound) return;
        float zero = 0.0f;
        CopyOut(hit + kHitAmount, &zero, sizeof(zero));
        const uint32_t k = g_arrowsSpared.fetch_add(1, std::memory_order_relaxed) + 1;
        if (k <= 6) {
            Log("%s: %s of %.1f by the bound %llX on the onryo does nothing (the damage function)", kName, how, -amount,
                static_cast<unsigned long long>(attacker));
        }
        return;
    }
    if (byEnemy || !IsBound(target)) return;
    float health = 0.0f;
    int32_t archetype = -1;
    if (!ReadValue(target + kHealth, &health) || !(health > 0.0f)) return;
    ReadValue(target + animal::kArchetype, &archetype);
    const bool boss = hitskill::KindOf(animal::Flags(archetype), archetype) == hitskill::Kind::Boss;
    int before = 0;
    if (boss) {
        std::lock_guard lock(g_lock);
        BossStrikes* slot = nullptr;
        for (BossStrikes& b : g_bossStrikes) {
            if (b.person == target) {
                slot = &b;
                break;
            }
            if (!slot && !b.person) slot = &b;
        }
        if (slot) {
            slot->person = target;
            before = slot->strikes++;
        }
    }
    const float out = StrikeAmount(amount, health, boss, before);
    if (out == amount) return;
    CopyOut(hit + kHitAmount, &out, sizeof(out));
    Log("%s: one strike on the bound %llX (%s%s): %.1f damage made %.1f (health %.1f)%s", kName,
        static_cast<unsigned long long>(target), animal::Name(archetype), boss ? ", a boss" : "", -amount, -out, health,
        boss && before + 1 < kBossStrikes ? ": halved, one more kills" : ": a kill");
}

void NoteAttacker(uintptr_t attacker) {
    if (!attacker) return;
    g_attacker.store(attacker, std::memory_order_relaxed);
    g_attackerAt.store(GetTickCount64(), std::memory_order_relaxed);
}

float RealmWeight(uint64_t now) {
    const uint64_t openAt = g_realmOpenAt.load(std::memory_order_acquire);
    if (!openAt) return 0.0f;
    {
        std::lock_guard lock(g_settingsLock);
        if (!g_settings.realm || !g_settings.on) return 0.0f;
    }
    return realm::Weight(openAt, g_realmCloseAt.load(std::memory_order_acquire),
                         g_realmCut.load(std::memory_order_relaxed), now);
}

int OwnCaps(uintptr_t jin, realm::Scene* scene) {
    realm::Scene& sc = *scene;
    // The onryo's own forearms and hands (Jin's joints by index) and the blade in the hand: dimmed,
    // not inked.
    int dims = 0;
    const auto dim = [&](const float a[3], const float b[3], float r) {
        if (dims >= realm::kMostDims || sc.capCount >= realm::kMostCaps) return;
        if (!realm::Finite3(a) || !realm::Finite3(b)) return;
        realm::Cap& c = sc.cap[sc.capCount++];
        std::memcpy(c.a, a, sizeof(c.a));
        std::memcpy(c.b, b, sizeof(c.b));
        c.r = r;
        c.body = realm::kDimBody;
        ++dims;
    };
    uintptr_t palette = 0;
    if (jin && ReadValue(jin + dismember::kJointsAt, &palette) && palette >= 0x10000) {
        const int arms[2][2] = {{505, 513}, {553, 561}};
        for (const auto& arm : arms) {
            float elbow[3], wrist[3];
            if (CopyIn(elbow, palette + static_cast<uintptr_t>(arm[0] + 1) * 0x40 + 0x30, 12) &&
                CopyIn(wrist, palette + static_cast<uintptr_t>(arm[1] + 1) * 0x40 + 0x30, 12)) {
                float hand[3];
                realm::Along(elbow, wrist, 1.6f, hand);  // past the wrist: the hand and its fingers
                dim(elbow, hand, 9.0f);
            }
        }
    }
    float guard[3], tip[3];
    if (realhit::HeldBladeEnds(false, guard, tip)) dim(guard, tip, 4.0f);
    if (realhit::HeldBladeEnds(true, guard, tip)) dim(guard, tip, 4.0f);
    sc.bodyWeight[realm::kDimBody] = dims > 0 ? 1.0f : 0.0f;
    return dims;
}

bool RealmScene(uint64_t now, realm::Scene* out) {
    out->strength = 0.0f;
    out->capCount = 0;
    out->particleCount = 0;
    const uint64_t openAt = g_realmOpenAt.load(std::memory_order_acquire);
    if (!openAt) return false;
    const uint64_t closeAt = g_realmCloseAt.load(std::memory_order_acquire);
    const float weight = realm::Weight(openAt, closeAt, g_realmCut.load(std::memory_order_relaxed), now);
    if (!(weight > 0.0f)) return false;
    Settings s;
    {
        std::lock_guard lock(g_settingsLock);
        s = g_settings;
    }
    if (!s.realm || !s.on) return false;
    // Who is bound, the killed whose red fades, the middle and the onryo (g_lock).
    uintptr_t bound[kMostBound] = {};
    int count = 0;
    Dying dying[kMostBound];
    float center[3] = {};
    uintptr_t jin = 0;
    {
        std::lock_guard lock(g_lock);
        count = g_count < kMostBound ? g_count : kMostBound;
        for (int i = 0; i < count; ++i) bound[i] = g_bound[i].person;
        std::memcpy(dying, g_dying, sizeof(dying));
        std::memcpy(center, g_center, sizeof(center));
        jin = g_jinAt;
    }
    std::lock_guard rigs(g_rigLock);
    realm::Scene& sc = *out;
    sc.strength = weight;
    sc.time = realm::ShaderTime(now);
    sc.look.dark = s.realmDark;
    std::memcpy(sc.look.red, s.enemyRed, sizeof(sc.look.red));
    sc.look.crows = s.crows;
    sc.look.leaves = s.leaves;
    sc.look.smoke = s.smoke;
    sc.look.sky.scale = s.radiusScale;
    sc.look.sky.skyCm = s.skyCm;
    sc.look.sky.crowCm = s.crowCm;
    for (float& w : sc.bodyWeight) w = 0.0f;
    const bool names = JinNames(jin);
    int bodies = 0, limbless = 0;
    float feet[kMostBound][3] = {};
    int feetCount = 0;
    const auto add = [&](uintptr_t who, float w) {
        if (bodies >= realm::kMostBodies || !(w > 0.0f)) return;
        realm::Body body;
        if (!names || !BodyOf(who, &body)) return;
        const int made = realm::BodyCaps(body, bodies, sc.cap + sc.capCount);
        if (made <= 0) return;
        if (made <= 2) ++limbless;
        sc.capCount += made;
        sc.bodyWeight[bodies] = w;
        if (body.feetKnown && feetCount < kMostBound) std::memcpy(feet[feetCount++], body.feet, sizeof(body.feet));
        ++bodies;
    };
    for (int i = 0; i < count; ++i) add(bound[i], 1.0f);
    for (const Dying& d : dying) {
        if (d.person && now >= d.at) add(d.person, realm::DyingWeight(now - d.at));
    }
    const int dims = OwnCaps(jin, &sc);
    // The crows, leaves and smoke: the realm's own time from its opening; the crows scatter as it
    // fades out.
    const float t = static_cast<float>(now - openAt) / 1000.0f;
    const float scatter = closeAt ? 1.0f - weight : 0.0f;
    sc.particleCount = realm::Spawn(sc.look, center, feet, feetCount, t, scatter, sc.particle);
    g_realmScenes.fetch_add(1, std::memory_order_relaxed);
    g_realmBodies.store(bodies, std::memory_order_relaxed);
    g_realmLimbless.store(limbless, std::memory_order_relaxed);
    g_realmCaps.store(sc.capCount, std::memory_order_relaxed);
    g_realmDims.store(dims, std::memory_order_relaxed);
    g_realmSprites.store(sc.particleCount, std::memory_order_relaxed);
    if (!closeAt && !g_realmSaid.exchange(true, std::memory_order_relaxed)) {
        Log("%s: realm: the world in ink (dark %.2f), %d of %d bound drawn red (%d capsules; %s), %d of the onryo's "
            "own dimmed; %d crows round %.0f m up, %d leaves from %.0f m, smoke %s, the realm x%.1f (crows %.0f to "
            "%.0f m out, the fog wall's add / %.1f); in over %u ms, out over %u ms",
            kName, s.realmDark, bodies, count, sc.capCount, names ? "joints by Jin's names" : "Jin's names NOT read",
            dims, s.crows, s.crowCm / 100.0f, s.leaves, s.skyCm / 100.0f, s.smoke ? "on" : "off", s.radiusScale,
            realm::kCrowNearCm * s.radiusScale / 100.0f, realm::kCrowFarCm * s.radiusScale / 100.0f, s.radiusScale,
            realm::kInMs, realm::kOutMs);
    }
    return true;
}

}  // namespace tsv::kanashibari
