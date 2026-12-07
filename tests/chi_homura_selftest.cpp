// Offline checks for Chi-Homura (src/game/ChiHomura.h): chi_homura.txt, the pose and the click,
// the refusals and their order, the burn's clock and its ends, the drain's arithmetic, the
// blade's points, the one-shots' timing, the probe's sorting and memory, and the library search.
//
//   build\bin\chi_homura_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

#include "game/ChiHomura.h"

using namespace tsv::chihomura;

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

void TestName() { Check("name: Chi-Homura, one constant", std::strcmp(kName, "Chi-Homura") == 0); }

void TestSettings() {
    Settings s = Parse(false, "");
    Check("settings: no file is ON (a development switch)", s.on);
    Check("settings: the defaults", s.timeMs == 12000 && Near(s.steal, 0.25f) &&
                                        s.cooldownMs == 30000 && Near(s.cost, 1.0f) &&
                                        s.sheatheEnds && s.blade.count == 0 && s.aura.count == 0 &&
                                        s.drain == kBloodShot && s.bladePoints == 3 &&
                                        Near(s.bladeFrom, 20.0f) && Near(s.bladeTo, 80.0f) &&
                                        s.bladeJoint == -1 && Near(s.auraUp, 90.0f) &&
                                        s.auraJoint == -1 && s.everyMs == 400 &&
                                        Near(s.fade, 0.4f) && !s.probe);
    s = Parse(true, "");
    Check("settings: an empty file is the defaults", s.on && s.timeMs == 12000);
    s = Parse(true, "OFF");
    Check("settings: off", !s.on);
    s = Parse(true, "time 20, steal 0.5\ncooldown 10 cost 2 sheathe 0 every 0.25 fade 1");
    Check("settings: the numbers", s.timeMs == 20000 && Near(s.steal, 0.5f) &&
                                       s.cooldownMs == 10000 && Near(s.cost, 2.0f) &&
                                       !s.sheatheEnds && s.everyMs == 250 && Near(s.fade, 1.0f));
    s = Parse(true, "time 0.2 steal 9 cooldown 9999 cost 50 every 0.001 fade 9");
    Check("settings: out of range keeps the defaults",
          s.timeMs == 12000 && Near(s.steal, 0.25f) && s.cooldownMs == 30000 &&
              Near(s.cost, 1.0f) && s.everyMs == 400 && Near(s.fade, 0.4f));
    s = Parse(true, "effect 0xAABBCCDD11223344 effect 5 aura 0x1234 drain 0x77");
    Check("settings: the IDs", s.blade.count == 2 && s.blade.id[0] == 0xAABBCCDD11223344ull &&
                                   s.blade.id[1] == 5 && s.aura.count == 1 &&
                                   s.aura.id[0] == 0x1234 && s.drain == 0x77);
    s = Parse(true, "effect 1 effect 2 effect 3 effect 4 effect 5 effect 0 effect zz");
    Check("settings: at most 4 blade IDs, none 0 or not hex", s.blade.count == 4 &&
                                                                 s.blade.id[3] == 4);
    s = Parse(true, "drain 0");
    Check("settings: drain 0 is none", s.drain == 0);
    s = Parse(true, "drain off");
    Check("settings: drain off is none", s.drain == 0);
    s = Parse(true, "blade points 5 blade from 10 blade to 95 blade joint 2 aura up 120 aura joint -1");
    Check("settings: the blade's and the aura's places",
          s.bladePoints == 5 && Near(s.bladeFrom, 10.0f) && Near(s.bladeTo, 95.0f) &&
              s.bladeJoint == 2 && Near(s.auraUp, 120.0f) && s.auraJoint == -1 &&
              s.aura.count == 0);
    s = Parse(true, "blade points 0 blade points 2.5 blade points 99 aura up 999");
    Check("settings: bad blade points and aura up keep the defaults",
          s.bladePoints == 3 && Near(s.auraUp, 90.0f));
    s = Parse(true, "probe");
    Check("settings: probe", s.probe && Near(s.probeRadius, 500.0f));
    s = Parse(true, "probe radius 12");
    Check("settings: probe radius alone does not turn the probe on", !s.probe &&
                                                                       Near(s.probeRadius, 1200.0f));
    s = Parse(true, "probe probe radius 2");
    Check("settings: probe and its radius", s.probe && Near(s.probeRadius, 200.0f));
}

void TestPose() {
    Check("pose: scabbard and hilt, sheathed", PoseHeld(true, true, false, true));
    Check("pose: scabbard and the drawn sword", PoseHeld(true, false, true, true));
    Check("pose: no scabbard", !PoseHeld(false, true, true, true));
    Check("pose: no hilt, nothing drawn", !PoseHeld(true, false, false, true));
    Check("pose: the katana in the left hand is not it", !PoseHeld(true, true, true, false));
    Check("click: taken with the pose", TakesClick(true, true));
    Check("click: off, never", !TakesClick(false, true));
    Check("click: no pose, the crouch's", !TakesClick(true, false));
}

Situation Ready(uint64_t now) {
    Situation in;
    in.now = now;
    in.pose = true;
    return in;
}

void TestGate() {
    Settings s;
    Burn burn;
    Situation in = Ready(1000);
    Check("gate: all clear", burn.Check(in, s) == Refuse::None);
    Settings off = s;
    off.on = false;
    Check("gate: off first", burn.Check(in, off) == Refuse::Off);
    in.ready = false;
    in.pose = false;
    Check("gate: no Jin before no pose", burn.Check(in, s) == Refuse::NotReady);
    in = Ready(1000);
    in.pose = false;
    in.dead = true;
    Check("gate: no pose before dead", burn.Check(in, s) == Refuse::NoPose);
    in = Ready(1000);
    in.dead = true;
    in.downed = true;
    Check("gate: dead", burn.Check(in, s) == Refuse::Dead);
    in.dead = false;
    Check("gate: downed", burn.Check(in, s) == Refuse::Downed);
    in = Ready(1000);
    in.cutscene = true;
    Check("gate: cutscene", burn.Check(in, s) == Refuse::Cutscene);
    in = Ready(1000);
    in.menu = true;
    Check("gate: menu", burn.Check(in, s) == Refuse::Menu);
    in = Ready(1000);
    in.mounted = true;
    Check("gate: mounted", burn.Check(in, s) == Refuse::Mounted);
    in = Ready(1000);
    in.busy = true;
    Check("gate: busy", burn.Check(in, s) == Refuse::Busy);
    in = Ready(1000);
    in.resolveKnown = true;
    in.resolve = 0.5f;
    Check("gate: not enough Resolve", burn.Check(in, s) == Refuse::Resolve);
    in.resolve = 1.0f;
    Check("gate: just enough Resolve", burn.Check(in, s) == Refuse::None);
    in.resolveKnown = false;
    in.resolve = 0.0f;
    Check("gate: Resolve not known is free", burn.Check(in, s) == Refuse::None);
    Settings free = s;
    free.cost = 0.0f;
    in.resolveKnown = true;
    Check("gate: cost 0 needs none", burn.Check(in, free) == Refuse::None);

    burn.Start(1000, false);
    Check("gate: it burns already", burn.Check(Ready(2000), s) == Refuse::Burning);
    Watch w;
    w.now = 1000 + s.timeMs;
    w.known = true;
    w.sheathed = true;
    const End end = burn.Update(w, s);
    Check("burn: started sheathed, sheathed still: its time ends it", end == End::Time);
    uint64_t left = 0;
    Check("gate: the cooldown counts from the end",
          burn.Check(Ready(w.now + 1000), s, &left) == Refuse::Cooldown &&
              left == s.cooldownMs - 1000);
    Check("gate: after the cooldown", burn.Check(Ready(w.now + s.cooldownMs), s) == Refuse::None);
}

void TestBurn() {
    Settings s;
    Watch w;
    w.known = true;
    {
        Burn burn;
        burn.Start(100, false);  // sheathed at the start
        w.now = 200;
        w.sheathed = true;
        Check("burn: sheathed at the start does not end it", burn.Update(w, s) == End::None);
        w.now = 300;
        w.sheathed = false;
        Check("burn: drawn", burn.Update(w, s) == End::None && burn.drawnSeen());
        w.now = 400;
        w.sheathed = true;
        Check("burn: sheathed after the draw ends it", burn.Update(w, s) == End::Sheathed &&
                                                           !burn.active() && burn.endedAt() == 400);
        Check("burn: over, nothing more", burn.Update(w, s) == End::None);
    }
    {
        Burn burn;
        burn.Start(100, true);  // drawn at the start
        w.now = 150;
        w.sheathed = true;
        Check("burn: drawn at the start, sheathed ends it", burn.Update(w, s) == End::Sheathed);
    }
    {
        Settings keep = s;
        keep.sheatheEnds = false;
        Burn burn;
        burn.Start(100, true);
        w.now = 150;
        w.sheathed = true;
        Check("burn: sheathe 0 burns on", burn.Update(w, keep) == End::None);
    }
    {
        Burn burn;
        burn.Start(100, true);
        Watch u = w;
        u.known = false;
        u.sheathed = true;
        u.now = 150;
        Check("burn: an unknown sword state never ends it", burn.Update(u, s) == End::None);
    }
    {
        Burn burn;
        burn.Start(100, false);
        Watch d = w;
        d.now = 120;
        d.sheathed = false;
        d.dead = true;
        Check("burn: dead ends it", burn.Update(d, s) == End::Dead);
        burn.Start(200, false);
        d.dead = false;
        d.cutscene = true;
        Check("burn: a cutscene ends it", burn.Update(d, s) == End::Cutscene);
        burn.Start(200, false);
        d.cutscene = false;
        d.menu = true;
        Check("burn: a menu ends it", burn.Update(d, s) == End::Menu);
        burn.Start(200, false);
        d.menu = false;
        d.on = false;
        Check("burn: off ends it", burn.Update(d, s) == End::Off);
    }
    Check("names: every end has one", std::strcmp(EndName(End::Sheathed), "?") != 0 &&
                                          std::strcmp(RefuseName(Refuse::Resolve), "?") != 0);
}

void TestDrain() {
    Check("dealt: damage", Near(Dealt(-40.0f, 100.0f), 40.0f));
    Check("dealt: kept to his health", Near(Dealt(-400.0f, 100.0f), 100.0f));
    Check("dealt: the killing blow", Near(Dealt(-3.4e38f, 75.0f), 75.0f));
    Check("dealt: -inf", Near(Dealt(-std::numeric_limits<float>::infinity(), 30.0f), 30.0f));
    Check("dealt: a blocked hit (0)", Dealt(0.0f, 100.0f) == 0.0f);
    Check("dealt: a heal", Dealt(10.0f, 100.0f) == 0.0f);
    Check("dealt: NaN", Dealt(std::numeric_limits<float>::quiet_NaN(), 100.0f) == 0.0f);
    Check("dealt: already dead", Dealt(-10.0f, 0.0f) == 0.0f);
    Check("drained: a quarter", Near(Drained(50.0f, 150.0f, 40.0f, 0.25f), 60.0f));
    Check("drained: never above the most", Near(Drained(140.0f, 150.0f, 100.0f, 0.25f), 150.0f));
    Check("drained: never lowers (above the most already)",
          Near(Drained(160.0f, 150.0f, 100.0f, 0.25f), 160.0f));
    Check("drained: never revives", Drained(0.0f, 150.0f, 100.0f, 0.25f) == 0.0f);
    Check("drained: nothing dealt", Near(Drained(50.0f, 150.0f, 0.0f, 0.25f), 50.0f));
    Check("drained: steal 0", Near(Drained(50.0f, 150.0f, 40.0f, 0.0f), 50.0f));
    Check("drained: most not read", Near(Drained(50.0f, 0.0f, 40.0f, 0.25f), 50.0f));
    Check("drained: NaN health left alone",
          std::isnan(Drained(std::numeric_limits<float>::quiet_NaN(), 150.0f, 40.0f, 0.25f)));
}

void TestPlaces() {
    Check("blade: one point is the middle", Near(BladePoint(0, 1, 20.0f, 80.0f), 50.0f));
    Check("blade: three points", Near(BladePoint(0, 3, 20.0f, 80.0f), 20.0f) &&
                                     Near(BladePoint(1, 3, 20.0f, 80.0f), 50.0f) &&
                                     Near(BladePoint(2, 3, 20.0f, 80.0f), 80.0f));
    Check("blade: out of range kept to the ends", Near(BladePoint(9, 3, 20.0f, 80.0f), 80.0f) &&
                                                      Near(BladePoint(-2, 3, 20.0f, 80.0f), 20.0f));
    Check("due: never spawned", Due(100, 0, 400));
    Check("due: too soon", !Due(450, 100, 400));
    Check("due: again", Due(500, 100, 400));
}

void TestProbe() {
    Check("probe: on Jin first", Classify(true, true, true, 10.0f, 500.0f) == Seen::OnJin);
    Check("probe: on his things", Classify(false, true, true, 10.0f, 500.0f) == Seen::OnJinsThing);
    Check("probe: by him", Classify(false, false, true, -1.0f, 500.0f) == Seen::ByJin);
    Check("probe: near him", Classify(false, false, false, 499.0f, 500.0f) == Seen::NearJin);
    Check("probe: far", Classify(false, false, false, 501.0f, 500.0f) == Seen::Elsewhere);
    Check("probe: no place", Classify(false, false, false, -1.0f, 500.0f) == Seen::Elsewhere);
    Seen1 seen;
    Check("probe: first time", seen.First(0x1234, Seen::OnJin));
    Check("probe: once", !seen.First(0x1234, Seen::OnJin));
    Check("probe: again for another place", seen.First(0x1234, Seen::NearJin));
    for (int i = 0; i < Seen1::kMost + 10; ++i) seen.First(0x100000ull + i, Seen::NearJin);
    Check("probe: full stays full", seen.count() == Seen1::kMost &&
                                        !seen.First(0xFFFFFFull, Seen::OnJin));
}

void TestLibrary() {
    // 16-byte rows, the ID first, sorted as signed numbers (negative IDs first).
    const uint64_t rows[] = {0xBEC8C1DA3C341B99ull, 0, 0xE21FBA0B9378E526ull, 0,
                             0x0000000000000005ull, 0, 0x1073DD52F5013BECull, 0,
                             0x69E7539DBBA688F4ull, 0};
    Check("library: found (negative)", InLibrary(rows, 5, 0xBEC8C1DA3C341B99ull));
    Check("library: found (negative, second)", InLibrary(rows, 5, 0xE21FBA0B9378E526ull));
    Check("library: found (small)", InLibrary(rows, 5, 5));
    Check("library: found (last)", InLibrary(rows, 5, 0x69E7539DBBA688F4ull));
    Check("library: missing", !InLibrary(rows, 5, 0x1234));
    Check("library: empty", !InLibrary(rows, 0, 5));
}

}  // namespace

int main() {
    TestName();
    TestSettings();
    TestPose();
    TestGate();
    TestBurn();
    TestDrain();
    TestPlaces();
    TestProbe();
    TestLibrary();
    std::printf("chi_homura_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
