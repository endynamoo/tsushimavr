// Offline checks for Chi-Homura (src/game/ChiHomura.h): chi_homura.txt, the weapon's class, the
// pose (the owner's sheathed gesture with generous reach) and the click,
// the refusals and their order, the burn's clock and its ends, the drain's arithmetic, the
// blade's points, the one-shots' timing, the probe's sorting and memory, the library's names,
// the picks by name and the cycle, and the library search.
//
//   build\bin\chi_homura_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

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
    Check("settings: the defaults (a toggle: no time limit, the sheathe keeps it)",
          s.timeMs == 0 && Near(s.steal, 0.25f) && s.cooldownMs == 0 && Near(s.cost, 1.0f) &&
                                        !s.sheatheEnds && s.blade.count == 0 && s.aura.count == 0 &&
                                        s.drain == kBloodShot && s.bladePoints == 3 &&
                                        Near(s.bladeFrom, 20.0f) && Near(s.bladeTo, 80.0f) &&
                                        s.bladeJoint == -1 && Near(s.auraUp, 90.0f) &&
                                        s.auraJoint == -1 && s.everyMs == 400 &&
                                        Near(s.fade, 0.4f) && !s.probe);
    s = Parse(true, "");
    Check("settings: an empty file is the defaults", s.on && s.timeMs == 0);
    Check("settings: time 0 is forever, time 12 a limit",
          Parse(true, "time 0").timeMs == 0 && Parse(true, "time 12").timeMs == 12000);
    s = Parse(true, "OFF");
    Check("settings: off", !s.on);
    s = Parse(true, "time 20, steal 0.5\ncooldown 10 cost 2 sheathe 0 every 0.25 fade 1");
    Check("settings: the numbers", s.timeMs == 20000 && Near(s.steal, 0.5f) &&
                                       s.cooldownMs == 10000 && Near(s.cost, 2.0f) &&
                                       !s.sheatheEnds && s.everyMs == 250 && Near(s.fade, 1.0f));
    s = Parse(true, "time 0.2 steal 9 cooldown 9999 cost 50 every 0.001 fade 9");
    Check("settings: out of range keeps the defaults",
          s.timeMs == 0 && Near(s.steal, 0.25f) && s.cooldownMs == 0 &&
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
    s = Parse(false, "");
    Check("settings: no list, no cycle by default", !s.list && !s.cycle && s.cycleFrom == -1);
    s = Parse(true, "list cycle");
    Check("settings: list and cycle", s.list && s.cycle && s.cycleFrom == -1);
    s = Parse(true, "cycle 40 time 30");
    Check("settings: cycle from 40, the next word still read",
          s.cycle && s.cycleFrom == 40 && s.timeMs == 30000);
    s = Parse(true, "cycle 2.5");
    Check("settings: cycle with no whole number", s.cycle && s.cycleFrom == -1);
}

// The catalogue's words (2026-12-08): blade, aura and drain by name, psys by name or hash, sounds.
void TestFxWords() {
    using tsv::fxcat::At;
    using tsv::fxcat::NameHash;
    Settings s = Parse(false, "");
    Check("fx: the default blade is the fire blade", At(s.bladeFx) &&
                                                         std::strcmp(At(s.bladeFx)->word, "fireblade") == 0);
    Check("fx: the default aura is the body burn", At(s.auraFx) &&
                                                       std::strcmp(At(s.auraFx)->word, "burn") == 0);
    Check("fx: no drain psys, no sounds, no list sounds by default",
          s.drainFx == -1 && s.sounds.count == 0 && !s.listSounds);
    s = Parse(true, "blade ashes aura glow drain leech");
    Check("fx: blade ashes", At(s.bladeFx) && std::strcmp(At(s.bladeFx)->word, "ashes") == 0);
    Check("fx: aura glow", At(s.auraFx) && std::strcmp(At(s.auraFx)->word, "glow") == 0);
    Check("fx: drain leech, the drain's sound kept",
          At(s.drainFx) && std::strcmp(At(s.drainFx)->word, "leech") == 0 && s.drain == kBloodShot);
    s = Parse(true, "Blade FIREBLADE aura Onfire");
    Check("fx: any case, and the aliases", At(s.bladeFx) &&
                                               std::strcmp(At(s.bladeFx)->word, "fireblade") == 0 &&
                                               At(s.auraFx) && std::strcmp(At(s.auraFx)->word, "burn") == 0);
    s = Parse(true, "blade off aura none");
    Check("fx: blade off, aura none", s.bladeFx == -1 && s.auraFx == -1);
    s = Parse(true, "blade nosuchthing blade points 4");
    Check("fx: an unknown blade word keeps the default and the next words",
          s.bladeFx == kBladeFxDefault && s.bladePoints == 4);
    s = Parse(true, "blade vampsword blade from 15 blade joint 3");
    Check("fx: blade words beside the blade's numbers",
          At(s.bladeFx) && std::strcmp(At(s.bladeFx)->word, "vampsword") == 0 &&
              Near(s.bladeFrom, 15.0f) && s.bladeJoint == 3);
    s = Parse(true, "effect fx_legends_vampsword_loop effect 0xD455F559C25A223A aura fx_cursed_charm_loop");
    Check("fx: a psys by its name is hashed as the game does",
          s.blade.count == 2 && s.blade.id[0] == NameHash("fx_legends_vampsword_loop") &&
              s.blade.id[0] == 0xD455F559C25A223Aull && s.blade.id[1] == 0xD455F559C25A223Aull);
    Check("fx: an aura psys by its name", s.aura.count == 1 &&
                                              s.aura.id[0] == NameHash("fx_cursed_charm_loop"));
    s = Parse(true, "aura beef aura up 50");
    Check("fx: a word of hex letters only is hex", s.aura.count == 1 && s.aura.id[0] == 0xBEEF &&
                                                       Near(s.auraUp, 50.0f));
    s = Parse(true, "sound 0xBEC8C1DA3C341B99 sound 12 sound zz");
    Check("fx: sounds by hex only", s.sounds.count == 2 && s.sounds.id[0] == kBloodShot &&
                                        s.sounds.id[1] == 0x12);
    s = Parse(true, "drain 0");
    Check("fx: drain 0 turns both off", s.drain == 0 && s.drainFx == -1);
    s = Parse(true, "drain leech drain none");
    Check("fx: drain none is not a word for the sound", At(s.drainFx) && s.drain == kBloodShot);
    s = Parse(true, "list sounds list");
    Check("fx: list sounds and list", s.listSounds && s.list);
    s = Parse(true, "list sounds");
    Check("fx: list sounds alone is not list", s.listSounds && !s.list);
}

// The owner's gesture: the katana sheathed, both grips pressed on or near it.
Grips Sheathed() {
    Grips g;
    g.known = true;
    g.inScabbard = true;
    g.grip[0] = g.grip[1] = true;
    g.reach[0] = 5.0f;
    g.reach[1] = 4.0f;
    return g;
}

void TestPose() {
    Check("class: the katana is of the katana class", IsKatanaClass(kKatanaClass));
    Check("class: the tanto and nothing are not", !IsKatanaClass(kTantoClass) &&
                                                      !IsKatanaClass(kNoWeapon));
    Grips g = Sheathed();
    Check("pose: sheathed, both grips near", PoseOf(g) == Pose::Held);
    g.reach[0] = 55.0f;  // a floating scabbard, well away from the hand
    g.reach[1] = 30.0f;
    Check("pose: sheathed, generous reach (a floating scabbard)", PoseOf(g) == Pose::Held);
    g.reach[0] = -1.0f;  // nothing can be taken from it: its distance is not known
    Check("pose: sheathed, the scabbard's distance not known: the left grip is enough",
          PoseOf(g) == Pose::Held);
    g = Sheathed();
    g.grip[0] = false;
    g.hold[0] = true;  // held from before, the grip read as let go this image
    g.grip[1] = false;
    g.hold[1] = true;
    Check("pose: sheathed, held by both grips", PoseOf(g) == Pose::Held);
    g = Sheathed();
    g.reach[0] = 61.0f;
    Check("pose: sheathed, the left hand too far", PoseOf(g) == Pose::NoScabbard);
    g = Sheathed();
    g.grip[0] = false;
    Check("pose: sheathed, no left grip", PoseOf(g) == Pose::NoScabbard);
    g = Sheathed();
    g.reach[1] = 36.0f;
    Check("pose: sheathed, the right hand too far", PoseOf(g) == Pose::NoHilt);
    g.reach[1] = -1.0f;
    Check("pose: sheathed, the right hand's distance not known", PoseOf(g) == Pose::NoHilt);
    g = Sheathed();
    g.grip[1] = false;
    Check("pose: sheathed, no right grip", PoseOf(g) == Pose::NoHilt);
    g = Sheathed();
    g.weapon = kTantoClass;
    Check("pose: not of the katana class", PoseOf(g) == Pose::NotKatana);
    g = Sheathed();
    g.katanaRight = false;
    Check("pose: the katana in the left hand (dual wield)", PoseOf(g) == Pose::LeftHanded);
    g = Sheathed();
    g.known = false;
    Check("pose: the sword not known", PoseOf(g) == Pose::Unknown);
    // Drawn: as before, the left grip holds the scabbard and the sword is in the hand.
    g = Grips{};
    g.known = true;
    g.held = true;
    g.hold[0] = true;
    g.grip[0] = g.grip[1] = true;
    g.reach[0] = 2.0f;
    Check("pose: drawn, the scabbard held", PoseOf(g) == Pose::Held);
    g.hold[0] = false;
    Check("pose: drawn, the left grip only near the scabbard is not it (as before)",
          PoseOf(g) == Pose::NoScabbard);
    g = Sheathed();
    g.inScabbard = false;
    Check("pose: dropped, neither sheathed nor held", PoseOf(g) == Pose::NotSheathed);
    Check("pose: every reason has a name",
          std::strcmp(PoseName(Pose::NotSheathed), "?") != 0 &&
              std::strcmp(PoseName(Pose::NoHilt), "?") != 0);
    Check("click: taken with the pose", TakesClick(true, true));
    Check("click: cycle while it burns takes any tap", TakesClick(true, false, true));
    Check("click: cycle, but off", !TakesClick(false, false, true));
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
    s.cooldownMs = 30000;  // set by the player (none by default since 2026-12-11)
    s.timeMs = 12000;      // set by the player (none by default since 2026-12-11)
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
    Settings cycle = s;
    cycle.cycle = true;
    Check("gate: cycle has no cooldown", burn.Check(Ready(w.now + 10), cycle) == Refuse::None);
    burn.Start(w.now + 10, false);
    burn.Extend(w.now + 5000);
    Watch c;
    c.known = true;
    c.sheathed = true;
    c.now = w.now + 10 + s.timeMs;
    Check("burn: cycle's tap starts the clock again", burn.Update(c, s) == End::None);
    c.now = w.now + 5000 + s.timeMs;
    Check("burn: and it ends a full time after the tap", burn.Update(c, s) == End::Time);
}

void TestBurn() {
    {
        // The toggle (2026-12-11): no time limit, the sheathe keeps it, Stop turns it off.
        const Settings d;
        Burn burn;
        burn.Start(100, true);
        Watch t;
        t.known = true;
        t.now = 100 + 3600000;
        t.drawn = true;
        Check("toggle: an hour later it still burns", burn.Update(t, d) == End::None && burn.active());
        t.drawn = false;
        t.sheathed = true;
        Check("toggle: sheathed after the draw it stays lit", burn.Update(t, d) == End::None && burn.active());
        Check("toggle: its gesture again turns it off", burn.Stop(t.now + 5) && !burn.active() &&
                                                            burn.endedAt() == t.now + 5);
        Check("toggle: not twice", !burn.Stop(t.now + 6));
        Check("toggle: its name", std::strcmp(EndName(End::Toggled), "?") != 0);
        Settings test = d;
        test.test = true;
        Burn tb;
        tb.Start(100, true);
        t.now = 200;
        Check("toggle: `test` still goes out at the sheathe", tb.Update(t, test) == End::Sheathed);
    }
    Settings s;
    s.sheatheEnds = true;  // "sheathe 1"
    Watch w;
    w.known = true;
    {
        Burn burn;
        burn.Start(100, false);  // sheathed at the start
        w.now = 200;
        w.sheathed = true;
        Check("burn: sheathed at the start does not end it", burn.Update(w, s) == End::None);
        w.now = 250;
        w.sheathed = false;  // the hand on the hilt, the blade sliding in the scabbard
        Check("burn: sliding in the scabbard is not a draw",
              burn.Update(w, s) == End::None && !burn.drawnSeen());
        w.now = 260;
        w.sheathed = true;  // bout 227: the watchdog snapped it back to sheathed
        Check("burn: sheathed again before any draw does not end it (bout 227)",
              burn.Update(w, s) == End::None && burn.active());
        w.now = 300;
        w.sheathed = false;
        w.drawn = true;
        Check("burn: drawn", burn.Update(w, s) == End::None && burn.drawnSeen());
        w.now = 400;
        w.sheathed = true;
        w.drawn = false;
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

void TestNames() {
    char out[64];
    const char path[] = "fx/legends/fireblade_loop.pfx\0garbage";
    Check("name: a path", LooksLikeName(path, sizeof(path), out, sizeof(out)) &&
                              std::strcmp(out, "fx/legends/fireblade_loop.pfx") == 0);
    const char word[] = "Ember\0";
    Check("name: a word", LooksLikeName(word, sizeof(word), out, sizeof(out)));
    const char shortName[] = "fx\0";
    Check("name: too short", !LooksLikeName(shortName, sizeof(shortName), out, sizeof(out)));
    const char digits[] = "1234567\0";
    Check("name: digits are no name", !LooksLikeName(digits, sizeof(digits), out, sizeof(out)));
    const unsigned char pointer[] = {0x10, 0x7A, 0x4F, 0x04, 0x05, 0, 0, 0};
    Check("name: a pointer's bytes are none",
          !LooksLikeName(reinterpret_cast<const char*>(pointer), sizeof(pointer), out, sizeof(out)));
    const char open[] = {'f', 'i', 'r', 'e', '_', 'x'};
    Check("name: no end within the bytes", !LooksLikeName(open, sizeof(open), out, sizeof(out)));
    const char space[] = " fire\0";
    Check("name: never starts with a space", !LooksLikeName(space, sizeof(space), out, sizeof(out)));
    char tiny[4];
    Check("name: never past the out", !LooksLikeName(word, sizeof(word), tiny, sizeof(tiny)));

    Check("pick: the Legends fire blade",
          NameScore("fx/legends/FireBladeLegends_loop", Place::Blade) == 7);
    Check("pick: a burning sword", NameScore("weapon_sword_burning", Place::Blade) == 4);
    Check("pick: a camp fire is no blade", NameScore("env/campfire_small", Place::Blade) == 0);
    Check("pick: a fire blade's impact ranks lower",
          NameScore("fireblade_impact", Place::Blade) < NameScore("fireblade_trail", Place::Blade));
    Check("pick: a fire aura", NameScore("char_fire_aura", Place::Aura) == 5);
    Check("pick: embers on the body", NameScore("hero_body_embers", Place::Aura) == 3);
    Check("pick: a fire blade is no aura", NameScore("fireblade_loop", Place::Aura) == 0);
    Check("pick: the vampire sword's leech", NameScore("ability_vamp_leech_beam", Place::Drain) == 5);
    Check("pick: Spirit Pull", NameScore("spirit_pull_legends", Place::Drain) == 5);
    Check("pick: nothing in no name", NameScore("", Place::Blade) == 0 &&
                                          NameScore(nullptr, Place::Drain) == 0);
    Check("pick: every place has a name", std::strcmp(PlaceName(Place::Drain), "?") != 0);

    Check("cycle: the first", CycleNext(-1, 328) == 0);
    Check("cycle: the next", CycleNext(5, 328) == 6);
    Check("cycle: round again", CycleNext(327, 328) == 0);
    Check("cycle: an empty library", CycleNext(-1, 0) == -1 && CycleNext(3, 0) == -1);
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


// The sword's trigger (2026-12-11): the right trigger with a sword-class weapon in the right hand.
void TestSwordTrigger() {
    RightHand r;
    Check("wield: not known", WieldOf(r) == Wield::Unknown);
    r.known = true;
    Check("wield: bare hands are not a sword", WieldOf(r) == Wield::Empty);
    r.katana = true;
    Check("wield: the katana drawn in the right hand", WieldOf(r) == Wield::Sword);
    r.tanto = true;
    Check("wield: the tanto in the right hand (pinched beside the katana) is not",
          WieldOf(r) == Wield::Tanto);
    r = RightHand{};
    r.known = true;
    r.taken = 8;  // a Mongol saber
    Check("wield: an enemy's saber", WieldOf(r) == Wield::Sword);
    r.taken = 9;
    Check("wield: the other saber", WieldOf(r) == Wield::Sword);
    r.taken = 49;
    Check("wield: an elite sword", WieldOf(r) == Wield::Sword);
    r.taken = 7;
    Check("wield: an enemy's katana", WieldOf(r) == Wield::Sword);
    r.taken = 44;
    Check("wield: a hook sword", WieldOf(r) == Wield::Sword);
    r.taken = 6;
    Check("wield: a tanto type is not a sword", WieldOf(r) == Wield::NotSword && !SwordType(6));
    r.taken = 46;
    Check("wield: the grenadier's dagger is not", WieldOf(r) == Wield::NotSword);
    r.taken = 999;
    Check("wield: an unknown type is not", WieldOf(r) == Wield::NotSword);
    Check("wield: names", std::strcmp(WieldName(Wield::Tanto), "?") != 0 &&
                              std::strcmp(WieldName(Wield::Empty), "?") != 0);
    RightHand still;
    still.speed = 50.0f;
    RightHand swing;
    swing.speed = 450.0f;
    RightHand lost;
    lost.speed = 1.0e9f;
    RightHand nan;
    nan.speed = std::numeric_limits<float>::quiet_NaN();
    Check("swing: still / swinging / untracked / not a number",
          !Swinging(still) && Swinging(swing) && Swinging(lost) && Swinging(nan));

    // The hold: 0.5 s, once, armed again on letting go.
    SwordTrigger h;
    Check("sword hold: not before its time",
          !h.Update(1000, true, true, false, false, 500) && !h.Update(1499, true, true, false, false, 500));
    Check("sword hold: holding", h.holding());
    Check("sword hold: lit at 0.5 s", h.Update(1500, true, true, false, false, 500));
    Check("sword hold: once while still held", !h.Update(1600, true, true, false, false, 500) &&
                                                   !h.Update(4000, true, true, false, false, 500));
    Check("sword hold: again after a let-go", !h.Update(4100, true, false, false, false, 500) &&
                                                  !h.Update(4200, true, true, false, false, 500) &&
                                                  h.Update(4700, true, true, false, false, 500));
    SwordTrigger z;
    Check("sword hold: at time 0 too",
          !z.Update(0, true, true, false, false, 500) && z.Update(500, true, true, false, false, 500));
    // No sword: never; a trigger held before the sword came waits for a let-go.
    SwordTrigger n;
    Check("sword hold: bare hands never", !n.Update(0, false, true, false, false, 500) &&
                                              !n.Update(5000, false, true, false, false, 500));
    Check("sword hold: the sword came with the trigger already held: not counted",
          !n.Update(5100, true, true, false, false, 500) && !n.Update(9000, true, true, false, false, 500) &&
              n.waiting());
    Check("sword hold: a fresh press counts", !n.Update(9100, true, false, false, false, 500) &&
                                                  !n.Update(9200, true, true, false, false, 500) &&
                                                  n.Update(9700, true, true, false, false, 500));
    // A swing restarts the clock: half a second with the sword still.
    SwordTrigger w;
    Check("sword hold: a swing restarts the clock",
          !w.Update(0, true, true, false, false, 500) && !w.Update(400, true, true, true, false, 500) &&
              !w.Update(800, true, true, false, false, 500) && w.Update(900, true, true, false, false, 500));
    // The dual wield pinch took this press: it never counts, the next press does.
    SwordTrigger p;
    Check("sword hold: a press the pinch took never counts",
          !p.Update(0, true, true, false, true, 500) && !p.Update(2000, true, true, false, false, 500) &&
              p.waiting());
    Check("sword hold: the next press does", !p.Update(2100, true, false, false, false, 500) &&
                                                 !p.Update(2200, true, true, false, false, 500) &&
                                                 p.Update(2700, true, true, false, false, 500));
    // The sword lost mid-hold (dropped, sheathed): it waits for a let-go.
    SwordTrigger d;
    Check("sword hold: the sword lost midway waits for a let-go",
          !d.Update(0, true, true, false, false, 500) && !d.Update(300, false, true, false, false, 500) &&
              !d.Update(400, true, true, false, false, 500) && !d.Update(2000, true, true, false, false, 500));

    // The feel: lit, cooling down, refused, each its own.
    Pulse lit[kMostPulses], cool[kMostPulses], no[kMostPulses];
    const int nl = PulsesOf(Feel::Lit, lit), nc = PulsesOf(Feel::Cooldown, cool), nn = PulsesOf(Feel::Refused, no);
    Check("feel: lit is one long strong pulse in both hands",
          nl == 1 && lit[0].both && lit[0].strength >= 0.7f && lit[0].ms >= 120);
    Check("feel: cooling down is two short ticks in the right hand",
          nc == 2 && !cool[0].both && !cool[1].both && cool[0].atMs == 0 && cool[1].atMs >= 100 &&
              cool[0].ms <= 60 && cool[1].ms > 0);
    Check("feel: a refusal is one light buzz", nn == 1 && no[0].strength < lit[0].strength);
    Check("feel: the cooldown differs from the refusal", nc != nn);

    // The banner.
    Check("banner: 12 s", CooldownBanner(12000) == "Chi-Homura: cooling down, 12 s");
    Check("banner: rounded up", CooldownBanner(11001) == "Chi-Homura: cooling down, 12 s");
    Check("banner: never 0 s while waiting", CooldownBanner(1) == "Chi-Homura: cooling down, 1 s");
}

void TestActivation() {
    // The words (2026-12-11): the sword's trigger hold is the default; the pose, the click, `test`.
    Settings s = Parse(false, "");
    Check("activation: its sign alone by default, no test, 0.5 s",
          s.gesture == Gesture::Sign && !s.test && s.holdMs == 500 && !TriggerGesture(s) &&
              !PoseGesture(s) && !ClickGesture(s));
    Check("activation: gesture sign", Parse(true, "gesture trigger gesture sign").gesture == Gesture::Sign);
    s = Parse(true, "gesture hold");
    Check("activation: gesture hold (the old default's word) is the sword's trigger", s.gesture == Gesture::Trigger);
    s = Parse(true, "gesture sword");
    Check("activation: gesture sword the same", s.gesture == Gesture::Trigger);
    s = Parse(true, "gesture pose");
    Check("activation: gesture pose is the scabbard and hilt pose with the trigger",
          PoseGesture(s) && !TriggerGesture(s) && !ClickGesture(s));
    s = Parse(true, "gesture scabbard");
    Check("activation: gesture scabbard the same", s.gesture == Gesture::PoseHold);
    s = Parse(true, "gesture click");
    Check("activation: gesture click is the old R3 tap alone",
          ClickGesture(s) && !TriggerGesture(s) && !PoseGesture(s));
    s = Parse(true, "gesture r3");
    Check("activation: gesture r3 the same", s.gesture == Gesture::Click);
    s = Parse(true, "gesture both hold 1.5");
    Check("activation: both (the sword's trigger or the tap), and the hold's time",
          ClickGesture(s) && TriggerGesture(s) && !PoseGesture(s) && s.holdMs == 1500);
    s = Parse(true, "hold 9 hold 0.01");
    Check("activation: a hold out of range keeps 0.5 s", s.holdMs == 500);
    s = Parse(true, "gesture banana time 20");
    Check("activation: an unknown gesture keeps its sign, the next word read",
          s.gesture == Gesture::Sign && s.timeMs == 20000);
    Check("activation: test", Parse(true, "test").test && Parse(true, "ALWAYS").test);
    Check("activation: names", std::strcmp(GestureName(Gesture::Trigger), "?") != 0 &&
                                   std::strcmp(GestureName(Gesture::PoseHold), "?") != 0 &&
                                   std::strcmp(GestureName(Gesture::Both), "?") != 0);

    // The trigger hold: 0.5 s of the pose and the trigger together, once, armed again on letting go.
    TriggerHold h;
    Check("hold: not before its time", !h.Update(1000, true, true, 500) && !h.Update(1499, true, true, 500));
    Check("hold: holding", h.holding());
    Check("hold: lit at 0.5 s", h.Update(1500, true, true, 500));
    Check("hold: once, while still held", !h.Update(1600, true, true, 500) && !h.Update(3000, true, true, 500));
    Check("hold: armed again after the trigger is let go",
          !h.Update(3100, true, false, 500) && !h.Update(3200, true, true, 500) && h.Update(3700, true, true, 500));
    TriggerHold g;
    Check("hold: the trigger without the pose never lights",
          !g.Update(0, false, true, 500) && !g.Update(2000, false, true, 500) && !g.holding());
    Check("hold: the pose lost midway starts over", !g.Update(2100, true, true, 500) &&
                                                        !g.Update(2400, false, true, 500) &&
                                                        !g.Update(2500, true, true, 500) &&
                                                        !g.Update(2900, true, true, 500) &&
                                                        g.Update(3000, true, true, 500));
    TriggerHold z;
    Check("hold: at time 0 too", !z.Update(0, true, true, 500) && z.Update(501, true, true, 500));

    TestSwordTrigger();

    // `test`: lit whenever the katana is drawn in the hand.
    Settings t = Parse(true, "test cooldown 30");
    Check("test: drawn and not burning lights", TestLights(t, true, true, false));
    Check("test: not drawn, burning, not known, off, or no test: not",
          !TestLights(t, true, false, false) && !TestLights(t, true, true, true) &&
              !TestLights(t, false, true, false) && !TestLights(Parse(true, "test off"), true, true, false) &&
              !TestLights(Parse(false, ""), true, true, false));
    Check("test: kept burning while drawn", TestKeeps(t, true, true, true) && !TestKeeps(t, true, false, true) &&
                                                !TestKeeps(t, true, true, false));
    // Its gate: free and no cooldown, the rest as a click's.
    Burn burn;
    Situation in = Ready(1000);
    burn.Start(1000, true);
    Watch w;
    w.now = 2000;
    w.known = true;
    w.sheathed = true;
    Check("test: the sheathe puts it out", burn.Update(w, t) == End::Sheathed);
    in.now = 2100;
    in.resolveKnown = true;
    in.resolve = 0.0f;
    Check("test: a click would wait for the cooldown", burn.Check(in, t) == Refuse::Cooldown);
    Check("test: drawn again it lights at once, with no Resolve", burn.Check(in, TestGate(t)) == Refuse::None);
    in.cutscene = true;
    Check("test: never in a cutscene", burn.Check(in, TestGate(t)) == Refuse::Cutscene);
    in.cutscene = false;
    burn.Start(2100, true);
    w.sheathed = false;
    w.drawn = true;
    w.now = 2100 + t.timeMs - 1;
    burn.Extend(w.now);  // TestKeeps each image
    w.now += t.timeMs - 1;
    Check("test: no time limit while drawn (the clock started again)", burn.Update(w, t) == End::None);
}

}  // namespace

// Our own fire (2026-12-10): where it comes from, and its words.
void TestOwnFire() {
    Settings s = Parse(false, "");
    Check("fx: both by default, our fire at its size", s.fx == FxSource::Both && s.fxSize == 1.0f &&
                                                           s.fxIntensity == 1.0f && s.fxKey == 0 &&
                                                           s.fxPoints == kFxPointsDefault &&
                                                           s.fxAura == kFxAuraDefault);
    Check("fx: game", Parse(true, "fx game").fx == FxSource::Game);
    Check("fx: own", Parse(true, "FX OWN").fx == FxSource::Own);
    Check("fx: both", Parse(true, "fx own fx both").fx == FxSource::Both);
    s = Parse(true, "fx size 2 fx intensity 1.5 fx points 6 fx aura 0");
    Check("fx: size, intensity, points, aura", Near(s.fxSize, 2.0f) && Near(s.fxIntensity, 1.5f) &&
                                                   s.fxPoints == 6 && s.fxAura == 0);
    s = Parse(true, "fx_size 0.5 fx_intensity 3");
    Check("fx: fx_size, fx_intensity", Near(s.fxSize, 0.5f) && Near(s.fxIntensity, 3.0f));
    s = Parse(true, "fx size 9 fx intensity -1 fx points 0 fx points 15 fx aura 7 fx_size 0.1");
    Check("fx: out of range leaves the defaults", s.fxSize == 1.0f && s.fxIntensity == 1.0f &&
                                                      s.fxPoints == kFxPointsDefault &&
                                                      s.fxAura == kFxAuraDefault);
    Check("fx: aura off", Parse(true, "fx aura off").fxAura == 0);
    Check("fx: the words after it still read", Parse(true, "fx size 2 time 20").timeMs == 20000);
    Check("fx_key: hex", Parse(true, "fx_key 1C1967A7C7053839").fxKey == 0x1C1967A7C7053839ull);
    Check("fx_key: a name is hashed", Parse(true, "fx_key fire_blade").fxKey == tsv::fxcat::NameHash("fire_blade"));
    Check("fx_key: nothing readable, none", Parse(true, "fx_key").fxKey == 0);
    // Its colour (live, `fx color`), black-red by default (the owner's pick).
    Check("fx color: black-red by default", Parse(false, "").fxColor == tsv::flame::kRampDefault &&
                                                std::strcmp(tsv::flame::kRamps[Parse(true, "").fxColor].name, "black-red") == 0);
    Check("fx color: a preset", Parse(true, "fx color blue").fxColor == 1 &&
                                    Parse(true, "fx colour spirit").fxColor == 6 &&
                                    Parse(true, "fx color White-Gold").fxColor == 3 &&
                                    Parse(true, "fx color crimson").fxColor == tsv::flame::kRampCrimson);
    s = Parse(true, "fx color 0.2 0.4 1 time 20");
    Check("fx color: r g b (0..1), and on", s.fxColor == -1 && Near(s.fxRgb[0], 0.2f) && Near(s.fxRgb[2], 1.0f) &&
                                               s.timeMs == 20000);
    s = Parse(true, "fx color 255 128 0");
    Check("fx color: r g b (0..255)", s.fxColor == -1 && Near(s.fxRgb[0], 1.0f) && Near(s.fxRgb[1], 128.0f / 255.0f));
    Check("fx color: unknown keeps it", Parse(true, "fx color pink").fxColor == tsv::flame::kRampDefault &&
                                            Parse(true, "fx color 300 0 0").fxColor == tsv::flame::kRampDefault);
    {
        float color[3][3], dark = -1.0f, rim = -1.0f;
        const char* name = FxColor(Parse(false, ""), color, &dark, &rim);
        Check("fx color: the ramp handed over", std::strcmp(name, "black-red") == 0 && dark > 0.5f && rim > 0.5f &&
                                                    color[2][0] == tsv::flame::kRamps[5].color[2][0]);
        name = FxColor(Parse(true, "fx color 0 1 0"), color, &dark, &rim);
        Check("fx color: one colour's ramp", color[2][1] == 1.0f && dark == 0.0f && std::strstr(name, "own"));
    }
    // Up and down the blade.
    s = Parse(false, "");
    Check("fx ignite/die: 0.4 and 0.6 s", Near(s.fxIgnite, 0.4f) && Near(s.fxDie, 0.6f));
    s = Parse(true, "fx ignite 1 fx die 2");
    Check("fx ignite/die: set", Near(s.fxIgnite, 1.0f) && Near(s.fxDie, 2.0f));
    s = Parse(true, "fx ignite 9 fx die -1");
    Check("fx ignite/die: out of range kept", Near(s.fxIgnite, 0.4f) && Near(s.fxDie, 0.6f));
    // Which fire shows.
    Check("source: own draws ours, never the game's", OwnFx(FxSource::Own, true) && !GameFx(FxSource::Own));
    Check("source: both draws both", OwnFx(FxSource::Both, true) && GameFx(FxSource::Both));
    Check("source: game, and ours only while the game's does not burn on the blade",
          GameFx(FxSource::Game) && OwnFx(FxSource::Game, false) && !OwnFx(FxSource::Game, true));
    Check("source: names", std::strcmp(FxSourceName(FxSource::Both), "both") == 0 &&
                               std::strcmp(FxSourceName(FxSource::Game), "game") == 0 &&
                               std::strcmp(FxSourceName(FxSource::Own), "own") == 0);
}

int main() {
    TestName();
    TestSettings();
    TestFxWords();
    TestPose();
    TestGate();
    TestBurn();
    TestDrain();
    TestPlaces();
    TestProbe();
    TestNames();
    TestLibrary();
    TestActivation();
    TestOwnFire();
    std::printf("chi_homura_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
