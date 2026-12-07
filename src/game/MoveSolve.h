#pragma once

// Jin's moves on his own clock in Mushin's focus: the game's move solve (docs/MUSHIN.md "The
// move solve", build/housekeeping/captures/MOVEMENT-CONTROL-RESEARCH-2026-12-06.md). The owner,
// 2026-12-06: "Mushin is almost perfect, moving is still sticky since we tried a few times
// already ... see if we can't find any addresses that let us completely control movement."
// No game or Windows code here: the sites, the callers and the decisions are tested on their own
// (move_solve_selftest); MoveSolveGame.cpp puts them in the game.
//
// What the game does [static, build v1053.9.1110.1020]. Every on-foot move of Jin's goes through
// the move solve +0x6A1720(request, flags): a skill fills a move request and the solve adds the
// animation's root motion, sweeps his capsule, finds and smooths the ground or integrates
// gravity, limits his acceleration and writes the result (+0x93DAA0: next position +0x220,
// velocity +0x200, step rate +0x240). It reads the game's dt ONCE (+0x6A179B, movss xmm15,
// [+0x149EDF8], kept at [rsp+0x50]); Jin's time dilation never reaches it. So in the focus his
// root motion (dilated) is real speed but his falls, his acceleration limit (so +0x200 lags about
// ten times) and the ground's smoothing run on the world's x0.1. The walk/run skill turns him with
// the game's dt as well (+0xC152DF into the turn spring, +0xC155C3/+0xC154CF and +0xC15756 in its
// sub-mode 7), so he kept running the old way. The mod's old stretch (RoomMove.cpp, at +0x93FBE5)
// acts after all of that: a frame late against walls and slopes.
//
// The fix ("solve" in mushin_layers.txt, on by default when every check passes): at +0x6A17A4,
// for Jin only, on foot, outside pairs, the solve's dt is multiplied by his clock (the factor of
// the dilation the mod holds on him: 1/scale times the momentum), the same at the walk skill's
// turn sites; in the air branch (+0x6A2D06) the dt is his real time without the momentum, so a
// fall is at real speed. Then for the walk/run skill's moves (and the default solve) the old
// stretch is not made: the dilation already moves him at real speed times the momentum.

#include <cmath>
#include <cstdint>

namespace tsv::movesolve {

// --- The places [static, build v1053.9.1110.1020] ------------------------------------------------

inline constexpr uintptr_t kSolve = 0x6A1720;      // the move solve (request, flags)
inline constexpr uintptr_t kGameDt = 0x149EDF8;    // the game channel's dt (the clock +0x149EDF0)
inline constexpr uintptr_t kGameScale = 0x149EE00; // the game channel's scale
inline constexpr uintptr_t kRealDt = 0x149EE18;    // the real channel's dt
inline constexpr uintptr_t kFrameId = 0x149EE44;   // the game's frame id (the solve's teleport test)
inline constexpr uintptr_t kLocalHero = 0x34DBC30; // Jin
inline constexpr uintptr_t kHeroSkillVtable = 0x12151D0;   // CHeroSkill (class 0x21E)
inline constexpr uintptr_t kWalkSkillVtable = 0x129AA60;   // CIntegratedMoveSkill (class 0x21F)
inline constexpr int kHeroSkillClass = 0x21E;
inline constexpr int kWalkSkillClass = 0x21F;

// In Jin (the entity) and his walk skill [static].
inline constexpr uintptr_t kPos = 0x120;
inline constexpr uintptr_t kVelCommitted = 0x1E0;
inline constexpr uintptr_t kVelNext = 0x200;
inline constexpr uintptr_t kRate = 0x240;
inline constexpr uintptr_t kTime = 0x2F8;         // his animation object: root motion +0x900..
inline constexpr uintptr_t kSweepOff = 0x6C8;     // > 0: no capsule sweep [inferred]
inline constexpr uintptr_t kFallOff = 0x6CC;      // > 0: no gravity and ground [inferred]
inline constexpr uintptr_t kComponents = 0x9C0;   // his components (chain +0x50, +0x50, ...)
inline constexpr uintptr_t kComponentNext = 0x50;
inline constexpr uintptr_t kMode = 0x658;         // the hero skill's controller mode
inline constexpr uintptr_t kSkillOwner = 0x38;    // the walk skill's Jin

// A mid hook: the 16 bytes at `check` (and at `check2` when not 0) are compared first; on a
// mismatch it is not put in and what it does stays the game's (logged).
enum class Role : uint8_t {
    SolveStart,  // +0x6A17A4: rsi Jin, rcx the request, ebx the flags, xmm15 the dt, before the
                 // store to [rsp+0x50]; [rbp+0x278] the caller's return, [rbp+0x290] its rsi
    SolveEnd,    // +0x6A2D5D: before SetNextPosVel; [rbp-0x50] position, [rbp-0x30] velocity
    Air,         // +0x6A2D06: the gravity branch (no ground under him, or forced air); xmm15 dt
    Turn,        // the walk skill's turn spring (sub-mode 1): xmm9 the dt, rdi the skill
    Steer7,      // sub-mode 7's step toward its target: xmm1 the dt, rbx the skill
    Spring7,     // sub-mode 7's yaw spring: xmm7 the dt, rbx the skill
};

struct Site {
    Role role;
    uintptr_t check;
    uint8_t bytes[16];
    uintptr_t check2;  // 0: none
    uint8_t bytes2[16];
    uintptr_t hook;
    const char* what;
};

inline constexpr Site kSites[] = {
    // movss xmm15, [game dt]; lea rdx, [rbp-0x20]; mov r14, rcx — hooked on the lea, before
    // `movss [rsp+0x50], xmm15` keeps it for every later use in the solve.
    {Role::SolveStart, 0x6A179B,
     {0xF3, 0x44, 0x0F, 0x10, 0x3D, 0x54, 0xD6, 0xDF, 0x00, 0x48, 0x8D, 0x55, 0xE0, 0x4C, 0x8B,
      0xF1},
     0x6A17A4,
     {0x48, 0x8D, 0x55, 0xE0, 0x4C, 0x8B, 0xF1, 0xF3, 0x44, 0x0F, 0x11, 0x7C, 0x24, 0x50, 0x48,
      0x8B},
     0x6A17A4, "the move solve's dt (+0x6A179B)"},
    // lea r8, [rbp-0x30]; mov rcx, rsi; lea rdx, [rbp-0x50]; call +0x93DAA0 (SetNextPosVel).
    {Role::SolveEnd, 0x6A2D5D,
     {0x4C, 0x8D, 0x45, 0xD0, 0x48, 0x8B, 0xCE, 0x48, 0x8D, 0x55, 0xB0, 0xE8, 0x33, 0xAD, 0x29,
      0x00},
     0, {}, 0x6A2D5D, "the move solve's result (before +0x93DAA0)"},
    // The research named +0x6A2D01 (the no-ground entry). Hooked one instruction on, +0x6A2D06,
    // where the forced-air entry (+0x6A2A51) joins it: both are the gravity branch, and no jump
    // lands inside the bytes the hook takes there (+0x6A2D06 itself is the forced-air target).
    // movaps xmm13, [rbp-0x20]; movaps xmm2, [rbp-0x30]; movaps xmm1, xmm15; mulss xmm1, [0.5].
    {Role::Air, 0x6A2D01,
     {0x44, 0x0F, 0x28, 0x6D, 0xE0, 0x0F, 0x28, 0x55, 0xD0, 0x41, 0x0F, 0x28, 0xCF, 0xF3, 0x0F,
      0x59},
     0, {}, 0x6A2D06, "the move solve's gravity branch (+0x6A2D01)"},
    // Think +0xC14FA0 (sub-mode 1): movss xmm9, [game dt]; movups xmm8, [rax+0x20]; ... the
    // turn spring +0x4D3190 takes xmm9 (+0xC15336) and writes the yaw step +0x100.
    {Role::Turn, 0xC152DF,
     {0xF3, 0x44, 0x0F, 0x10, 0x0D, 0x10, 0x9B, 0x88, 0x00, 0x44, 0x0F, 0x10, 0x40, 0x20, 0x41,
      0x0F},
     0, {}, 0xC152E8, "the walk skill's turn (+0xC152DF)"},
    // +0xC15410 (sub-mode 7): both loads of the game's dt (+0xC155C3, and +0xC154CF that jumps
    // here) meet at +0xC155D6 in xmm1, the acceleration x dt step toward the target.
    {Role::Steer7, 0xC155C3,
     {0xF3, 0x0F, 0x10, 0x0D, 0x2D, 0x98, 0x88, 0x00, 0x48, 0x8D, 0x4D, 0xE0, 0x0F, 0x2F, 0xC1,
      0x48},
     0xC154CF,
     {0xF3, 0x0F, 0x10, 0x0D, 0x21, 0x99, 0x88, 0x00, 0xE9, 0xFA, 0x00, 0x00, 0x00, 0x0F, 0x28,
      0x1D},
     0xC155D6, "the walk skill's steer, sub-mode 7 (+0xC155C3, +0xC154CF)"},
    // +0xC15756: movss xmm7, [game dt]; the yaw spring +0xB29810 takes it (+0xC157B5) and the
    // yaw step +0x100 follows.
    {Role::Spring7, 0xC15756,
     {0xF3, 0x0F, 0x10, 0x3D, 0x9A, 0x96, 0x88, 0x00, 0x48, 0x8D, 0x55, 0xE0, 0x48, 0x8B, 0xCE,
      0xE8},
     0, {}, 0xC1575E, "the walk skill's yaw spring, sub-mode 7 (+0xC15756)"},
};
inline constexpr int kSiteCount = static_cast<int>(sizeof(kSites) / sizeof(kSites[0]));

// --- Who called the solve (the return address, [rbp+0x278] at the hook) ----------------------

enum class Caller : uint8_t {
    WalkRun,    // the walk/run skill's move +0xC13F40 (CIntegratedMoveSkill)
    Default,    // the default solve +0x6A2FF0 (no skill moved him: gravity and the ground)
    AnimSkill,  // a data-driven animation skill +0x88C888 (flags from its data)
    Land,       // the land skill +0xA717E2
    Jump,       // the jump skill +0xC23A20 (its planned step over the game's clock)
    Vault,      // +0xC45F84
    Swim,       // +0xA1385E, +0xA13A4E
    Pair,       // a paired move +0xB1B64A (the melee component's pairs, finishers)
    Horse,      // the riding skill and the horse +0x9C70DF, +0x9CA840, +0x9CABA7
    Stun,       // +0xB853C0, +0xB85868, +0xB842C0
    Other,      // the rest (+0xA9D410 .. +0xA9E650 and any not known)
};

// Each caller's return address and the call before it (E8 rel32 to +0x6A1720), checked at start.
struct CallSite {
    uintptr_t ret;
    Caller caller;
    int32_t rel;  // the call's rel32: ret + rel == kSolve
};

inline constexpr CallSite kCallers[] = {
    {0xC141D2, Caller::WalkRun, static_cast<int32_t>(0xFFA8D54E)},
    {0x6A31B1, Caller::Default, static_cast<int32_t>(0xFFFFE56F)},
    {0x88C8AD, Caller::AnimSkill, static_cast<int32_t>(0xFFE14E73)},
    {0xA717EE, Caller::Land, static_cast<int32_t>(0xFFC2FF32)},
    {0xC23C6D, Caller::Jump, static_cast<int32_t>(0xFFA7DAB3)},
    {0xC4633D, Caller::Vault, static_cast<int32_t>(0xFFA5B3E3)},
    {0xA13A40, Caller::Swim, static_cast<int32_t>(0xFFC8DCE0)},
    {0xA13CDE, Caller::Swim, static_cast<int32_t>(0xFFC8DA42)},
    {0xB1B7B6, Caller::Pair, static_cast<int32_t>(0xFFB85F6A)},
    {0x9C71C7, Caller::Horse, static_cast<int32_t>(0xFFCDA559)},
    {0xB85552, Caller::Stun, static_cast<int32_t>(0xFFB1C1CE)},
    {0xB859BE, Caller::Stun, static_cast<int32_t>(0xFFB1BD62)},
};
inline constexpr int kCallerCount = static_cast<int>(sizeof(kCallers) / sizeof(kCallers[0]));

inline Caller CallerOf(uintptr_t ret) {
    for (const CallSite& c : kCallers) {
        if (c.ret == ret) return c.caller;
    }
    // The other places in the horse's code (+0x9CAA3F, +0x9CACB6) and the stun's (+0xB842F1).
    if (ret >= 0x9C7000 && ret < 0x9CB000) return Caller::Horse;
    if (ret == 0xB842F6) return Caller::Stun;
    return Caller::Other;
}

inline const char* CallerName(Caller c) {
    switch (c) {
        case Caller::WalkRun: return "walk";
        case Caller::Default: return "default";
        case Caller::AnimSkill: return "anim";
        case Caller::Land: return "land";
        case Caller::Jump: return "jump";
        case Caller::Vault: return "vault";
        case Caller::Swim: return "swim";
        case Caller::Pair: return "pair";
        case Caller::Horse: return "horse";
        case Caller::Stun: return "stun";
        case Caller::Other: return "other";
    }
    return "?";
}

// --- The decisions -------------------------------------------------------------------------------

// His clock in a solve's dt is held to this (s): a real frame's dt times the momentum stays far
// under it; a pause or a hitch is not made a bigger step than the game would make.
inline constexpr float kSolveDtMost = 0.1f;
inline constexpr float kClockMost = 60.0f;  // kMostFactor x kMomentumCapMost (MushinLayers.h)
inline constexpr uint64_t kClockFreshMs = 250;  // the game's thread renews it each image

// The callers whose dt goes on his clock: their travel is the animation's root motion (already
// on his clock through the dilation) plus the solve's own gravity, acceleration limit and ground.
// Left on the world's: the jump (its planned step is over the game's clock: real-time gravity
// against it would flatten the jump; research 4.7, a second step), pairs and finishers (two
// people on the world's time), the horse, and the callers not known yet (the probe says).
inline bool OnHisClock(Caller c) {
    return c == Caller::WalkRun || c == Caller::Default || c == Caller::AnimSkill ||
           c == Caller::Land;
}

// The moves whose old after-collision stretch is no longer made when their dt is on his clock:
// the walk/run skill's and the default solve's (root motion and the solve's own terms only; the
// walk skill's own step, request +0x20, is put on his clock in the same hook).
inline bool Covered(Caller c) { return c == Caller::WalkRun || c == Caller::Default; }

// The dt `dt` (the game's, in a solve or the walk skill) made his: x`k`, never under the game's,
// never over kSolveDtMost or `realDt` x 3 (the most momentum) when the real dt is known.
inline float ClockDt(float dt, float k, float realDt) {
    if (!std::isfinite(dt) || !(dt > 0.0f) || !std::isfinite(k) || !(k > 1.0f)) return dt;
    if (k > kClockMost) k = kClockMost;
    const float out = dt * k;
    float most = kSolveDtMost;
    if (std::isfinite(realDt) && realDt > 0.0f && realDt * 3.0f < most) most = realDt * 3.0f;
    if (!std::isfinite(out)) return dt;
    if (out > most) return most > dt ? most : dt;
    return out;
}

struct Clock {
    bool on = false;          // "solve" asked and every check passed
    bool fresh = false;       // the game's thread set it within kClockFreshMs
    float clock = 1.0f;       // the dilation the mod holds on Jin now (1/scale x the momentum)
    float real = 1.0f;        // his real time's factor (1/scale with his share, no momentum)
};

struct SolvePlan {
    bool scale = false;    // xmm15 x his clock
    float dt = 0.0f;       // the solve's dt
    float airDt = 0.0f;    // the gravity branch's dt (his real time, no momentum)
    bool step = false;     // the walk skill's own step (request +0x20) x his clock too
    bool covered = false;  // the old stretch is not made for this move
    float k = 1.0f;
};

// One solve for Jin: `dt` the game's, `realDt` the real channel's; `onFoot` not riding or
// climbing; `pair` in a pair of the game's (his own pair state, or one the combat arbiter
// follows).
inline SolvePlan PlanSolve(const Clock& c, Caller caller, bool onFoot, bool pair, float dt,
                           float realDt) {
    SolvePlan p;
    p.dt = p.airDt = dt;
    if (!c.on || !c.fresh || !(c.clock > 1.0f) || !std::isfinite(c.clock) || !onFoot || pair ||
        !OnHisClock(caller)) {
        return p;
    }
    p.dt = ClockDt(dt, c.clock, realDt);
    if (!(p.dt > dt)) {
        p.dt = dt;
        return p;
    }
    p.scale = true;
    p.k = p.dt / dt;
    const float real = c.real > 1.0f && std::isfinite(c.real) ? (c.real < c.clock ? c.real : c.clock)
                                                               : 1.0f;
    p.airDt = ClockDt(dt, real, realDt);
    p.step = caller == Caller::WalkRun;
    p.covered = Covered(caller);
    return p;
}

// The walk skill's dt at a turn site: his clock when the skill is Jin's (its +0x38) and he is on
// foot and in no pair.
inline float TurnDt(const Clock& c, bool jinsSkill, bool onFoot, bool pair, float dt,
                    float realDt) {
    if (!c.on || !c.fresh || !jinsSkill || !onFoot || pair || !(c.clock > 1.0f)) return dt;
    return ClockDt(dt, c.clock, realDt);
}

// The gravity branch's dt: the solve's own `now` (xmm15 there) is put back to `airDt` only if it
// is still the one the start of this solve made (`made`); anything else is left.
inline float AirDt(float now, float made, float airDt) {
    if (!(now == made) || !std::isfinite(airDt) || !(airDt > 0.0f) || airDt > now) return now;
    return airDt;
}

// The commit (+0x93FBE5) for Jin: of his solves since the last commit, `solves` in all and
// `covered` covered. The old stretch is skipped only when there was one and all were covered.
inline bool AllCovered(uint32_t solves, uint32_t covered) {
    return solves > 0 && covered == solves;
}

// --- The probe (movement_probe.txt) --------------------------------------------------------------
//
// One CSV line per solve for Jin: every one in the focus and kAroundMs around it (before and
// after: lines are written kAroundMs late), one in kEvery elsewhere.
inline constexpr double kAroundMs = 2000.0;
inline constexpr uint32_t kEvery = 10;
inline constexpr int kMostEdges = 32;

class Sieve {
public:
    // Each record, in time order: `t` ms, `focus`.
    void Note(double t, bool focus) {
        if (!started_ || focus != focus_) {
            if (started_) Edge(t);
            focus_ = focus;
            started_ = true;
        }
        if (t > newest_) newest_ = t;
    }
    // A record noted earlier may be decided once the newest is kAroundMs later (or at the end).
    bool Ready(double t, bool end) const { return end || newest_ - t >= kAroundMs; }
    bool Keep(double t, bool focus, uint32_t seq) const {
        if (focus) return true;
        for (int i = 0; i < count_; ++i) {
            if (std::fabs(t - edges_[i]) <= kAroundMs) return true;
        }
        return seq % kEvery == 0;
    }
    int edges() const { return count_; }

private:
    void Edge(double t) {
        // The oldest go first: they are long decided.
        if (count_ == kMostEdges) {
            for (int i = 1; i < kMostEdges; ++i) edges_[i - 1] = edges_[i];
            --count_;
        }
        edges_[count_++] = t;
    }
    double edges_[kMostEdges] = {};
    int count_ = 0;
    double newest_ = 0.0;
    bool focus_ = false;
    bool started_ = false;
};

}  // namespace tsv::movesolve
