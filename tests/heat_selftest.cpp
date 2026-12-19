// Offline checks for heat at a contested place (src/game/Heat.h, docs/MACRO-LOOP.md 3.1): each
// input's weight, quiet play adding nothing, the alarm's steps, the gait only inside, the party
// only while alarmed (and once at the alarm), the perks, the cooling rule and the clamp.
//   build\bin\heat_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/Heat.h"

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

bool Near(float a, float b) { return std::fabs(a - b) < 0.01f; }

using namespace tsv::heat;

const Weights kW;

void TestQuiet() {
    // A stealth tick: nothing noticed, no alarm, creeping: no heat, and the old heat cools.
    Inputs in;
    in.dtS = 0.25f;
    in.inside = true;
    in.alarm = 0;
    Result r = Step(0.0f, in, kW);
    Check("quiet: nothing adds nothing", Near(r.after, 0.0f) && r.why == 0);
    r = Step(10.0f, in, kW);
    Check("quiet: cools 2/s", Near(r.after, 9.5f) && (r.why & kCooling) && !r.Event());
    in.filling = true;
    r = Step(10.0f, in, kW);
    Check("quiet: no cooling while a meter fills", Near(r.after, 10.0f));
    in.filling = false;
    in.alarm = 2;
    r = Step(10.0f, in, kW);
    Check("quiet: no cooling while alarmed", Near(r.after, 10.0f));
    in.alarm = -1;
    r = Step(10.0f, in, kW);
    Check("quiet: an unread alarm cools", Near(r.after, 9.5f));
    in.alarm = 1;
    r = Step(0.3f, in, kW);
    Check("quiet: cools to 0, not under", Near(r.after, 0.0f) && Near(r.cooled, 0.3f));
}

void TestEvents() {
    Inputs in;
    in.dtS = 0.25f;
    in.alarm = 1;
    in.filling = true;
    in.spotted = 1;
    Result r = Step(12.0f, in, kW);
    Check("spotted: +12", Near(r.after, 24.0f) && (r.why & kSpotted) && r.Event());
    in.spotted = 0;
    in.halves = 2;
    r = Step(0.0f, in, kW);
    Check("half: +3 each", Near(r.after, 6.0f) && (r.why & kHalf));
    in.halves = 0;
    in.alarmFrom = 1;
    in.alarmTo = 2;
    in.alarm = 2;
    r = Step(0.0f, in, kW);
    Check("alarm: normal to alarmed +15", Near(r.after, 15.0f) && (r.why & kAlarmed) && !(r.why & kCritical));
    in.alarmFrom = 2;
    in.alarmTo = 3;
    in.alarm = 3;
    r = Step(0.0f, in, kW);
    Check("alarm: alarmed to critical +30", Near(r.after, 30.0f) && (r.why & kCritical) && !(r.why & kAlarmed));
    in.alarmFrom = 1;
    r = Step(0.0f, in, kW);
    Check("alarm: normal to critical +45", Near(r.after, 45.0f));
    in.alarmFrom = 3;
    in.alarmTo = 2;
    in.alarm = 2;
    r = Step(5.0f, in, kW);
    Check("alarm: a fall adds nothing", Near(r.after, 5.0f));
    in.alarmFrom = in.alarmTo = -1;
    in.openKills = 2;
    r = Step(0.0f, in, kW);
    Check("open kill: +4 each", Near(r.after, 8.0f) && (r.why & kOpenKill));
    in.openKills = 0;
    in.horns = 1;
    r = Step(0.0f, in, kW);
    Check("horn: +40", Near(r.after, 40.0f) && (r.why & kHorn));
}

void TestGait() {
    Inputs in;
    in.dtS = 1.0f;
    in.alarm = 2;  // no cooling
    in.gait = Gait::Run;
    Result r = Step(0.0f, in, kW);
    Check("gait: outside the place nothing", Near(r.after, 0.0f));
    in.inside = true;
    r = Step(0.0f, in, kW);
    Check("gait: a run inside +0.5/s", Near(r.after, 0.5f) && (r.why & kGait) && !r.Event());
    in.gait = Gait::Sprint;
    r = Step(0.0f, in, kW);
    Check("gait: a sprint inside +1/s", Near(r.after, 1.0f));
    in.gait = Gait::Quiet;
    r = Step(0.0f, in, kW);
    Check("gait: quiet nothing", Near(r.after, 0.0f));
}

void TestParty() {
    Inputs in;
    in.dtS = 1.0f;
    in.alarm = 1;
    in.filling = true;
    in.party.straw = 2;
    in.party.legends = 1;
    Result r = Step(0.0f, in, kW);
    Check("party: nothing while not alarmed", Near(r.after, 0.0f));
    in.alarm = 2;
    r = Step(0.0f, in, kW);
    Check("party: 2 straw + 1 legend = 4/s while alarmed", Near(r.after, 4.0f) && (r.why & kParty));
    in.alarmFrom = 1;
    in.alarmTo = 2;
    r = Step(0.0f, in, kW);
    Check("party: +5 per follower at the alarm (and the alarm's 15)", Near(r.after, 4.0f + 15.0f + 15.0f) &&
                                                                         (r.why & kPartyAtAlarm));
    Check("party: weight straw x1 legend x2", PartyWeight(in.party) == 4 && PartyWeight(Party{}) == 0 &&
                                                   PartyWeight(Party{-3, 0}) == 0);
    // Rally scales the party only; Muffled every input.
    Perks p;
    p.rally = 0.5f;
    in.alarmFrom = in.alarmTo = -1;
    r = Step(0.0f, in, kW, p);
    Check("rally: halves the party", Near(r.after, 2.0f));
    in.party = Party{};
    in.spotted = 1;
    r = Step(0.0f, in, kW, p);
    Check("rally: not the rest", Near(r.after, 12.0f));
    p = Perks{};
    p.muffled = 0.25f;
    r = Step(0.0f, in, kW, p);
    Check("muffled: scales the inputs", Near(r.after, 9.0f));
    p.muffled = 5.0f;
    r = Step(0.0f, in, kW, p);
    Check("muffled: at most 0.9", Near(r.after, 1.2f));
}

void TestClamp() {
    Inputs in;
    in.horns = 3;
    in.alarm = 3;
    Result r = Step(90.0f, in, kW);
    Check("clamp: at most 100", Near(r.after, kMost));
    r = Step(-50.0f, Inputs{}, kW);
    Check("clamp: never under 0", Near(r.after, 0.0f) && Near(r.before, 0.0f));
    r = Step(NAN, Inputs{}, kW);
    Check("clamp: NAN is 0", Near(r.after, 0.0f));
    in = Inputs{};
    in.dtS = 1000.0f;
    in.inside = true;
    in.gait = Gait::Sprint;
    in.alarm = 2;
    r = Step(0.0f, in, kW);
    Check("clamp: a long dt counts at most 5 s", Near(r.after, 5.0f));
}

void TestWords() {
    Weights w;
    Check("words: set spotted", SetWeight(&w, "spotted", 20.0f) && Near(w.spotted, 20.0f));
    Check("words: set cool", SetWeight(&w, "cool", 4.0f) && Near(w.coolPerS, 4.0f));
    Check("words: unknown refused", !SetWeight(&w, "spot", 1.0f) && !SetWeight(&w, "spottedx", 1.0f));
    Check("words: out of range refused", !SetWeight(&w, "horn", -1.0f) && !SetWeight(&w, "horn", 500.0f));
    char b[160];
    WhyText(kSpotted | kAlarmed | kCooling, b, sizeof(b));
    Check("words: why text", std::strcmp(b, "SPOTTED, the alarm up, cooling") == 0);
    char tiny[8];
    WhyText(kSpotted | kHorn, tiny, sizeof(tiny));
    Check("words: why text cut, ended", std::strlen(tiny) == 7);
}

}  // namespace

int main() {
    TestQuiet();
    TestEvents();
    TestGait();
    TestParty();
    TestClamp();
    TestWords();
    std::printf("heat_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
