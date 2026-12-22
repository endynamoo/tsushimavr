// Offline checks for the Iai Flash (src/game/Iai.h), reworked 2026-12-07: iai.txt (the new
// words, the old ones ignored, the key), the draw's exit (how fast, how far across the draw line,
// the window round the blade coming free, either hand), the gate (Mushin and the standoff take
// the draw as their draw-cut; the refusals and their order; the game's counter window; the
// cooldown, given back when nothing happened, and the Resolve), the target (in reach, in front,
// one who is attacking first), the route after the ask (the counter, the fallback hit within the
// blade's reach, nothing), the ask again (Mushin's dive's limits), `kill`, the fallback's damage,
// the time scale watch and the probe's timing.
//
//   build\bin\iai_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

#include "game/Iai.h"

using namespace tsv::iai;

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

bool Near(float a, float b, float within = 1e-3f) { return std::fabs(a - b) < within; }

void TestSettings() {
    Settings s = Parse(false, "");
    Check("settings: on with no file", s.on);
    Check("settings: the defaults",
          Near(s.speed, 260.0f) && Near(s.across, 0.0f) && Near(s.reach, 300.0f) &&
              s.cooldownMs == 0 && Near(s.cost, 0.0f) && s.key == 0xC35806AF769BB7FFull &&
              s.strike == StrikeKind::Own && !s.keySet && AskKey(s) == 0 &&
              !s.kill && s.fallback == Fallback::Own && Near(s.damage, 4.0f) && !s.probe &&
              s.removed == 0 && !s.badKey && s.dash && Near(s.dashReach, 800.0f) &&
              Near(s.dashCone, 60.0f));
    Check("settings: the key is the parry counter's", s.key == kCounterAsk &&
                                                          kCounterMove == 0x598BA50B2450B1ACull &&
                                                          kCounterMoveB == 0xB9EA921BFD74396Dull);
    s = Parse(true, "off");
    Check("settings: off", !s.on);
    s = Parse(true, "speed 900\nacross 40, reach 1.5 cooldown 4 cost 1 key 0xC35806AF2D079700 kill "
                    "fallback none damage 6 probe");
    Check("settings: every word",
          s.on && Near(s.speed, 900.0f) && Near(s.across, 40.0f) && Near(s.reach, 150.0f) &&
              s.cooldownMs == 4000 && Near(s.cost, 1.0f) && s.key == 0xC35806AF2D079700ull &&
              s.kill && s.fallback == Fallback::None && Near(s.damage, 6.0f) && s.probe &&
              s.removed == 0);
    s = Parse(true, "fallback own key C35806AF769BB7FF");
    Check("settings: fallback own, a key without 0x",
          s.fallback == Fallback::Own && s.key == kCounterAsk && !s.badKey);
    s = Parse(true, "speed 5 across 120 reach 0.5 damage 0.5 cost 50 cooldown 500");
    Check("settings: out of range keeps the defaults",
          Near(s.speed, 260.0f) && Near(s.across, 0.0f) && Near(s.reach, 300.0f) &&
              Near(s.damage, 4.0f) && Near(s.cost, 0.0f) && s.cooldownMs == 0);
    s = Parse(true, "reach 10.5");
    Check("settings: reach at most 10 m", Near(s.reach, 300.0f));
    s = Parse(true, "reach 10");
    Check("settings: reach to 10 m (2026-12-10)", Near(s.reach, 1000.0f));
    s = Parse(true, "reach 1");
    Check("settings: reach from 1 m", Near(s.reach, 100.0f));
    s = Parse(true, "reach 3");
    Check("settings: reach to 3 m", Near(s.reach, 300.0f));
    // A bad or 0 key: refused, the default kept, said once.
    s = Parse(true, "key 0");
    Check("settings: key 0 refused", s.key == kCounterAsk && s.badKey);
    s = Parse(true, "key zz12 speed 900");
    Check("settings: a key that is not hex refused, the next words still read",
          s.key == kCounterAsk && s.badKey && Near(s.speed, 900.0f));
    s = Parse(true, "key");
    Check("settings: key with nothing after it refused", s.key == kCounterAsk && s.badKey);
    // The old words: ignored, their numbers too, and noted for one log line.
    s = Parse(true, "dash 3 hitch 0.2 slow 0.25 perfect 8 aim 20 strong 1100 nodash speed 900");
    Check("settings: the old words ignored, all seen (dash is a word again)",
          s.removed == (kRemovedHitch | kRemovedSlow | kRemovedPerfect | kRemovedAim |
                        kRemovedStrong | kRemovedNoDash) &&
              Near(s.speed, 900.0f) && Near(s.reach, 300.0f) && s.dash &&
              Near(s.dashReach, 300.0f));
    s = Parse(true, "hitch 0.2 reach 1.5");
    Check("settings: an old word's number is not the next word's", s.removed == kRemovedHitch &&
                                                                       Near(s.reach, 150.0f));
    char words[96];
    DescribeRemoved(kRemovedDash | kRemovedHitch | kRemovedNoDash, words, sizeof(words));
    Check("settings: the old words named", std::strcmp(words, "dash, hitch, nodash") == 0);
    DescribeRemoved(0, words, sizeof(words));
    Check("settings: none named", words[0] == 0);
    char tiny[8];
    DescribeRemoved(kRemovedDash | kRemovedHitch | kRemovedSlow, tiny, sizeof(tiny));
    Check("settings: the names cut short, never past the buffer", std::strlen(tiny) < sizeof(tiny));
    Settings a = Parse(true, ""), b = Parse(false, "");
    Check("settings: equal", a == b);
    b.key = 1;
    Check("settings: not equal (key)", !(a == b));
    b = a;
    b.fallback = Fallback::None;
    Check("settings: not equal (fallback)", !(a == b));
}

void TestAcross() {
    const float axis[3] = {0.0f, 0.0f, 1.0f};
    const float along[3] = {0.0f, 0.0f, 900.0f};
    const float back[3] = {0.0f, 0.0f, -900.0f};
    const float square[3] = {900.0f, 0.0f, 0.0f};
    const float diag[3] = {500.0f, 0.0f, 500.0f};
    const float still[3] = {0.0f, 0.0f, 0.5f};
    const float none[3] = {0.0f, 0.0f, 0.0f};
    Check("across: along the line is 0", Near(AcrossDeg(along, axis), 0.0f, 0.1f));
    Check("across: either way along it", Near(AcrossDeg(back, axis), 0.0f, 0.1f));
    Check("across: square across is 90", Near(AcrossDeg(square, axis), 90.0f, 0.1f));
    Check("across: half way is 45", Near(AcrossDeg(diag, axis), 45.0f, 0.1f));
    Check("across: a still hand is 0", Near(AcrossDeg(still, axis), 0.0f));
    Check("across: no line is 0", Near(AcrossDeg(square, none), 0.0f));
}

ExitInput Sample(uint64_t now, float speed, float across, bool held = true, bool freed = false) {
    ExitInput in;
    in.now = now;
    in.speed = speed;
    in.across = across;
    in.known = true;
    in.held = held;
    in.freed = freed;
    return in;
}

void TestExit() {
    const Settings s = Parse(false, "speed 800");  // the exit tests were made at 800
    {
        ExitWatch w;
        Exit e = w.Update(Sample(1000, 1200.0f, 60.0f, false), s);
        Check("exit: nothing before the blade comes free", !e.decided && !w.open());
        e = w.Update(Sample(1014, 1300.0f, 62.0f, true, true), s);
        Check("exit: fast and across as it comes free: a flash at once",
              e.decided && e.flash && Near(e.speed, 1300.0f) && Near(e.across, 62.0f));
        e = w.Update(Sample(1028, 1500.0f, 70.0f), s);
        Check("exit: once a draw", !e.decided);
    }
    {
        ExitWatch w;
        w.Update(Sample(1000, 300.0f, 10.0f, false), s);
        Exit e = w.Update(Sample(1014, 400.0f, 20.0f, true, true), s);
        Check("exit: slow as it comes free: the window stays open", !e.decided && w.open());
        e = w.Update(Sample(1028, 950.0f, 48.0f), s);
        Check("exit: the snap just after it comes free counts", e.decided && e.flash &&
                                                                     Near(e.speed, 950.0f));
    }
    {
        ExitWatch w;
        w.Update(Sample(950, 1200.0f, 60.0f, false), s);  // 64 ms before: out of the window
        w.Update(Sample(1000, 500.0f, 60.0f, false), s);
        Exit e = w.Update(Sample(1014, 500.0f, 60.0f, true, true), s);
        Check("exit: a fast image too long before it is not the exit", !e.decided);
        w.Update(Sample(1100, 600.0f, 60.0f), s);
        e = w.Update(Sample(1170, 650.0f, 60.0f), s);
        Check("exit: the window ends: too slow", e.decided && !e.flash && e.why == Why::Slow &&
                                                     Near(e.speed, 650.0f));
    }
    {
        // `across 30` (the default until 2026-12-10): 12 and 20 degrees are pulls.
        const Settings s30 = Parse(true, "across 30");
        ExitWatch w;
        w.Update(Sample(1000, 1000.0f, 5.0f, false), s30);
        Exit e = w.Update(Sample(1014, 1400.0f, 12.0f, true, true), s30);
        Check("exit: fast but straight up the line: not yet", !e.decided);
        e = w.Update(Sample(1180, 1100.0f, 20.0f), s30);
        Check("exit: a pull, not a cut", e.decided && !e.flash && e.why == Why::Straight &&
                                             Near(e.bestAcross, 20.0f));
    }
    {
        // 2026-12-11: across 0 by default: every fast draw flashes, straight or across; `across
        // 10` (the 2026-12-10 tune) still makes 5 degrees a pull.
        Check("exit: 16 deg across is a flash", ExitWatch::Qualifies(900.0f, 16.0f, s));
        Check("exit: straight along the line is a flash now", ExitWatch::Qualifies(1000.0f, 0.0f, s));
        Check("exit: across 10: 5 deg is a pull", !ExitWatch::Qualifies(1000.0f, 5.0f, Parse(true, "across 10")));
        Check("exit: slow is still no flash", !ExitWatch::Qualifies(20.0f, 60.0f, s));
        Check("air: an enemy far below may be dashed to", DashableFromJin(-900.0f, 250.0f));
        Check("air: not too far below", !DashableFromJin(-1600.0f, 250.0f));
        Check("air: not a tower above", !DashableFromJin(400.0f, 250.0f));
        Check("air: on the flat", DashableFromJin(-100.0f, 250.0f) && DashableFromJin(200.0f, 250.0f));
        Check("air: NaN is not", !DashableFromJin(std::numeric_limits<float>::quiet_NaN(), 250.0f));
    }
    {
        ExitWatch w;
        w.Update(Sample(1014, 400.0f, 20.0f, true, true), s);
        Exit e = w.Update(Sample(1028, 1200.0f, 60.0f, false), s);
        Check("exit: the blade left the hand", e.decided && !e.flash && e.why == Why::LeftHand);
    }
    {
        ExitWatch w;
        ExitInput in = Sample(1014, 0.0f, 0.0f, true, true);
        in.known = false;
        w.Update(in, s);
        in = Sample(1200, 0.0f, 0.0f);
        in.known = false;
        const Exit e = w.Update(in, s);
        Check("exit: no tracked hand round it", e.decided && !e.flash && e.why == Why::Untracked);
    }
    {
        ExitWatch w;
        Exit e = w.Update(Sample(1014, 2.0e9f, 80.0f, true, true), s);
        Check("exit: an untracked hand's huge speed is no flash", !e.decided);
    }
    {
        // Two draws in a row: the second has its own window.
        ExitWatch w;
        w.Update(Sample(1014, 1300.0f, 62.0f, true, true), s);
        Exit e = w.Update(Sample(5000, 1250.0f, 50.0f, true, true), s);
        Check("exit: the next draw is its own", e.decided && e.flash);
    }
    {
        const Settings t = Parse(true, "speed 900 across 40");
        ExitWatch w;
        Exit e = w.Update(Sample(1014, 880.0f, 60.0f, true, true), t);
        Check("exit: its own speed", !e.decided);
        e = w.Update(Sample(1028, 910.0f, 39.0f), t);
        Check("exit: its own across", !e.decided);
        e = w.Update(Sample(1042, 910.0f, 41.0f), t);
        Check("exit: both met", e.decided && e.flash);
    }
}

void TestGate() {
    Check("gate: no cooldown by default", Parse(false, "").cooldownMs == 0);
    Settings s = Parse(false, "");
    s.cooldownMs = 6000;  // set by the player (none by default since 2026-12-11)
    Cooldown c;
    GateInput in;
    in.now = 10000;
    Check("gate: free to strike", c.Check(in, s) == Gate::Strike);
    in.mushin = true;
    Check("gate: inside Mushin it is Mushin's draw-cut", c.Check(in, s) == Gate::Mushin);
    in.standoff = true;
    Check("gate: a challenge comes first (its own flash)", c.Check(in, s) == Gate::Standoff);
    in = GateInput{};
    in.now = 10000;
    in.dead = true;
    in.scene = true;
    Check("gate: dead before a scene", c.Check(in, s) == Gate::Dead);
    in.dead = false;
    Check("gate: a scene", c.Check(in, s) == Gate::Scene);
    in.scene = false;
    in.riding = true;
    Check("gate: on horseback", c.Check(in, s) == Gate::Riding);
    in.riding = false;
    in.busy = true;
    in.window = true;
    Check("gate: something has his body (a game move runs)", c.Check(in, s) == Gate::Busy);
    in.busy = false;
    Check("gate: the game's own counter window: its counter, not ours",
          c.Check(in, s) == Gate::Window);
    in.window = false;
    c.Struck(10000);
    in.now = 12000;
    uint64_t left = 0;
    Check("gate: cooling down", c.Check(in, s, &left) == Gate::Cooldown && left == 4000);
    in.window = true;
    Check("gate: the window before the cooldown", c.Check(in, s) == Gate::Window);
    in.window = false;
    in.now = 16000;
    Check("gate: cooled down after 6 s", c.Check(in, s) == Gate::Strike);
    in.mushin = true;
    in.now = 11000;
    Check("gate: Mushin takes it even in the cooldown", c.Check(in, s) == Gate::Mushin);
    // The cooldown given back when nothing happened (Route::Nothing), only for its own flash.
    {
        Cooldown d;
        GateInput g;
        g.now = 20000;
        d.Struck(20000);
        Check("cooldown: spent", d.Check(g, s) == Gate::Cooldown);
        Check("cooldown: not given back for another flash", !d.Refund(19000) &&
                                                                d.Check(g, s) == Gate::Cooldown);
        Check("cooldown: given back for its own", d.Refund(20000) && d.Check(g, s) == Gate::Strike);
        Check("cooldown: not twice", !d.Refund(20000));
        d.Struck(0);
        Check("cooldown: a flash at 0 still counts, and is given back", d.Refund(0));
    }
    // The cost.
    const Settings costly = Parse(true, "cost 1");
    Cooldown d;
    GateInput r;
    r.now = 1000;
    r.resolveKnown = true;
    r.resolve = 0.5f;
    Check("gate: not enough Resolve", d.Check(r, costly) == Gate::Resolve);
    r.resolve = 1.0f;
    Check("gate: just enough Resolve", d.Check(r, costly) == Gate::Strike);
    r.resolve = 0.0f;
    r.resolveKnown = false;  // infinite_resolve.txt, or not known: free
    Check("gate: free when Resolve is not counted", d.Check(r, costly) == Gate::Strike);
    r.resolveKnown = true;
    Check("gate: cost 0 needs none", d.Check(r, s) == Gate::Strike);
    Check("gate: off", d.Check(r, Parse(true, "off")) == Gate::Off);
}

void TestTarget() {
    const Settings s = Parse(false, "reach 2");  // the target tests were made at 2 m
    // Aim.
    Check("aim: straight ahead", Near(AimDeg(180.0f, 0.0f, true, 0.0f), 0.0f, 0.1f));
    Check("aim: 45 off", Near(AimDeg(100.0f, 100.0f, true, 0.0f), 45.0f, 0.1f));
    Check("aim: no gaze is 0", Near(AimDeg(0.0f, 100.0f, false, 0.0f), 0.0f));
    // In reach (2 m), in front (45 deg either side), the nearest.
    Foe foes[4] = {{-120.0f, 0.0f}, {280.0f, 20.0f}, {120.0f, 160.0f}, {150.0f, 30.0f}};
    float apart = 0.0f;
    Check("target: the nearest in front within 2 m",
          PickTarget(foes, 4, true, 0.0f, s.reach, &apart) == 3 && Near(apart, 153.0f, 1.0f));
    Check("target: behind, 53 deg aside, and 2.8 m (beyond reach) do not count: a plain draw",
          PickTarget(foes, 3, true, 0.0f, s.reach, &apart) == -1);
    Check("target: reach 3 m finds 2.8 m", PickTarget(foes, 3, true, 0.0f, 300.0f, &apart) == 1);
    Check("target: no gaze, any way: the nearest", PickTarget(foes, 4, false, 0.0f, s.reach) == 0);
    Check("target: none", PickTarget(foes, 0, true, 0.0f, s.reach) == -1);
    // One who is attacking first, even if farther.
    Foe two[3] = {{100.0f, 0.0f, false}, {180.0f, 10.0f, true}, {170.0f, -10.0f, true}};
    Check("target: one attacking before a nearer one who is not",
          PickTarget(two, 3, true, 0.0f, s.reach, &apart) == 2 && Near(apart, 170.3f, 1.0f));
    two[2].dx = 250.0f;  // beyond reach: no longer counts
    Check("target: the attacking one beyond reach does not count",
          PickTarget(two, 3, true, 0.0f, s.reach) == 1);
    Foe bad[2] = {{NAN, 0.0f, true}, {90.0f, 0.0f, false}};
    Check("target: a foe at NaN is left out", PickTarget(bad, 2, true, 0.0f, s.reach) == 1);
}

void TestRoute() {
    // Started (the game's counter) / refused (nothing started) -> the fallback within the blade's
    // reach / nothing.
    Check("route: the counter started", RouteAfter(true, Fallback::Own, 150.0f) == Route::Counter);
    Check("route: started, no fallback even in reach",
          RouteAfter(true, Fallback::Own, 50.0f) == Route::Counter);
    Check("route: started, fallback none",
          RouteAfter(true, Fallback::None, 300.0f) == Route::Counter);
    Check("route: nothing started, in the blade's reach: the fallback hit",
          RouteAfter(false, Fallback::Own, 150.0f) == Route::Fallback);
    Check("route: nothing started, at the blade's reach exactly: the fallback hit",
          RouteAfter(false, Fallback::Own, kBladeReach) == Route::Fallback);
    Check("route: nothing started, beyond the blade (no pull): nothing",
          RouteAfter(false, Fallback::Own, 170.0f) == Route::Nothing);
    Check("route: nothing started, not known how far: nothing",
          RouteAfter(false, Fallback::Own, -1.0f) == Route::Nothing);
    Check("route: nothing started, fallback none: nothing",
          RouteAfter(false, Fallback::None, 100.0f) == Route::Nothing);
    Check("route: the blade's reach is 1.6 m", Near(kBladeReach, 160.0f));
    Check("route: only nothing gives the cooldown back",
          KeepsCooldown(Route::Counter) && KeepsCooldown(Route::Fallback) &&
              !KeepsCooldown(Route::Nothing));
    Check("route: names", std::strcmp(RouteName(Route::Fallback), "the fallback hit") == 0);
    // The reasons and the ask again: Mushin's dive's (123 then 117; 200 ms, 8 asks).
    Check("ask: reason 123 first, then 117", kReasons[0] == 123 && kReasons[1] == 117);
    Check("ask: the reasons named", std::strcmp(ReasonName(123), "by its key") == 0 &&
                                        std::strcmp(ReasonName(117), "the perfect dodge's window") == 0);
    Check("ask: again while nothing started", AskAgain(16, 1, false));
    Check("ask: not once it started", !AskAgain(16, 1, true));
    Check("ask: not after 200 ms", !AskAgain(tsv::mushin::kDiveAskMs, 2, false) &&
                                       tsv::mushin::kDiveAskMs == 200);
    Check("ask: not past 8 asks", !AskAgain(50, tsv::mushin::kDiveMostAsks, false) &&
                                      tsv::mushin::kDiveMostAsks == 8);
    Check("ask: not before the first", !AskAgain(0, 0, false));
    for (uint64_t t = 0; t < 400; t += 17) {
        for (int n = 0; n < 12; ++n) {
            if (AskAgain(t, n, false) != tsv::mushin::AskDiveAgain(t, n, false)) {
                Check("ask: the same limits as Mushin's dive", false);
                return;
            }
        }
    }
    Check("ask: the same limits as Mushin's dive", true);
    Check("ask: the counter's moves", CounterMove(kCounterMove) && CounterMove(kCounterMoveB) &&
                                          !CounterMove(tsv::mushin::kDiveMove) && !CounterMove(0));
}

void TestDamage() {
    // `kill`: lowered so that the counter kills, only if the fallback's damage would kill too.
    Check("kill: a 100 against 4x a 25: lowered to 12.5", Near(KillLowerTo(25.0f, 100.0f, 4.0f), 12.5f));
    Check("kill: a brute's 600 kept", Near(KillLowerTo(25.0f, 600.0f, 4.0f), 0.0f));
    Check("kill: already under half the weapon's: kept", Near(KillLowerTo(25.0f, 10.0f, 4.0f), 0.0f));
    Check("kill: never on NaN or nothing",
          KillLowerTo(NAN, 100.0f, 4.0f) == 0.0f && KillLowerTo(25.0f, NAN, 4.0f) == 0.0f &&
              KillLowerTo(25.0f, 0.0f, 4.0f) == 0.0f && KillLowerTo(0.0f, 100.0f, 4.0f) == 0.0f);
    // The fallback hit.
    Check("damage: 4 times a 25 does 100", Near(HitAmount(25.0f, 300.0f, 4.0f), 100.0f));
    Check("damage: exactly his health is raised past it", HitAmount(25.0f, 100.0f, 4.0f) > 100.0f);
    Check("damage: never negative or NaN",
          HitAmount(NAN, 100.0f, 4.0f) == 0.0f && HitAmount(-5.0f, 100.0f, 4.0f) == 0.0f);
}

void TestScale() {
    ScaleWatch w;
    Check("scale: none read", w.reads() == 0 && Near(w.least(), -1.0f) && !w.slowed());
    w.Add(1.0f);
    w.Add(1.0f);
    Check("scale: real time", w.reads() == 2 && Near(w.least(), 1.0f) && !w.slowed());
    w.Add(NAN);
    w.Add(-1.0f);
    Check("scale: NaN and negative are not reads", w.reads() == 2);
    w.Add(0.96f);
    Check("scale: 0.96 is still real time", !w.slowed());
    w.Add(0.1f);
    w.Add(0.6f);
    Check("scale: the parry's 0.10 is slowed (phase 2)", w.slowed() && Near(w.least(), 0.1f) &&
                                                             w.reads() == 5);
    // The probe: at once, then every 100 ms, for 1.5 s.
    Check("probe: the first at once", ProbeDue(0, true, 0));
    Check("probe: not 50 ms after the last", !ProbeDue(150, false, 100));
    Check("probe: 100 ms after the last", ProbeDue(200, false, 100));
    Check("probe: none after 1.5 s", !ProbeDue(1600, false, 1400) && !ProbeDue(1501, true, 0));
}

void TestWords() {
    char out[64];
    DescribeExit(1340.0f, 62.0f, out, sizeof(out));
    Check("log: the exit's words", std::strcmp(out, "exit 1340 cm/s, across 62 deg") == 0);
    Check("log: the hands", std::strcmp(HandName(1, false), "the right hand") == 0 &&
                                std::strcmp(HandName(0, true), "the left hand (a reverse draw)") == 0);
    Check("log: the name", std::strcmp(kName, "Iai") == 0);
    Check("log: the window's gate named",
          std::strstr(GateName(Gate::Window), "counter window") != nullptr);
}

}  // namespace

// Rework 2 (bout 230): the own cut by default, the dive or the counter by word; the speed from
// the owner's draws; the own cut's reach after an ask that started nothing.
void TestRework2() {
    Settings s = Parse(false, "");
    // Owner 2026-12-17 ("triggers too easily"; then "260"): just over bout 230's casual draws (30 to 252),
    // under its meant ones (411 to 794).
    const float casual[] = {5.0f, 30.0f, 132.0f, 223.0f, 252.0f};
    const float meant[] = {260.0f, 298.0f, 357.0f, 411.0f, 479.0f, 794.0f};
    bool ok = true;
    for (float v : casual) ok = ok && !ExitWatch::Qualifies(v, 60.0f, s);
    Check("rework 2: a casual draw is no flash", ok);
    ok = true;
    for (float v : meant) ok = ok && ExitWatch::Qualifies(v, 60.0f, s);
    Check("rework 2: every meant draw of bout 230 is one", ok);
    Check("rework 2: an enemy at 1.7 m and 2.4 m in reach (3 m since 2026-12-10)",
          s.reach >= 240.0f && s.reach <= 300.0f);
    s = Parse(true, "strike dive");
    Check("rework 2: strike dive asks the dash strike",
          s.strike == StrikeKind::Dive && AskKey(s) == 0xC35806AF2D079700ull);
    s = Parse(true, "strike counter");
    Check("rework 2: strike counter asks the parry counter",
          s.strike == StrikeKind::Counter && AskKey(s) == kCounterAsk);
    s = Parse(true, "strike dive key 1234");
    Check("rework 2: a key given is asked", s.keySet && AskKey(s) == 0x1234ull);
    s = Parse(true, "strike own key 1234");
    Check("rework 2: own asks nothing", AskKey(s) == 0);
    s = Parse(true, "strike sideways speed 900");
    Check("rework 2: a bad strike word keeps own, the next words read",
          s.strike == StrikeKind::Own && Near(s.speed, 900.0f));
    Check("rework 2: Parse == tells strike apart", !(Parse(true, "strike dive") == Parse(true, "")));
    // Bout 230's fallback was at 0.8 m; the own cut after an ask goes to the reach and the slack.
    const float reach = Parse(true, "reach 2.5").reach + kReachSlack;  // rework 2's 2.5 m
    Check("rework 2: the own cut after an ask at 0.8 m",
          RouteAfter(false, Fallback::Own, 80.0f, reach) == Route::Fallback);
    Check("rework 2: and at 2.9 m", RouteAfter(false, Fallback::Own, 290.0f, reach) == Route::Fallback);
    Check("rework 2: not at 3.1 m", RouteAfter(false, Fallback::Own, 310.0f, reach) == Route::Nothing);
    Check("rework 2: the own cut keeps the cooldown", KeepsCooldown(Route::Own) &&
                                                       std::strcmp(RouteName(Route::Own), "the own cut") == 0);
}

// 2026-12-10: the dash beyond `reach`, the comments, the words, the miss's nearest enemy.
void TestDash() {
    Settings s = Parse(true, "dash off");
    Check("dash: off", !s.dash);
    s = Parse(true, "dash off dash on");
    Check("dash: on again", s.dash);
    s = Parse(true, "dash_reach 10 dash_cone 45");
    Check("dash: reach and cone", Near(s.dashReach, 1000.0f) && Near(s.dashCone, 45.0f));
    s = Parse(true, "dash_reach 1 dash_cone 5 dash 30");
    Check("dash: out of range keeps the defaults",
          Near(s.dashReach, 800.0f) && Near(s.dashCone, 60.0f) && s.dash);
    s = Parse(true, "dash\nspeed 900");
    Check("dash: alone is on, the next word read", s.dash && Near(s.speed, 900.0f));
    Check("dash: == tells the dash apart", !(Parse(true, "dash off") == Parse(true, "")) &&
                                               !(Parse(true, "dash_cone 30") == Parse(true, "")));
    // The owner's live iai.txt (14:12): its comment's "dash" and "reach" are not words.
    s = Parse(true, "# live 14:12: the most reach this build allows (3 m); longer needs the dash "
                    "(queued)\nreach 3\nacross 10\n");
    Check("dash: a comment is skipped to its line's end",
          Near(s.reach, 300.0f) && Near(s.across, 10.0f) && s.removed == 0 && s.dash &&
              Near(s.dashReach, 800.0f));
    s = Parse(true, "reach 2 # dash off\nspeed 900");
    Check("dash: a comment after words", Near(s.reach, 200.0f) && s.dash && Near(s.speed, 900.0f));

    s = Parse(false, "");
    // Ahead is +x (heading 0).
    Foe foes[4];
    foes[0].dx = 250.0f;  // 2.5 m ahead: the near cut
    foes[1].dx = 500.0f;  // 5 m ahead
    foes[2].dx = 0.0f;
    foes[2].dy = 400.0f;  // 4 m to the side (90 deg)
    foes[3].dx = 900.0f;  // 9 m ahead: past the dash
    Choice c = Choose(foes, 4, true, 0.0f, s);
    Check("dash: within reach, the near cut", c.reach == Reach::Cut && c.pick == 0 &&
                                                   Near(c.apart, 250.0f, 1.0f));
    c = Choose(foes + 1, 3, true, 0.0f, s);
    Check("dash: 5 m ahead, the dash", c.reach == Reach::Dash && c.pick == 0 &&
                                           Near(c.apart, 500.0f, 1.0f));
    c = Choose(foes + 2, 2, true, 0.0f, s);
    Check("dash: 90 deg off and 9 m: none", c.reach == Reach::None && c.pick == -1);
    Settings off = Parse(true, "dash off");
    c = Choose(foes + 1, 3, true, 0.0f, off);
    Check("dash: off, 5 m: none", c.reach == Reach::None);
    // The 13:48:14 case: an enemy 4 m away 50 deg off the gaze: the dash (60), not the cut (45).
    Foe side[1];
    side[0].dx = 400.0f * std::cos(50.0f / 57.2957795f);
    side[0].dy = 400.0f * std::sin(50.0f / 57.2957795f);
    c = Choose(side, 1, true, 0.0f, s);
    Check("dash: 4 m at 50 deg, the dash", c.reach == Reach::Dash && Near(c.apart, 400.0f, 1.0f));
    s.dashCone = 45.0f;
    c = Choose(side, 1, true, 0.0f, s);
    Check("dash: 50 deg outside a 45-deg cone: none", c.reach == Reach::None);
    s = Parse(false, "");
    // 2 m at 55 deg: outside the near cut's 45, inside the dash's 60, within reach: cut, no dash.
    side[0].dx = 200.0f * std::cos(55.0f / 57.2957795f);
    side[0].dy = 200.0f * std::sin(55.0f / 57.2957795f);
    c = Choose(side, 1, true, 0.0f, s);
    Check("dash: 2 m at 55 deg, cut where he stands", c.reach == Reach::Cut);
    // The nearest in the cone, not the first listed.
    Foe two[2];
    two[0].dx = 700.0f;
    two[1].dx = 450.0f;
    c = Choose(two, 2, true, 0.0f, s);
    Check("dash: the nearest in the cone", c.reach == Reach::Dash && c.pick == 1);
    // No gaze (2026-12-15): any way within `reach` only, never a blind dash.
    c = Choose(foes + 2, 1, false, 0.0f, s);
    Check("dash: no gaze, 4 m to the side: no blind dash", c.reach == Reach::None);
    c = Choose(foes, 1, false, 0.0f, s);
    Check("dash: no gaze, within reach: the cut", c.reach == Reach::Cut && c.pick == 0);
    // A NaN foe is left out.
    Foe bad[2];
    bad[0].dx = std::nanf("");
    bad[1].dx = 600.0f;
    c = Choose(bad, 2, true, 0.0f, s);
    Check("dash: a NaN foe is left out", c.reach == Reach::Dash && c.pick == 1);
    // A wider reach (10 m) cuts with no dash.
    Settings wide = Parse(true, "reach 10");
    c = Choose(foes + 1, 1, true, 0.0f, wide);
    Check("dash: reach 10 m cuts at 5 m", c.reach == Reach::Cut);
    Check("dash: the cone's cosine", Near(ConeCos(60.0f), 0.5f) && Near(ConeCos(0.0f), 1.0f));

    // The nearest for the miss's log line.
    float apart = 0.0f, aim = 0.0f;
    Check("nearest: the side one at 4 m, 90 deg",
          Nearest(foes + 1, 3, true, 0.0f, &apart, &aim) == 1 && Near(apart, 400.0f, 1.0f) &&
              Near(aim, 90.0f, 0.5f));
    Check("nearest: none", Nearest(foes, 0, true, 0.0f, &apart, &aim) == -1);
    char words[96];
    DescribeNearest(1, 420.0f, 35.0f, true, 2000.0f, words, sizeof(words));
    Check("nearest: words", std::strcmp(words, "the nearest alive: 4.2 m, 35 deg off the gaze") == 0);
    DescribeNearest(-1, 0.0f, 0.0f, true, 2000.0f, words, sizeof(words));
    Check("nearest: none words", std::strcmp(words, "no enemy alive on the flat within 20 m") == 0);
    DescribeNearest(0, 150.0f, 0.0f, false, 2000.0f, words, sizeof(words));
    Check("nearest: no gaze words",
          std::strcmp(words, "the nearest alive: 1.5 m (the gaze not known)") == 0);
    Check("dash: the route", KeepsCooldown(Route::Dash) &&
                                 std::strcmp(RouteName(Route::Dash), "the dash and cut") == 0);
    Check("dash: names", std::strcmp(ReachName(Reach::Cut), "the own cut where he stands") == 0);
}

// 2026-12-15 (fix/iai-flash): the logged draws of 12-14 and 12-15 replayed.
struct LoggedDraw {
    const char* at;
    float speed;     // exit cm/s
    float across;    // deg
    uint64_t pullMs; // Sliding -> Held in the log
    bool flash;      // what it should be now
};

Exit Replay(const LoggedDraw& d, const Settings& s) {
    ExitWatch w;
    ExitInput e;
    e.known = true;
    e.held = true;
    e.speed = d.speed;
    e.across = d.across;
    // The hand at its exit speed for the images just before the blade is free.
    for (uint64_t t = 1000; t < 1050; t += 11) {
        e.now = t;
        w.Update(e, s);
    }
    e.now = 1050;
    e.freed = true;
    e.pullMs = d.pullMs;
    Exit x = w.Update(e, s);
    e.freed = false;
    for (uint64_t t = 1061; t <= 1300 && !x.decided; t += 11) {
        e.now = t;
        e.speed = d.speed * 0.5f;
        x = w.Update(e, s);
    }
    return x;
}

void TestLoggedDraws() {
    // The draws below were judged at `speed 35` (12-14 to 12-16): the table still checks the watch.
    const Settings s = Parse(true, "speed 35");
    Check("gesture: the defaults", Near(Parse(false, "").speed, 260.0f) && Near(s.speed, 35.0f) && s.drawMs == 800 && Near(s.cone, 60.0f) &&
                                       Near(s.farCone, 15.0f) && s.readyTick && !s.missPulse);
    const LoggedDraw draws[] = {
        // With an enemy to cut: every one a flash.
        {"12-15 09:06:18 reverse, 11.8 m", 138.0f, 48.0f, 256, true},
        {"12-15 07:51:42 8.5 m", 221.0f, 40.0f, 234, true},
        {"12-14 16:26:17 0.9 m", 240.0f, 86.0f, 166, true},
        {"12-14 16:36:16 19.5 m", 194.0f, 33.0f, 321, true},
        {"12-14 15:09:40 9.4 m", 447.0f, 29.0f, 93, true},
        {"12-14 15:10:59 2.5 m", 357.0f, 82.0f, 163, true},
        // Nobody near: each flashes too (empty: the glint and the pulse).
        {"12-15 08:57:53", 259.0f, 30.0f, 220, true},
        {"12-15 09:03:45", 273.0f, 23.0f, 286, true},
        {"12-15 08:25:17", 177.0f, 52.0f, 265, true},
        {"12-15 08:27:15", 249.0f, 35.0f, 239, true},
        {"12-15 08:05:00", 182.0f, 27.0f, 260, true},
        {"12-15 07:50:03 (88 cm/s)", 88.0f, 29.0f, 351, true},
        {"12-14 16:39:45 (536 ms)", 161.0f, 43.0f, 536, true},
        {"12-14 16:37:38", 157.0f, 52.0f, 277, true},
        {"12-14 15:09:29", 200.0f, 28.0f, 235, true},
        {"12-14 15:10:40 (468 ms)", 181.0f, 61.0f, 468, true},
        // A slow, deliberate draw (over 0.8 s): the way to draw with no flash.
        {"a slow draw, 1.1 s", 161.0f, 43.0f, 1100, false},
        // A near-still hand (bout 230's casual 5 to 30 cm/s).
        {"a near-still hand", 20.0f, 43.0f, 300, false},
        {"12-14 15:11:45", 153.0f, 27.0f, 251, true},
    };
    char name[128];
    for (const LoggedDraw& d : draws) {
        const Exit x = Replay(d, s);
        std::snprintf(name, sizeof(name), "gesture: %s is %s", d.at, d.flash ? "a flash" : "not");
        Check(name, x.decided && x.flash == d.flash);
    }
    Check("gesture: too slow says so", Replay(draws[17], s).why == Why::Slow);
    const Exit slow = Replay(draws[16], s);
    Check("gesture: drawn too slowly says so, with its time",
          slow.why == Why::SlowDraw && slow.pullMs == 1100 && Near(slow.speed, 161.0f));
    // `draw_time 0`: any time; `draw_time 0.45` and `speed 100`: stricter.
    Check("gesture: draw_time 0 takes the slow draw", Replay(draws[16], Parse(true, "speed 35 draw_time 0")).flash);
    Check("gesture: draw_time 0.45 refuses the 536 ms draw",
          !Replay(draws[12], Parse(true, "draw_time 0.45")).flash);
    Check("gesture: speed 100 refuses the 88", !Replay(draws[11], Parse(true, "speed 100")).flash);
    // An unknown draw time (0) is never refused for it.
    LoggedDraw unknown = draws[0];
    unknown.pullMs = 0;
    Check("gesture: no draw time known: the speed alone", Replay(unknown, s).flash);
    Check("gesture: words",
          Parse(true, "draw_time 0.3").drawMs == 300 && Parse(true, "draw_time 0").drawMs == 0 &&
              Parse(true, "draw_time 9").drawMs == 800 && Parse(true, "draw_time 0.05").drawMs == 800 &&
              Near(Parse(true, "cone 75").cone, 75.0f) && Near(Parse(true, "cone 10").cone, 60.0f) &&
              Near(Parse(true, "far_cone 25").farCone, 25.0f) &&
              !Parse(true, "ready_tick off").readyTick && Parse(true, "miss_pulse on").missPulse &&
              !(Parse(true, "cone 70") == Parse(true, "")) &&
              !(Parse(true, "miss_pulse on") == Parse(true, "")));
    Check("gesture: the names", std::strcmp(WhyName(Why::SlowDraw), "?") != 0);
}

Foe At(float m, float deg, bool attacking = false) {
    Foe f;
    f.dx = m * 100.0f * std::cos(deg / 57.2957795f);
    f.dy = m * 100.0f * std::sin(deg / 57.2957795f);
    f.attacking = attacking;
    return f;
}

void TestLookedAt() {
    const Settings s = Parse(false, "");
    const Settings live = Parse(true, "reach 4\ndash_reach 20\ncooldown 0\n");  // the live iai.txt
    Check("cone: near, the dash's edge, the far end",
          Near(ConeAtDeg(100.0f, s), 60.0f) && Near(ConeAtDeg(300.0f, s), 60.0f) &&
              Near(ConeAtDeg(800.0f, s), 15.0f) && Near(ConeAtDeg(550.0f, s), 37.5f) &&
              Near(ConeAtDeg(2000.0f, live), 15.0f));
    // The logged flashes, each alone, with the live iai.txt: all still taken.
    struct Case { const char* at; float m, deg; bool attacking; Reach want; };
    const Case cases[] = {
        {"12-14 16:26:17 0.9 m 59 deg", 0.9f, 59.0f, false, Reach::Cut},
        {"12-14 15:10:59 2.5 m 35 deg", 2.5f, 35.0f, true, Reach::Cut},
        {"12-14 15:09:40 9.4 m 3 deg", 9.4f, 3.0f, false, Reach::Dash},
        {"12-15 07:51:42 8.5 m 20 deg", 8.5f, 20.0f, true, Reach::Dash},
        {"12-15 09:06:18 11.8 m 29 deg", 11.8f, 29.0f, false, Reach::Dash},
        {"12-14 16:36:16 19.5 m 15 deg", 19.5f, 15.0f, false, Reach::Dash},
        // Not looked at: no longer taken.
        {"19.5 m 25 deg", 19.5f, 25.0f, false, Reach::None},
        {"12 m 45 deg", 12.0f, 45.0f, false, Reach::None},
        {"6 m 55 deg", 6.0f, 55.0f, false, Reach::None},
        {"3 m 70 deg", 3.0f, 70.0f, false, Reach::None},
    };
    char name[128];
    for (const Case& k : cases) {
        const Foe f = At(k.m, k.deg, k.attacking);
        const Choice c = Choose(&f, 1, true, 0.0f, live);
        std::snprintf(name, sizeof(name), "looked at: %s", k.at);
        Check(name, c.reach == k.want && (k.want == Reach::None || c.pick == 0));
    }
    // The defaults reach 8 m for the dash.
    const Foe far = At(9.4f, 3.0f);
    Check("looked at: defaults: 9.4 m is beyond the dash", Choose(&far, 1, true, 0.0f, s).reach == Reach::None);
    // The one looked at before a nearer one at the cone's edge.
    Foe two[2] = {At(1.5f, 40.0f), At(6.0f, 2.0f)};
    Choice c = Choose(two, 2, true, 0.0f, s);
    Check("looked at: 6 m straight ahead before 1.5 m at 40 deg", c.pick == 1 && c.reach == Reach::Dash &&
                                                                 Near(c.aim, 2.0f, 0.1f));
    // A near attacker before a near one looked at a little better.
    Foe pair[2] = {At(2.0f, 20.0f, true), At(2.5f, 15.0f)};
    c = Choose(pair, 2, true, 0.0f, s);
    Check("looked at: the near attacker first", c.pick == 0 && c.reach == Reach::Cut);
    // Two straight ahead: the nearer.
    Foe line[2] = {At(7.0f, 0.0f), At(4.5f, 0.0f)};
    Check("looked at: two ahead, the nearer", Choose(line, 2, true, 0.0f, s).pick == 1);
}

void TestReadyCue() {
    ReadyCue cue;
    Check("ready: off the hilt, nothing", !cue.Update(100, false, true));
    Check("ready: on the hilt and ready: the tick", cue.Update(200, true, true));
    Check("ready: still ready: no second tick", !cue.Update(400, true, true));
    Check("ready: not ready, then ready too soon: none", !cue.Update(500, true, false) &&
                                                             !cue.Update(700, true, true));
    Check("ready: ready again after the gap", !cue.Update(1000, true, false) &&
                                                  cue.Update(1300, true, true));
    Check("ready: off the hilt resets, but the gap holds", !cue.Update(1400, false, true) &&
                                                               !cue.Update(1500, true, true));
    Check("ready: a fresh grip after the gap", !cue.Update(2000, false, false) &&
                                                   cue.Update(2100, true, true));
    Check("ready: never while not ready", !cue.Update(9000, false, false) && !cue.Update(9100, true, false));
}

// 2026-12-18 (bout 390): READY named 3D13BF85000 at 8.0 m, the draw chose 3D16534F000 at 15.0 m behind
// a wall, and the dash was refused. Rank's order, the walled passed by, the Sight table, the wait.
void TestWalledChoice() {
    Settings s = Parse(true, "dash_reach 20");
    Check("walled: dash_reach 20 m", s.dash && Near(s.dashReach, 2000.0f));
    auto at = [](float m, float deg) {
        Foe f;
        f.dx = m * 100.0f * std::cos(deg / 57.2957795f);
        f.dy = m * 100.0f * std::sin(deg / 57.2957795f);
        return f;
    };
    // The bout-390 shape: 15 m at 1 deg is the best fit (the near one off to the side), but walled.
    Foe foes[4] = {at(15.0f, 1.0f), at(8.0f, 30.0f), at(25.0f, 0.0f), at(2.0f, 170.0f)};
    Choice ranked[kMostTried];
    int walled = -1;
    int n = Rank(foes, 4, true, 0.0f, s, ranked, kMostTried, true, &walled);
    Check("walled: two in the cone, the 15 m one at 1 deg the better fit",
          n == 2 && walled == 0 && ranked[0].pick == 0 && ranked[1].pick == 1 &&
              ranked[0].reach == Reach::Dash);
    Choice c = Choose(foes, 4, true, 0.0f, s);
    Check("walled: Choose is Rank's first", n >= 1 && c.pick == ranked[0].pick &&
                                                 c.reach == ranked[0].reach && c.walled == 0);
    // The far one's line found blocked: passed by, the reachable one taken, the pass counted.
    foes[0].walled = true;
    c = Choose(foes, 4, true, 0.0f, s);
    Check("walled: the walled one passed by, the 8 m one taken",
          c.pick == 1 && c.reach == Reach::Dash && c.walled == 1);
    n = Rank(foes, 4, true, 0.0f, s, ranked, kMostTried, true, &walled);
    Check("walled: Rank without him", n == 1 && ranked[0].pick == 1 && walled == 1);
    n = Rank(foes, 4, true, 0.0f, s, ranked, kMostTried, false, &walled);
    Check("walled: walls not counted (the ask), both", n == 2 && walled == 0);
    // Every one in the cone walled: none (an empty flash, no dash).
    foes[1].walled = true;
    c = Choose(foes, 4, true, 0.0f, s);
    Check("walled: all walled, none", c.reach == Reach::None && c.pick == -1 && c.walled == 2);
    // A cut where he stands is never passed by for a wall (no line to fly).
    Foe close[2] = {at(2.0f, 0.0f), at(6.0f, 0.0f)};
    close[0].walled = true;
    c = Choose(close, 2, true, 0.0f, s);
    Check("walled: within reach, a wall does not matter", c.pick == 0 && c.reach == Reach::Cut &&
                                                             c.walled == 0);

    // Rank's order and ties: the better fit first, equal fits as listed.
    Foe line[5] = {at(12.0f, 0.0f), at(6.0f, 0.0f), at(9.0f, 0.0f), at(6.0f, 0.0f), at(4.0f, 0.0f)};
    Choice all[kRankMost];
    n = Rank(line, 5, true, 0.0f, s, all, kRankMost);
    Check("rank: all five, nearest first",
          n == 5 && all[0].pick == 4 && all[1].pick == 1 && all[2].pick == 3 && all[3].pick == 2 &&
              all[4].pick == 0);
    n = Rank(line, 5, true, 0.0f, s, all, 2);
    Check("rank: the best two only", n == 2 && all[0].pick == 4 && all[1].pick == 1);
    n = Rank(line, 5, true, 0.0f, s, all, 0);
    Check("rank: none asked", n == 0);
    // An attacker within reach before a nearer one that is not.
    Foe atk[2] = {at(1.0f, 0.0f), at(2.5f, 10.0f)};
    atk[1].attacking = true;
    c = Choose(atk, 2, true, 0.0f, s);
    Check("rank: the attacker within reach first (as before)", c.pick == 1);

    // The lines asked for: the first kMostTried DASH candidates, walls not counted.
    Foe ask[6] = {at(2.0f, 0.0f), at(5.0f, 0.0f), at(7.0f, 0.0f), at(9.0f, 0.0f), at(11.0f, 0.0f),
                  at(6.0f, 120.0f)};
    ask[1].walled = true;
    int picks[kMostTried] = {-1, -1, -1};
    const int k = SightCandidates(ask, 6, true, 0.0f, s, picks);
    Check("sight: the first three dash candidates", k == 3 && picks[0] == 1 && picks[1] == 2 &&
                                                        picks[2] == 3);
    Settings noDash = Parse(true, "dash off");
    Check("sight: no dash, none asked", SightCandidates(ask, 6, true, 0.0f, noDash, picks) == 0);

    // The Sight table: fresh answers, change seen, the oldest given up.
    Sight sight;
    Check("sight: unknown at first", sight.Of(0x100, 1000) == Line::Unknown);
    Check("sight: a first note was unknown", sight.Note(0x100, true, 1000) == Line::Unknown);
    Check("sight: walled while fresh", sight.Of(0x100, 1000 + kSightFreshMs) == Line::Walled);
    Check("sight: stale, unknown", sight.Of(0x100, 1001 + kSightFreshMs) == Line::Unknown);
    Check("sight: a change returns the line before", sight.Note(0x100, false, 2000) == Line::Walled);
    Check("sight: clear now", sight.Of(0x100, 2000) == Line::Clear);
    Check("sight: no one: unknown", sight.Note(0, true, 2000) == Line::Unknown &&
                                        sight.Of(0, 2000) == Line::Unknown);
    for (uintptr_t w = 1; w <= Sight::kMost; ++w) sight.Note(0x200 + w, true, 3000 + w);
    Check("sight: the oldest given up for a new one", sight.Of(0x100, 3100) == Line::Unknown &&
                                                          sight.Of(0x201, 3100) == Line::Walled &&
                                                          sight.Of(0x200 + Sight::kMost, 3100) == Line::Walled);
    sight.Note(0x300, false, 3500);
    Check("sight: the next oldest given up", sight.Of(0x201, 3500) == Line::Unknown &&
                                                 sight.Of(0x202, 3500) == Line::Walled &&
                                                 sight.Of(0x300, 3500) == Line::Clear);

    // The ready tick waits for an unknown line on a dash, at most kSightWaitMs.
    Choice dash;
    dash.reach = Reach::Dash;
    dash.pick = 0;
    Choice cut = dash;
    cut.reach = Reach::Cut;
    Check("wait: a dash, unknown, not started", WaitForSight(dash, Line::Unknown, 0, 5000));
    Check("wait: a dash, unknown, within the wait", WaitForSight(dash, Line::Unknown, 5000, 5000 + kSightWaitMs - 1));
    Check("wait: a dash, unknown, the wait over", !WaitForSight(dash, Line::Unknown, 5000, 5000 + kSightWaitMs));
    Check("wait: a dash, the line known", !WaitForSight(dash, Line::Clear, 0, 5000) &&
                                              !WaitForSight(dash, Line::Walled, 0, 5000));
    Check("wait: a cut never waits", !WaitForSight(cut, Line::Unknown, 0, 5000));
    Check("wait: none never waits", !WaitForSight(Choice{}, Line::Unknown, 0, 5000));
    Check("sight: the names", std::strcmp(LineName(Line::Walled), "a wall between") == 0 &&
                                  std::strcmp(LineName(Line::Unknown), "not known") == 0);
}

// The flash's cut read during its dash (2026-12-22): at the flash the blade had no motion yet (NAN).
void TestCut() {
    Check("cut: not read: nothing", !BetterCut(false, 0.0f, false, 2000.0f));
    Check("cut: a NaN is nothing", !BetterCut(false, 0.0f, true, NAN));
    Check("cut: the draw's slow first image is not a cut", !BetterCut(false, 0.0f, true, 293.0f - 5.0f));
    Check("cut: the first real image is it", BetterCut(false, 0.0f, true, 900.0f));
    Check("cut: a faster one replaces it", BetterCut(true, 900.0f, true, 2545.0f));
    Check("cut: a slower one does not", !BetterCut(true, 2545.0f, true, 900.0f));
    Check("cut: a jump of the pose is no hand", !BetterCut(true, 900.0f, true, 9000.0f));
}

int main() {
    TestSettings();
    TestAcross();
    TestExit();
    TestGate();
    TestTarget();
    TestRoute();
    TestDamage();
    TestScale();
    TestWords();
    TestRework2();
    TestDash();
    TestLoggedDraws();
    TestLookedAt();
    TestReadyCue();
    TestWalledChoice();
    TestCut();
    std::printf("iai_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
