// Offline checks for the parry kick (src/game/ParryKick.h): parry_kick.txt, the machine (armed
// by a perfect arm parry, the window, the swing, the target, once per parry, busy), the rank
// table, and the kick's hit through the hand weapon's strike path.
//
//   build\bin\parry_kick_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/ParryKick.h"
#include "game/Unarmed.h"

using namespace tsv;
namespace pk = tsv::parrykick;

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

bool Near(float a, float b, float within = 1.0e-3f) { return std::fabs(a - b) <= within; }

void TestParse() {
    const pk::Settings none = pk::Parse(false, "probe ask");
    Check("parse: off without the file", none.mode == pk::Mode::Off && !none.ask);
    const pk::Settings plain = pk::Parse(true, "");
    Check("parse: the file alone is the mod's kick", plain.mode == pk::Mode::Kick && !plain.ask);
    Check("parse: the defaults", plain.windowMs == 1200 && plain.afterMs == 120 && Near(plain.swing, 700.0f) &&
                                     Near(plain.cone, 60.0f) && Near(plain.reach, 250.0f) &&
                                     Near(plain.damage, 2.0f) && Near(plain.launch, 400.0f) &&
                                     Near(plain.launchTime, 0.5f) && plain.key == 0xC558A7367555F00Aull);
    Check("parse: probe logs only", pk::Parse(true, "Probe").mode == pk::Mode::Probe);
    Check("parse: probe ask", pk::Parse(true, "probe\nask").ask);
    Check("parse: ask only with probe", !pk::Parse(true, "ask").ask);
    Check("parse: off wins", pk::Parse(true, "probe off").mode == pk::Mode::Off);
    const pk::Settings w = pk::Parse(true, "window 2000, after 200 swing 500 cone 45 reach 3 damage 1.5 "
                                           "launch 6 0.8 key 098942A18D703A96");
    Check("parse: the words", w.windowMs == 2000 && w.afterMs == 200 && Near(w.swing, 500.0f) &&
                                  Near(w.cone, 45.0f) && Near(w.reach, 300.0f) && Near(w.damage, 1.5f) &&
                                  Near(w.launch, 600.0f) && Near(w.launchTime, 0.8f) &&
                                  w.key == 0x098942A18D703A96ull);
    const pk::Settings bad = pk::Parse(true, "window 50 swing 9000 reach 20 launch 99 key zz cone 1");
    Check("parse: out of range keeps the default", bad.windowMs == 1200 && Near(bad.swing, 700.0f) &&
                                                       Near(bad.reach, 250.0f) && Near(bad.launch, 400.0f) &&
                                                       bad.key == pk::kTyphoonKick && Near(bad.cone, 60.0f));
    Check("parse: after below the window", pk::Parse(true, "window 300 after 500").afterMs == 0);
    Check("parse: equality", pk::Parse(true, "") == pk::Parse(true, "") &&
                                 pk::Parse(true, "") != pk::Parse(true, "probe"));
}

pk::Parry ParryAt(uint32_t number, uint64_t at, uint64_t owner = 0xABC) {
    pk::Parry p;
    p.number = number;
    p.owner = owner;
    p.arm = 0;
    p.atMs = at;
    return p;
}

pk::Swing SwingOf(float speed, float x, float y, float z = 0.0f) {
    pk::Swing s;
    s.known = true;
    s.arm = 1;
    s.speed = speed;
    s.way[0] = x;
    s.way[1] = y;
    s.way[2] = z;
    return s;
}

pk::Target InFront(float x = 150.0f, float y = 0.0f) {
    pk::Target t;
    t.strikable = true;
    t.toHim[0] = x;
    t.toHim[1] = y;
    return t;
}

void TestMachine() {
    const pk::Settings s = pk::Parse(true, "");
    const float forward[2] = {1.0f, 0.0f};
    const pk::Swing kick = SwingOf(800.0f, 800.0f, 0.0f);
    pk::Machine m;
    Check("machine: idle with nothing armed", m.Step(1000, kick, InFront(), forward, false, s) == pk::Why::Idle);
    Check("machine: no number, no arm", !m.Arm(ParryAt(0, 1000), 1000, s));
    Check("machine: an old parry does not arm", !m.Arm(ParryAt(1, 1000), 3000, s) && !m.armed());
    Check("machine: a perfect parry arms", m.Arm(ParryAt(2, 1000), 1010, s) && m.armed());
    Check("machine: the same parry does not arm again", !m.Arm(ParryAt(2, 1000), 1020, s));
    Check("machine: too soon (the parry's follow-through)",
          m.Step(1100, kick, InFront(), forward, false, s) == pk::Why::TooSoon);
    Check("machine: busy", m.Step(1200, kick, InFront(), forward, true, s) == pk::Why::Busy && m.armed());
    Check("machine: too slow, waiting", m.Step(1200, SwingOf(600.0f, 600, 0), InFront(), forward, false, s) ==
                                            pk::Why::Waiting);
    pk::Swing unknown;
    Check("machine: no swing known, waiting", m.Step(1200, unknown, InFront(), forward, false, s) == pk::Why::Waiting);
    pk::Target dead = InFront();
    dead.strikable = false;
    Check("machine: he is gone, the window stays", m.Step(1200, kick, dead, forward, false, s) == pk::Why::Gone &&
                                                       m.armed());
    Check("machine: too far", m.Step(1200, kick, InFront(300.0f), forward, false, s) == pk::Why::TooFar);
    Check("machine: not in front", m.Step(1200, kick, InFront(0.0f, 150.0f), forward, false, s) ==
                                       pk::Why::NotInFront);
    Check("machine: in front within 60 degrees",
          m.Step(1200, SwingOf(800.0f, 0, 0, 0), InFront(100.0f, 150.0f), forward, false, s) == pk::Why::Kick);
    Check("machine: once per parry", !m.armed() &&
                                         m.Step(1210, kick, InFront(), forward, false, s) == pk::Why::Idle);
    m.Arm(ParryAt(3, 2000), 2000, s);
    Check("machine: the swing away from him", m.Step(2200, SwingOf(800.0f, -800, 0), InFront(), forward, false, s) ==
                                                  pk::Why::WrongWay);
    Check("machine: an uppercut (mostly up) counts by the facing",
          m.Step(2200, SwingOf(800.0f, -100, 0, 790), InFront(), forward, false, s) == pk::Why::Kick);
    m.Arm(ParryAt(4, 3000), 3000, s);
    Check("machine: a kick toward him", m.Step(3500, kick, InFront(), forward, false, s) == pk::Why::Kick);
    m.Arm(ParryAt(5, 4000), 4000, s);
    Check("machine: the window runs out", m.Step(5201, kick, InFront(), forward, false, s) == pk::Why::Expired &&
                                              !m.armed());
    m.Arm(ParryAt(6, 6000), 6000, s);
    const float unknownFacing[2] = {0.0f, 0.0f};
    Check("machine: a facing not known is not in front",
          m.Step(6200, kick, InFront(), unknownFacing, false, s) == pk::Why::NotInFront);
    Check("machine: on top of him, any way", m.Step(6200, SwingOf(800.0f, -800, 0), InFront(0.5f, 0.0f),
                                                    unknownFacing, false, s) == pk::Why::Kick);
    m.Arm(ParryAt(7, 7000), 7000, s);
    m.Clear();
    Check("machine: cleared", !m.armed() && m.Step(7200, kick, InFront(), forward, false, s) == pk::Why::Idle);
    Check("machine: a new parry arms a new kick", m.Arm(ParryAt(8, 8000), 8000, s) && m.parry().number == 8 &&
                                                      m.parry().owner == 0xABC);
    Check("why: names", std::string(pk::WhyName(pk::Why::Kick)) == "KICK" &&
                            std::string(pk::ModeName(pk::Mode::Probe)) == "PROBE (logs only)");
    Check("angle: flat", Near(pk::FlatAngle(forward, InFront(0.0f, 10.0f).toHim), 90.0f, 0.01f) &&
                             std::isnan(pk::FlatAngle(forward, unknownFacing)));
}

void TestEffects() {
    const pk::Effect normal = pk::EffectFor(eliteboss::Rank::Normal);
    const pk::Effect elite = pk::EffectFor(eliteboss::Rank::Elite);
    const pk::Effect boss = pk::EffectFor(eliteboss::Rank::Boss);
    Check("effect: a normal enemy is stunned and launched in full",
          normal.reaction == 3 && !normal.guardBreak && !normal.stagger && Near(normal.launchShare, 1.0f));
    Check("effect: an elite's guard is broken, half the launch",
          elite.reaction == 1 && elite.guardBreak && Near(elite.launchShare, 0.5f));
    Check("effect: a boss staggers, no launch", boss.reaction == pk::kReactionNone && boss.stagger &&
                                                    boss.launchShare == 0.0f && !boss.guardBreak);
    // The hit: the bare hands' hardest punch to the body, twice: the katana's 25 x 0.5 x 1.5 x 2.
    const weapon::HandWeaponDef hands = unarmed::BareHands(unarmed::Parse(true, ""));
    const pk::Settings s = pk::Parse(true, "");
    Check("hit: twice the hardest punch", Near(pk::KickAmount(hands, 25.0f, s), 37.5f));
    Check("hit: the hardest punch is the strike path's",
          Near(pk::KickAmount(hands, 25.0f, s),
               2.0f * weapon::StrikeAmount(hands.strikes[0], hands.speed, 25.0f, 5000.0f, false, NAN)));
    Check("hit: damage 0 does nothing", pk::KickAmount(hands, 25.0f, pk::Parse(true, "damage 0")) == 0.0f);
    // A gauntlet would kick through the same path (its armoured knuckles: 25 x 0.6 x 1.5 x 2).
    Check("hit: a gauntlet's kick", Near(pk::KickAmount(weapon::GauntletDef(), 25.0f, s), 45.0f));
    weapon::HandWeaponDef empty;
    Check("hit: no strike, no kick", pk::KickAmount(empty, 25.0f, s) == 0.0f);
}

}  // namespace

int main() {
    TestParse();
    TestMachine();
    TestEffects();
    std::printf("parry_kick_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
