// Offline checks for the move solve on Jin's clock (src/game/MoveSolve.h): its sites (each a
// load of the game's dt, or the solve's own instructions, hooked where the research says), the
// callers' calls (each an E8 to the solve), the decisions (his clock in the solve's dt, held
// sane; falls at real time without the momentum; turns; what keeps the old stretch), and the
// probe's sieve (every line in the focus and 2 s around it, one in ten elsewhere).
//
//   build\bin\move_solve_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/MoveSolve.h"
#include "game/MushinLayers.h"

using namespace tsv::movesolve;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

bool Near(float a, float b, float tolerance = 1e-5f) { return std::fabs(a - b) < tolerance; }

const Site* SiteOf(Role role) {
    for (const Site& s : kSites) {
        if (s.role == role) return &s;
    }
    return nullptr;
}

// movss xmm, [rip + disp32] at `bytes`: the register loaded, its target, its length; -1 if not.
int LoadOf(const uint8_t* bytes, uintptr_t at, uintptr_t* target, int* length) {
    const int rex = bytes[1] == 0x44 ? 1 : 0;
    if (bytes[0] != 0xF3 || bytes[1 + rex] != 0x0F || bytes[2 + rex] != 0x10) return -1;
    const uint8_t modrm = bytes[3 + rex];
    if ((modrm & 0xC7) != 0x05) return -1;
    int32_t disp = 0;
    std::memcpy(&disp, bytes + 4 + rex, 4);
    *length = 8 + rex;
    *target = at + static_cast<uintptr_t>(*length) + static_cast<intptr_t>(disp);
    return ((modrm >> 3) & 7) + (rex ? 8 : 0);
}

void TestSites() {
    Check("sites: six", kSiteCount == 6);
    for (const Site& s : kSites) {
        Check("site: says what it is", s.what && std::strlen(s.what) > 10);
        Check("site: the hook is inside or right after its checked bytes",
              s.hook >= s.check && s.hook < s.check + 16 + (s.check2 ? 0x200 : 0));
    }
    // The solve's start: the load of the game's dt into xmm15, hooked on the next instruction,
    // and the second check is the hook's own bytes up to the store to [rsp+0x50].
    const Site* start = SiteOf(Role::SolveStart);
    uintptr_t target = 0;
    int length = 0;
    Check("start: there", start != nullptr);
    if (start) {
        Check("start: loads xmm15", LoadOf(start->bytes, start->check, &target, &length) == 15);
        Check("start: the game's dt", target == kGameDt);
        Check("start: hooked after the load", start->hook == start->check + length);
        Check("start: +0x6A17A4 (the research's place)", start->hook == 0x6A17A4);
        Check("start: its second check is the hook's place", start->check2 == start->hook);
        Check("start: the hook's bytes agree in both checks",
              std::memcmp(start->bytes + length, start->bytes2, 16 - length) == 0);
        // movss [rsp+0x50], xmm15 = F3 44 0F 11 7C 24 50, right after the 7 bytes hooked.
        const uint8_t store[7] = {0xF3, 0x44, 0x0F, 0x11, 0x7C, 0x24, 0x50};
        Check("start: the store to [rsp+0x50] follows",
              std::memcmp(start->bytes2 + 7, store, sizeof(store)) == 0);
    }
    const Site* end = SiteOf(Role::SolveEnd);
    Check("end: there", end != nullptr);
    if (end) {
        // ... E8 rel32 to SetNextPosVel +0x93DAA0 at +0x6A2D68.
        int32_t rel = 0;
        std::memcpy(&rel, end->bytes + 12, 4);
        Check("end: the call to +0x93DAA0", end->bytes[11] == 0xE8 &&
                                                0x6A2D68 + 5 + static_cast<intptr_t>(rel) ==
                                                    0x93DAA0);
        Check("end: hooked on its first bytes", end->hook == end->check && end->hook == 0x6A2D5D);
    }
    const Site* air = SiteOf(Role::Air);
    Check("air: there", air != nullptr);
    if (air) {
        Check("air: checked from +0x6A2D01, hooked at +0x6A2D06",
              air->check == 0x6A2D01 && air->hook == 0x6A2D06);
        // movaps xmm13, [rbp-0x20] is 5 bytes; the hook's place follows it.
        Check("air: the first instruction is 5 bytes", air->bytes[0] == 0x44 &&
                                                           air->bytes[2] == 0x28 &&
                                                           air->hook == air->check + 5);
        // movaps xmm1, xmm15 (41 0F 28 CF): the dt the gravity uses is xmm15.
        Check("air: gravity reads xmm15", air->bytes[9] == 0x41 && air->bytes[10] == 0x0F &&
                                              air->bytes[11] == 0x28 && air->bytes[12] == 0xCF);
    }
    // The walk skill's sites: each a load of the game's dt into the register its hook scales.
    const Site* turn = SiteOf(Role::Turn);
    Check("turn: there", turn != nullptr);
    if (turn) {
        Check("turn: loads xmm9 from the game's dt",
              LoadOf(turn->bytes, turn->check, &target, &length) == 9 && target == kGameDt);
        Check("turn: hooked after it", turn->hook == turn->check + length);
    }
    const Site* steer = SiteOf(Role::Steer7);
    Check("steer: there", steer != nullptr);
    if (steer) {
        Check("steer: loads xmm1 from the game's dt",
              LoadOf(steer->bytes, steer->check, &target, &length) == 1 && target == kGameDt);
        uintptr_t target2 = 0;
        int length2 = 0;
        Check("steer: the other load, xmm1 from the game's dt too",
              LoadOf(steer->bytes2, steer->check2, &target2, &length2) == 1 &&
                  target2 == kGameDt);
        // ... then jmp rel32 to the join, where the hook is.
        int32_t rel = 0;
        std::memcpy(&rel, steer->bytes2 + length2 + 1, 4);
        Check("steer: the other load jumps to the hook",
              steer->bytes2[length2] == 0xE9 &&
                  steer->check2 + length2 + 5 + static_cast<intptr_t>(rel) == steer->hook);
        // lea rcx, [rbp-0x20]; comiss xmm0, xmm1; cmovbe rax, rcx (4 bytes): the join follows.
        Check("steer: the first load falls through to the hook",
              steer->hook == steer->check + length + 4 + 3 + 4);
    }
    const Site* spring = SiteOf(Role::Spring7);
    Check("spring: there", spring != nullptr);
    if (spring) {
        Check("spring: loads xmm7 from the game's dt",
              LoadOf(spring->bytes, spring->check, &target, &length) == 7 && target == kGameDt);
        Check("spring: hooked after it", spring->hook == spring->check + length);
    }
    for (int i = 0; i < kSiteCount; ++i) {
        for (int j = i + 1; j < kSiteCount; ++j) {
            Check("sites: each its own place", kSites[i].hook != kSites[j].hook);
        }
    }
}

void TestCallers() {
    for (const CallSite& c : kCallers) {
        Check("caller: its call reaches the solve",
              c.ret + static_cast<intptr_t>(c.rel) == kSolve);
        Check("caller: known by its return", CallerOf(c.ret) == c.caller);
        Check("caller: named", std::strlen(CallerName(c.caller)) > 2);
    }
    Check("caller: the walk/run skill's", CallerOf(0xC141D2) == Caller::WalkRun);
    Check("caller: the horse's other places", CallerOf(0x9CAA44) == Caller::Horse &&
                                                  CallerOf(0x9CACBB) == Caller::Horse);
    Check("caller: unknown", CallerOf(0xA9D48D) == Caller::Other && CallerOf(0) == Caller::Other);
    Check("caller: on his clock: walk, default, anim, land",
          OnHisClock(Caller::WalkRun) && OnHisClock(Caller::Default) &&
              OnHisClock(Caller::AnimSkill) && OnHisClock(Caller::Land));
    Check("caller: the world's: jump, pair, horse, other",
          !OnHisClock(Caller::Jump) && !OnHisClock(Caller::Pair) && !OnHisClock(Caller::Horse) &&
              !OnHisClock(Caller::Other) && !OnHisClock(Caller::Vault));
    Check("caller: the old stretch is dropped for walk and default only",
          Covered(Caller::WalkRun) && Covered(Caller::Default) && !Covered(Caller::AnimSkill) &&
              !Covered(Caller::Jump));
}

Clock Focus(float clock, float real) {
    Clock c;
    c.on = true;
    c.fresh = true;
    c.clock = clock;
    c.real = real;
    return c;
}

void TestClockDt() {
    // The world at x0.1, 90 updates a second: the game's dt 1.1 ms, the real 11.1 ms.
    const float game = 0.00111f, real = 0.0111f;
    Check("dt: his clock x10 is the real dt", Near(ClockDt(game, 10.0f, real), 0.0111f));
    Check("dt: with the momentum x1.8", Near(ClockDt(game, 18.0f, real), 0.01998f));
    Check("dt: never over 3 real dts", Near(ClockDt(game, 60.0f, real), real * 3.0f));
    Check("dt: never over kSolveDtMost", Near(ClockDt(0.02f, 20.0f, 0.2f), kSolveDtMost));
    Check("dt: a factor of 1 or less leaves it", ClockDt(game, 1.0f, real) == game &&
                                                     ClockDt(game, 0.5f, real) == game);
    Check("dt: not a number leaves it", ClockDt(game, NAN, real) == game &&
                                            std::isnan(ClockDt(NAN, 10.0f, real)));
    Check("dt: zero stays zero", ClockDt(0.0f, 10.0f, real) == 0.0f);
    Check("dt: an unknown real dt only caps at kSolveDtMost",
          Near(ClockDt(game, 10.0f, NAN), 0.0111f) && Near(ClockDt(game, 10.0f, 0.0f), 0.0111f));
    Check("dt: never under the game's", ClockDt(0.2f, 2.0f, 0.01f) == 0.2f);
}

void TestPlan() {
    const float game = 0.00111f, real = 0.0111f;
    SolvePlan p = PlanSolve(Focus(18.0f, 10.0f), Caller::WalkRun, true, false, game, real);
    Check("plan: the walk in the focus on his clock", p.scale && Near(p.dt, game * 18.0f));
    Check("plan: k is his clock", Near(p.k, 18.0f, 1e-3f));
    Check("plan: falls at real time, no momentum", Near(p.airDt, game * 10.0f));
    Check("plan: the walk skill's own step too", p.step);
    Check("plan: the old stretch not made", p.covered);
    p = PlanSolve(Focus(10.0f, 10.0f), Caller::Default, true, false, game, real);
    Check("plan: the default on his clock, covered, no step", p.scale && p.covered && !p.step);
    p = PlanSolve(Focus(10.0f, 10.0f), Caller::AnimSkill, true, false, game, real);
    Check("plan: an animation skill on his clock, the old stretch kept", p.scale && !p.covered);
    p = PlanSolve(Focus(10.0f, 10.0f), Caller::Jump, true, false, game, real);
    Check("plan: the jump left on the world's (its planned step)", !p.scale && p.dt == game &&
                                                                       !p.covered);
    p = PlanSolve(Focus(10.0f, 10.0f), Caller::WalkRun, true, true, game, real);
    Check("plan: in a pair, the world's", !p.scale && !p.covered && p.dt == game);
    p = PlanSolve(Focus(10.0f, 10.0f), Caller::WalkRun, false, false, game, real);
    Check("plan: riding or climbing, the world's", !p.scale);
    p = PlanSolve(Focus(10.0f, 10.0f), Caller::Pair, true, false, game, real);
    Check("plan: a paired move, the world's", !p.scale);
    Clock c = Focus(10.0f, 10.0f);
    c.on = false;
    p = PlanSolve(c, Caller::WalkRun, true, false, game, real);
    Check("plan: \"solve off\": the world's, the old stretch", !p.scale && !p.covered);
    c = Focus(10.0f, 10.0f);
    c.fresh = false;
    p = PlanSolve(c, Caller::WalkRun, true, false, game, real);
    Check("plan: a stale clock: the world's", !p.scale);
    p = PlanSolve(Focus(1.0f, 1.0f), Caller::WalkRun, true, false, 0.0111f, 0.0111f);
    Check("plan: no focus (his clock 1): nothing", !p.scale && !p.covered && p.dt == 0.0111f);
    // His share under 1 ("jin 0.5"): his clock is his dilation; gravity never faster than it.
    p = PlanSolve(Focus(3.16f, 10.0f), Caller::WalkRun, true, false, game, real);
    Check("plan: gravity at most his clock", Near(p.airDt, p.dt));
    // Out of the focus a hitch: never a bigger step than the cap.
    p = PlanSolve(Focus(18.0f, 10.0f), Caller::WalkRun, true, false, 0.02f, 0.2f);
    Check("plan: held to kSolveDtMost", Near(p.dt, kSolveDtMost) && p.scale);
}

void TestTurnAndAir() {
    const float game = 0.00111f, real = 0.0111f;
    Check("turn: Jin's skill in the focus", Near(TurnDt(Focus(18.0f, 10.0f), true, true, false,
                                                        game, real),
                                                 game * 18.0f));
    Check("turn: not his skill: the game's",
          TurnDt(Focus(18.0f, 10.0f), false, true, false, game, real) == game);
    Check("turn: in a pair: the game's",
          TurnDt(Focus(18.0f, 10.0f), true, true, true, game, real) == game);
    Check("turn: riding: the game's",
          TurnDt(Focus(18.0f, 10.0f), true, false, false, game, real) == game);
    Check("turn: no focus: the game's", TurnDt(Focus(1.0f, 1.0f), true, true, false, game, real) ==
                                            game);
    // The gravity branch: only the dt this solve's start made is put back to real time.
    Check("air: the start's dt made real", AirDt(0.02f, 0.02f, 0.0111f) == 0.0111f);
    Check("air: another dt is left", AirDt(0.0011f, 0.02f, 0.0111f) == 0.0011f);
    Check("air: never longer", AirDt(0.01f, 0.01f, 0.02f) == 0.01f);
    Check("air: not a number is left", AirDt(0.02f, 0.02f, NAN) == 0.02f);
}

void TestCovered() {
    Check("covered: all of them", AllCovered(2, 2));
    Check("covered: one of two keeps the old stretch", !AllCovered(2, 1));
    Check("covered: no solve keeps the old stretch", !AllCovered(0, 0));
}

void TestSieve() {
    Sieve s;
    // 20 s at 100 solves a second, the focus from 8 s to 12 s.
    int kept = 0, keptFocus = 0, keptNear = 0, keptFar = 0, near = 0, far = 0;
    for (uint32_t i = 0; i < 2000; ++i) {
        const double t = i * 10.0;
        s.Note(t, t >= 8000.0 && t < 12000.0);
    }
    for (uint32_t i = 0; i < 2000; ++i) {
        const double t = i * 10.0;
        const bool focus = t >= 8000.0 && t < 12000.0;
        const bool around = !focus && ((t >= 6000.0 && t < 8000.0) || (t >= 12000.0 && t <= 14000.0));
        const bool keep = s.Keep(t, focus, i);
        kept += keep ? 1 : 0;
        if (focus) keptFocus += keep ? 1 : 0;
        if (around) {
            ++near;
            keptNear += keep ? 1 : 0;
        }
        if (!focus && !around) {
            ++far;
            keptFar += keep ? 1 : 0;
        }
    }
    Check("sieve: every line in the focus", keptFocus == 400);
    Check("sieve: every line 2 s around it", keptNear == near && near > 300);
    Check("sieve: one in ten elsewhere", keptFar == far / 10 || keptFar == far / 10 + 1);
    Check("sieve: two edges", s.edges() == 2);
    Check("sieve: a line waits 2 s", !s.Ready(19000.0, false) && s.Ready(17990.0, false) &&
                                         s.Ready(19990.0, true));
    (void)kept;
    // Many short focuses: the oldest edges go, none is lost for the newest.
    Sieve m;
    for (int i = 0; i < 200; ++i) m.Note(i * 100.0, i % 2 == 1);
    Check("sieve: edges capped", m.edges() == kMostEdges);
    Check("sieve: the newest edge kept", m.Keep(19900.0, false, 1));
}

void TestWords() {
    using namespace tsv::mushinlayers;
    Table t = Parse(false, "");
    Check("words: solve on by default", t.solve);
    t = Parse(true, "solve off");
    Check("words: solve off", !t.solve && t.bad == 0);
    t = Parse(true, "Solve 0\n");
    Check("words: solve 0", !t.solve && t.bad == 0);
    t = Parse(true, "solve off\nsolve on");
    Check("words: the last wins", t.solve && t.bad == 0);
    t = Parse(true, "solve");
    Check("words: solve alone is on", t.solve && t.bad == 0);
    t = Parse(true, "solve maybe\nwind slow");
    Check("words: a bad solve line", t.solve && t.bad == 1 && t.mode[kWind] == Mode::Slow);
    // His clock's cap: the most factor times the most momentum.
    Check("words: the clock's cap", Near(kClockMost, kMostFactor * kMomentumCapMost));
}

}  // namespace

int main() {
    TestSites();
    TestCallers();
    TestClockDt();
    TestPlan();
    TestTurnAndAir();
    TestCovered();
    TestSieve();
    TestWords();
    std::printf("move_solve_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
