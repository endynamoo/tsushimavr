// Jin's moves on his own clock in Mushin's focus, and the move solve's probe (MoveSolve.h,
// MoveSolveGame.h, docs/MUSHIN.md "The move solve"). The owner, 2026-12-06: "Mushin is almost
// perfect, moving is still sticky since we tried a few times already ... see if we can't find
// any addresses that let us completely control movement."
//
// The solve may run on a job thread (+0x6A2FF0 queues one): the hooks read atomics and the
// game's memory under SEH only; the probe's lines go to a ring a thread of its own writes out.

#include "game/MoveSolveGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/JumpClock.h"
#include "game/MoveSolve.h"
#include "game/MushinGame.h"
#include "game/MushinLocoGame.h"
#include "game/RoomMove.h"

namespace tsv::movesolve {
namespace {

std::atomic<uintptr_t> g_base{0};
SafetyHookMid g_hooks[kSiteCount];
bool g_hooked[kSiteCount] = {};
std::atomic<bool> g_installed{false};
bool g_walkClass = false;  // the walk skill's vtable gives class 0x21F
bool g_heroClass = false;  // the hero skill's gives 0x21E
uint32_t g_callerOk = 0;   // a bit per Caller: every call site of it calls the solve

std::atomic<bool> g_wanted{true};  // mushin_layers.txt "solve"
std::atomic<float> g_clock{1.0f};
std::atomic<float> g_real{1.0f};
std::atomic<uint64_t> g_clockTick{0};

// Counts (any thread): Jin's solves by caller, those on his clock, and the rest.
constexpr int kCallerKinds = static_cast<int>(Caller::Other) + 1;
std::atomic<uint32_t> g_solves[kCallerKinds] = {};
std::atomic<uint32_t> g_scaled[kCallerKinds] = {};
std::atomic<uint32_t> g_solvesAll{0};
std::atomic<uint32_t> g_coveredAll{0};
std::atomic<uint32_t> g_air{0};
std::atomic<uint32_t> g_airScaled{0};
std::atomic<uint32_t> g_turns{0};
std::atomic<uint32_t> g_commits{0};
std::atomic<uint32_t> g_skipped{0};
std::atomic<uint32_t> g_lastSolves{0};
std::atomic<uint32_t> g_lastCovered{0};
// Mushin's speed (MushinSpeed.h): his walk/run skill's solves, and TakeWalkGround's own marks.
std::atomic<uint32_t> g_walkAll{0};
std::atomic<uint32_t> g_groundSolves{0};
std::atomic<uint32_t> g_groundWalk{0};
std::atomic<uint32_t> g_groundAir{0};
// The attack lunge's (TakeSteady): its own marks.
std::atomic<uint32_t> g_steadySolves{0};
std::atomic<uint32_t> g_steadyOk{0};
std::atomic<uint32_t> g_steadyAir{0};
// mushin.txt's "grip" and "turn" (MushinGrip.h): the walk/run's acceleration limit as asked and as
// made, the last seen, and how many solves and turns were given them.
std::atomic<float> g_accelGame{0.0f};
std::atomic<float> g_accelMade{0.0f};
std::atomic<uint32_t> g_gripped{0};
std::atomic<uint32_t> g_turned{0};

bool HookIn(Role role) {
    for (int i = 0; i < kSiteCount; ++i) {
        if (kSites[i].role == role) return g_hooked[i];
    }
    return false;
}

bool Wanted() { return g_wanted.load(std::memory_order_relaxed); }

Clock CurrentClock() {
    Clock c;
    c.on = Wanted() && g_installed.load(std::memory_order_acquire) && HookIn(Role::SolveStart);
    const uint64_t at = g_clockTick.load(std::memory_order_relaxed);
    c.fresh = at != 0 && GetTickCount64() - at <= kClockFreshMs;
    c.clock = g_clock.load(std::memory_order_relaxed);
    c.real = g_real.load(std::memory_order_relaxed);
    return c;
}

// --- Reads (no C++ objects in the functions with __try) ----------------------------------------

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

void Read3(uintptr_t at, float out[3]) {
    if (at < 0x10000) {
        out[0] = out[1] = out[2] = NAN;
        return;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(at), 3 * sizeof(float));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = out[1] = out[2] = NAN;
    }
}

// A class's vtable: its [+0x20] is `mov eax, class; ret`.
bool ClassIs(uintptr_t base, uintptr_t vtable, int cls) {
    const uintptr_t getter = ReadPtr(base + vtable + 0x20);
    if (getter < 0x10000) return false;
    uint8_t want[6] = {0xB8, 0, 0, 0, 0, 0xC3};
    std::memcpy(want + 1, &cls, 4);
    uint8_t got[6] = {};
    __try {
        std::memcpy(got, reinterpret_cast<const void*>(getter), sizeof(got));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return std::memcmp(got, want, sizeof(want)) == 0;
}

// The walk skill's own step (request +0x20, its velocity x the game's dt) x k.
bool ScaleStep(uintptr_t request, float k) {
    __try {
        float* step = reinterpret_cast<float*>(request + 0x20);
        for (int i = 0; i < 3; ++i) {
            const float v = step[i] * k;
            if (std::isfinite(v)) step[i] = v;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The walk/run's acceleration limit (request +0x08, cm/s^2, flag 0x10) made firmer by mushin.txt's
// "grip" (MushinGrip.h GripAccel). The game's as it asked is kept for the log.
void GripRequest(uintptr_t request, float grip) {
    __try {
        float* accel = reinterpret_cast<float*>(request + 0x08);
        const float was = *accel;
        const float made = mushingrip::GripAccel(was, grip);
        if (made != was) {
            *accel = made;
            g_accelGame.store(was, std::memory_order_relaxed);
            g_accelMade.store(made, std::memory_order_relaxed);
            g_gripped.fetch_add(1, std::memory_order_relaxed);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// The hero skill's controller mode (GoTVR's list: 1 move, 2 jump, 3 land, 16 ability, ...), or
// -1: the hero skill found by its vtable in his components.
int32_t ControllerMode(uintptr_t base, uintptr_t jin) {
    if (!g_heroClass) return -1;
    const uintptr_t list = ReadPtr(jin + kComponents);
    uintptr_t comp = list ? ReadPtr(list + kComponentNext) : 0;
    for (int i = 0; i < 128 && comp; ++i) {
        if (ReadPtr(comp) == base + kHeroSkillVtable) return ReadInt(comp + kMode, -1);
        comp = ReadPtr(comp + kComponentNext);
    }
    return -1;
}

bool IsJinsWalkSkill(uintptr_t base, uintptr_t skill, uintptr_t jin) {
    return g_walkClass && skill >= 0x10000 && ReadPtr(skill) == base + kWalkSkillVtable &&
           ReadPtr(skill + kSkillOwner) == jin;
}

// --- The probe's records ------------------------------------------------------------------------

struct Record {
    double ms = 0.0;  // QueryPerformanceCounter, ms
    uint32_t seq = 0;
    uint32_t thread = 0;
    int32_t frame = 0;
    uint32_t ret = 0;
    uint32_t flags = 0;
    uint8_t caller = 0;
    bool focus = false, onFoot = false, pair = false, scaled = false, covered = false;
    bool air = false, ended = false, skill = false;
    float dt = 0, dtUsed = 0, dtReal = 0, scale = 0, clock = 0, momentum = 0;
    float req08 = 0, req0C = 0;
    float req20[3] = {}, req40[3] = {}, req60[3] = {}, req80[3] = {}, reqC0[3] = {};
    uint32_t reqE0 = 0;
    bool reqE8 = false;
    float rm900[3] = {}, rm920[3] = {}, rm940[3] = {};
    float pos[3] = {}, v1E0[3] = {}, v200[3] = {}, r240[3] = {};
    int32_t c6C8 = 0, c6CC = 0;
    int32_t sk60 = 0, sk168 = 0;
    float sk100 = 0, sk108 = 0, sk16C = 0, skF0[3] = {}, skAccel = 0;
    int32_t mode = -1;
    float newPos[3] = {}, newVel[3] = {};
};

struct Pending {
    bool active = false;
    bool scaled = false;
    float made = 0.0f;   // the dt this solve's start left in xmm15
    float airDt = 0.0f;  // the gravity branch's
    bool probe = false;
    Record rec;
};
thread_local Pending t_pending;

std::atomic<bool> g_probe{false};
std::atomic<uint32_t> g_seq{0};
std::mutex g_ringLock;
constexpr size_t kRingMost = 1u << 15;  // about 200 s of solves in the focus
std::vector<Record> g_ring;              // under g_ringLock
uint32_t g_dropped = 0;                  // under g_ringLock
std::mutex g_writerLock;
std::wstring g_dir;                      // under g_writerLock
bool g_writer = false;                   // under g_writerLock

double NowMs() {
    LARGE_INTEGER t{}, f{};
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    return static_cast<double>(t.QuadPart) * 1000.0 / static_cast<double>(f.QuadPart);
}

void FillStart(Record& r, uintptr_t base, uintptr_t jin, uintptr_t request, uintptr_t callerRsi,
               Caller caller) {
    r.req08 = ReadFloat(request + 0x08);
    r.req0C = ReadFloat(request + 0x0C);
    Read3(request + 0x20, r.req20);
    Read3(request + 0x40, r.req40);
    Read3(request + 0x60, r.req60);
    Read3(request + 0x80, r.req80);
    Read3(request + 0xC0, r.reqC0);
    r.reqE0 = static_cast<uint32_t>(ReadInt(request + 0xE0, 0));
    r.reqE8 = ReadPtr(request + 0xE8) != 0;
    const uintptr_t anim = ReadPtr(jin + kTime);
    Read3(anim ? anim + 0x900 : 0, r.rm900);
    Read3(anim ? anim + 0x920 : 0, r.rm920);
    Read3(anim ? anim + 0x940 : 0, r.rm940);
    Read3(jin + kPos, r.pos);
    Read3(jin + kVelCommitted, r.v1E0);
    Read3(jin + kVelNext, r.v200);
    Read3(jin + kRate, r.r240);
    r.c6C8 = ReadInt(jin + kSweepOff, 0);
    r.c6CC = ReadInt(jin + kFallOff, 0);
    r.skill = caller == Caller::WalkRun && IsJinsWalkSkill(base, callerRsi, jin);
    if (r.skill) {
        r.sk60 = ReadInt(callerRsi + 0x60, 0);
        r.sk100 = ReadFloat(callerRsi + 0x100);
        r.sk108 = ReadFloat(callerRsi + 0x108);
        r.sk168 = ReadInt(callerRsi + 0x168, 0);
        r.sk16C = ReadFloat(callerRsi + 0x16C);
        Read3(callerRsi + 0xF0, r.skF0);
        const uintptr_t data = ReadPtr(callerRsi + 0x80);
        r.skAccel = data ? ReadFloat(data + 0x18) : NAN;
    }
    r.mode = ControllerMode(base, jin);
    r.scale = ReadFloat(base + kGameScale);
    r.frame = ReadInt(base + kFrameId, 0);
}

void Push(const Record& r) {
    std::lock_guard lock(g_ringLock);
    if (g_ring.size() >= kRingMost) {
        ++g_dropped;
        return;
    }
    g_ring.push_back(r);
}

// --- The hooks -----------------------------------------------------------------------------------

void OnSolveStart(SafetyHookContext& ctx) {
    Pending& p = t_pending;
    p.active = false;
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    const uintptr_t jin = ReadPtr(base + kLocalHero);
    if (!jin || ctx.rsi != jin) return;
    const float dt = ctx.xmm15.f32[0];
    const float realDt = ReadFloat(base + kRealDt);
    const uintptr_t retAbs = ReadPtr(ctx.rbp + 0x278);
    const uintptr_t ret = retAbs > base ? retAbs - base : 0;
    Caller caller = CallerOf(ret);
    if (!(g_callerOk & (1u << static_cast<int>(caller)))) caller = Caller::Other;
    const bool probe = g_probe.load(std::memory_order_relaxed);
    const Clock c = CurrentClock();
    const bool focusClock = c.fresh && c.clock > 1.0f;
    // Outside the focus and without the probe: nothing to do but count.
    if (!focusClock && !probe) {
        g_solvesAll.fetch_add(1, std::memory_order_relaxed);
        g_solves[static_cast<int>(caller)].fetch_add(1, std::memory_order_relaxed);
        if (caller == Caller::WalkRun) g_walkAll.fetch_add(1, std::memory_order_relaxed);
        p.active = true;
        p.scaled = false;
        p.probe = false;
        return;
    }
    const bool onFoot = roommove::OnFoot();
    // A pair as the old stretch takes it (RoomMove.cpp's pair pause: his own pair state, not
    // when stuck, or a pair the combat arbiter follows), and the paired move's own solve.
    const bool pair = caller == Caller::Pair || roommove::PairMoves();
    SolvePlan plan = PlanSolve(c, caller, onFoot, pair, dt, realDt);
    // The dt must be the game's as just loaded (+0x6A179B); anything else is left.
    if (plan.scale && !(dt == ReadFloat(base + kGameDt))) plan = SolvePlan{};
    Record r;
    if (probe) {
        r.ms = NowMs();
        r.seq = g_seq.fetch_add(1, std::memory_order_relaxed);
        r.thread = GetCurrentThreadId();
        r.ret = static_cast<uint32_t>(ret);
        r.flags = static_cast<uint32_t>(ctx.rbx);
        r.caller = static_cast<uint8_t>(caller);
        r.focus = focusClock;
        r.onFoot = onFoot;
        r.pair = pair;
        r.dt = dt;
        r.dtReal = realDt;
        r.clock = c.clock;
        r.momentum = mushin::JinMomentum();
        // Read before the walk skill's step is scaled: the game's own request.
        FillStart(r, base, jin, ctx.rcx, ReadPtr(ctx.rbp + 0x290), caller);
    }
    if (plan.scale) {
        ctx.xmm15.f32[0] = plan.dt;
        if (plan.step) ScaleStep(ctx.rcx, plan.k);
        // His footing (the owner, 2026-12-07: "very ice skatey"): the walk/run's acceleration
        // limit `grip` times firmer, so his velocity follows the run, stop and turn sooner.
        if (caller == Caller::WalkRun) GripRequest(ctx.rcx, mushin::MoveTuningNow().grip);
        g_scaled[static_cast<int>(caller)].fetch_add(1, std::memory_order_relaxed);
    }
    g_solvesAll.fetch_add(1, std::memory_order_relaxed);
    g_solves[static_cast<int>(caller)].fetch_add(1, std::memory_order_relaxed);
    if (caller == Caller::WalkRun) g_walkAll.fetch_add(1, std::memory_order_relaxed);
    if (plan.covered) g_coveredAll.fetch_add(1, std::memory_order_relaxed);
    p.active = true;
    p.scaled = plan.scale;
    p.made = plan.dt;
    p.airDt = plan.airDt;
    p.probe = probe;
    if (probe) {
        r.scaled = plan.scale;
        r.covered = plan.covered;
        r.dtUsed = plan.dt;
        p.rec = r;
    }
}

void OnAir(SafetyHookContext& ctx) {
    Pending& p = t_pending;
    if (!p.active) return;
    g_air.fetch_add(1, std::memory_order_relaxed);
    if (p.probe) p.rec.air = true;
    if (!p.scaled) return;
    const float now = ctx.xmm15.f32[0];
    const float out = AirDt(now, p.made, p.airDt);
    if (out != now) {
        ctx.xmm15.f32[0] = out;
        g_airScaled.fetch_add(1, std::memory_order_relaxed);
    }
}

void OnSolveEnd(SafetyHookContext& ctx) {
    Pending& p = t_pending;
    if (!p.active) return;
    p.active = false;
    if (!p.probe) return;
    Record& r = p.rec;
    Read3(ctx.rbp - 0x50, r.newPos);
    Read3(ctx.rbp - 0x30, r.newVel);
    r.ended = true;
    Push(r);
}

template <Role R>
void OnTurn(SafetyHookContext& ctx) {
    const Clock c = CurrentClock();
    if (!c.on || !c.fresh || !(c.clock > 1.0f)) return;
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    const uintptr_t skill = R == Role::Turn ? ctx.rdi : ctx.rbx;
    safetyhook::Xmm& reg = R == Role::Turn ? ctx.xmm9 : R == Role::Steer7 ? ctx.xmm1 : ctx.xmm7;
    const float dt = reg.f32[0];
    if (!(dt == ReadFloat(base + kGameDt))) return;  // not the game's dt as loaded: left
    const uintptr_t jin = ReadPtr(base + kLocalHero);
    // Native locomotion (MushinLoco.h): the thread is inside Jin's own skill manager, whatever
    // register holds the skill; else the skill is known by its register, as before.
    if (mushinloco::Native()) {
        if (!mushinloco::InJinsScope()) return;
    } else if (!jin || !IsJinsWalkSkill(base, skill, jin)) {
        return;
    }
    const bool pair = roommove::PairMoves();
    const float clockDt = TurnDt(c, true, roommove::OnFoot(), pair, dt, ReadFloat(base + kRealDt));
    // Sharper than a normal run (mushin.txt "turn", MushinGrip.h TurnDt): on top of his clock.
    const float out = mushingrip::TurnDt(clockDt, dt, mushin::MoveTuningNow().turn);
    if (out != dt) {
        reg.f32[0] = out;
        g_turns.fetch_add(1, std::memory_order_relaxed);
        if (out != clockDt) g_turned.fetch_add(1, std::memory_order_relaxed);
    }
}

// --- The jump on his clock (JumpClock.h) -------------------------------------------------------

SafetyHookMid g_jumpHooks[jumpclock::kSiteCount];
bool g_jumpHooked[jumpclock::kSiteCount] = {};
bool g_jumpClass = false;  // the jump skill's vtable gives class 0x220
std::atomic<uint32_t> g_flights{0};        // Jin's flight updates (states 2 and 3)
std::atomic<uint32_t> g_flightState3{0};   // of them, state 3's
std::atomic<uint32_t> g_flightGates[jumpclock::kGateCount] = {};
std::atomic<uint32_t> g_flightReads{0};    // state 3's other dt reads put on his clock
std::atomic<uint32_t> g_flightTicks{0};    // ticks the jump's clocks were moved back
std::atomic<float> g_flightDtGame{0.0f};   // the last scaled update's dt, the game's and his
std::atomic<float> g_flightDtHis{0.0f};
std::atomic<int32_t> g_flightStartSeen{0}; // the jump start of the last scaled update
std::atomic<uint32_t> g_flightNew{0};      // a new jump on his clock (the game's thread logs it)
std::atomic<int32_t> g_flightNewState{0};

// Per thread, per move call: the state 3 entry's decision for its later dt reads.
struct JumpCall {
    uintptr_t skill = 0;
    bool scaled = false;
};
thread_local JumpCall t_jump;

bool JumpHookIn(jumpclock::Role role) {
    for (int i = 0; i < jumpclock::kSiteCount; ++i) {
        if (jumpclock::kSites[i].role == role) return g_jumpHooked[i];
    }
    return false;
}

safetyhook::Xmm& XmmOf(SafetyHookContext& ctx, int reg) {
    switch (reg) {
        case 2: return ctx.xmm2;
        case 6: return ctx.xmm6;
        case 10: return ctx.xmm10;
    }
    return ctx.xmm6;
}

bool ReadInt32(uintptr_t at, int32_t* out) {
    if (at < 0x10000) return false;
    __try {
        *out = *reinterpret_cast<const int32_t*>(at);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteInt32(uintptr_t at, int32_t v) {
    if (at < 0x10000) return false;
    __try {
        *reinterpret_cast<int32_t*>(at) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The jump skill's move, at a flight's entry (state 2 or 3): `skill` the jump skill, `person`
// its owner (r14), `reg` xmm6 with the game's dt just loaded.
template <jumpclock::Role R>
void OnJumpEntry(SafetyHookContext& ctx) {
    const uintptr_t skill = R == jumpclock::Role::Flight ? ctx.rdi : ctx.rsi;
    t_jump = JumpCall{};
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    const uintptr_t jin = ReadPtr(base + kLocalHero);
    if (!jin || ctx.r14 != jin) return;  // another person's jump: nothing counted, nothing done
    safetyhook::Xmm& reg = XmmOf(ctx, 6);
    const Clock c = CurrentClock();
    static thread_local jumpclock::Shift shift;
    jumpclock::In in;
    in.on = c.on && c.fresh && c.real > 1.0f;
    in.real = c.real;
    in.jins = g_jumpClass && ReadPtr(skill) == base + jumpclock::kJumpSkillVtable &&
              ReadPtr(skill + jumpclock::kSkillOwner) == jin;
    in.onFoot = roommove::OnFoot();
    in.pair = roommove::PairMoves();
    in.dt = reg.f32[0];
    in.gameDt = ReadFloat(base + kGameDt);
    in.realDt = ReadFloat(base + kRealDt);
    const jumpclock::Plan plan = jumpclock::PlanDt(in);
    g_flights.fetch_add(1, std::memory_order_relaxed);
    if (R == jumpclock::Role::Flight3) g_flightState3.fetch_add(1, std::memory_order_relaxed);
    g_flightGates[static_cast<int>(plan.gate)].fetch_add(1, std::memory_order_relaxed);
    // A move of his this update that is no walk: the ground speed and the lunge's steadiness
    // leave it (MushinSpeed.h, Lunge.h); covered when on his clock (no stretch after it).
    g_solvesAll.fetch_add(1, std::memory_order_relaxed);
    if (plan.gate != jumpclock::Gate::Scaled) {
        shift.Reset();
        return;
    }
    reg.f32[0] = plan.dt;
    g_coveredAll.fetch_add(1, std::memory_order_relaxed);
    t_jump.skill = skill;
    t_jump.scaled = true;
    int32_t jumpStart = jumpclock::kNoStart, stateStart = jumpclock::kNoStart;
    const bool haveJump = ReadInt32(skill + jumpclock::kJumpStart, &jumpStart);
    const bool haveState = ReadInt32(skill + jumpclock::kStateStart, &stateStart);
    const int32_t ticks = shift.Take(skill, jumpStart, plan.gained);
    if (ticks > 0) {
        if (haveJump) {
            WriteInt32(skill + jumpclock::kJumpStart, jumpclock::Moved(jumpStart, ticks));
        }
        if (haveState) {
            WriteInt32(skill + jumpclock::kStateStart, jumpclock::Moved(stateStart, ticks));
        }
        g_flightTicks.fetch_add(static_cast<uint32_t>(ticks), std::memory_order_relaxed);
    }
    g_flightDtGame.store(in.dt, std::memory_order_relaxed);
    g_flightDtHis.store(plan.dt, std::memory_order_relaxed);
    const int32_t state = R == jumpclock::Role::Flight ? 2 : 3;
    if (g_flightStartSeen.exchange(jumpStart, std::memory_order_relaxed) != jumpStart ||
        g_flightNewState.load(std::memory_order_relaxed) != state) {
        g_flightNewState.store(state, std::memory_order_relaxed);
        g_flightNew.fetch_add(1, std::memory_order_relaxed);
    }
}

// State 3's later dt reads: on his clock when its entry was, in this call, and still the game's.
template <jumpclock::Role R>
void OnJumpRead(SafetyHookContext& ctx) {
    if (!t_jump.scaled || ctx.rsi != t_jump.skill) return;
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    int reg = 10;
    for (const jumpclock::Site& s : jumpclock::kSites) {
        if (s.role == R) reg = s.reg;
    }
    safetyhook::Xmm& x = XmmOf(ctx, reg);
    const float dt = x.f32[0];
    if (!(dt == ReadFloat(base + kGameDt))) return;  // already his (the joined path) or not the dt
    const float out = jumpclock::HisDt(dt, CurrentClock().real, ReadFloat(base + kRealDt));
    if (out != dt) {
        x.f32[0] = out;
        g_flightReads.fetch_add(1, std::memory_order_relaxed);
    }
}

void (*JumpCallbackOf(jumpclock::Role role))(SafetyHookContext&) {
    switch (role) {
        case jumpclock::Role::Flight: return &OnJumpEntry<jumpclock::Role::Flight>;
        case jumpclock::Role::Flight3: return &OnJumpEntry<jumpclock::Role::Flight3>;
        case jumpclock::Role::Damp3: return &OnJumpRead<jumpclock::Role::Damp3>;
        case jumpclock::Role::Join3: return &OnJumpRead<jumpclock::Role::Join3>;
        case jumpclock::Role::Spring3: return &OnJumpRead<jumpclock::Role::Spring3>;
    }
    return nullptr;
}

void InstallJump(uintptr_t base) {
    g_jumpClass = ClassIs(base, jumpclock::kJumpSkillVtable, 0x220);
    if (!g_jumpClass) {
        Log("solve: jump: the jump skill's vtable +0x%X NOT found (other bytes): his jump stays on "
            "the world's time in Mushin",
            static_cast<unsigned>(jumpclock::kJumpSkillVtable));
        return;
    }
    int in = 0;
    for (int i = 0; i < jumpclock::kSiteCount; ++i) {
        const jumpclock::Site& s = jumpclock::kSites[i];
        bool same = std::memcmp(reinterpret_cast<const void*>(base + s.check), s.bytes, 16) == 0;
        if (same && s.check2) {
            same = std::memcmp(reinterpret_cast<const void*>(base + s.check2), s.bytes2, 16) == 0;
        }
        // State 3's later reads only with its entry.
        if (same && !jumpclock::Entry(s.role) && !g_jumpHooked[1]) same = false;
        if (same) {
            g_jumpHooks[i] = safetyhook::create_mid(reinterpret_cast<void*>(base + s.hook),
                                                    JumpCallbackOf(s.role));
            g_jumpHooked[i] = static_cast<bool>(g_jumpHooks[i]);
        }
        if (g_jumpHooked[i]) ++in;
        Log("solve: jump: %s %s at +0x%X", s.what,
            g_jumpHooked[i] ? "hooked"
            : same          ? "NOT hooked (the hook failed)"
                            : "NOT hooked (other bytes)",
            static_cast<unsigned>(s.hook));
    }
    Log("solve: jump: %d of %d of the jump skill's flight dt reads hooked: his jump on his clock "
        "in Mushin's focus %s",
        in, jumpclock::kSiteCount,
        JumpHookIn(jumpclock::Role::Flight) ? "READY (with the solve layer)"
                                            : "NOT possible (state 2 not hooked)");
}

void (*CallbackOf(Role role))(SafetyHookContext&) {
    switch (role) {
        case Role::SolveStart: return &OnSolveStart;
        case Role::SolveEnd: return &OnSolveEnd;
        case Role::Air: return &OnAir;
        case Role::Turn: return &OnTurn<Role::Turn>;
        case Role::Steer7: return &OnTurn<Role::Steer7>;
        case Role::Spring7: return &OnTurn<Role::Spring7>;
    }
    return nullptr;
}

// --- The probe's writer --------------------------------------------------------------------------

std::string LocalTime(double ms, double baseMs, const SYSTEMTIME& at) {
    const double d = ms - baseMs;
    long long total = (static_cast<long long>(at.wHour) * 3600 + at.wMinute * 60 + at.wSecond) *
                          1000 +
                      at.wMilliseconds + static_cast<long long>(std::floor(d));
    total %= 86400000LL;
    if (total < 0) total += 86400000LL;
    char text[16];
    std::snprintf(text, sizeof(text), "%02lld:%02lld:%02lld.%03lld", total / 3600000,
                  total / 60000 % 60, total / 1000 % 60, total % 1000);
    return text;
}

const char* kHeader =
    "time,t_ms,frame,thread,caller,ret,flags,dt,dt_used,dt_real,scale,focus,clock,momentum,"
    "on_foot,pair,scaled,covered,air,req_accel,req_vlim,req20_x,req20_y,req20_z,req40_x,req40_y,"
    "req40_z,req60_x,req60_y,req60_z,req80_x,req80_y,req80_z,reqC0_x,reqC0_y,reqC0_z,reqE0,"
    "reqE8,rm900_x,rm900_y,rm900_z,rm920_x,rm920_y,rm920_z,rm940_x,rm940_y,rm940_z,pos_x,pos_y,"
    "pos_z,v1E0_x,v1E0_y,v1E0_z,v200_x,v200_y,v200_z,r240_x,r240_y,r240_z,c6C8,c6CC,sk_mode,"
    "sk_yaw100,sk_108,sk_input168,sk_want16C,skF0_x,skF0_y,skF0_z,sk_accel,ctl_mode,new_x,new_y,"
    "new_z,newv_x,newv_y,newv_z\n";

void Line(std::string& out, const Record& r, const std::string& when, double baseMs) {
    char b[2048];
    const int n = std::snprintf(
        b, sizeof(b),
        "%s,%.3f,%d,%u,%s,%X,%X,%.6f,%.6f,%.6f,%.4f,%d,%.3f,%.3f,%d,%d,%d,%d,%d,%.1f,%.1f,"
        "%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%.1f,%.1f,%.1f,%X,%d,"
        "%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,"
        "%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%.5f,%.5f,%d,%.4f,%.2f,%.2f,%.2f,%.1f,%d,%.2f,%.2f,%.2f,"
        "%.2f,%.2f,%.2f\n",
        when.c_str(), r.ms - baseMs, r.frame, r.thread, CallerName(static_cast<Caller>(r.caller)),
        r.ret, r.flags, r.dt, r.dtUsed, r.dtReal, r.scale, r.focus ? 1 : 0, r.clock, r.momentum,
        r.onFoot ? 1 : 0, r.pair ? 1 : 0, r.scaled ? 1 : 0, r.covered ? 1 : 0, r.air ? 1 : 0,
        r.req08, r.req0C, r.req20[0], r.req20[1], r.req20[2], r.req40[0], r.req40[1], r.req40[2],
        r.req60[0], r.req60[1], r.req60[2], r.req80[0], r.req80[1], r.req80[2], r.reqC0[0],
        r.reqC0[1], r.reqC0[2], r.reqE0, r.reqE8 ? 1 : 0, r.rm900[0], r.rm900[1], r.rm900[2],
        r.rm920[0], r.rm920[1], r.rm920[2], r.rm940[0], r.rm940[1], r.rm940[2], r.pos[0],
        r.pos[1], r.pos[2], r.v1E0[0], r.v1E0[1], r.v1E0[2], r.v200[0], r.v200[1], r.v200[2],
        r.r240[0], r.r240[1], r.r240[2], r.c6C8, r.c6CC, r.skill ? r.sk60 : -1,
        r.skill ? r.sk100 : 0.0f, r.skill ? r.sk108 : 0.0f, r.skill ? r.sk168 : -1,
        r.skill ? r.sk16C : 0.0f, r.skill ? r.skF0[0] : 0.0f, r.skill ? r.skF0[1] : 0.0f,
        r.skill ? r.skF0[2] : 0.0f, r.skill ? r.skAccel : 0.0f, r.mode, r.newPos[0], r.newPos[1],
        r.newPos[2], r.newVel[0], r.newVel[1], r.newVel[2]);
    if (n > 0) out.append(b, static_cast<size_t>(n < static_cast<int>(sizeof(b)) ? n : sizeof(b) - 1));
}

void Writer() {
    std::vector<Record> pending, taken;
    Sieve sieve;
    FILE* file = nullptr;
    std::wstring path;
    SYSTEMTIME startAt{};
    double baseMs = 0.0;
    uint64_t written = 0, seen = 0;
    int32_t lastMode = -2;
    bool wasOn = false;
    for (;;) {
        Sleep(500);
        const bool on = g_probe.load(std::memory_order_relaxed);
        {
            std::lock_guard lock(g_ringLock);
            taken.swap(g_ring);
            if (g_dropped) {
                Log("move probe: %u solve(s) not kept (the ring was full)", g_dropped);
                g_dropped = 0;
            }
        }
        if (on && !wasOn) {
            GetLocalTime(&startAt);
            baseMs = NowMs();
            std::wstring dir;
            {
                std::lock_guard lock(g_writerLock);
                dir = g_dir;
            }
            wchar_t name[96];
            swprintf_s(name, L"movement_probe_%04u%02u%02u-%02u%02u%02u.csv", startAt.wYear,
                       startAt.wMonth, startAt.wDay, startAt.wHour, startAt.wMinute,
                       startAt.wSecond);
            path = dir + name;
            if (_wfopen_s(&file, path.c_str(), L"wb") != 0) file = nullptr;
            if (file) std::fwrite(kHeader, 1, std::strlen(kHeader), file);
            Log("move probe: %s (one line per solve for Jin: every one in Mushin's focus and "
                "%.0f s around it, one in %u elsewhere)",
                file ? "ON, writing movement_probe_<date>.csv in the game's folder"
                     : "ON, but its CSV could not be made",
                kAroundMs / 1000.0, kEvery);
            written = seen = 0;
            lastMode = -2;
            sieve = Sieve{};
            pending.clear();
        }
        for (const Record& r : taken) {
            if (!on && !wasOn) break;
            sieve.Note(r.ms, r.focus);
            pending.push_back(r);
            ++seen;
            // The controller mode as it changes (the draw at a run: does it go to 16?).
            if (r.mode != lastMode) {
                if (lastMode != -2) {
                    const float speed = std::sqrt(r.v200[0] * r.v200[0] + r.v200[1] * r.v200[1]);
                    Log("move probe: %s Jin's controller mode %d -> %d (%s, flags %X, his velocity "
                        "%.0f cm/s%s)",
                        LocalTime(r.ms, baseMs, startAt).c_str(), lastMode, r.mode,
                        CallerName(static_cast<Caller>(r.caller)), r.flags, speed,
                        r.focus ? ", in the focus" : "");
                }
                lastMode = r.mode;
            }
        }
        taken.clear();
        const bool end = wasOn && !on;
        std::string text;
        size_t used = 0;
        for (; used < pending.size(); ++used) {
            const Record& r = pending[used];
            if (!sieve.Ready(r.ms, end)) break;
            if (sieve.Keep(r.ms, r.focus, r.seq)) {
                Line(text, r, LocalTime(r.ms, baseMs, startAt), baseMs);
                ++written;
            }
        }
        pending.erase(pending.begin(), pending.begin() + static_cast<std::ptrdiff_t>(used));
        if (file && !text.empty()) {
            std::fwrite(text.data(), 1, text.size(), file);
            std::fflush(file);
        }
        if (end) {
            if (file) std::fclose(file);
            file = nullptr;
            Log("move probe: off: %llu of %llu solves written", static_cast<unsigned long long>(written),
                static_cast<unsigned long long>(seen));
        }
        wasOn = on;
    }
}

// --- The log -------------------------------------------------------------------------------------

const char* OffReason() {
    if (!g_installed.load(std::memory_order_acquire)) return "not installed yet";
    if (!HookIn(Role::SolveStart)) {
        return "the move solve's bytes differ at +0x6A179B or its hook failed (another build?)";
    }
    if (!Wanted()) return "\"solve off\" in mushin_layers.txt";
    return nullptr;
}

}  // namespace

void Install(uintptr_t base) {
    if (g_installed.load(std::memory_order_acquire) || !base) return;
    g_base.store(base, std::memory_order_relaxed);
    // The classes the turn sites and the probe know a skill by.
    g_walkClass = ClassIs(base, kWalkSkillVtable, kWalkSkillClass);
    g_heroClass = ClassIs(base, kHeroSkillVtable, kHeroSkillClass);
    Log("solve: the walk/run skill's vtable +0x%X %s; the hero skill's +0x%X %s",
        static_cast<unsigned>(kWalkSkillVtable),
        g_walkClass ? "found (class 0x21F)" : "NOT found (other bytes): no turns on his clock",
        static_cast<unsigned>(kHeroSkillVtable),
        g_heroClass ? "found (class 0x21E): the probe reads the controller mode"
                    : "NOT found: no controller mode in the probe");
    // The callers: each call site's E8 rel32 must reach the solve, or the caller is not known.
    uint32_t bad = 0;
    int good = 0;
    for (const CallSite& c : kCallers) {
        uint8_t want[5] = {0xE8, 0, 0, 0, 0};
        std::memcpy(want + 1, &c.rel, 4);
        if (std::memcmp(reinterpret_cast<const void*>(base + c.ret - 5), want, 5) == 0) {
            ++good;
        } else {
            bad |= 1u << static_cast<int>(c.caller);
            Log("solve: the %s call before +0x%X NOT found (other bytes): that caller is not "
                "told apart",
                CallerName(c.caller), static_cast<unsigned>(c.ret));
        }
    }
    uint32_t ok = 0;
    for (int i = 0; i < kCallerKinds; ++i) ok |= 1u << i;
    g_callerOk = ok & ~bad;
    g_callerOk |= 1u << static_cast<int>(Caller::Other);
    Log("solve: %d of %d of the move solve's callers found (+0x%X)", good, kCallerCount,
        static_cast<unsigned>(kSolve));
    for (int i = 0; i < kSiteCount; ++i) {
        const Site& s = kSites[i];
        const bool turn = s.role == Role::Turn || s.role == Role::Steer7 || s.role == Role::Spring7;
        bool same = std::memcmp(reinterpret_cast<const void*>(base + s.check), s.bytes, 16) == 0;
        if (same && s.check2) {
            same = std::memcmp(reinterpret_cast<const void*>(base + s.check2), s.bytes2, 16) == 0;
        }
        if (!same) {
            Log("solve: %s NOT hooked at +0x%X (other bytes)%s", s.what,
                static_cast<unsigned>(s.hook),
                s.role == Role::SolveStart ? ": Jin's moves stay as today (the old stretch)" : "");
            continue;
        }
        if (turn && !g_walkClass) {
            Log("solve: %s not hooked (the walk skill's class not found)", s.what);
            continue;
        }
        g_hooks[i] = safetyhook::create_mid(reinterpret_cast<void*>(base + s.hook),
                                            CallbackOf(s.role));
        g_hooked[i] = static_cast<bool>(g_hooks[i]);
        Log("solve: %s %s at +0x%X", s.what, g_hooked[i] ? "hooked" : "NOT hooked (the hook failed)",
            static_cast<unsigned>(s.hook));
    }
    InstallJump(base);  // the jump on his clock (JumpClock.h)
    g_installed.store(true, std::memory_order_release);
    const char* off = OffReason();
    Log("solve: Jin's moves on his own clock in Mushin's focus: %s%s", off ? "OFF: " : "READY",
        off ? off : " (mushin_layers.txt \"solve off\" turns it off)");
}

void SetSolve(bool wanted) {
    const bool was = g_wanted.exchange(wanted, std::memory_order_relaxed);
    static bool logged = false;
    if (logged && was == wanted) return;
    logged = true;
    if (!g_installed.load(std::memory_order_acquire)) return;  // Install logs it
    const char* off = OffReason();
    Log("solve: mushin_layers.txt: Jin's moves on his own clock in the focus %s%s",
        off ? "OFF: " : "ON", off ? off : "");
}

void SetProbe(bool on, const std::wstring& dir) {
    {
        std::lock_guard lock(g_writerLock);
        g_dir = dir;
        if (on && !g_writer) {
            g_writer = true;
            std::thread(Writer).detach();
        }
    }
    if (on && !HookIn(Role::SolveStart)) {
        static bool told = false;
        if (!told) {
            told = true;
            Log("move probe: movement_probe.txt is there, but the move solve is not hooked: no "
                "lines");
        }
    }
    g_probe.store(on && HookIn(Role::SolveStart), std::memory_order_relaxed);
}

void SetClock(float focusScale, float real, float clock) {
    const bool focus = focusScale > 0.0f && focusScale < 1.0f;
    g_real.store(focus && real > 1.0f ? real : 1.0f, std::memory_order_relaxed);
    g_clock.store(focus && clock > 1.0f ? clock : 1.0f, std::memory_order_relaxed);
    g_clockTick.store(GetTickCount64(), std::memory_order_relaxed);
    static bool was = false;
    static uint64_t lastLog = 0;
    static uint32_t s0[kCallerKinds] = {}, k0[kCallerKinds] = {};
    static uint32_t air0 = 0, airK0 = 0, turns0 = 0, commits0 = 0, skipped0 = 0;
    if (!focus && !was) return;
    const uint64_t now = GetTickCount64();
    const auto snapshot = [&] {
        for (int i = 0; i < kCallerKinds; ++i) {
            s0[i] = g_solves[i].load(std::memory_order_relaxed);
            k0[i] = g_scaled[i].load(std::memory_order_relaxed);
        }
        air0 = g_air.load();
        airK0 = g_airScaled.load();
        turns0 = g_turns.load();
        commits0 = g_commits.load();
        skipped0 = g_skipped.load();
        lastLog = now;
    };
    if (focus && !was) {
        snapshot();
        const char* off = OffReason();
        if (off) {
            Log("Mushin: solve: OFF (%s): his steps are stretched after the collision as before",
                off);
        } else {
            int turns = 0;
            for (int i = 0; i < kSiteCount; ++i) {
                const Role r = kSites[i].role;
                if ((r == Role::Turn || r == Role::Steer7 || r == Role::Spring7) && g_hooked[i]) {
                    ++turns;
                }
            }
            Log("Mushin: solve: the move solve's dt on Jin's clock (his dilation, x%.2f now: real "
                "x%.2f, the momentum on top) for the walk/run, default, animation and land "
                "moves; falls at real time%s; turns at %d of 3 sites; the old after-collision "
                "stretch only for the moves it does not cover (jump, vault, swim, ...)",
                clock > 1.0f ? clock : real, real,
                HookIn(Role::Air) ? "" : " (NOT: the gravity branch's hook is not in: falls on his clock)",
                turns);
        }
    } else if (!focus && was) {
        Log("Mushin: solve: back to the world's time");
    }
    // The jump on his clock (JumpClock.h): each new jump said once, and a line every 10 s while
    // he flew in the focus.
    {
        static uint32_t new0 = 0, f0 = 0, f30 = 0, reads0 = 0, ticks0 = 0;
        static uint32_t g0[jumpclock::kGateCount] = {};
        static uint64_t airLog = 0;
        const auto airSnapshot = [&] {
            f0 = g_flights.load();
            f30 = g_flightState3.load();
            reads0 = g_flightReads.load();
            ticks0 = g_flightTicks.load();
            for (int i = 0; i < jumpclock::kGateCount; ++i) g0[i] = g_flightGates[i].load();
            airLog = now;
        };
        if (focus && !was) {
            airSnapshot();
            new0 = g_flightNew.load();
        }
        const uint32_t jumps = g_flightNew.load(std::memory_order_relaxed);
        if (focus && jumps != new0) {
            new0 = jumps;
            Log("Mushin: air: Jin's jump (state %d) on his clock: dt %.4f -> %.4f s (x%.2f, his "
                "real time, no momentum): the rise, the fall, the drift and the jump's timers at "
                "real speed",
                g_flightNewState.load(), g_flightDtGame.load(), g_flightDtHis.load(),
                g_flightDtGame.load() > 0.0f ? g_flightDtHis.load() / g_flightDtGame.load() : 1.0f);
        }
        if ((focus && now - airLog >= 10000) || (!focus && was)) {
            const uint32_t flights = g_flights.load() - f0;
            if (flights > 0) {
                uint32_t g[jumpclock::kGateCount];
                for (int i = 0; i < jumpclock::kGateCount; ++i) {
                    g[i] = g_flightGates[i].load() - g0[i];
                }
                using jumpclock::Gate;
                const auto n = [&](Gate x) { return g[static_cast<int>(x)]; };
                Log("Mushin: air: %u of Jin's %u flight updates on his clock x%.2f (state 3: "
                    "%u; %u more dt reads; the jump's clocks moved back %.2f s); not: %u no "
                    "focus, %u not on foot, %u a pair, %u not the game's dt",
                    n(Gate::Scaled), flights,
                    g_flightDtGame.load() > 0.0f ? g_flightDtHis.load() / g_flightDtGame.load()
                                                 : 1.0f,
                    g_flightState3.load() - f30,
                    g_flightReads.load() - reads0,
                    (g_flightTicks.load() - ticks0) / jumpclock::kTicksPerSecond, n(Gate::NoFocus),
                    n(Gate::NotFoot), n(Gate::Pair), n(Gate::NotGame));
            }
            airSnapshot();
        }
    }
    if (focus && now - lastLog >= 1000) {
        uint32_t s[kCallerKinds], k[kCallerKinds], all = 0, onClock = 0;
        for (int i = 0; i < kCallerKinds; ++i) {
            s[i] = g_solves[i].load(std::memory_order_relaxed) - s0[i];
            k[i] = g_scaled[i].load(std::memory_order_relaxed) - k0[i];
            all += s[i];
            onClock += k[i];
        }
        const auto n = [&](Caller c) { return s[static_cast<int>(c)]; };
        const auto m = [&](Caller c) { return k[static_cast<int>(c)]; };
        if (all > 0) {
            Log("Mushin: solve: %u of Jin's %u solves on his clock x%.2f (walk %u/%u, default "
                "%u/%u, anim %u/%u, land %u/%u; left on the world's: jump %u, vault %u, swim %u, "
                "pair %u, horse %u, stun %u, other %u); %u in the air (%u at real time); turns "
                "%u; the old stretch skipped in %u of %u updates",
                onClock, all, clock, m(Caller::WalkRun), n(Caller::WalkRun), m(Caller::Default),
                n(Caller::Default), m(Caller::AnimSkill), n(Caller::AnimSkill), m(Caller::Land),
                n(Caller::Land), n(Caller::Jump), n(Caller::Vault), n(Caller::Swim),
                n(Caller::Pair), n(Caller::Horse), n(Caller::Stun), n(Caller::Other),
                g_air.load() - air0, g_airScaled.load() - airK0, g_turns.load() - turns0,
                g_skipped.load() - skipped0, g_commits.load() - commits0);
        }
        snapshot();
    }
    was = focus;
}

bool TakeCovered() {
    const uint32_t s = g_solvesAll.load(std::memory_order_relaxed);
    const uint32_t c = g_coveredAll.load(std::memory_order_relaxed);
    const uint32_t ds = s - g_lastSolves.exchange(s, std::memory_order_relaxed);
    const uint32_t dc = c - g_lastCovered.exchange(c, std::memory_order_relaxed);
    const bool all = AllCovered(ds, dc);
    g_commits.fetch_add(1, std::memory_order_relaxed);
    if (all) g_skipped.fetch_add(1, std::memory_order_relaxed);
    return all;
}

bool TakeWalkGround() {
    const uint32_t s = g_solvesAll.load(std::memory_order_relaxed);
    const uint32_t w = g_walkAll.load(std::memory_order_relaxed);
    const uint32_t a = g_air.load(std::memory_order_relaxed);
    const uint32_t ds = s - g_groundSolves.exchange(s, std::memory_order_relaxed);
    const uint32_t dw = w - g_groundWalk.exchange(w, std::memory_order_relaxed);
    const uint32_t da = a - g_groundAir.exchange(a, std::memory_order_relaxed);
    return ds > 0 && dw == ds && da == 0;
}

bool TakeSteady() {
    const uint32_t s = g_solvesAll.load(std::memory_order_relaxed);
    const uint32_t ok = g_walkAll.load(std::memory_order_relaxed) +
                        g_solves[static_cast<int>(Caller::Default)].load(std::memory_order_relaxed);
    const uint32_t a = g_air.load(std::memory_order_relaxed);
    const uint32_t ds = s - g_steadySolves.exchange(s, std::memory_order_relaxed);
    const uint32_t dok = ok - g_steadyOk.exchange(ok, std::memory_order_relaxed);
    const uint32_t da = a - g_steadyAir.exchange(a, std::memory_order_relaxed);
    return dok == ds && da == 0;
}

bool Ready() { return OffReason() == nullptr; }

bool AirOnClock() {
    return OffReason() == nullptr && JumpHookIn(jumpclock::Role::Flight);
}

void GripSeen(float* accelGame, float* accelMade, uint32_t* gripped, uint32_t* turned) {
    *accelGame = g_accelGame.load(std::memory_order_relaxed);
    *accelMade = g_accelMade.load(std::memory_order_relaxed);
    *gripped = g_gripped.load(std::memory_order_relaxed);
    *turned = g_turned.load(std::memory_order_relaxed);
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "movesolve"; }
    // Optional (MoveSolve.h): Jin's moves on his own clock in the move solve, and its probe.
    bool Install(const feature::InstallCtx& c) override {
        movesolve::Install(c.base);
        return true;
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // movement_probe.txt: one CSV line per move solve of Jin's (MoveSolveGame.h), read only.
        movesolve::SetProbe(switches::SwitchOn(v.Dir(), L"movement_probe.txt"),
                            v.Dir());
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::movesolve
