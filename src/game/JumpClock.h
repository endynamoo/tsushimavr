#pragma once

// Jin's jump on his own clock in Mushin's focus (docs/MUSHIN.md "The jump on his clock"). The
// owner, 2026-12-14: "Mushin needs the same speed fix for when Jin is in the air. Right now when
// he jumps he slows down while using Mushin."
//
// No game or Windows code here: the sites, the dt and the clock shift are tested on their own
// (jump_clock_selftest); MoveSolveGame.cpp puts them in the game, next to the move solve's.
//
// Why he slowed [static, build v1053.9.1110.1020]. On the ground the move solve's dt is put on
// his clock (MoveSolve.h: the dilation the mod holds on him makes his root motion real speed,
// the solve's dt x 1/scale does the rest). A jump never goes through the solve while he flies:
// the jump skill (CJumpSkill, vtable +0x129ADD0, its move +0xC21340 by the state +0x108)
// integrates its own flight. State 2 (+0xC213AD, the plain jump's flight; BigJump.h) loads the
// game channel's dt (+0x149EDF8 = the real dt x the world's scale) into xmm6 at +0xC213E1 and
// hands it to the air steer (+0xC8E510) and the ballistic step +0xC1B450 (p += (v + g dt/2) dt,
// v += g dt; its horizontal pull toward the air steer's velocity is exp(-c dt), with c a ramp
// +0x4CFAC0 over the time since the jump began: the game's clock +0x149EDF4, 1440 a second,
// minus the skill's +0x4B0). State 3 (+0xC23CD0) is a second flight of the same build: the same
// dt in xmm6 (+0xC23D4E), two ramps over +0x4B0, one over the state's start +0x10C, a damping
// exp(-2 x c x dt) and a velocity over dt in xmm10 (+0xC2400C, again at +0xC24081), and a spring
// with dt in xmm2 (+0xC241F5). All of it on the world's x0.1: the rise, the fall and the drift
// ten times slower, the jump's own timers ten times longer.
//
// The fix: while his jump skill's move runs (its owner +0x38 is Jin), in the focus, every one of
// those dt loads is multiplied by his real time (1/scale, no momentum: the same height and
// distance as without Mushin), as the move solve's gravity branch already is; and the jump's two
// clocks (+0x4B0, +0x10C) are moved back by the time he gained this update (his dt minus the
// game's), so every ramp and timer of the jump reads his elapsed time, not the world's. Out of
// the focus nothing is touched (the dt reads are left as loaded, the clocks run on as the game
// runs them: the time he gained stays his, as it truly passed for him). The flight's updates
// count as covered moves for the after-collision stretch (RoomMove.cpp), so his travel is never
// stretched twice.

#include <cmath>
#include <cstdint>

namespace tsv::jumpclock {

// --- The places [static, build v1053.9.1110.1020] ------------------------------------------------

inline constexpr uintptr_t kJumpSkillVtable = 0x129ADD0;  // CJumpSkill (class 0x220)
inline constexpr uintptr_t kSkillOwner = 0x38;           // the skill's person
inline constexpr uintptr_t kState = 0x108;               // 0 start, 2 flight, 3 second flight, ...
inline constexpr uintptr_t kStateStart = 0x10C;          // the game's clock as the state began
inline constexpr uintptr_t kJumpStart = 0x4B0;           // the game's clock as the jump began
inline constexpr int32_t kNoStart = -14400;              // +0xC1A0FC: "no start" (-10 s)
inline constexpr float kTicksPerSecond = 1440.0f;        // +0x149EDF4 (x 1/1440 at +0x1126000)

enum class Role : uint8_t {
    Flight,       // state 2: xmm6 the dt, rdi the skill, r14 the person (the entry: the clocks)
    Flight3,      // state 3: xmm6 the dt, rsi the skill, r14 the person (the entry: the clocks)
    Damp3,        // state 3: xmm10 the dt (the damping and the velocity over dt)
    Join3,        // state 3: xmm10 reloaded on one path (+0xC24081), joined here
    Spring3,      // state 3: xmm2 the dt (the spring +0x4D0310)
};

struct Site {
    Role role;
    uintptr_t check;     // the dt's load (`movss xmmN, [rip + game dt]`)
    uint8_t bytes[16];
    uintptr_t check2;    // the hook's own bytes when they are past the first 16 (0: none)
    uint8_t bytes2[16];
    uintptr_t hook;      // where the register holds the dt (no branch lands inside its bytes)
    int reg;             // the xmm register
    const char* what;
};

inline constexpr Site kSites[] = {
    // movss xmm6, [game dt]; lea rcx, [rbp-0x40]; call +0xC89C70 ... call +0xC1D900; hooked on
    // `lea r9, [rbp-0x70]; movaps xmm1, xmm6` (+0xC213FE), before the air steer, the elapsed
    // ramp (+0xC21447) and the ballistic step (+0xC214C6) read it. xmm6 is kept across the calls.
    {Role::Flight, 0xC213E1,
     {0xF3, 0x0F, 0x10, 0x35, 0x0F, 0xDA, 0x87, 0x00, 0x48, 0x8D, 0x4D, 0xC0, 0xE8, 0x7E, 0x88,
      0x06},
     0xC213FE,
     {0x4C, 0x8D, 0x4D, 0x90, 0x0F, 0x28, 0xCE, 0x4C, 0x8D, 0x45, 0xF0, 0x48, 0x8D, 0x4D, 0xC0,
      0xE8},
     0xC213FE, 6, "the jump's flight, state 2 (+0xC213E1)"},
    // The same in state 3: movss xmm6, [game dt] (+0xC23D4E); hooked on `lea r9, [rbp-0x20];
    // movaps xmm1, xmm6` (+0xC23D6B), before its ramps (+0xC23D9D, +0xC23E75, +0xC2405A).
    {Role::Flight3, 0xC23D4E,
     {0xF3, 0x0F, 0x10, 0x35, 0xA2, 0xB0, 0x87, 0x00, 0x48, 0x8D, 0x4D, 0x00, 0xE8, 0x11, 0x5F,
      0x06},
     0xC23D6B,
     {0x4C, 0x8D, 0x4D, 0xE0, 0x0F, 0x28, 0xCE, 0x4C, 0x8D, 0x45, 0x30, 0x48, 0x8D, 0x4D, 0x00,
      0xE8},
     0xC23D6B, 6, "the jump's flight, state 3 (+0xC23D4E)"},
    // movss xmm10, [game dt]; xorps xmm9, xmm9; movss [rsp+0x54], xmm6: hooked on the xorps.
    {Role::Damp3, 0xC2400C,
     {0xF3, 0x44, 0x0F, 0x10, 0x15, 0xE3, 0xAD, 0x87, 0x00, 0x45, 0x0F, 0x57, 0xC9, 0xF3, 0x0F,
      0x11},
     0, {}, 0xC24015, 10, "the state 3 damping's dt (+0xC2400C)"},
    // movss xmm10, [game dt] (+0xC24081); movaps xmm9, xmm0; and the join +0xC2408E (the jbe at
    // +0xC2404B lands there with xmm10 from +0xC2400C): `movups xmm4, [rsi+0x440]`. Only a dt
    // still the game's is changed there (the other path's is his already).
    {Role::Join3, 0xC24081,
     {0xF3, 0x44, 0x0F, 0x10, 0x15, 0x6E, 0xAD, 0x87, 0x00, 0x44, 0x0F, 0x28, 0xC8, 0x0F, 0x10,
      0xA6},
     0xC2408E,
     {0x0F, 0x10, 0xA6, 0x40, 0x04, 0x00, 0x00, 0x0F, 0x57, 0xC9, 0x0F, 0x28, 0x05, 0x11, 0x33,
      0x50},
     0xC2408E, 10, "the state 3 velocity's dt (+0xC24081, joined at +0xC2408E)"},
    // movss xmm2, [game dt]; movss xmm1, [-21]: hooked on the second load, before the spring.
    {Role::Spring3, 0xC241F5,
     {0xF3, 0x0F, 0x10, 0x15, 0xFB, 0xAB, 0x87, 0x00, 0xF3, 0x0F, 0x10, 0x0D, 0xD7, 0x6F, 0x67,
      0x00},
     0, {}, 0xC241FD, 2, "the state 3 spring's dt (+0xC241F5)"},
};
inline constexpr int kSiteCount = static_cast<int>(sizeof(kSites) / sizeof(kSites[0]));

inline bool Entry(Role r) { return r == Role::Flight || r == Role::Flight3; }

// --- The decisions -------------------------------------------------------------------------------

inline constexpr float kDtMost = 0.1f;     // s: no step bigger than this (MoveSolve.h kSolveDtMost)
inline constexpr float kRealMost = 20.0f;  // Mushin.h kJinMostFactor

// Why a flight update was or was not put on his clock (the log's columns).
enum class Gate : uint8_t {
    Scaled,    // on his clock
    NoFocus,   // no focus of Mushin's (or the solve layer off, or stale)
    NotJin,    // another person's jump
    NotFoot,   // riding or climbing
    Pair,      // a pair or a finisher has him
    NotGame,   // the register is not the game's dt as loaded
};
inline constexpr int kGateCount = 6;

inline const char* GateName(Gate g) {
    switch (g) {
        case Gate::Scaled: return "on his clock";
        case Gate::NoFocus: return "no focus";
        case Gate::NotJin: return "not Jin's";
        case Gate::NotFoot: return "not on foot";
        case Gate::Pair: return "a pair";
        case Gate::NotGame: return "not the game's dt";
    }
    return "?";
}

struct In {
    bool on = false;      // the solve layer is on, its clock fresh (MoveSolve.h Clock)
    float real = 1.0f;    // his real time's factor (1/scale, no momentum)
    bool jins = false;    // the skill's owner is Jin
    bool onFoot = false;  // not riding or climbing
    bool pair = false;
    float dt = 0.0f;      // the register
    float gameDt = 0.0f;  // the game channel's dt now
    float realDt = 0.0f;  // the real channel's dt now
};

struct Plan {
    Gate gate = Gate::NoFocus;
    float dt = 0.0f;      // the dt to use (the register's when not scaled)
    float gained = 0.0f;  // s he gained over the world this update (dt - the game's)
};

// His dt: x`real`, never under the game's, never over kDtMost or 3 real dts.
inline float HisDt(float dt, float real, float realDt) {
    if (!std::isfinite(dt) || !(dt > 0.0f) || !std::isfinite(real) || !(real > 1.0f)) return dt;
    if (real > kRealMost) real = kRealMost;
    const float out = dt * real;
    float most = kDtMost;
    if (std::isfinite(realDt) && realDt > 0.0f && realDt * 3.0f < most) most = realDt * 3.0f;
    if (!std::isfinite(out)) return dt;
    if (out > most) return most > dt ? most : dt;
    return out;
}

inline Plan PlanDt(const In& in) {
    Plan p;
    p.dt = in.dt;
    if (!in.on || !(in.real > 1.0f) || !std::isfinite(in.real)) return p;
    if (!in.jins) {
        p.gate = Gate::NotJin;
        return p;
    }
    if (!in.onFoot) {
        p.gate = Gate::NotFoot;
        return p;
    }
    if (in.pair) {
        p.gate = Gate::Pair;
        return p;
    }
    if (!(in.dt == in.gameDt) || !(in.dt > 0.0f)) {
        p.gate = Gate::NotGame;
        return p;
    }
    const float out = HisDt(in.dt, in.real, in.realDt);
    if (!(out > in.dt)) {
        p.gate = Gate::NotGame;
        return p;
    }
    p.gate = Gate::Scaled;
    p.dt = out;
    p.gained = out - in.dt;
    return p;
}

// The jump's clocks moved back by the time he gained, in whole ticks; the part of a tick left is
// kept for the next update (so 10 updates of 0.3 ticks move it 3). A new jump (another skill or
// another start) begins again from nothing.
class Shift {
public:
    // Ticks to take off both clocks this update (>= 0).
    int32_t Take(uintptr_t skill, int32_t jumpStart, float gainedSeconds) {
        if (skill != skill_ || jumpStart != expect_) {
            skill_ = skill;
            carry_ = 0.0f;
        }
        int32_t ticks = 0;
        if (std::isfinite(gainedSeconds) && gainedSeconds > 0.0f && gainedSeconds < 1.0f) {
            carry_ += gainedSeconds * kTicksPerSecond;
            ticks = static_cast<int32_t>(std::floor(carry_));
            carry_ -= static_cast<float>(ticks);
        }
        // The start as it will read after the shift: the same jump on the next update.
        expect_ = jumpStart == kNoStart ? jumpStart : jumpStart - ticks;
        return ticks;
    }
    void Reset() {
        skill_ = 0;
        carry_ = 0.0f;
        expect_ = 0;
    }
    float carry() const { return carry_; }

private:
    uintptr_t skill_ = 0;
    int32_t expect_ = 0;
    float carry_ = 0.0f;
};

// A clock moved back by `ticks`, unless it holds "no start".
inline int32_t Moved(int32_t clock, int32_t ticks) {
    if (clock == kNoStart || ticks <= 0) return clock;
    return clock - ticks;
}

}  // namespace tsv::jumpclock
