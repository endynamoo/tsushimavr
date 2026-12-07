// Offline checks for the kill effects of Mushin's (and the standoff's) own dash hit (Mushin.h
// PlanKillEffects; the owner after bout 227: "I didn't notice any difference with
// dismemberment, gashes, or blood ... double check that the code is actually doing something"):
// a hit made goes to the real hit's effects as a firm cut along the dash, strong enough and
// across an upright body, so a killing strike may dismember; a failed one goes nowhere.
//
//   build\bin\mushin_kill_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/DamagePower.h"
#include "game/Dismember.h"
#include "game/Mushin.h"

using namespace tsv::mushin;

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

bool Near(float a, float b, float tolerance = 0.5f) { return std::fabs(a - b) < tolerance; }

void TestRoute() {
    const float way[2] = {300.0f, 400.0f};
    KillEffects k = PlanKillEffects(true, 100.0f, 150.0f, way, 800.0f);
    Check("route: a killing strike goes to the effects", k.route && k.kill);
    Check("route: at least the strike's cut speed", k.speed == kStrikeCutSpeed);
    Check("route: along the dash, on the ground",
          Near(k.move[0], 0.6f * kStrikeCutSpeed) && Near(k.move[1], 0.8f * kStrikeCutSpeed) &&
              k.move[2] == 0.0f);
    k = PlanKillEffects(true, 300.0f, 150.0f, way, 800.0f);
    Check("route: not a kill: the gash only", k.route && !k.kill);
    k = PlanKillEffects(false, 100.0f, 150.0f, way, 800.0f);
    Check("route: a failed hit goes nowhere", !k.route && !k.kill);
    k = PlanKillEffects(true, 100.0f, 150.0f, way, 6000.0f);
    Check("route: a faster swing counts", k.speed == 6000.0f);
    k = PlanKillEffects(true, 100.0f, 150.0f, way, NAN);
    Check("route: a tip not known: the strike's", k.speed == kStrikeCutSpeed);
    const float none[2] = {NAN, NAN};
    k = PlanKillEffects(true, 100.0f, 150.0f, none, 800.0f);
    Check("route: no way known: no motion, still routed",
          k.route && k.move[0] == 0.0f && k.move[1] == 0.0f);
    k = PlanKillEffects(true, 100.0f, 100.0f, way, 800.0f);
    Check("route: exactly his health kills", k.kill);
}

void TestStrongEnough() {
    using namespace tsv::damagepower;
    Swing s;
    s.speed = kStrikeCutSpeed;
    const float power = Power(Config(), s);
    Check("power: the strike's cut is over a firm one", power > 1.0f);
    Check("power: kStrikeCutSpeed past kCutFirm", kStrikeCutSpeed > kCutFirm);
    // dismember.txt's own test of the swing: a killing, firm cut across the limb.
    const float way[2] = {1000.0f, 0.0f};
    const KillEffects k = PlanKillEffects(true, 50.0f, 150.0f, way, 0.0f);
    tsv::dismember::Swing sw;
    sw.killed = k.kill;
    sw.thrust = false;
    sw.power = power;
    sw.across = 90.0f;  // a level cut across an upright body
    sw.acrossKnown = true;
    Check("power: dismember.txt's swing test passes",
          tsv::dismember::JudgeSwing(tsv::dismember::Config(), sw) == tsv::dismember::Why::Cut);
    sw.killed = false;
    Check("power: never without the kill",
          tsv::dismember::JudgeSwing(tsv::dismember::Config(), sw) != tsv::dismember::Why::Cut);
}

}  // namespace

int main() {
    TestRoute();
    TestStrongEnough();
    std::printf("mushin_kill_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
