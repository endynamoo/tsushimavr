// Offline checks for the relief director (src/game/Reinforce.h, docs/MACRO-LOOP.md 3.2 and 8):
// reinforce.txt's words; no alarm, no relief; the clock (delay - heat/2, at least 25 s, the Swift
// perk); the wave sizes by fort, party and heat; at most per_wave and most; waves that wait while
// the alarm is down or the heat is cold; the sources a) b) c) in order; the far side; the verdicts
// Unseen, Swift and Unbroken; relief arriving with its first member in the world, never on a timer;
// the level-2 arrival alarm (Normal); the alarm held steady (HoldAlarm: bout 407's flaps); the spawn system's Relief caller, which answers to the cap and
// the budget but not the frame-rate guard; and two whole attempts, a stealth clear and a loud assault.
//   build\bin\reinforce_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/Heat.h"
#include "game/Reinforce.h"
#include "game/SpawnSystem.h"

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

using namespace tsv::reinforce;
namespace heat = tsv::heat;
namespace ss = tsv::spawnsys;

void TestParse() {
    int bad = -1;
    Settings s = Parse("", false, &bad);
    Check("parse: no file is off", !s.on && bad == 0);
    s = Parse("", true, &bad);
    Check("parse: an empty file is on with the defaults",
          s.on && !s.probe && Near(s.delayS, 60.0f) && Near(s.leastS, 25.0f) && Near(s.gapS, 40.0f) &&
              Near(s.gapHeat, 30.0f) && Near(s.startHeat, 50.0f) && s.perWave == 8 && s.most == 20 &&
              Near(s.heldM, 300.0f) && Near(s.farNearM, 60.0f) && Near(s.farM, 150.0f) && Near(s.fallM, 80.0f) &&
              s.pull && s.add && s.farOn && s.bodies && !s.banner && bad == 0);
    s = Parse("banner", true, &bad);
    Check("parse: banner shows the director's own fall banner too (the territory shows one)", s.banner && bad == 0);
    s = Parse("off", true, &bad);
    Check("parse: off", !s.on);
    s = Parse("PROBE delay 90 least 10 gap 20 # a comment: gap 99\nper_wave 5 most 12 held 200 far_near 50 far 120 "
              "no_pull no_add no_far no_bodies no_banner gap_heat 20 start_heat 40 arrive 5 fall 60",
              true, &bad);
    Check("parse: the words", s.on && s.probe && Near(s.delayS, 90.0f) && Near(s.leastS, 10.0f) && Near(s.gapS, 20.0f) &&
                                  s.perWave == 5 && s.most == 12 && Near(s.heldM, 200.0f) && Near(s.farNearM, 50.0f) &&
                                  Near(s.farM, 120.0f) && !s.pull && !s.add && !s.farOn && !s.bodies && !s.banner &&
                                  Near(s.gapHeat, 20.0f) && Near(s.startHeat, 40.0f) && Near(s.arriveS, 5.0f) &&
                                  Near(s.fallM, 60.0f) && bad == 0);
    s = Parse("per_wave 999 most 0 delay 1 heat spotted 20 heat cool 4", true, &bad);
    Check("parse: clamped", s.perWave == kMostPerWave && s.most == 1 && Near(s.delayS, 5.0f) && bad == 0);
    Check("parse: heat weights", Near(s.weights.spotted, 20.0f) && Near(s.weights.coolPerS, 4.0f));
    s = Parse("delay soon heat nothing 3 wobble", true, &bad);
    Check("parse: bad words counted", s.on && bad == 3 && Near(s.delayS, 60.0f));
    s = Parse("far_near 200 far 100", true, &bad);
    Check("parse: the far band kept in order", s.farNearM <= s.farM);
}

void TestSizes() {
    Settings s = Parse("", true);
    Check("delay: 60 - heat/2", Near(FirstDelayS(0.0f, 0.0f, s), 60.0f) && Near(FirstDelayS(42.0f, 0.0f, s), 39.0f));
    Check("delay: at least 25", Near(FirstDelayS(100.0f, 0.0f, s), 25.0f) && Near(FirstDelayS(80.0f, 0.0f, s), 25.0f));
    Check("delay: the Swift perk adds", Near(FirstDelayS(100.0f, 8.0f, s), 33.0f) && Near(FirstDelayS(0.0f, 500.0f, s), 120.0f));
    Check("waves: 1 + fort", MaxWaves(0) == 1 && MaxWaves(1) == 2 && MaxWaves(3) == 4 && MaxWaves(9) == 4 && MaxWaves(-2) == 1);
    // 2 + fort + ceil(pw/2) + floor(heat/25).
    Check("size: fort 0, no party, heat 0", WaveSize(0, 0, 0.0f, s, 0) == 2);
    Check("size: fort 1, heat 46", WaveSize(1, 0, 46.0f, s, 0) == 4);
    Check("size: party 3 adds 2", WaveSize(0, 3, 0.0f, s, 0) == 4);
    Check("size: two Legends (weight 4) add 2", WaveSize(0, 4, 0.0f, s, 0) == 4);
    Check("size: a stronghold, a full party, full heat: per_wave", WaveSize(3, 8, 100.0f, s, 0) == 8);
    Check("size: what is left of most", WaveSize(3, 8, 100.0f, s, 17) == 3 && WaveSize(0, 0, 0.0f, s, 20) == 0 &&
                                           WaveSize(0, 0, 0.0f, s, 30) == 0);
    Check("arrival: level 2 only Normal (stealth stays)", ArrivalAlarm(2) == 1);
    Check("arrival: level 3 Alarmed", ArrivalAlarm(3) == kAlarmed);
    Check("arrival: below 2 nothing", ArrivalAlarm(0) == -1 && ArrivalAlarm(1) == -1);
}

Attempt Fresh(uint64_t id = 7) {
    Attempt a;
    a.id = id;
    a.active = true;
    return a;
}

Obs At(uint64_t ms, int alarm, float heatNow, int fort = 0, int party = 0) {
    Obs o;
    o.nowMs = ms;
    o.alarm = alarm;
    o.heat = heatNow;
    o.fort = fort;
    o.partyWeight = party;
    return o;
}

void TestNoAlarmNoRelief() {
    const Settings s = Parse("", true);
    Attempt a = Fresh();
    int acts = 0;
    for (uint64_t t = 0; t <= 600000; t += 250) {
        const Decision d = Tick(a, At(t, t < 300000 ? 0 : 1, 40.0f, 3, 6), s);
        acts += d.act != Act::None ? 1 : 0;
    }
    Check("no alarm: ten minutes, a stronghold, a party, heat 40: nothing", acts == 0 && !a.clock && a.waves == 0);
    Attempt idle;
    Check("no alarm: an inactive attempt does nothing", Tick(idle, At(0, 3, 100.0f), s).act == Act::None);
    // Heat alone starts the clock, but the wave still waits for the alarm.
    Attempt h = Fresh();
    Decision d = Tick(h, At(1000, 1, 55.0f), s);
    Check("heat: start_heat starts the clock", d.act == Act::StartClock && h.clock && Near(d.delayS, 32.5f) &&
                                                   std::strstr(d.why, "heat") != nullptr);
    d = Tick(h, At(1000 + 32500, 1, 55.0f), s);
    Check("heat: the due wave waits for the alarm", d.act == Act::Held && h.waves == 0 &&
                                                        std::strstr(d.why, "no alarm, no relief") != nullptr);
    d = Tick(h, At(1000 + 33000, 1, 55.0f), s);
    Check("heat: said once", d.act == Act::None);
    d = Tick(h, At(1000 + 40000, 2, 55.0f), s);
    Check("heat: the alarm up, the wave goes", d.act == Act::Wave && d.wave == 1 && d.size == 2 + 0 + 2 && !h.heldSaid);
}

void TestClock() {
    const Settings s = Parse("", true);
    Attempt a = Fresh();
    Decision d = Tick(a, At(5000, 2, 42.0f, 1), s);
    Check("clock: starts at the alarm", d.act == Act::StartClock && a.clockMs == 5000 && Near(d.delayS, 39.0f) &&
                                            a.nextWaveMs == 5000 + 39000);
    d = Tick(a, At(5000 + 38750, 2, 42.0f, 1), s);
    Check("clock: not before the delay", d.act == Act::None && a.waves == 0);
    d = Tick(a, At(5000 + 39000, 2, 46.0f, 1), s);
    Check("clock: wave 1 at the delay", d.act == Act::Wave && d.wave == 1 && d.size == 4 && a.sent == 4 &&
                                            a.firstWaveMs == 44000 && a.nextWaveMs == 44000 + 40000);
    d = Tick(a, At(84000, 3, 60.0f, 1), s);
    Check("clock: wave 2 a gap later", d.act == Act::Wave && d.wave == 2 && d.size == 5 && a.sent == 9);
    d = Tick(a, At(124000, 3, 60.0f, 1), s);
    Check("clock: fort 1: two waves, then no more", d.act == Act::Spent && a.waves == 2);
    d = Tick(a, At(200000, 3, 60.0f, 1), s);
    Check("clock: spent said once", d.act == Act::None);
    // Cold: after the first wave the heat fell under gap_heat: the next waits, then goes.
    Attempt c = Fresh();
    Tick(c, At(0, 2, 0.0f, 3), s);
    Tick(c, At(60000, 2, 10.0f, 3), s);
    Check("cold: the first wave goes whatever the heat", c.waves == 1);
    d = Tick(c, At(100000, 2, 20.0f, 3), s);
    Check("cold: the second waits under gap_heat", d.act == Act::Held && c.waves == 1 &&
                                                       std::strstr(d.why, "gap_heat") != nullptr);
    d = Tick(c, At(110000, 2, 35.0f, 3), s);
    Check("cold: heat back up, it goes", d.act == Act::Wave && d.wave == 2);
    // The attempt's most.
    Settings few = Parse("most 6", true);
    Attempt m = Fresh();
    Tick(m, At(0, 3, 100.0f, 3, 8), few);
    d = Tick(m, At(25000, 3, 100.0f, 3, 8), few);
    Check("most: the first wave cut to most", d.act == Act::Wave && d.size == 6 && m.sent == 6);
    d = Tick(m, At(65000, 3, 100.0f, 3, 8), few);
    Check("most: then no more", d.act == Act::Spent && m.waves == 1 && std::strstr(d.why, "most") != nullptr);
}

void TestSplit() {
    const Settings s = Parse("", true);
    const int held[] = {3, 0, 6, 2};
    Plan p = Split(5, held, 4, true, true, s);
    Check("split: a) whole places that fit, nearest first", p.pull[0] && !p.pull[1] && !p.pull[2] && p.pull[3] &&
                                                               p.pulled == 5 && p.places == 2 && p.add == 0 && p.fromFar == 0);
    p = Split(8, held, 4, true, true, s);
    Check("split: a) then b) for the rest", p.pulled == 3 + 2 && p.add == 3 && p.fromFar == 0);
    p = Split(8, held, 4, false, true, s);
    Check("split: no own roster: c)", p.add == 0 && p.fromFar == 3);
    p = Split(8, held, 4, false, false, s);
    Check("split: no donor: the rest has no source", p.pulled == 5 && p.add == 0 && p.fromFar == 0);
    p = Split(4, nullptr, 0, true, true, s);
    Check("split: no held place near: all b)", p.pulled == 0 && p.add == 4);
    Settings bodiless = Parse("no_bodies", true);
    p = Split(8, held, 4, true, true, bodiless);
    Check("split: no_bodies: the alarm pull only", p.pulled == 5 && p.add == 0 && p.fromFar == 0);
    Settings nopull = Parse("no_pull", true);
    p = Split(8, held, 4, true, true, nopull);
    Check("split: no_pull: all made", p.pulled == 0 && p.add == 8);
    const int many[] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
    p = Split(16, many, 10, true, false, s);
    Check("split: at most kMostHeld places read", p.places == kMostHeld && p.pulled == kMostHeld);
    Check("far side: away from the approach", AwaySide(-100.0f, 0.0f, 500.0f, 0.0f) && !AwaySide(100.0f, 50.0f, 500.0f, 0.0f));
    Check("far side: square to it counts", AwaySide(0.0f, 100.0f, 500.0f, 0.0f));
    Check("far side: an unknown approach takes any side", AwaySide(100.0f, 0.0f, 0.0f, 0.0f));
}

void TestVerdicts() {
    const Settings s = Parse("", true);
    Attempt a = Fresh();
    Verdict v = Judge(a, 60000, s);
    Check("verdict: a stealth clear: Unseen and Unbroken, not Swift (no alarm)", v.unseen && !v.swift && v.unbroken);
    a.clock = true;
    v = Judge(a, 60000, s);
    Check("verdict: alarmed, no wave sent: Swift", v.swift);
    a.firstWaveMs = 50000;
    Check("verdict: a wave sent, nobody appeared yet: Swift", Judge(a, 64999, s).swift);
    Check("verdict: long after the wave, still nobody appeared: Swift (no timer)", Judge(a, 600000, s).swift);
    a.arrivedMs = 70000;
    Check("verdict: fell before the first member appeared: Swift", Judge(a, 69999, s).swift);
    Check("verdict: fell once the first member appeared: not Swift", !Judge(a, 70000, s).swift);
    a.arrivedMs = 65000;
    a.spotted = 1;
    a.died = true;
    v = Judge(a, 70000, s);
    Check("verdict: spotted and died", !v.unseen && !v.unbroken && !v.swift);
    char b[64];
    Check("verdict: text", std::strcmp(VerdictText(Verdict{true, true, true}, b, sizeof(b)), "Unseen, Swift, Unbroken") == 0);
    Check("verdict: text of one", std::strcmp(VerdictText(Verdict{false, false, true}, b, sizeof(b)), "Unbroken") == 0);
    Check("verdict: none", VerdictText(Verdict{}, b, sizeof(b))[0] == 0);
}

void TestArrival() {
    const Settings s = Parse("", true);
    Attempt a = Fresh();
    a.active = true;
    a.clock = true;
    Check("arrival: nothing before a wave is sent", !NoteAppeared(a, 1, 30000) && a.arrivedMs == 0);
    a.firstWaveMs = 40000;
    Check("arrival: none appeared, none noted", !NoteAppeared(a, 0, 55000) && a.arrivedMs == 0);
    Check("arrival: no arrival on the timer alone (old arrive 15 s long past)",
          a.arrivedMs == 0 && Judge(a, 40000 + 300000, s).swift);
    Check("arrival: the first member noted once", NoteAppeared(a, 2, 61000) && a.arrivedMs == 61000);
    Check("arrival: later members are not a second arrival", !NoteAppeared(a, 3, 70000) && a.arrivedMs == 61000);
    Check("arrival: Swift lost after it", !Judge(a, 61000, s).swift && Judge(a, 60999, s).swift);
    Attempt idle = Fresh();
    idle.active = false;
    idle.firstWaveMs = 40000;
    Check("arrival: an ended attempt notes nothing", !NoteAppeared(idle, 1, 50000) && idle.arrivedMs == 0);
    // The place cleared before any relief appeared: no arrival, Swift stands.
    Attempt cleared = Fresh();
    cleared.active = true;
    cleared.clock = true;
    cleared.firstWaveMs = 40000;
    Check("arrival: cleared first: Swift", Judge(cleared, 90000, s).swift && cleared.arrivedMs == 0);
    // A wave filled by the alarm pull alone: nobody is made, so nothing ever appears. Its people arrive
    // when one of them stands at the place.
    const int eight[] = {8};
    const Plan pull = Split(8, eight, 1, true, true, s);
    Check("pulled: a wave of 8 from a held place of 8 makes nobody", pull.pulled == 8 && pull.add == 0 && pull.fromFar == 0);
    Attempt pulled = Fresh();
    pulled.active = true;
    pulled.clock = true;
    pulled.firstWaveMs = 40000;
    const uintptr_t garrison[] = {0x1000, 0x2000, 0x3000};  // 0x3000: the held place's too, partly here already
    PulledRosters p;
    Check("pulled: its rosters are followed, each once", p.Add(0xA000, garrison, 3) && p.Add(0xB000, garrison, 3) &&
                                                             !p.Add(0xA000, garrison, 3) && p.count == 2);
    Check("pulled: a roster with somebody here already is not", !p.Add(0x3000, garrison, 3) && !p.Add(0, garrison, 3) && p.count == 2);
    Check("pulled: still on the road: not arrived", !NoteAppeared(pulled, PulledHere(p, garrison, 3), 600000) &&
                                                        Judge(pulled, 600000, s).swift);
    const uintptr_t came[] = {0x1000, 0xB000};
    Check("pulled: the first of them at the place: arrived, once", NoteAppeared(pulled, PulledHere(p, came, 2), 610000) &&
                                                                       pulled.arrivedMs == 610000 &&
                                                                       !NoteAppeared(pulled, PulledHere(p, came, 2), 620000));
    Check("pulled: Swift lost from then", !Judge(pulled, 610000, s).swift && Judge(pulled, 609999, s).swift);
    PulledRosters full;
    int added = 0;
    for (uintptr_t r = 1; r <= 40; ++r) added += full.Add(r * 0x1000, nullptr, 0) ? 1 : 0;
    Check("pulled: no more than its table holds", added == PulledRosters::kMost && full.count == PulledRosters::kMost);
}

void TestCaller() {
    Check("caller: relief is named", std::strcmp(ss::CallerName(ss::Caller::Relief), "relief") == 0);
    const ss::Policy p = ss::PolicyOf(ss::Caller::Relief);
    Check("caller: relief answers to the cap and the budget, not the frame-rate guard", p.cap && !p.fps && p.budget);
    ss::Budget empty;
    while (empty.Take()) {
    }
    Check("caller: refused at the cap", ss::Admit(ss::Caller::Relief, 10, 10, true, ss::Budget{}, false) == ss::Refusal::Cap);
    Check("caller: admitted under the frame-rate guard (like the fortress)",
          ss::Admit(ss::Caller::Relief, 0, 10, false, ss::Budget{}, false) == ss::Refusal::None);
    Check("caller: under the guard and at the cap: still refused at the cap",
          ss::Admit(ss::Caller::Relief, 48, 48, false, ss::Budget{}, false) == ss::Refusal::Cap);
    Check("caller: under the guard with the budget spent: still refused by the budget",
          ss::Admit(ss::Caller::Relief, 0, 48, false, empty, false) == ss::Refusal::Budget);
    Check("caller: the other background callers keep the guard",
          ss::Admit(ss::Caller::Groups, 0, 48, false, ss::Budget{}, false) == ss::Refusal::Fps);
    Check("caller: refused with the budget spent", ss::Admit(ss::Caller::Relief, 0, 10, true, empty, false) == ss::Refusal::Budget);
    Check("caller: admitted otherwise", ss::Admit(ss::Caller::Relief, 0, 10, true, ss::Budget{}, false) == ss::Refusal::None);
    Check("caller: its people appear out of view", ss::MustHide(ss::Caller::Relief, ss::Faction::Mongol));
    Check("caller: the last before Count", static_cast<int>(ss::Caller::Relief) + 1 == ss::kCallers);
}

// Two whole attempts on a fort-1 camp, heat and director together, four steps a second.
struct Sim {
    Settings s = Parse("", true);
    Attempt a = Fresh();
    float h = 0.0f;
    int alarm = 0;
    int waves = 0, relief = 0;
    uint64_t t = 0;
    uint64_t appearAt = 0;  // the first wave's first member appears 10 s after it was sent
    void Step(const heat::Inputs& extra, int alarmNow) {
        heat::Inputs in = extra;
        in.dtS = 0.25f;
        in.alarmFrom = alarmNow != alarm ? alarm : -1;
        in.alarmTo = alarmNow != alarm ? alarmNow : -1;
        in.alarm = alarmNow;
        alarm = alarmNow;
        a.spotted += in.spotted;
        h = heat::Step(h, in, s.weights).after;
        const Decision d = Tick(a, At(t, alarm, h, 1), s);
        if (d.act == Act::Wave) {
            ++waves;
            relief += d.size;
            if (!appearAt) appearAt = t + 10000;
        }
        if (appearAt && t >= appearAt) NoteAppeared(a, 1, t);
        t += 250;
    }
};

void TestStealthClear() {
    Sim sim;
    // Three minutes creeping through, two meters past half (nobody spotted), four assassinations
    // (quiet kills add nothing), the alarm never up.
    for (int i = 0; i < 720; ++i) {
        heat::Inputs in;
        in.inside = true;
        in.halves = (i == 100 || i == 400) ? 1 : 0;
        in.filling = i >= 95 && i <= 105;
        sim.Step(in, i < 360 ? 0 : 1);
    }
    const Verdict v = Judge(sim.a, sim.t, sim.s);
    Check("stealth: no relief at all", sim.waves == 0 && sim.relief == 0 && !sim.a.clock);
    Check("stealth: the heat stayed low and cooled", sim.h < 1.0f && sim.a.peakHeat < 10.0f);
    Check("stealth: Unseen and Unbroken", v.unseen && v.unbroken && !v.swift);
}

void TestLoudAssault() {
    Sim sim;
    // Spotted at once, the alarm up a second later, running and open kills; then critical.
    for (int i = 0; i < 4 * 150; ++i) {
        heat::Inputs in;
        in.inside = true;
        in.gait = heat::Gait::Run;
        in.filling = true;
        in.spotted = i == 0 ? 1 : 0;
        in.openKills = (i % 40 == 20) ? 1 : 0;
        sim.Step(in, i < 4 ? 1 : (i < 160 ? 2 : 3));
    }
    const Verdict v = Judge(sim.a, sim.t, sim.s);
    Check("loud: the clock started at the alarm", sim.a.clock && sim.a.clockMs == 1000);
    Check("loud: fort 1: two waves within two and a half minutes", sim.waves == 2 && sim.a.waves == 2);
    Check("loud: relief within the attempt's most", sim.relief >= 8 && sim.relief <= sim.s.most);
    Check("loud: the heat ran high", sim.h >= 80.0f);
    Check("loud: neither Unseen nor Swift", !v.unseen && !v.swift && v.unbroken);
    // The same place falling before the first relief arrives: Swift.
    Sim fast;
    for (int i = 0; i < 4 * 30; ++i) {
        heat::Inputs in;
        in.spotted = i == 0 ? 1 : 0;
        in.filling = true;
        fast.Step(in, 2);
    }
    Check("loud: a fall inside half a minute of the alarm is Swift", fast.waves == 0 && Judge(fast.a, fast.t, fast.s).swift);
}


// The alarm held steady (HoldAlarm): bout 407's flap (1 -> 2 for one 0.5 s read, then 1) adds no
// heat and starts no clock; a real alarm counts after 1.5 s; lowering waits 5 s, an unknown read 10 s.
void TestAlarmHold() {
    // Reads every 0.5 s from t = 500 ms; returns the step at each read.
    AlarmHold h;
    uint64_t t = 500;
    AlarmStep st = HoldAlarm(h, 1, t);
    Check("hold: the first read under Alarmed counts at once", st.changed && st.from == -1 && st.to == 1 && h.held == 1);
    st = HoldAlarm(h, 2, t += 500);
    Check("hold: a read of 2 waits", !st.changed && st.waits && h.held == 1);
    st = HoldAlarm(h, 1, t += 500);
    Check("hold: bout 407's flap (2 for one read) is dropped", !st.changed && st.dropped && st.flapLevel == 2 &&
                                                                    st.flapMs == 500 && h.held == 1);
    // The flap through the director: no heat, no clock.
    {
        AlarmHold hh;
        Attempt a;
        a.id = 1;
        a.active = true;
        Settings s = Parse("on\n", true);
        float heatNow = 0.0f;
        bool clock = false;
        const int reads[] = {1, 2, 1, 1, 2, 1, 1, 1};
        uint64_t now = 500;
        for (int r : reads) {
            const AlarmStep x = HoldAlarm(hh, r, now);
            heat::Inputs in;
            in.dtS = 0.5f;
            if (x.changed) {
                in.alarmFrom = x.from;
                in.alarmTo = x.to;
            }
            in.alarm = hh.held;
            heatNow = heat::Step(heatNow, in, heat::Weights{}, heat::Perks{}).after;
            Obs o;
            o.alarm = hh.held;
            o.heat = heatNow;
            o.fort = 3;
            o.nowMs = now;
            if (Tick(a, o, s).act == Act::StartClock) clock = true;
            now += 500;
        }
        Check("hold: two flaps add no heat", heatNow < 0.5f);
        Check("hold: two flaps start no relief clock", !clock && !a.clock);
    }
    // A real alarm: 2 held for 1.5 s (four reads) counts, once.
    AlarmHold r;
    t = 500;
    HoldAlarm(r, 1, t);
    int changes = 0;
    for (int i = 0; i < 3; ++i) changes += HoldAlarm(r, 2, t += 500).changed ? 1 : 0;
    Check("hold: 2 for 1.0 s does not count yet", changes == 0 && r.held == 1);
    st = HoldAlarm(r, 2, t += 500);
    Check("hold: 2 for 1.5 s counts (1 -> 2)", st.changed && st.from == 1 && st.to == 2 && r.held == 2);
    // A rise through 3 then 2 counts the lowest level read while it held.
    AlarmHold m;
    HoldAlarm(m, 1, 500);
    HoldAlarm(m, 3, 1000);
    HoldAlarm(m, 2, 1500);
    HoldAlarm(m, 3, 2000);
    st = HoldAlarm(m, 3, 2500);
    Check("hold: 3, 2, 3, 3 counts 2 (the lowest while it held)", st.changed && st.to == 2 && m.held == 2);
    // Lowering: one read of 1 does not calm it; 5 s of 1 does.
    t = 2500;
    st = HoldAlarm(m, 1, t += 500);
    Check("hold: one read of 1 does not lower it", !st.changed && st.waits && m.held == 2);
    st = HoldAlarm(m, 2, t += 500);
    Check("hold: back to 2: the lowering is dropped", st.dropped && st.flapLevel == 1 && m.held == 2);
    const uint64_t downAt = t + 500;
    t = downAt;
    HoldAlarm(m, 1, t);
    while (t < downAt + 4500) {
        st = HoldAlarm(m, 1, t += 500);
        Check("hold: 1 for under 5 s keeps it alarmed", !st.changed && m.held == 2);
    }
    st = HoldAlarm(m, 1, t += 500);
    Check("hold: 1 for 5 s lowers it (2 -> 1)", st.changed && st.from == 2 && st.to == 1 && m.held == 1);
    // Unknown (-1, nobody near read): 10 s, not 5; bout 407's 3 -> -1 -> 3.
    AlarmHold u;
    HoldAlarm(u, 3, 500);
    t = 500;
    for (int i = 0; i < 3; ++i) HoldAlarm(u, 3, t += 500);
    Check("hold: a first read of 3 counts after 1.5 s", u.held == 3);
    const uint64_t goneAt = t + 500;
    t = goneAt;
    HoldAlarm(u, -1, t);
    while (t < goneAt + 9500) HoldAlarm(u, -1, t += 500);
    Check("hold: -1 for under 10 s keeps it critical", u.held == 3);
    st = HoldAlarm(u, -1, t += 500);
    Check("hold: -1 for 10 s lowers it (3 -> -1)", st.changed && st.to == -1 && u.held == -1);
    // A lowering that reads 1 then -1 counts the highest (1), after 5 s.
    AlarmHold d;
    HoldAlarm(d, 2, 500);
    HoldAlarm(d, 2, 1000);
    HoldAlarm(d, 2, 1500);
    HoldAlarm(d, 2, 2000);
    Check("hold: (setup) 2 counts", d.held == 2);
    HoldAlarm(d, 1, 2500);
    HoldAlarm(d, -1, 3000);
    st = HoldAlarm(d, -1, 7500);
    Check("hold: 1 then -1 for 5 s lowers to 1 (the highest while it held)", st.changed && st.to == 1);
    // Under Alarmed nothing waits: -1 -> 0 -> 1 at once; a waiting rise cut by a 0 is a flap.
    AlarmHold q;
    HoldAlarm(q, -1, 500);
    st = HoldAlarm(q, 0, 1000);
    Check("hold: -1 -> 0 at once", st.changed && q.held == 0);
    HoldAlarm(q, 2, 1500);
    st = HoldAlarm(q, 1, 2000);
    Check("hold: 0, 2, 1: the 2 is a flap and 1 counts at once", st.dropped && st.flapLevel == 2 && st.changed &&
                                                                     st.to == 1 && q.held == 1);
}

}  // namespace

// One held alarm per place, shared (AlarmHold.h PlaceAlarm): the director at 0.5 s and the territory
// at 1.5 s read the same state.
void TestPlaceAlarm() {
    using tsv::alarmhold::PlaceAlarm;
    {
        PlaceAlarm p;
        Check("place: nothing known, a read due", p.Held() == -1 && !p.known && p.ReadDue(500));
        p.Note(1, 500);
        Check("place: normal counts at once", p.known && p.Held() == 1 && !p.ReadDue(800) && p.ReadDue(900));
        p.Note(2, 1000);
        p.Note(1, 1500);
        Check("place: bout 407's blip does not count, once a flap", p.Held() == 1 && p.flaps == 1 && p.flapLevel == 2 &&
                                                                        p.flapMs == 500);
    }
    {
        PlaceAlarm p;  // the first read after a load is up
        p.Note(2, 500);
        Check("place: a first read up is not known yet", !p.known && p.Held() == -1);
        p.Note(1, 1000);
        Check("place: and back down: normal", p.known && p.Held() == 1 && p.flaps == 1);
        PlaceAlarm q;
        for (uint64_t t = 500; t <= 2000; t += 500) q.Note(3, t);
        Check("place: a first read up that holds", q.known && q.Held() == 3 && q.flaps == 0);
    }
    {
        PlaceAlarm p;  // the territory alone: a read each 1.5 s
        p.Note(1, 1500);
        p.Note(2, 3000);
        Check("place: slow reads: not on the first", p.Held() == 1);
        p.Note(2, 4500);
        Check("place: slow reads: on the second", p.Held() == 2);
    }
    {
        PlaceAlarm p;  // nobody asked for a while
        p.Note(1, 1000);
        p.Note(2, 1500);
        p.Note(2, 6000);
        Check("place: a gap is not time held", p.Held() == 1);
        p.Note(2, 7500);
        Check("place: held after the gap", p.Held() == 2);
        p.Note(1, 60000);
        Check("place: long unread: what is read now", p.known && p.Held() == 1);
        p.Note(2, 90000);
        Check("place: long unread and up: has to hold", !p.known && p.Held() == -1);
    }
}

int main() {
    TestParse();
    TestSizes();
    TestNoAlarmNoRelief();
    TestClock();
    TestSplit();
    TestVerdicts();
    TestArrival();
    TestCaller();
    TestStealthClear();
    TestLoudAssault();
    TestAlarmHold();
    TestPlaceAlarm();
    std::printf("reinforce_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
