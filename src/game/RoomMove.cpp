#include "game/RoomMove.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/AirDash.h"
#include "game/ArmSprint.h"
#include "game/CombatPace.h"
#include "game/GhostHost.h"
#include "game/Launch.h"
#include "game/MushinGame.h"
#include "game/MushinLayers.h"
#include "game/MushinLocoGame.h"
#include "game/MushinSpeed.h"
#include "game/MoveSolveGame.h"
#include "game/RoomFollow.h"
#include "game/OwnDash.h"

namespace tsv::roommove {
namespace {

// In +0x93FA80, after it has checked the next position and before it copies it. rbx is
// the object.
constexpr uintptr_t kOffset = 0x93FBE5;
constexpr uint8_t kBytes[7] = {0x0F, 0x10, 0x83, 0x20, 0x02, 0x00, 0x00};  // movups xmm0, [rbx+220h]
constexpr uintptr_t kCurrent = 0x120;
constexpr uintptr_t kNext = 0x220;
constexpr ULONGLONG kFreshMs = 100;

SafetyHookMid g_hook;
std::atomic<bool> g_ready{false};
std::atomic<uintptr_t> g_jin{0};

// Combat pace and the finisher pull (CombatPace.h).
constexpr uintptr_t kCombatFlags = 0x5AC;  // in Jin: 0x20 while the game is in a fight [live]
constexpr uint8_t kInCombat = 0x20;
std::atomic<bool> g_paceOn{false};
// The game's fight flag, read each time Jin goes through the hook (GameFight).
std::atomic<bool> g_gameFight{false};
std::atomic<ULONGLONG> g_gameFightTick{0};
std::atomic<float> g_stick{0.0f};
// His own speed (the game's step over dt, cm/s), eased over about 0.1 s (JinSpeed).
std::atomic<float> g_speed{-1.0f};
std::atomic<ULONGLONG> g_speedTick{0};
std::atomic<ULONGLONG> g_stickTick{0};
std::atomic<bool> g_free{false};
std::atomic<bool> g_onFoot{false};  // not riding or climbing (Mushin's travel, SetOnFoot)
std::atomic<uintptr_t> g_foe{0};          // in a finisher, the enemy
std::atomic<float> g_dashFastest{0.0f};  // SetDash's: 0 the dash's own
std::atomic<float> g_dashPullTime{0.0f};
std::atomic<uintptr_t> g_dash{0};         // the mod's own dash (Mushin's, Kage-Kubi's): Jin to him, fast
std::atomic<ULONGLONG> g_foeSeenTick{0};  // the enemy goes through this hook too
std::atomic<float> g_foeAdd[2] = {};      // his share of the pull, for his next turn
std::atomic<uintptr_t> g_fighter{0};      // the last enemy who attacked or was hit
std::atomic<ULONGLONG> g_fighterTick{0};
// A pair holds Jin (CombatPace.h PairPause): the arbiter's word, and his own pair state.
std::atomic<bool> g_held{false};
std::atomic<ULONGLONG> g_heldTick{0};
// What the pace's pair pause decided in the last update, for the move solve (PairMoves).
std::atomic<bool> g_pairMoves{false};
std::atomic<ULONGLONG> g_pairMovesTick{0};
constexpr uintptr_t kComp = 0x9C8;        // in a person: his melee component
constexpr uintptr_t kPairState = 0x10B0;  // in it: int, -1 when in no pair (FakeAttack.cpp)
constexpr int kMostPauseLogs = 200;
constexpr float kStickMoves = 0.15f;  // the move stick this far: the game moves Jin itself

std::mutex g_lock;  // everything below
roomfollow::Mover g_mover;
float g_left[2] = {};
ULONGLONG g_askTick = 0;
// Strict room scale (RoomFollow.h UpdateStrict): the camera's last measure and the total it
// had taken in.
bool g_strict = true;
float g_ask[2] = {};
double g_askTotal[2] = {};
ULONGLONG g_strictTick = 0;
uintptr_t g_object = 0;
DWORD g_thread = 0;
LARGE_INTEGER g_last{};

bool ReadPlace(uintptr_t object, float out[2]) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(object + kCurrent), 2 * sizeof(float));
        return std::isfinite(out[0]) && std::isfinite(out[1]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uint8_t ReadByte(uintptr_t address) {
    __try {
        return *reinterpret_cast<const uint8_t*>(address);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// Jin's own pair state, or -1 when it cannot be read (then he is taken as in no pair).
int ReadPairState(uintptr_t jin) {
    __try {
        const uintptr_t comp = *reinterpret_cast<const uintptr_t*>(jin + kComp);
        if (comp < 0x10000) {
            return -1;
        }
        return *reinterpret_cast<const int*>(comp + kPairState);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// The game's new velocity (+0x200, cm/s in its own time; +0x93FBE5 copies it to +0x1E0), X and
// Y; zeros when it cannot be read or is not a number.
constexpr uintptr_t kVelocity = 0x200;
void ReadVelocity(uintptr_t object, float out[2], uintptr_t at = kVelocity) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(object + at), 2 * sizeof(float));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = out[1] = 0.0f;
    }
    if (!std::isfinite(out[0]) || !std::isfinite(out[1])) out[0] = out[1] = 0.0f;
}

combatpace::Pace g_pace;  // under g_lock
combatpace::PairPause g_pause;  // under g_lock
// Mushin's travel (MushinLayers.h TravelBlend, the owner 2026-12-06): the stretch blended from
// the game's own velocity (+0x200) and step rate (+0x240), and the step held to his velocity's
// distance.
mushinlayers::TravelBlend g_blend;    // under g_lock
mushinlayers::TravelBudget g_budget;  // under g_lock
mushinspeed::Stretch g_mushinSpeed;   // under g_lock (MushinSpeed.h)

// Mushin's speed (MushinSpeed.h): his ground run in the focus, `speed` x the sprint. Each of
// Jin's updates, after the focus's travel and footing (his real-time step). Logs once a second in
// the focus, and once as it ends (the scale back to 1 at once). Under g_lock.
void MushinSpeedStep(float step[2], float dt, bool walkGround, bool pair, bool dash,
                     ULONGLONG tick) {
    static ULONGLONG lastLog = 0;
    static uint32_t gates[mushinspeed::kGateCount] = {};
    static float most = 1.0f, before = 0.0f, after = 0.0f, time = 0.0f;
    static bool was = false;
    mushinspeed::In in;
    in.speed = mushin::SpeedNow();
    in.focus = mushin::Active();
    in.onFoot = g_onFoot.load(std::memory_order_relaxed);
    in.pair = pair;
    in.dash = dash;
    in.walkGround = walkGround;
    mushinloco::GaitSpeeds(&in.run, &in.sprint);
    in.dt = dt;
    const float length = std::sqrt(step[0] * step[0] + step[1] * step[1]);
    const float scale = g_mushinSpeed.Update(step, in);
    const bool on = in.focus && in.speed > mushinspeed::kSpeedLeast;
    if (on) {
        ++gates[static_cast<int>(g_mushinSpeed.gate())];
        most = std::fmax(most, scale);
        if (dt > 0.0f && dt <= 0.25f && std::isfinite(length)) {
            before += length;
            after += length * scale;
            time += dt;
        }
        if (!was) lastLog = tick;
    }
    const auto log = [&](const char* when) {
        Log("Mushin: speed x%.2f%s: %u updates scaled (up to x%.2f; %u standing), left as the "
            "game's: %u not his walk/run (jump, fall, dodge, roll, ...), %u a game move's step, "
            "%u a pair, %u the dash, %u not on foot; %.0f -> %.0f cm/s (run %.0f, sprint %.0f "
            "cm/s%s)",
            in.speed > 1.0f ? in.speed : 1.0f, when,
            gates[static_cast<int>(mushinspeed::Gate::Scaled)], most,
            gates[static_cast<int>(mushinspeed::Gate::Standing)],
            gates[static_cast<int>(mushinspeed::Gate::NotWalk)],
            gates[static_cast<int>(mushinspeed::Gate::GameMove)],
            gates[static_cast<int>(mushinspeed::Gate::Pair)],
            gates[static_cast<int>(mushinspeed::Gate::Dash)],
            gates[static_cast<int>(mushinspeed::Gate::NotFoot)],
            time > 0.0f ? before / time : 0.0f, time > 0.0f ? after / time : 0.0f, in.run,
            in.sprint, in.run > 0.0f ? "" : ": not read, no lift to the sprint");
        for (uint32_t& g : gates) g = 0;
        most = 1.0f;
        before = after = time = 0.0f;
        lastLog = tick;
    };
    if (on && tick - lastLog >= 1000) {
        log("");
    } else if (!on && was) {
        log(": the focus ended, his steps are the game's again (x1 from this update)");
    }
    was = on;
}
// The arm-swing sprint (ArmSprint.h Stretch): the arms' stretch from the pad's thread, and its
// step past the game's sprint here. Logs once a second while asked, and once as it ends.
std::atomic<float> g_armStretch{1.0f};
std::atomic<float> g_armEnergy{0.0f};  // the arms' speed (m/s), > 0 while the arms sprint
std::atomic<ULONGLONG> g_armTick{0};
constexpr ULONGLONG kArmFreshMs = 150;
armsprint::Stretch g_armSpeed;  // under g_lock

void ArmSprintStep(float step[2], float dt, bool walkGround, bool pair, bool dash,
                   ULONGLONG tick) {
    static ULONGLONG lastLog = 0;
    static uint32_t gates[armsprint::kStepGateCount] = {};
    static float most = 1.0f, before = 0.0f, after = 0.0f, time = 0.0f;
    static float arms = 0.0f, armsTime = 0.0f, target = 0.0f, targetTime = 0.0f;
    static bool was = false;
    static ULONGLONG offAt = 0;
    static int baseSaid = -1;
    static ULONGLONG baseSaidAt = 0;
    armsprint::StepIn in;
    const ULONGLONG at = g_armTick.load(std::memory_order_relaxed);
    const bool fresh = at != 0 && tick - at <= kArmFreshMs;
    in.want = fresh ? g_armStretch.load(std::memory_order_relaxed) : 1.0f;
    const float energy = fresh ? g_armEnergy.load(std::memory_order_relaxed) : 0.0f;
    in.onFoot = g_onFoot.load(std::memory_order_relaxed);
    in.pair = pair;
    in.dash = dash;
    in.mushin = mushin::Active();
    in.walkGround = walkGround;
    mushinloco::GaitSpeeds(&in.run, &in.sprint);
    in.dt = dt;
    const float length = std::sqrt(step[0] * step[0] + step[1] * step[1]);
    const float scale = g_armSpeed.Update(step, in);
    // On while the arms sprint (from the game's sprint threshold up), so the log shows the
    // mapping at x1 too; held 0.3 s so a flicker of the pad's thread is not an end.
    const bool onNow = in.want > 1.0f || energy > 0.0f;
    if (onNow) offAt = 0;
    else if (was && offAt == 0) offAt = tick;
    const bool on = onNow || (was && tick - offAt < 300);
    // The base the multiple is of (ArmSprint.h StepBase): said once each time it changes (at
    // most every 5 s), so a fallback is never silent.
    if (onNow && g_armSpeed.gate() == armsprint::StepGate::Scaled) {
        const armsprint::BaseSpeed& b = g_armSpeed.base();
        if (static_cast<int>(b.kind) != baseSaid && (baseSaidAt == 0 || tick - baseSaidAt >= 5000)) {
            baseSaid = static_cast<int>(b.kind);
            baseSaidAt = tick;
            Log("armsprint: the multiple is of his %s, %.0f cm/s (read: run %.0f, sprint %.0f "
                "cm/s)%s",
                armsprint::BaseName(b.kind), b.speed, in.run, in.sprint,
                b.kind == armsprint::Base::Sprint || b.kind == armsprint::Base::Run
                    ? ""
                    : ": the gait speeds are not read, so a fallback");
        }
    }
    if (on) {
        ++gates[static_cast<int>(g_armSpeed.gate())];
        most = std::fmax(most, scale);
        // The test sheet's proof: one line when his steps reach twice the sprint (30 s apart).
        static ULONGLONG twiceSaid = 0;
        if (armsprint::ReachedTwice(scale) && (twiceSaid == 0 || tick - twiceSaid >= 30000)) {
            twiceSaid = tick;
            Log("armsprint: x2 reached: his step x%.2f his own (%.0f cm/s %s base, arms %.2f m/s)",
                scale, g_armSpeed.base().speed, armsprint::BaseName(g_armSpeed.base().kind),
                energy);
        }
        if (dt > 0.0f && dt <= 0.25f && std::isfinite(length)) {
            before += length;
            after += length * scale;
            time += dt;
            arms += energy * dt;
            armsTime += dt;
            if (g_armSpeed.target() > 0.0f) {
                target += g_armSpeed.target() * dt;
                targetTime += dt;
            }
        }
        if (!was) lastLog = tick;
    }
    const auto log = [&](const char* when) {
        // The mapping, the second's means: the arms' speed -> the ground speed wanted -> got.
        const float meanArms = armsTime > 0.0f ? arms / armsTime : 0.0f;
        const armsprint::BaseSpeed& b = g_armSpeed.base();
        Log("armsprint: x%.2f (effort %.2f, arms %.2f m/s) of %.0f cm/s %s base -> %.0f cm/s "
            "wanted; ground %.0f cm/s (the game's %.0f)%s",
            in.want, armsprint::Detector::EffortOf(meanArms), meanArms, b.speed,
            armsprint::BaseName(b.kind),
            targetTime > 0.0f ? target / targetTime : in.want * b.speed,
            time > 0.0f ? after / time : 0.0f, time > 0.0f ? before / time : 0.0f, when);
        Log("armsprint: step x%.2f asked%s: %u updates scaled (up to x%.2f), left as the game's: "
            "%u not running yet, %u not his walk/run (jump, fall, dodge, roll, ...), %u a game "
            "move's step, %u a pair, %u the dash, %u Mushin, %u not on foot; "
            "%.0f -> %.0f cm/s (run %.0f / sprint %.0f cm/s read)",
            in.want, when, gates[static_cast<int>(armsprint::StepGate::Scaled)], most,
            gates[static_cast<int>(armsprint::StepGate::NotRunning)],
            gates[static_cast<int>(armsprint::StepGate::NotWalk)],
            gates[static_cast<int>(armsprint::StepGate::GameMove)],
            gates[static_cast<int>(armsprint::StepGate::Pair)],
            gates[static_cast<int>(armsprint::StepGate::Dash)],
            gates[static_cast<int>(armsprint::StepGate::Mushin)],
            gates[static_cast<int>(armsprint::StepGate::NotFoot)],
            time > 0.0f ? before / time : 0.0f, time > 0.0f ? after / time : 0.0f, in.run,
            in.sprint);
        for (uint32_t& g : gates) g = 0;
        most = 1.0f;
        before = after = time = 0.0f;
        arms = armsTime = target = targetTime = 0.0f;
        lastLog = tick;
    };
    if (on && tick - lastLog >= 1000) {
        log("");
    } else if (!on && was) {
        log(": the arms stopped, his steps are the game's again");
    }
    was = on;
}

constexpr uintptr_t kStepRate = 0x240;  // the step over the game's dt (+0x93DA40, +0x93DAA0)

// The strike dash's clearance (MushinLayers.h DashZ): the ground the camera update's ray found
// under Jin (SetDashGround), and where to look (DashAim).
std::atomic<float> g_groundZ{0.0f};
std::atomic<uint64_t> g_groundTick{0};
std::atomic<bool> g_aimOn{false};
std::atomic<float> g_aim[4] = {};  // x, y, z of Jin, then the dash's way (radians)
float g_liftWeight = 0.0f;         // under g_lock
// The dash's log (under g_lock): its length, the clearance kept, how often the ground was known.
struct DashSeen {
    float time = 0.0f;
    float most = 0.0f;   // cm over the ground, the most
    float sum = 0.0f;    // cm x s
    int frames = 0;
    int grounded = 0;    // frames with a fresh, sane ground
    float rise = 0.0f;   // cm the ground rose under him, all told
};
DashSeen g_dashSeen;
bool g_dashing = false;

constexpr uintptr_t kNextZ = kNext + 8;
int g_pauseLogs = 0;            // under g_lock

// What the pace saw in the last second, for its log line (under g_lock).
struct PaceSeen {
    int updates = 0;
    int twice = 0;     // a second update within kShortest
    int flag = 0;      // the game's fight flag set
    int foe = 0;       // an enemy near who attacked or was hit
    int free = 0;
    int pushed = 0;    // the stick at least kLeastStick
    int paired = 0;    // a pair moved him (PairPause): his steps left as the game's
    int stretched = 0;
    int fast = 0;      // the game's own speed at kFastest or more
    int still = 0;     // under kSlowest
    float stick = 0.0f;
    float game = 0.0f;  // cm, the game's own moves
    float moved = 0.0f; // cm, after the stretch
    float time = 0.0f;  // s
    float most = 1.0f;  // the largest scale
    uint8_t flags = 0;  // the flag's byte, last
};
PaceSeen g_seen;
ULONGLONG g_seenTick = 0;

void LogPace(ULONGLONG tick) {
    if (g_seenTick == 0) {
        g_seenTick = tick;
    }
    if (tick - g_seenTick < 1000) {
        return;
    }
    g_seenTick = tick;
    const PaceSeen s = g_seen;
    g_seen = {};
    if (s.pushed == 0 || s.free == 0 || s.updates == 0 || !(s.time > 0.0f)) {
        return;  // only while the player walks him on foot
    }
    Log("pace: %d updates (%d twice in a frame); fight flag in %d (byte %02X), enemy near "
        "in %d, on foot in %d, stick in %d (%.2f on average); the game %.0f cm/s (%d "
        "standing, %d fast), stretched in %d, up to %.1f times; so %.0f cm/s; a pair moved "
        "him in %d (left as the game's)",
        s.updates, s.twice, s.flag, s.flags, s.foe, s.free, s.pushed,
        s.stick / static_cast<float>(s.updates), s.game / s.time, s.still, s.fast,
        s.stretched, s.most, s.moved / s.time, s.paired);
}

void OnFoe(SafetyHookContext& ctx) {
    g_foeSeenTick.store(GetTickCount64(), std::memory_order_relaxed);
    const float add[2] = {g_foeAdd[0].exchange(0.0f), g_foeAdd[1].exchange(0.0f)};
    if (add[0] == 0.0f && add[1] == 0.0f) {
        return;
    }
    float next[2];
    std::memcpy(next, reinterpret_cast<const void*>(ctx.rbx + kNext), sizeof(next));
    next[0] += add[0];
    next[1] += add[1];
    std::memcpy(reinterpret_cast<void*>(ctx.rbx + kNext), next, sizeof(next));
}

bool ReadZ(uintptr_t object, float* z) {
    __try {
        std::memcpy(z, reinterpret_cast<const void*>(object + kNextZ), sizeof(float));
        return std::isfinite(*z);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteZ(uintptr_t object, float z) {
    __try {
        std::memcpy(reinterpret_cast<void*>(object + kNextZ), &z, sizeof(float));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Under g_lock, after the step is made: `pullMoved` the pulls' share of it (cm, X and Y).
void DashHeight(uintptr_t object, const float now[2], const float next[2],
                const float pullMoved[2], float dt, ULONGLONG tick) {
    const float lift = mushin::DashLift();
    const float pulled = std::sqrt(pullMoved[0] * pullMoved[0] + pullMoved[1] * pullMoved[1]);
    const bool dashing = lift > 0.0f && mushin::Active() && pulled > 0.05f;
    // Where the camera update casts next: at him, and ahead along the dash.
    float z = 0.0f;
    const bool haveZ = ReadZ(object, &z);
    if (dashing && haveZ) {
        g_aim[0].store(next[0], std::memory_order_relaxed);
        g_aim[1].store(next[1], std::memory_order_relaxed);
        g_aim[2].store(z, std::memory_order_relaxed);
        g_aim[3].store(std::atan2(pullMoved[1], pullMoved[0]), std::memory_order_relaxed);
    }
    g_aimOn.store(dashing && haveZ, std::memory_order_relaxed);
    const float was = g_liftWeight;
    g_liftWeight = mushinlayers::LiftWeight(g_liftWeight, dashing, dt);
    if (g_liftWeight > 0.0f && haveZ) {
        const bool fresh = tick - g_groundTick.load(std::memory_order_relaxed) <=
                           mushinlayers::kGroundFreshMs;
        const float ground = g_groundZ.load(std::memory_order_relaxed);
        const float made =
            fresh ? mushinlayers::DashZ(z, ground, lift, g_liftWeight) : z;
        if (made != z) WriteZ(object, made);
        DashSeen& s = g_dashSeen;
        ++s.frames;
        if (fresh && made != z) {
            ++s.grounded;
            const float over = made - ground;
            s.most = std::fmax(s.most, over);
            if (dt > 0.0f && dt <= 0.25f) s.sum += over * dt;
            if (ground > z) s.rise += ground - z;
        }
        if (dt > 0.0f && dt <= 0.25f) s.time += dt;
    }
    (void)now;
    if (dashing && !g_dashing) {
        g_dashSeen = {};
        Log("dash: Mushin's strike dash: Jin %.0f cm over the ground under him (the ground ray), "
            "eased in over %.2f s",
            lift, mushinlayers::kLiftEase);
    }
    g_dashing = dashing;
    if (was > 0.0f && g_liftWeight == 0.0f) {
        const DashSeen& s = g_dashSeen;
        Log("dash: done: %.2f s, the ground known in %d of %d frames, at most %.1f cm over it "
            "(%.1f on average), %.0f cm of rising ground followed; the game's height again",
            s.time, s.grounded, s.frames, s.most, s.time > 0.0f ? s.sum / s.time : 0.0f, s.rise);
    }
}

// The attack lunge (Lunge.h, lunge.txt): asked by the camera update (Lunge), made in Jin's
// move commit after every other add, so that its stop short of the target counts them. Under
// g_lock.
lunge::Push g_lunge;
lunge::Request g_lungeAsk;
bool g_lungeAsked = false;
ULONGLONG g_lungeAskTick = 0;
bool g_lungeWallWaits = false;  // the wall ray answered before the push began
float g_lungeWallAt[3] = {};
ULONGLONG g_lungeSeen = 0;      // his last update that stepped it
int g_lungeLogs = 0;
constexpr int kMostLungeLogs = 400;
constexpr ULONGLONG kLungeAskMs = 200;   // an ask older than this is dropped
constexpr ULONGLONG kLungeLostMs = 500;  // no update of his for this long ends the push

// "<swing N (1450 cm/s)>" for the log.
void LungeName(const lunge::Request& r, char* out, size_t size) {
    std::snprintf(out, size, "%s %u (%.0f cm/s)", lunge::SourceName(r.source), r.number, r.speed);
}

// "toward 1A2B3C (his attack target)" or "along the gaze (no target)".
void LungeToward(const lunge::Request& r, char* out, size_t size) {
    if (r.aim.who) {
        std::snprintf(out, size, "toward %llX (%s)", static_cast<unsigned long long>(r.aim.who),
                      lunge::TowardName(r.aim.toward));
    } else {
        std::snprintf(out, size, "along %s", lunge::TowardName(r.aim.toward));
    }
}

// One line for each lunge, when it is over.
void LungeSay(const lunge::Push& p) {
    if (g_lungeLogs >= kMostLungeLogs) return;
    ++g_lungeLogs;
    const lunge::Request& r = p.request();
    char name[64], toward[96], how[128];
    LungeName(r, name, sizeof(name));
    LungeToward(r, toward, sizeof(toward));
    switch (p.end()) {
        case lunge::End::Short:
            std::snprintf(how, sizeof(how), "stopped %.1f m short", r.stopShort / 100.0f);
            break;
        case lunge::End::Wall:
            std::snprintf(how, sizeof(how), "stopped %.1f m short of a wall %.2f m along",
                          lunge::kStandOff / 100.0f, p.wall() / 100.0f);
            break;
        case lunge::End::Gated:
            std::snprintf(how, sizeof(how), "cut short: %s", lunge::GateName(p.gate()));
            break;
        case lunge::End::Lost:
            std::snprintf(how, sizeof(how), "lost: no update of his");
            break;
        default:
            if (p.gapLeft() >= 0.0f) {
                std::snprintf(how, sizeof(how), "the whole push, %.2f m from him",
                              p.gapLeft() / 100.0f);
            } else {
                std::snprintf(how, sizeof(how), "the whole push");
            }
            break;
    }
    Log("lunge: %s -> %.2f m %s over %.2f s (%s; asked %.2f m over %.2f s)", name,
        p.pushed() / 100.0f, toward, p.elapsed(), how, r.distance / 100.0f, r.seconds);
}

void LungeApplyWall(const float at[3]) {
    const float* start = g_lunge.start();
    const float* way = g_lunge.way();
    g_lunge.SetWall((at[0] - start[0]) * way[0] + (at[1] - start[1]) * way[1]);
}

// Each of Jin's updates: begins the lunge asked (or says why not), and adds its step to `add`.
// `next`: where the game puts him, before `add`.
void LungeStep(const float now[2], const float next[2], float add[2], float dt, ULONGLONG tick,
               bool pair, bool finisher, bool dash, bool steady) {
    if (!g_lungeAsked && !g_lunge.running()) return;
    lunge::GateIn gates;
    gates.onFoot = g_onFoot.load(std::memory_order_relaxed);
    gates.pair = pair;
    gates.finisher = finisher;
    gates.dash = dash;
    // Without the move solve's hooks his solves are not known: taken as on the ground.
    gates.ground = steady || !movesolve::Ready();
    gates.roomBlocked = g_strict && g_mover.blocked();
    gates.roomWay[0] = g_mover.blockedWay()[0];
    gates.roomWay[1] = g_mover.blockedWay()[1];
    if (g_lungeAsked) {
        g_lungeAsked = false;
        if (tick - g_lungeAskTick <= kLungeAskMs) {
            const lunge::Gate gate = lunge::GateOf(gates, g_lungeAsk.aim.way);
            if (gate != lunge::Gate::Open) {
                if (g_lungeLogs < kMostLungeLogs) {
                    ++g_lungeLogs;
                    char name[64], toward[96];
                    LungeName(g_lungeAsk, name, sizeof(name));
                    LungeToward(g_lungeAsk, toward, sizeof(toward));
                    Log("lunge: %s -> none %s: %s", name, toward, lunge::GateName(gate));
                }
                g_lungeWallWaits = false;
            } else {
                if (g_lunge.running()) {
                    g_lunge.Lose();
                    LungeSay(g_lunge);
                }
                g_lunge.Begin(g_lungeAsk, now);
                g_lungeSeen = tick;
                if (g_lungeWallWaits) {
                    LungeApplyWall(g_lungeWallAt);
                    g_lungeWallWaits = false;
                }
            }
        }
    }
    if (!g_lunge.running()) return;
    if (tick - g_lungeSeen > kLungeLostMs) {
        g_lunge.Lose();
        LungeSay(g_lunge);
        return;
    }
    g_lungeSeen = tick;
    const float placed[2] = {next[0] + add[0], next[1] + add[1]};
    const uint64_t who = g_lunge.request().aim.who;
    float target[2] = {};
    const bool known = who && ReadPlace(static_cast<uintptr_t>(who), target);
    float step[2];
    const lunge::End end = g_lunge.Step(placed, known, target, dt, gates, step);
    add[0] += step[0];
    add[1] += step[1];
    if (end != lunge::End::Running) {
        LungeSay(g_lunge);
    }
}

// The charged punch's launches (Launch.h, hand-to-hand H3): each person's push, made in his own
// move commit as the finisher pull's (OnFoe). Under g_launchLock; g_launching is how many, so
// the hook, which runs for every object, looks at nothing while there are none.
std::mutex g_launchLock;
launch::Table g_launches;
struct LaunchNote {
    char what[64] = {};
    bool killed = false;
    ULONGLONG begun = 0;
    ULONGLONG seen = 0;     // his last move commit
    ULONGLONG rayAt = 0;    // the last wall ray asked
    LONGLONG last = 0;      // QPC of his last move commit
    float z = 0.0f;         // his height, last
    float sampled = -1.0f;  // the flight's time of the last "launch:" sample
    float wallSaid = launch::kNoWall;
};
LaunchNote g_launchNotes[launch::kMost];
std::atomic<int> g_launching{0};
constexpr float kLaunchSampleS = 0.1f;  // a "launch:" line this often (P3's travel, thinned)
constexpr ULONGLONG kLaunchLostMs = 1000;

int SlotOf(const launch::Flight* f) { return static_cast<int>(f - &g_launches.At(0)); }

// The end of a flight: its line (charge punch: ...), into `line`.
void LaunchDone(const launch::Flight& f, const LaunchNote& n, const char* why, char* line,
                size_t size) {
    char wall[64] = "";
    if (f.walled) {
        std::snprintf(wall, sizeof(wall), ", stopped %.1f m short of a wall",
                      launch::kStandOff / 100.0f);
    }
    std::snprintf(line, size,
                  "charge punch: %llX %s %s, travelled %.1f m (%.1f m along the way; the push "
                  "%.1f of %.1f m in %.2f s%s; the game's own %.1f m; the fastest %.0f cm/s; "
                  "followed %.2f s%s)",
                  static_cast<unsigned long long>(f.who), n.what, n.killed ? "killed" : "launched",
                  f.travelled / 100.0f, f.along / 100.0f, f.pushed / 100.0f, f.distance / 100.0f,
                  f.elapsed, wall, f.game / 100.0f, f.peak, f.time, why);
}

void FinishLaunch(uint64_t who) {
    g_launches.Remove(who);
    g_launching.store(g_launches.Count(), std::memory_order_relaxed);
}

// A launched person's move commit: the push's step onto his next position. True if he is one.
bool OnLaunched(SafetyHookContext& ctx) {
    static LARGE_INTEGER frequency{};
    if (frequency.QuadPart == 0) {
        QueryPerformanceFrequency(&frequency);
    }
    LARGE_INTEGER time{};
    QueryPerformanceCounter(&time);
    char sample[256] = "", done[512] = "";
    {
        std::lock_guard guard(g_launchLock);
        launch::Flight* f = g_launches.Find(ctx.rbx);
        if (!f) {
            return false;
        }
        LaunchNote& n = g_launchNotes[SlotOf(f)];
        float now[2], next[2], add[2] = {};
        std::memcpy(now, reinterpret_cast<const void*>(ctx.rbx + kCurrent), sizeof(now));
        std::memcpy(next, reinterpret_cast<const void*>(ctx.rbx + kNext), sizeof(next));
        const float dt = n.last ? static_cast<float>(static_cast<double>(time.QuadPart - n.last) /
                                                     static_cast<double>(frequency.QuadPart))
                                : 0.0f;
        n.last = time.QuadPart;
        n.seen = GetTickCount64();
        const bool pushing = f->pushing;
        launch::Step(*f, now, next, dt, add);
        if (add[0] != 0.0f || add[1] != 0.0f) {
            next[0] += add[0];
            next[1] += add[1];
            std::memcpy(reinterpret_cast<void*>(ctx.rbx + kNext), next, sizeof(next));
        }
        float z = 0.0f;
        std::memcpy(&z, reinterpret_cast<const void*>(ctx.rbx + kNextZ), sizeof(z));
        if (std::isfinite(z)) {
            n.z = z;
        }
        if (f->time - n.sampled >= kLaunchSampleS || (pushing && !f->pushing)) {
            n.sampled = f->time;
            std::snprintf(sample, sizeof(sample),
                          "launch: %llX %.2f s: %.0f cm along (the push %.0f, the game's %.0f), "
                          "%.0f cm from the start, height %.0f%s",
                          static_cast<unsigned long long>(f->who), f->time, f->along, f->pushed,
                          f->game, f->travelled, n.z,
                          pushing && !f->pushing ? (f->walled ? ": the push stops at a wall"
                                                              : ": the push is done")
                                                 : "");
        }
        if (launch::Over(*f)) {
            LaunchDone(*f, n, "", done, sizeof(done));
            FinishLaunch(f->who);
        }
    }
    if (*sample) {
        Log("%s", sample);
    }
    if (*done) {
        Log("%s", done);
    }
    return true;
}

// Ghost Host's clones (Lead): each one's anchor, renewed by the camera update.
struct Led {
    uintptr_t who = 0;
    float to[2] = {};
    ULONGLONG asked = 0;  // the last Lead
    LONGLONG last = 0;    // QPC of his last move commit
};
std::mutex g_ledLock;
Led g_led[kMostLed];
std::atomic<int> g_leading{0};
constexpr ULONGLONG kLedStaleMs = 500;

int CountLed() {
    int n = 0;
    for (const Led& l : g_led) n += l.who != 0;
    return n;
}

// A led person's move commit: his step toward his anchor. True if he is one.
bool OnLed(SafetyHookContext& ctx) {
    static LARGE_INTEGER frequency{};
    if (frequency.QuadPart == 0) {
        QueryPerformanceFrequency(&frequency);
    }
    LARGE_INTEGER time{};
    QueryPerformanceCounter(&time);
    std::lock_guard guard(g_ledLock);
    for (Led& l : g_led) {
        if (l.who != ctx.rbx) continue;
        if (GetTickCount64() - l.asked > kLedStaleMs) {
            l = Led{};
            g_leading.store(CountLed(), std::memory_order_relaxed);
            return false;
        }
        const float dt = l.last ? static_cast<float>(static_cast<double>(time.QuadPart - l.last) /
                                                     static_cast<double>(frequency.QuadPart))
                                : 0.0f;
        l.last = time.QuadPart;
        float now[2], next[2], add[2];
        std::memcpy(now, reinterpret_cast<const void*>(ctx.rbx + kCurrent), sizeof(now));
        std::memcpy(next, reinterpret_cast<const void*>(ctx.rbx + kNext), sizeof(next));
        ghosthost::LeadStep(now, l.to, dt, add);
        if ((add[0] != 0.0f || add[1] != 0.0f) && std::isfinite(add[0] + add[1])) {
            next[0] += add[0];
            next[1] += add[1];
            std::memcpy(reinterpret_cast<void*>(ctx.rbx + kNext), next, sizeof(next));
        }
        return true;
    }
    return false;
}

// The air dash (AirDash.h) in a fall that is not the jump's flight (off a roof; the flight's own is
// BigJumpGame.cpp DashFlight): his next place is the dash's, whatever the fall made it. Before the
// room's and the rest's adds, which then go on top as on any step of the game's.
void AirDashCommit(uintptr_t jin, float dt, ULONGLONG tick, float next[2]) {
    float to[3], speed = 0.0f, at[3], move[3];
    if (!airdash::Flying(tick, to, &speed) || airdash::InJumpFlight(tick)) return;
    std::memcpy(at, reinterpret_cast<const void*>(jin + kCurrent), sizeof(at));
    airdash::StepTo(at, to, speed, dt, move);
    if (!std::isfinite(at[0] + at[1] + at[2] + move[0] + move[1] + move[2])) return;
    next[0] = at[0] + move[0];
    next[1] = at[1] + move[1];
    std::memcpy(reinterpret_cast<void*>(jin + kNext), next, 2 * sizeof(float));
    WriteZ(jin, at[2] + move[2]);
    airdash::Live().byCommit.fetch_add(1, std::memory_order_relaxed);
}

void OnCopy(SafetyHookContext& ctx) {
    const uintptr_t foe = g_foe.load(std::memory_order_relaxed);
    if (ctx.rbx && foe && ctx.rbx == foe) {
        OnFoe(ctx);
        return;
    }
    if (ctx.rbx && g_launching.load(std::memory_order_relaxed) > 0 &&
        ctx.rbx != g_jin.load(std::memory_order_relaxed) && OnLaunched(ctx)) {
        return;
    }
    if (ctx.rbx && g_leading.load(std::memory_order_relaxed) > 0 &&
        ctx.rbx != g_jin.load(std::memory_order_relaxed) && OnLed(ctx)) {
        return;
    }
    if (!ctx.rbx || ctx.rbx != g_jin.load(std::memory_order_relaxed)) {
        return;
    }
    g_gameFight.store((ReadByte(ctx.rbx + kCombatFlags) & kInCombat) != 0,
                      std::memory_order_relaxed);
    g_gameFightTick.store(GetTickCount64(), std::memory_order_relaxed);
    // The game has just read the next position, and is about to write the current one.
    float now[2], next[2], add[2];
    std::memcpy(now, reinterpret_cast<const void*>(ctx.rbx + kCurrent), sizeof(now));
    std::memcpy(next, reinterpret_cast<const void*>(ctx.rbx + kNext), sizeof(next));
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);

    std::lock_guard guard(g_lock);
    float dt = static_cast<float>(static_cast<double>(time.QuadPart - g_last.QuadPart) /
                                  static_cast<double>(frequency.QuadPart));
    g_last = time;
    if (ctx.rbx != g_object) {  // a new Jin, such as after a load
        g_object = ctx.rbx;
        dt = 0.0f;
    }
    g_thread = GetCurrentThreadId();
    const ULONGLONG tick = GetTickCount64();
    const bool fresh = g_askTick != 0 && tick - g_askTick <= kFreshMs;
    const float none[2] = {0.0f, 0.0f};
    // A pair moves him (CombatPace.h PairPause): the game's steps are left as they are.
    const bool held = g_held.load(std::memory_order_relaxed) &&
                      tick - g_heldTick.load(std::memory_order_relaxed) <= kFreshMs;
    const int pairState = ReadPairState(ctx.rbx);
    const bool wasGame = g_pause.game();
    const float wasTime = g_pause.gameTime();
    const bool wasStale = g_pause.stale();
    const bool gameMoves = g_pause.Update(held, pairState != -1, dt);
    g_pairMoves.store(gameMoves, std::memory_order_relaxed);
    g_pairMovesTick.store(tick, std::memory_order_relaxed);
    if ((gameMoves != wasGame || (g_pause.stale() && !wasStale)) && g_pauseLogs < kMostPauseLogs) {
        ++g_pauseLogs;
        if (g_pause.stale() && !wasStale) {
            Log("pace: Jin's pair state %d has stayed set for %.1f s: taken as stale, the pace "
                "and room scale are his again",
                pairState, combatpace::kMostPairPause);
        } else if (gameMoves) {
            Log("pace: a pair moves Jin (%s, his pair state %d): no pace and no room scale "
                "until it lets go",
                held ? "one the combat arbiter follows" : "his own", pairState);
        } else {
            Log("pace: the pair let go of Jin after %.0f ms: the pace eases in again, room scale "
                "catches up",
                wasTime * 1000.0f);
        }
    }
    if (!gameMoves && !foe) AirDashCommit(ctx.rbx, dt, tick, next);
    // The game's own step this frame, before the room's: in a fight, at the player's pace.
    float step[2] = {next[0] - now[0], next[1] - now[1]};
    const float game[2] = {step[0], step[1]};
    if (dt > 0.0f && dt <= 0.25f) {  // JinSpeed: the game's own step, before the mod's
        const float raw = std::sqrt(game[0] * game[0] + game[1] * game[1]) / dt;
        if (std::isfinite(raw)) {
            const float was = g_speed.load(std::memory_order_relaxed);
            const float k = dt / (dt + 0.05f);
            g_speed.store(was < 0.0f ? raw : was + (raw - was) * k, std::memory_order_relaxed);
            g_speedTick.store(tick, std::memory_order_relaxed);
        }
    }
    // Mushin's focus (MushinLayers.h Travel, the jin layer): the game's step is made at his
    // real speed times the momentum. On foot, out of the game's pairs, finishers and the
    // mod's pulls (the game's own or in real time already); the pace waits meanwhile, as it
    // would judge the slowed steps.
    const uintptr_t dash = g_dash.load(std::memory_order_relaxed);
    const float travel = mushin::JinTravel();
    // Nor the air dash's, which is in real time already (AirDash.h).
    const bool airDash = airdash::Fresh(airdash::Live().flyAt.load(std::memory_order_relaxed), tick);
    const bool mushinTravel = travel > 1.0f && g_onFoot.load(std::memory_order_relaxed) &&
                              !gameMoves && !foe && !dash && !airDash;
    // The move solve on Jin's clock (MoveSolve.h, the owner 2026-12-06: "moving is still
    // sticky"): when every solve of his since the last update was the walk/run skill's or the
    // default's with its dt on his clock, the dilation already made this step at his real speed
    // times the momentum, and the game's own capsule sweep and ground answered it: no stretch
    // after the collision. Any other move (a jump, a vault, ...) keeps the old stretch.
    const bool solved = movesolve::TakeCovered();
    const bool walkGround = movesolve::TakeWalkGround();  // Mushin's speed (MushinSpeed.h)
    const bool steady = movesolve::TakeSteady();          // the attack lunge (Lunge.h)
    // Native locomotion (MushinLoco.h): his walk/run step is the game's own at his real speed, so
    // the combat pace judges it as outside the focus, and no momentum is built.
    const bool native = mushinloco::Native();
    if (g_paceOn.load(std::memory_order_relaxed)) {
        const bool stickFresh = tick - g_stickTick.load(std::memory_order_relaxed) <= kFreshMs;
        const float stick = stickFresh ? g_stick.load(std::memory_order_relaxed) : 0.0f;
        const uint8_t flags = ReadByte(ctx.rbx + kCombatFlags);
        const bool flag = (flags & kInCombat) != 0;
        bool foeNear = false;
        const uintptr_t fighter = g_fighter.load(std::memory_order_relaxed);
        float fighterPlace[2];
        if (!flag && fighter && ReadPlace(fighter, fighterPlace)) {
            const ULONGLONG at = g_fighterTick.load(std::memory_order_relaxed);
            foeNear = combatpace::FoeNear(static_cast<float>(tick - at) / 1000.0f, now,
                                          fighterPlace);
        }
        const bool free = g_free.load(std::memory_order_relaxed) && !gameMoves &&
                          (!mushinTravel || (native && solved));
        const float scale = g_pace.Update(step, dt, stick, flag || foeNear, free);
        const float gameLength = std::sqrt(game[0] * game[0] + game[1] * game[1]);
        PaceSeen& s = g_seen;
        ++s.updates;
        s.twice += dt > 0.0f && dt < combatpace::kShortest ? 1 : 0;
        s.flag += flag ? 1 : 0;
        s.foe += foeNear ? 1 : 0;
        s.free += free ? 1 : 0;
        s.pushed += stick >= combatpace::kLeastStick ? 1 : 0;
        s.paired += gameMoves ? 1 : 0;
        s.stretched += scale > 1.05f ? 1 : 0;
        s.fast += g_pace.speed() >= combatpace::kFastest ? 1 : 0;
        s.still += g_pace.speed() < combatpace::kSlowest ? 1 : 0;
        s.stick += std::isfinite(stick) ? stick : 0.0f;
        if (dt > 0.0f && dt <= 0.25f && std::isfinite(gameLength)) {
            s.game += gameLength;
            s.moved += gameLength * scale;
            s.time += dt;
        }
        s.most = std::fmax(s.most, scale);
        s.flags = flags;
        LogPace(tick);
    }
    // How much longer his step is made (MushinLayers.h TravelBlend; the owner, 2026-12-06: "Mushin
    // still has too much jank"): his natural speed (+0x200) over the step's rate (+0x240, the
    // step over the game's dt), times 1/scale and the momentum: about 1 for root motion the
    // dilation already made real (bout 211's 17-22 m/s when it was stretched), 1/scale for a
    // step timed by the game's dt (bout 213's "speed completely gone"), between for a blend.
    // Eased, never a jump (bout 223's x1 <-> x10 flips), held to his velocity's distance.
    float velocityNow = 0.0f, used = 1.0f;
    bool budgetHeld = false;
    if (mushinTravel && !solved) {
        float velocity[2] = {0.0f, 0.0f}, rate[2] = {0.0f, 0.0f};
        ReadVelocity(ctx.rbx, velocity, kVelocity);
        ReadVelocity(ctx.rbx, rate, kStepRate);
        velocityNow = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1]);
        const float rateNow = std::sqrt(rate[0] * rate[0] + rate[1] * rate[1]);
        const float momentum = mushin::JinMomentum();
        const float factor = g_blend.Update(velocityNow, rateNow, dt, 1.0f / travel, momentum);
        const float stretched = g_budget.Apply(step, factor, velocityNow, momentum, dt);
        budgetHeld = stretched < factor - 1e-3f;
        // Never over kTravelMost (MushinLayers.h Travel), and never shorter than the game's.
        const float len = std::sqrt(step[0] * step[0] + step[1] * step[1]);
        const float limit = std::fmax(std::sqrt(game[0] * game[0] + game[1] * game[1]),
                                      mushinlayers::kTravelMost * dt);
        float most = 1.0f;
        if (dt > 0.0f && len > limit && len > 0.0f) {
            most = limit / len;
            step[0] *= most;
            step[1] *= most;
        }
        used = stretched * most;
    } else {
        g_blend.Reset();
        g_budget.Reset();
        if (mushinTravel) {  // the solve path: his own velocity for the log only
            float velocity[2] = {0.0f, 0.0f};
            ReadVelocity(ctx.rbx, velocity, kVelocity);
            velocityNow = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1]);
        }
    }
    // Mushin's footing (MushinGrip.h, the owner 2026-12-07: "very ice skatey"): a quick stop once
    // the stick is let go, and every step held to the top speed. Only ever shorter.
    {
        const bool stickFresh = tick - g_stickTick.load(std::memory_order_relaxed) <= kFreshMs;
        mushin::FootingStep(step, dt, stickFresh ? g_stick.load(std::memory_order_relaxed) : -1.0f,
                            mushinTravel, solved || !movesolve::Ready());
    }
    // Room scale waits while a pair moves him, and catches up after (its follow keeps what is
    // left to go).
    if (g_strict) {
        const bool strictFresh = g_strictTick != 0 && tick - g_strictTick <= kFreshMs;
        const bool stick = tick - g_stickTick.load(std::memory_order_relaxed) <= kFreshMs &&
                           g_stick.load(std::memory_order_relaxed) >= kStickMoves;
        g_mover.UpdateStrict(now, next, g_ask, g_askTotal, strictFresh && !gameMoves, stick, dt,
                             add);
    } else {
        g_mover.Update(now, next, fresh && !gameMoves ? g_left : none, dt, add);
    }
    // The momentum judges all his travel: the game's step as made, and room scale's.
    const float moved[2] = {step[0] + add[0], step[1] + add[1]};
    mushin::NoteJinMove(moved, game, dt, mushinTravel && !native, used, velocityNow,
                        g_blend.target(),
                        g_blend.factor(), budgetHeld);
    // Mushin's speed (MushinSpeed.h): after the momentum judged his travel, so it never feeds it.
    MushinSpeedStep(step, dt, walkGround, gameMoves || foe != 0, dash != 0, tick);
    // The arm-swing sprint (ArmSprint.h): past the game's sprint, after Mushin's (never both).
    ArmSprintStep(step, dt, walkGround, gameMoves || foe != 0, dash != 0, tick);
    add[0] += step[0] - game[0];
    add[1] += step[1] - game[1];
    // In a finisher: toward the enemy, and he toward Jin (CombatPace.h).
    float pullMoved[2] = {0.0f, 0.0f};  // the pulls' share of this step (the strike's dash)
    float foePlace[2];
    if (foe && ReadPlace(foe, foePlace)) {
        const bool both = tick - g_foeSeenTick.load(std::memory_order_relaxed) <= kFreshMs;
        float jinMove[2], foeMove[2];
        combatpace::Pull(now, foePlace, dt, both, jinMove, foeMove);
        add[0] += jinMove[0];
        add[1] += jinMove[1];
        pullMoved[0] += jinMove[0];
        pullMoved[1] += jinMove[1];
        g_foeAdd[0].store(foeMove[0], std::memory_order_relaxed);
        g_foeAdd[1].store(foeMove[1], std::memory_order_relaxed);
    }
    // The mod's own dash (OwnDash.h DashPull): Jin alone, to him, fast.
    float dashPlace[2];
    if (!foe && dash && ReadPlace(dash, dashPlace)) {
        float jinMove[2];
        const float fastest = g_dashFastest.load(std::memory_order_relaxed);
        const float pullTime = g_dashPullTime.load(std::memory_order_relaxed);
        owndash::DashPull(now, dashPlace, dt, jinMove,
                          fastest > 0.0f ? fastest : owndash::kDashFastest,
                          pullTime > 0.0f ? pullTime : owndash::kDashPullTime);
        add[0] += jinMove[0];
        add[1] += jinMove[1];
        pullMoved[0] += jinMove[0];
        pullMoved[1] += jinMove[1];
    }
    // The attack lunge (Lunge.h): last, so that its stop short of him counts every other add.
    LungeStep(now, next, add, dt, tick, gameMoves, foe != 0, dash != 0 || g_dashing, steady);
    if (add[0] != 0.0f || add[1] != 0.0f) {
        next[0] += add[0];
        next[1] += add[1];
        std::memcpy(reinterpret_cast<void*>(ctx.rbx + kNext), next, sizeof(next));
    }
    // Mushin's strike dash: his height follows the ground under him (the camera update's ray)
    // a little over it, eased in and out; out of it, the game's (MushinLayers.h DashZ).
    DashHeight(ctx.rbx, now, next, pullMoved, dt, tick);
}

}  // namespace

void Install(uintptr_t base) {
    if (std::memcmp(reinterpret_cast<const void*>(base + kOffset), kBytes, sizeof(kBytes)) ==
        0) {
        g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + kOffset), TSV_PERF_MID(OnCopy, "RoomMove: OnCopy"));
    }
    g_ready.store(static_cast<bool>(g_hook));
    Log("room: %s", g_hook ? "ready (room_scale.txt turns it on)" : "NOT ready");
}

void Remove() {
    g_ready.store(false);
    g_hook = {};
}

bool Ready() { return g_ready.load(std::memory_order_relaxed); }

void SetArmSprint(float stretch, float armSpeed) {
    g_armStretch.store(std::isfinite(stretch) ? stretch : 1.0f, std::memory_order_relaxed);
    g_armEnergy.store(std::isfinite(armSpeed) && armSpeed > 0.0f ? armSpeed : 0.0f,
                      std::memory_order_relaxed);
    g_armTick.store(GetTickCount64(), std::memory_order_relaxed);
}

float JinSpeed() {
    const ULONGLONG at = g_speedTick.load(std::memory_order_relaxed);
    if (at == 0 || GetTickCount64() - at > 250) return -1.0f;
    return g_speed.load(std::memory_order_relaxed);
}

bool GameFight() {
    const ULONGLONG tick = g_gameFightTick.load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 500 &&
           g_gameFight.load(std::memory_order_relaxed);
}

bool InFight() {
    if (GameFight()) {
        return true;
    }
    const uintptr_t fighter = g_fighter.load(std::memory_order_relaxed);
    const uintptr_t jin = g_jin.load(std::memory_order_relaxed);
    const ULONGLONG at = g_fighterTick.load(std::memory_order_relaxed);
    float foe[2], me[2];
    if (!fighter || !jin || at == 0 || !ReadPlace(fighter, foe) || !ReadPlace(jin, me)) {
        return false;
    }
    return combatpace::FoeNear(static_cast<float>(GetTickCount64() - at) / 1000.0f, me, foe);
}

void SetJin(uintptr_t pawn) { g_jin.store(pawn, std::memory_order_relaxed); }

void SetPace(bool on) {
    if (g_paceOn.exchange(on) != on) {
        Log("pace: Jin keeps his pace in a fight: %s", on ? "ON" : "off");
    }
}

void SetStick(float amount) {
    g_stick.store(amount, std::memory_order_relaxed);
    g_stickTick.store(GetTickCount64(), std::memory_order_relaxed);
}

void NoteFoe(uintptr_t person) {
    if (person && person != g_jin.load(std::memory_order_relaxed)) {
        g_fighter.store(person, std::memory_order_relaxed);
        g_fighterTick.store(GetTickCount64(), std::memory_order_relaxed);
    }
}

namespace {

bool ReadPlace3(uintptr_t object, float out[3]) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(object + kCurrent), 3 * sizeof(float));
        return std::isfinite(out[0] + out[1] + out[2]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

}  // namespace

bool Launch(uintptr_t person, uintptr_t jin, const float fallback[2], float distance,
            float seconds, const char* what, bool killed) {
    if (!person || person == jin || person == g_jin.load(std::memory_order_relaxed)) {
        return false;
    }
    float start[3], me[2];
    if (!ReadPlace3(person, start)) {
        return false;
    }
    float way[2] = {fallback[0], fallback[1]};
    if (jin && ReadPlace(jin, me) && std::hypot(start[0] - me[0], start[1] - me[1]) >= 1.0f) {
        way[0] = start[0] - me[0];
        way[1] = start[1] - me[1];
    }
    bool begun = false;
    float unit[2] = {};
    {
        std::lock_guard guard(g_launchLock);
        launch::Flight* f = g_launches.Add(person);
        begun = launch::Begin(f, person, start, way, distance, seconds);
        if (begun) {
            LaunchNote& n = g_launchNotes[SlotOf(f)];
            n = LaunchNote{};
            std::snprintf(n.what, sizeof(n.what), "%s", what ? what : "");
            n.killed = killed;
            n.begun = n.seen = GetTickCount64();
            n.z = start[2];
            unit[0] = f->way[0];
            unit[1] = f->way[1];
            g_launching.store(g_launches.Count(), std::memory_order_relaxed);
        } else {
            FinishLaunch(person);
        }
    }
    if (begun) {
        Log("launch: %llX (%s) pushed %.1f m in %.2f s, eased out, toward %.0f deg (from Jin "
            "to him), from {%.0f, %.0f, %.0f}",
            static_cast<unsigned long long>(person), what ? what : "", distance / 100.0f, seconds,
            std::atan2(unit[1], unit[0]) * 57.2957795f, start[0], start[1], start[2]);
    }
    return begun;
}

int LaunchRays(LaunchRay* out, int most) {
    if (g_launching.load(std::memory_order_relaxed) <= 0) {
        return 0;
    }
    char lost[launch::kMost][512] = {};
    int count = 0;
    {
        std::lock_guard guard(g_launchLock);
        const ULONGLONG now = GetTickCount64();
        for (int i = 0; i < launch::kMost; ++i) {
            if (!g_launches.Used(i)) {
                continue;
            }
            launch::Flight& f = g_launches.At(i);
            LaunchNote& n = g_launchNotes[i];
            if (now - n.seen > kLaunchLostMs) {
                LaunchDone(f, n,
                           f.begun ? ": he left the move commit (gone, or dead and still)"
                                   : ": he never came through the move commit, nothing pushed",
                           lost[i], sizeof(lost[i]));
                FinishLaunch(f.who);
                continue;
            }
            const float here[3] = {f.last[0], f.last[1], n.z};
            if (count < most && f.pushing && now - n.rayAt >= 50 &&
                launch::WallRay(f, here, out[count].from, out[count].to)) {
                out[count].person = static_cast<uintptr_t>(f.who);
                n.rayAt = now;
                ++count;
            }
        }
    }
    for (int i = 0; i < launch::kMost; ++i) {
        if (*lost[i]) {
            Log("%s", lost[i]);
        }
    }
    return count;
}

void LaunchWall(uintptr_t person, const float at[3]) {
    float along = 0.0f;
    bool nearer = false;
    {
        std::lock_guard guard(g_launchLock);
        launch::Flight* f = g_launches.Find(person);
        if (!f || !f->pushing) {
            return;
        }
        along = launch::AlongOf(*f, at);
        launch::SetWall(*f, along);
        LaunchNote& n = g_launchNotes[SlotOf(f)];
        nearer = f->wall < n.wallSaid - 10.0f;
        if (nearer) {
            n.wallSaid = f->wall;
        }
    }
    if (nearer) {
        Log("launch: %llX: a wall %.1f m along his way: the push stops %.1f m short of it",
            static_cast<unsigned long long>(person), along / 100.0f, launch::kStandOff / 100.0f);
    }
}

void SetScene(bool free, uintptr_t finishing) {
    g_free.store(free, std::memory_order_relaxed);
    if (g_foe.exchange(finishing, std::memory_order_relaxed) != finishing) {
        g_foeAdd[0].store(0.0f);
        g_foeAdd[1].store(0.0f);
        if (finishing) {
            Log("pull: Jin and %llX float together for the finisher",
                static_cast<unsigned long long>(finishing));
        }
    }
}

bool DashAim(float at[3], float* way) {
    if (!g_aimOn.load(std::memory_order_relaxed)) return false;
    at[0] = g_aim[0].load(std::memory_order_relaxed);
    at[1] = g_aim[1].load(std::memory_order_relaxed);
    at[2] = g_aim[2].load(std::memory_order_relaxed);
    *way = g_aim[3].load(std::memory_order_relaxed);
    return true;
}

void SetDashGround(float z) {
    g_groundZ.store(z, std::memory_order_relaxed);
    g_groundTick.store(GetTickCount64(), std::memory_order_relaxed);
}

void SetOnFoot(bool onFoot) { g_onFoot.store(onFoot, std::memory_order_relaxed); }

bool OnFoot() { return g_onFoot.load(std::memory_order_relaxed); }

bool PairMoves() {
    const ULONGLONG at = g_pairMovesTick.load(std::memory_order_relaxed);
    return at != 0 && GetTickCount64() - at <= kFreshMs &&
           g_pairMoves.load(std::memory_order_relaxed);
}

void SetDash(uintptr_t foe, float fastest, float pullTime) {
    g_dashFastest.store(foe ? fastest : 0.0f, std::memory_order_relaxed);
    g_dashPullTime.store(foe ? pullTime : 0.0f, std::memory_order_relaxed);
    if (g_dash.exchange(foe, std::memory_order_relaxed) != foe && foe) {
        Log("pull: Jin dashes to %llX (%s)", static_cast<unsigned long long>(foe),
            fastest > 0.0f ? "Kage-Kubi's blink" : "the standoff chain");
    }
}

void Lunge(const lunge::Request& r) {
    std::lock_guard guard(g_lock);
    g_lungeAsk = r;
    g_lungeAsked = true;
    g_lungeAskTick = GetTickCount64();
    g_lungeWallWaits = false;
}

void LungeRaise(lunge::Source source, uint32_t number, float distance, float seconds, float speed) {
    std::lock_guard guard(g_lock);
    if (g_lungeAsked && g_lungeAsk.source == source && g_lungeAsk.number == number) {
        g_lungeAsk.distance = std::fmax(g_lungeAsk.distance, distance);
        g_lungeAsk.seconds = std::fmax(g_lungeAsk.seconds, seconds);
        g_lungeAsk.speed = std::fmax(g_lungeAsk.speed, speed);
    }
    g_lunge.Raise(source, number, distance, seconds, speed);
}

void LungeWall(lunge::Source source, uint32_t number, const float at[3]) {
    if (!std::isfinite(at[0] + at[1] + at[2])) return;
    std::lock_guard guard(g_lock);
    if (g_lungeAsked && g_lungeAsk.source == source && g_lungeAsk.number == number) {
        std::memcpy(g_lungeWallAt, at, sizeof(g_lungeWallAt));
        g_lungeWallWaits = true;
        return;
    }
    const lunge::Request& r = g_lunge.request();
    if (g_lunge.running() && r.source == source && r.number == number) {
        LungeApplyWall(at);
    }
}

void SetHeld(bool held) {
    g_held.store(held, std::memory_order_relaxed);
    g_heldTick.store(GetTickCount64(), std::memory_order_relaxed);
}

void Ask(const float left[2]) {
    std::lock_guard guard(g_lock);
    g_left[0] = left[0];
    g_left[1] = left[1];
    g_askTick = GetTickCount64();
}

void SetStrict(bool strict) {
    std::lock_guard guard(g_lock);
    g_strict = strict;
    g_strictTick = 0;
    g_askTick = 0;
}

void AskStrict(const float lead[2], const double seenTotal[2]) {
    std::lock_guard guard(g_lock);
    g_ask[0] = lead[0];
    g_ask[1] = lead[1];
    g_askTotal[0] = seenTotal[0];
    g_askTotal[1] = seenTotal[1];
    g_strictTick = GetTickCount64();
}

State Read() {
    std::lock_guard guard(g_lock);
    return {{g_mover.total()[0], g_mover.total()[1]},
            g_mover.added(),
            g_mover.pushed(),
            g_mover.blocked(),
            g_thread,
            g_pause.game(),
            {g_mover.blockedWay()[0], g_mover.blockedWay()[1]},
            g_mover.blocks()};
}

void Lead(uintptr_t person, const float to[2]) {
    if (!person || !to || person == g_jin.load(std::memory_order_relaxed) ||
        !std::isfinite(to[0] + to[1])) {
        return;
    }
    std::lock_guard guard(g_ledLock);
    Led* slot = nullptr;
    for (Led& l : g_led) {
        if (l.who == person) {
            slot = &l;
            break;
        }
        if (!slot && !l.who) slot = &l;
    }
    if (!slot) return;
    if (slot->who != person) *slot = Led{};
    slot->who = person;
    slot->to[0] = to[0];
    slot->to[1] = to[1];
    slot->asked = GetTickCount64();
    g_leading.store(CountLed(), std::memory_order_relaxed);
}

void Unlead(uintptr_t person) {
    std::lock_guard guard(g_ledLock);
    for (Led& l : g_led) {
        if (person && l.who == person) l = Led{};
    }
    g_leading.store(CountLed(), std::memory_order_relaxed);
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "roommove"; }
    // Optional: without it, Jin does not follow the player's steps.
    bool Install(const feature::InstallCtx& c) override {
        roommove::Install(c.base);
        return true;
    }
    void Remove() override {
        roommove::Remove();
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        roommove::SetPace(switches::SwitchOn(v.Dir(), L"combat_pace.txt"));
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::roommove
