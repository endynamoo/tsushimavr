// Offline checks for the Iai Flash (src/game/Iai.h): iai.txt, the draw's exit (how fast, how far
// across the draw line, the window round the blade coming free, either hand), the gate (Mushin
// and the standoff take the draw as their draw-cut; the refusals and their order; the cooldown
// and the Resolve), the grade (strong, perfect, the reach), the damage, the cut speed for the
// dismemberment, the hitch, and the focus slot's third owner (Mushin.h Arbitrate).
//
//   build\bin\iai_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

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
          Near(s.speed, 800.0f) && Near(s.strong, 1100.0f) && Near(s.across, 30.0f) &&
              Near(s.aim, 20.0f) && Near(s.reach, 250.0f) && Near(s.dash, 300.0f) &&
              Near(s.damage, 4.0f) && Near(s.perfect, 8.0f) && s.hitchMs == 200 &&
              Near(s.slow, 0.25f) && s.cooldownMs == 6000 && Near(s.cost, 0.0f));
    s = Parse(true, "off");
    Check("settings: off", !s.on);
    s = Parse(true, "speed 900\nstrong 1300, across 40 aim 15 reach 2 dash 3.5 damage 5 perfect 10 "
                    "hitch 0.15 slow 0.3 cooldown 4 cost 1");
    Check("settings: every word",
          s.on && Near(s.speed, 900.0f) && Near(s.strong, 1300.0f) && Near(s.across, 40.0f) &&
              Near(s.aim, 15.0f) && Near(s.reach, 200.0f) && Near(s.dash, 350.0f) &&
              Near(s.damage, 5.0f) && Near(s.perfect, 10.0f) && s.hitchMs == 150 &&
              Near(s.slow, 0.3f) && s.cooldownMs == 4000 && Near(s.cost, 1.0f));
    s = Parse(true, "speed 50 across 120 reach 40 damage 0.5 hitch 2 slow 0.01 cost 50");
    Check("settings: out of range keeps the defaults",
          Near(s.speed, 800.0f) && Near(s.across, 30.0f) && Near(s.reach, 250.0f) &&
              Near(s.damage, 4.0f) && s.hitchMs == 200 && Near(s.slow, 0.25f) && Near(s.cost, 0.0f));
    s = Parse(true, "nodash");
    Check("settings: nodash: the strong draw reaches as far as any", Near(s.dash, s.reach));
    s = Parse(true, "reach 4 dash 3");
    Check("settings: the strong draw never reaches less", Near(s.dash, 400.0f));
    s = Parse(true, "speed 1500 strong 1000 damage 9 perfect 6");
    Check("settings: strong at least speed, perfect at least damage",
          Near(s.strong, 1500.0f) && Near(s.perfect, 9.0f));
    s = Parse(true, "hitch 0");
    Check("settings: hitch 0 is none", s.hitchMs == 0 && Near(HitchScale(10, s.hitchMs, s.slow), 1.0f));
    Settings a = Parse(true, ""), b = Parse(false, "");
    Check("settings: equal", a == b);
    b.cooldownMs = 1;
    Check("settings: not equal", !(a == b));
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
    const Settings s = Parse(false, "");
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
        ExitWatch w;
        w.Update(Sample(1000, 1000.0f, 5.0f, false), s);
        Exit e = w.Update(Sample(1014, 1400.0f, 12.0f, true, true), s);
        Check("exit: fast but straight up the line: not yet", !e.decided);
        e = w.Update(Sample(1180, 1100.0f, 20.0f), s);
        Check("exit: a pull, not a cut", e.decided && !e.flash && e.why == Why::Straight &&
                                             Near(e.bestAcross, 20.0f));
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
    const Settings s = Parse(false, "");
    Cooldown c;
    GateInput in;
    in.now = 10000;
    Check("gate: free to strike", c.Check(in, s) == Gate::Strike);
    in.mushin = true;
    Check("gate: inside Mushin it is Mushin's draw-cut", c.Check(in, s) == Gate::Mushin);
    in.standoff = true;
    Check("gate: the standoff comes first", c.Check(in, s) == Gate::Standoff);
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
    Check("gate: something has his body", c.Check(in, s) == Gate::Busy);
    in.busy = false;
    c.Struck(10000);
    in.now = 12000;
    uint64_t left = 0;
    Check("gate: cooling down", c.Check(in, s, &left) == Gate::Cooldown && left == 4000);
    in.now = 16000;
    Check("gate: cooled down", c.Check(in, s) == Gate::Strike);
    in.mushin = true;
    in.now = 11000;
    Check("gate: Mushin takes it even in the cooldown", c.Check(in, s) == Gate::Mushin);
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

void TestGrade() {
    const Settings s = Parse(false, "");
    Check("grade: 900 is not strong", !Strong(900.0f, s) && Near(ReachOf(900.0f, s), 250.0f));
    Check("grade: 1100 is strong: the dash", Strong(1100.0f, s) && Near(ReachOf(1100.0f, s), 300.0f));
    Check("grade: perfect: strong, across, aimed", Perfect(1340.0f, 62.0f, 10.0f, s));
    Check("grade: not perfect: not strong", !Perfect(1000.0f, 62.0f, 10.0f, s));
    Check("grade: not perfect: not across enough", !Perfect(1340.0f, 40.0f, 10.0f, s));
    Check("grade: not perfect: off the gaze", !Perfect(1340.0f, 62.0f, 25.0f, s));
    Check("grade: the damage", Near(TimesOf(false, s), 4.0f) && Near(TimesOf(true, s), 8.0f));
    // Aim.
    Check("aim: straight ahead", Near(AimDeg(180.0f, 0.0f, true, 0.0f), 0.0f, 0.1f));
    Check("aim: 45 off", Near(AimDeg(100.0f, 100.0f, true, 0.0f), 45.0f, 0.1f));
    Check("aim: behind", Near(AimDeg(-100.0f, 0.0f, true, 0.0f), 180.0f, 0.1f));
    Check("aim: no gaze is 0", Near(AimDeg(0.0f, 100.0f, false, 0.0f), 0.0f));
    Check("aim: the gaze turned", Near(AimDeg(0.0f, 150.0f, true, 1.5707963f), 0.0f, 0.1f));
    // The target: Mushin's own pick, in front and within the flash's reach.
    tsv::mushin::Foe foes[3] = {{-120.0f, 0.0f}, {280.0f, 20.0f}, {120.0f, 160.0f}};
    float apart = 0.0f;
    Check("target: behind him and 53 deg aside do not count, 2.8 m is beyond a flash",
          tsv::mushin::PickDashTarget(foes, 3, true, 0.0f, ReachOf(900.0f, s), &apart) == -1);
    Check("target: a strong draw dashes to 2.8 m",
          tsv::mushin::PickDashTarget(foes, 3, true, 0.0f, ReachOf(1200.0f, s), &apart) == 1 &&
              Near(apart, 280.7f, 1.0f));
}

void TestDamage() {
    Check("damage: 8 times a 25 kills a 120", HitAmount(25.0f, 120.0f, 8.0f) > 120.0f);
    Check("damage: 4 times a 25 does 100", Near(HitAmount(25.0f, 300.0f, 4.0f), 100.0f));
    Check("damage: exactly his health is raised past it", HitAmount(25.0f, 100.0f, 4.0f) > 100.0f);
    Check("damage: never negative or NaN",
          HitAmount(NAN, 100.0f, 4.0f) == 0.0f && HitAmount(-5.0f, 100.0f, 4.0f) == 0.0f);
    Check("damage: a brute takes it all but lives", Near(HitAmount(25.0f, 600.0f, 8.0f), 200.0f));
    // The cut's speed for the dismemberment (DamagePower.h kCutFirm 2500).
    Check("cut: a perfect one is firm", Near(CutSpeed(true, 900.0f, 1300.0f, 2500.0f), 2500.0f));
    Check("cut: a perfect one keeps a faster tip", Near(CutSpeed(true, 3200.0f, 1300.0f, 2500.0f), 3200.0f));
    Check("cut: a flash keeps the tip", Near(CutSpeed(false, 1800.0f, 1000.0f, 2500.0f), 1800.0f));
    Check("cut: no tip: twice the hand", Near(CutSpeed(false, -1.0f, 1000.0f, 2500.0f), 2000.0f));
}

void TestHitch() {
    Check("hitch: slow at once", Near(HitchScale(0, 200, 0.25f), 0.25f));
    Check("hitch: slow through most of it", Near(HitchScale(110, 200, 0.25f), 0.25f));
    Check("hitch: half way back at the end", Near(HitchScale(150, 200, 0.25f), 0.625f));
    Check("hitch: over", Near(HitchScale(200, 200, 0.25f), 1.0f));
    Check("hitch: long over", Near(HitchScale(100000, 200, 0.25f), 1.0f));
    Check("hitch: slow 1 is none", Near(HitchScale(10, 200, 1.0f), 1.0f));
    // The focus slot's third owner: never over the standoff or Mushin.
    using tsv::mushin::Arbitrate;
    using tsv::mushin::Owner;
    Check("slot: the hitch alone", Arbitrate(1.0f, 1.0f, 0.25f).owner == Owner::Iai &&
                                       Near(Arbitrate(1.0f, 1.0f, 0.25f).scale, 0.25f));
    Check("slot: Mushin over the hitch", Arbitrate(1.0f, 0.1f, 0.25f).owner == Owner::Mushin &&
                                             Near(Arbitrate(1.0f, 0.1f, 0.25f).scale, 0.1f));
    Check("slot: the standoff over all", Arbitrate(0.3f, 0.1f, 0.25f).owner == Owner::Standoff);
    Check("slot: nobody", Arbitrate(1.0f, 1.0f, 1.0f).owner == Owner::None);
    Check("slot: the old two-way call", Arbitrate(1.0f, 0.1f).owner == Owner::Mushin);
}

void TestWords() {
    char out[64];
    DescribeExit(1340.0f, 62.0f, out, sizeof(out));
    Check("log: the exit's words", std::strcmp(out, "exit 1340 cm/s, across 62 deg") == 0);
    Check("log: the hands", std::strcmp(HandName(1, false), "the right hand") == 0 &&
                                std::strcmp(HandName(0, true), "the left hand (a reverse draw)") == 0);
    Check("log: the name", std::strcmp(kName, "iai") == 0);
}

}  // namespace

int main() {
    TestSettings();
    TestAcross();
    TestExit();
    TestGate();
    TestGrade();
    TestDamage();
    TestHitch();
    TestWords();
    std::printf("iai_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
