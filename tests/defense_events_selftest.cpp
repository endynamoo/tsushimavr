// Offline checks for the defense events (src/game/DefenseEvents.h, docs/DEFENSE-EVENTS.md): the
// bus (publish once, subscribe by kind, in order, the ring's overflow, the newest), the
// per-weapon rules (the katana's grading unchanged, the tanto's looser), the fallback decision
// (the katana's X, the tanto's X then own strike), the mod's own counter window, and how the
// tanto impale and the dodge counter share a perfect dodge's window.
//
//   build\bin\defense_events_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/BladeBlock.h"
#include "game/DefenseEvents.h"
#include "game/DodgeCounter.h"
#include "game/PoleParry.h"
#include "game/TantoImpale.h"

using namespace tsv;
namespace de = tsv::defense;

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

de::Event Ev(de::Kind kind, de::Source source, de::Weapon weapon, uint64_t time,
             uintptr_t attacker = 0) {
    de::Event e;
    e.kind = kind;
    e.source = source;
    e.weapon = weapon;
    e.time = time;
    e.attacker = attacker;
    e.quality = de::QualityOf(kind);
    return e;
}

void TestBus() {
    de::Bus bus;
    de::Cursor all = bus.Subscribe(de::kAllKinds);
    de::Cursor perfects = bus.Subscribe(de::kPerfects);
    Check("bus: nothing to read at first", !bus.Next(all, nullptr) && bus.last() == 0);
    const uint32_t a = bus.Publish(Ev(de::Kind::Block, de::Source::Mod, de::Weapon::Katana, 10, 0xA));
    const uint32_t b =
        bus.Publish(Ev(de::Kind::PerfectParry, de::Source::Mod, de::Weapon::Tanto, 20, 0xB));
    const uint32_t c =
        bus.Publish(Ev(de::Kind::PerfectDodge, de::Source::Game, de::Weapon::Tanto, 30));
    Check("bus: ids count up from 1", a == 1 && b == 2 && c == 3);
    de::Event e;
    Check("bus: every kind, in order", bus.Next(all, &e) && e.id == 1 && e.attacker == 0xA &&
                                           bus.Next(all, &e) && e.id == 2 && bus.Next(all, &e) &&
                                           e.id == 3 && !bus.Next(all, &e));
    Check("bus: a mask reads only its kinds",
          bus.Next(perfects, &e) && e.kind == de::Kind::PerfectParry && bus.Next(perfects, &e) &&
              e.kind == de::Kind::PerfectDodge && !bus.Next(perfects, &e));
    Check("bus: each event once per cursor", !bus.Next(all, &e) && !bus.Next(perfects, &e));
    de::Cursor late = bus.Subscribe(de::kAllKinds);
    Check("bus: a new subscriber reads only what comes after", !bus.Next(late, &e));
    bus.Publish(Ev(de::Kind::Dodge, de::Source::Game, de::Weapon::Katana, 40));
    Check("bus: and then it does", bus.Next(late, &e) && e.kind == de::Kind::Dodge);
    Check("bus: the newest of a mask",
          bus.Latest(de::Bit(de::Kind::PerfectParry), &e) && e.id == 2 &&
              bus.Latest(de::kAllKinds, &e) && e.id == 4 && !bus.Latest(de::Bit(de::Kind::Parry), &e));
    Check("bus: counts by kind", bus.count(de::Kind::Block) == 1 &&
                                     bus.count(de::Kind::PerfectParry) == 1 &&
                                     bus.count(de::Kind::Parry) == 0);
    // Overflow: a slow reader skips what fell out of the ring, and says how many.
    de::Bus ring;
    de::Cursor slow = ring.Subscribe(de::kAllKinds);
    for (uint32_t i = 0; i < de::Bus::kSize + 10; ++i) {
        ring.Publish(Ev(de::Kind::Block, de::Source::Mod, de::Weapon::Katana, i));
    }
    Check("bus: the oldest it still has after an overflow",
          ring.Next(slow, &e) && e.id == 11 && slow.missed == 10);
    uint32_t read = 1;
    while (ring.Next(slow, &e)) ++read;
    Check("bus: then the rest", read == de::Bus::kSize && e.id == de::Bus::kSize + 10);
    // The shared bus behaves as the bus.
    de::SharedBus shared;
    de::Cursor sc = shared.Subscribe(de::kPerfects);
    shared.Publish(Ev(de::Kind::Parry, de::Source::Mod, de::Weapon::Katana, 1));
    shared.Publish(Ev(de::Kind::PerfectParry, de::Source::Game, de::Weapon::Katana, 2));
    Check("bus: the shared one", shared.Next(sc, &e) && e.kind == de::Kind::PerfectParry &&
                                     e.source == de::Source::Game && !shared.Next(sc, &e) &&
                                     shared.Count(de::Kind::Parry) == 1);
    char line[320];
    Check("bus: an event says itself", de::Describe(e, line, sizeof(line)) > 0);
}

void TestRules() {
    const de::Rules& k = de::RulesFor(de::Weapon::Katana);
    Check("rules: the katana's row is the old grading",
          k.swingScale == 1.0f && k.angleScale == 1.0f && k.turnScale == 1.0f &&
              k.nearScale == 1.0f && k.modWindowMs == 0 && k.fallback == de::Fallback::X &&
              !k.takesDodge);
    Check("rules: the katana's counter is dodge_counter.txt's defaults",
          k.counterSpeed == dodgecounter::Config{}.speed &&
              k.counterReach == dodgecounter::Config{}.reach &&
              k.counterCone == dodgecounter::Config{}.cone);
    // The katana's grade is exactly the old one, over a grid of angles, swings and turns.
    bool same = true, samePole = true;
    const blade::PoleParry pole;
    const float mine[3] = {-500.0f, 0.0f, 0.0f}, theirs[3] = {800.0f, 0.0f, 0.0f};
    for (float off = 0.0f; off <= 60.0f; off += 2.5f) {
        for (float swing = 0.0f; swing <= 3000.0f; swing += 125.0f) {
            for (float turned = 0.0f; turned <= 90.0f; turned += 7.5f) {
                same &= blade::ClassifySwing(off, swing, false, blade::kSoftSwing,
                                             blade::kPerfectSwing, turned) ==
                        blade::ClassifySwing(de::GradeAngle(k, off), de::GradeSwing(k, swing),
                                             false, blade::kSoftSwing, blade::kPerfectSwing,
                                             de::GradeTurn(k, turned));
                samePole &= blade::ClassifyPoleThrust(off, swing, turned, mine, theirs, pole) ==
                            blade::ClassifyPoleThrust(de::GradeAngle(k, off),
                                                      de::GradeSwing(k, swing),
                                                      de::GradeTurn(k, turned), mine, theirs, pole);
            }
        }
    }
    Check("rules: the katana grades a sword's attack as before", same);
    Check("rules: the katana grades a pole's thrust as before", samePole);
    Check("rules: the katana's reach as before", de::GradeReach(k, 1.3f) == 1.3f);

    // The tanto: looser.
    const de::Rules& t = de::RulesFor(de::Weapon::Tanto);
    Check("rules: the tanto needs less swing and turn, allows wider angles and more distance",
          t.swingScale < 1.0f && t.turnScale < 1.0f && t.angleScale > 1.0f && t.nearScale > 1.0f);
    // A firm tanto flick of 800 cm/s, 30 degrees turned, 20 off: the katana's soft parry, the
    // tanto's perfect one.
    const blade::Guard asKatana = blade::ClassifySwing(20.0f, 800.0f, false, blade::kSoftSwing,
                                                       blade::kPerfectSwing, 30.0f);
    const blade::Guard asTanto = blade::ClassifySwing(
        de::GradeAngle(t, 20.0f), de::GradeSwing(t, 800.0f), false, blade::kSoftSwing,
        blade::kPerfectSwing, de::GradeTurn(t, 30.0f));
    Check("rules: an 800 cm/s tanto flick is perfect, the katana's same swing is a block",
          asKatana == blade::Guard::Block && asTanto == blade::Guard::Perfect);
    // 400 cm/s: a soft parry with the tanto (840 x 0.45 = 378), a block with the katana.
    Check("rules: a 400 cm/s tanto swing is a soft parry",
          blade::ClassifySwing(de::GradeAngle(t, 20.0f), de::GradeSwing(t, 400.0f), false,
                               blade::kSoftSwing, blade::kPerfectSwing,
                               de::GradeTurn(t, 10.0f)) == blade::Guard::Soft);
    // 50 degrees off: past the katana's block (45); a block for the tanto (50 / 1.25 = 40).
    Check("rules: 50 deg off meets with the tanto, not with the katana",
          blade::ClassifySwing(50.0f, 100.0f, false) == blade::Guard::None &&
              blade::ClassifySwing(de::GradeAngle(t, 50.0f), de::GradeSwing(t, 100.0f), false) ==
                  blade::Guard::Block);
    // Still not a parry: a still tanto, or a turn far too small.
    Check("rules: a still tanto is still a block",
          blade::ClassifySwing(de::GradeAngle(t, 5.0f), de::GradeSwing(t, 50.0f), false) ==
              blade::Guard::Block);
    Check("rules: the tanto's blades meet further apart",
          de::GradeReach(t, 1.0f) * blade::kNear > blade::kNear);
    Check("rules: a bad number passes through", std::isnan(de::GradeSwing(t, NAN)));
    Check("rules: the hands have no blade fallback",
          de::RulesFor(de::Weapon::Hands).fallback == de::Fallback::None &&
              de::RulesFor(de::Weapon::Foreign).modWindowMs == 0);
    // tanto_impale.txt's defaults are the tanto's row.
    const tantoimpale::Config c = tantoimpale::Parse(true, "");
    const de::Rules r = tantoimpale::RulesOf(c);
    Check("rules: tanto_impale.txt's defaults are the tanto's row",
          c.speed == t.counterSpeed && c.reach == t.counterReach && c.cone == t.counterCone &&
              c.grace == t.graceMs && c.dodge == t.takesDodge && c.fallback == t.fallback &&
              c.modWindow == static_cast<float>(t.modWindowMs) && c.damage == t.fallbackDamage &&
              c.fallbackReach == t.fallbackReach && r.swingScale == t.swingScale);
    const tantoimpale::Config w = tantoimpale::Parse(
        true, "no_dodge fallback x mod_window 0 damage 3.5 fallback_reach 9000 speed 450");
    const de::Rules wr = tantoimpale::RulesOf(w);
    Check("rules: tanto_impale.txt's words reach its row",
          !w.dodge && w.fallback == de::Fallback::X && w.modWindow == 0.0f && w.damage == 3.5f &&
              w.fallbackReach == 600.0f && !wr.takesDodge && wr.modWindowMs == 0 &&
              wr.counterSpeed == 450.0f && wr.fallbackReach == 600.0f);
    Check("rules: fallback none and own", tantoimpale::Parse(true, "fallback none").fallback ==
                                                  de::Fallback::None &&
                                              tantoimpale::Parse(true, "fallback x\nfallback own")
                                                      .fallback == de::Fallback::Own);
    Check("rules: an unknown fallback keeps the default",
          tantoimpale::Parse(true, "fallback sideways").fallback == de::Fallback::Own);
    char line[600];
    Check("rules: tanto_impale.txt says itself", tantoimpale::Describe(c, line, sizeof(line)) > 0);
}

void TestFallback() {
    const de::Rules& k = de::kKatana;
    const de::Rules& t = de::kTanto;
    // The katana: X, always (Mushin's dive and the dodge counter, as before).
    Check("fallback: the katana presses X in the slow motion", de::AfterRefusal(k, true, 100.0f) ==
                                                                   de::After::PressX);
    Check("fallback: the katana presses X after it too",
          de::AfterRefusal(k, false, 900.0f) == de::After::PressX &&
              de::AfterRefusal(k, false, -1.0f) == de::After::PressX);
    // The tanto: X while the slow motion lasts, then its own strike within reach.
    Check("fallback: the tanto presses X in the slow motion",
          de::AfterRefusal(t, true, 400.0f) == de::After::PressX);
    Check("fallback: after it, the tanto's own strike within reach",
          de::AfterRefusal(t, false, 150.0f) == de::After::OwnStrike &&
              de::AfterRefusal(t, false, t.fallbackReach) == de::After::OwnStrike);
    Check("fallback: out of reach, or not known, nothing",
          de::AfterRefusal(t, false, t.fallbackReach + 1.0f) == de::After::Nothing &&
              de::AfterRefusal(t, false, -1.0f) == de::After::Nothing);
    Check("fallback: none is none", de::AfterRefusal(de::kHands, true, 50.0f) == de::After::Nothing);
    // tanto_impale.txt `fallback x`: the old way exactly (TantoImpale.h FallbackX).
    const tantoimpale::Config old = tantoimpale::Parse(true, "fallback x");
    Check("fallback: tanto `fallback x` is X in the slow motion only",
          tantoimpale::AfterRefusal(old, true, 100.0f) == de::After::PressX &&
              tantoimpale::AfterRefusal(old, false, 100.0f) == de::After::Nothing);
    const tantoimpale::Config own = tantoimpale::Parse(true, "");
    Check("fallback: tanto default is own",
          tantoimpale::AfterRefusal(own, true, 100.0f) == de::After::PressX &&
              tantoimpale::AfterRefusal(own, false, 100.0f) == de::After::OwnStrike &&
              tantoimpale::AfterRefusal(own, false, 300.0f) == de::After::Nothing);
    const tantoimpale::Config far = tantoimpale::Parse(true, "fallback_reach 400");
    Check("fallback: fallback_reach", tantoimpale::AfterRefusal(far, false, 300.0f) ==
                                          de::After::OwnStrike);
    Check("fallback: names", de::AfterName(de::After::OwnStrike)[0] != '?' &&
                                 de::FallbackName(de::Fallback::Own)[0] == 'o');
}

void TestModWindow() {
    const de::Rules& t = de::kTanto;
    de::ModWindow m;
    // The mod's perfect parry with the tanto arms it, at swing 7.
    const de::Event parry =
        Ev(de::Kind::PerfectParry, de::Source::Mod, de::Weapon::Tanto, 10000, 0xBEEF);
    Check("mod window: the mod's perfect parry arms it",
          m.Feed(parry, t, 7) == de::ModWindow::Change::Armed && m.armed() && m.count() == 1 &&
              m.attacker() == 0xBEEF);
    Check("mod window: not before the game's own would have started",
          !m.Live(10000 + t.modWaitMs - 1, t, false, 8));
    Check("mod window: live after the wait", m.Live(10000 + t.modWaitMs, t, false, 8));
    Check("mod window: never for the parry's own swing", !m.Live(10000 + t.modWaitMs, t, false, 7));
    Check("mod window: not while the game's own window is open",
          !m.Live(10000 + t.modWaitMs + 10, t, true, 8));
    Check("mod window: to its end, not after",
          m.Live(10000 + t.modWaitMs + t.modWindowMs, t, false, 8) &&
              !m.Live(10000 + t.modWaitMs + t.modWindowMs + 1, t, false, 8));
    Check("mod window: expired after its end", !m.Expired(10000 + t.modWaitMs + t.modWindowMs, t) &&
                                                   m.Expired(10000 + t.modWaitMs + t.modWindowMs + 1, t));
    m.Use();
    Check("mod window: one strike spends it", !m.Live(10000 + t.modWaitMs + 50, t, false, 9) &&
                                                  !m.Expired(20000, t));
    // The game's own perfect parry supersedes it.
    de::ModWindow g;
    g.Feed(parry, t, 3);
    Check("mod window: the game's own perfect parry supersedes it",
          g.Feed(Ev(de::Kind::PerfectParry, de::Source::Game, de::Weapon::Tanto, 10200), t, 3) ==
                  de::ModWindow::Change::Superseded &&
              !g.armed() && !g.Live(10000 + t.modWaitMs, t, false, 4));
    Check("mod window: a game window with nothing armed changes nothing",
          g.Feed(Ev(de::Kind::PerfectDodge, de::Source::Game, de::Weapon::Tanto, 10300), t, 3) ==
              de::ModWindow::Change::None);
    // Not armed by a soft parry, nor for the katana (no window in its row).
    de::ModWindow s;
    Check("mod window: a soft parry does not arm it",
          s.Feed(Ev(de::Kind::Parry, de::Source::Mod, de::Weapon::Tanto, 1), t, 1) ==
                  de::ModWindow::Change::None &&
              !s.armed());
    Check("mod window: the katana's row has none",
          s.Feed(Ev(de::Kind::PerfectParry, de::Source::Mod, de::Weapon::Katana, 1), de::kKatana,
                 1) == de::ModWindow::Change::None);
    Check("mod window: a clock before it is not live", !m.Live(5, t, false, 99));
}

// The perfect dodge's window: the dodge counter's with the katana (as before), the tanto
// impale's with the tanto.
void TestDodgeShare() {
    namespace ti = tsv::tantoimpale;
    namespace dc = tsv::dodgecounter;
    ti::Window katana;
    Check("dodge: with the katana a dodge's window is not the tanto impale's",
          katana.Update(1000, true, true, false) == ti::Window::Event::None);
    ti::Window tanto;
    Check("dodge: with the tanto it is", tanto.Update(1000, true, true, true) ==
                                             ti::Window::Event::Opened &&
                                             tanto.dodge() && tanto.Live(1000, 300.0f));
    Check("dodge: a parry's window is a parry's", [] {
        ti::Window w;
        return w.Update(10, true, false, true) == ti::Window::Event::Opened && !w.dodge();
    }());
    const dc::Config c;
    Check("dodge: the dodge counter asks with the katana",
          dc::Gate(c, true, true, false, false, 900.0f) == dc::Why::Ask &&
              dc::Gate(c, true, true, false, false, 900.0f, false) == dc::Why::Ask);
    Check("dodge: and yields to the tanto impale with the tanto",
          dc::Gate(c, true, true, false, false, 900.0f, true) == dc::Why::Tanto);
    Check("dodge: a parry's window stays not the dodge counter's",
          dc::Gate(c, true, false, false, false, 900.0f, true) == dc::Why::NotDodge);
    Check("dodge: the reason says itself", dc::WhyText(dc::Why::Tanto)[0] != '?');
}

}  // namespace

int main() {
    TestBus();
    TestRules();
    TestFallback();
    TestModWindow();
    TestDodgeShare();
    std::printf("defense events: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
