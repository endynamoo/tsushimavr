// Offline checks for the rescue during Jin's kills (src/game/Rescue.h, docs/RESCUE-AGGRESSION.md):
// the words in more_attackers.txt (and that the attackers' numbers ignore them), the kills it
// answers, who is sent in, the alarm, the wave and the cap decisions, the kill window and the hits.

#include "game/MoreAttackers.h"
#include "game/Rescue.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace tsv;
using rescue::Foe;
using rescue::Settings;
using rescue::Wave;
using rescue::Window;

namespace {
int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, double value = 0.0) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s value=%.3f\n", name, value);
    }
}
}  // namespace

int main() {
    // --- The words ---
    {
        const Settings s = rescue::Parse("");
        Check("no words: on, 3, 12 m, the alarm on",
              s.on && s.count == 3 && s.rangeM == 12.0f && s.alarm);
        Check("no text either", rescue::Parse(nullptr).on);
    }
    {
        const Settings s = rescue::Parse("8 8 0 1 8 3 6 4\nrescue off\n");
        Check("rescue off", !s.on);
        const Settings t = rescue::Parse("8 8 0 1 8 3 6 4\r\nrescue on\r\nrescue_count 2\r\nrescue_range 9.5\r\nrescue_alarm off\r\n");
        Check("count", t.count == 2, t.count);
        Check("range", t.rangeM == 9.5f, t.rangeM);
        Check("alarm off", !t.alarm);
        Check("and on", t.on);
    }
    {
        const Settings s = rescue::Parse("rescue_count 99\nrescue_range 500\n");
        Check("count held to the most", s.count == rescue::kMostRescuers, s.count);
        Check("range held to the most", s.rangeM == rescue::kMostRangeM, s.rangeM);
        const Settings t = rescue::Parse("rescue_count -4\nrescue_range 0.5\n");
        Check("count never below 0", t.count == 0, t.count);
        Check("range at least the least", t.rangeM == rescue::kLeastRangeM, t.rangeM);
        const Settings u = rescue::Parse("rescue_range nan\nrescue_count\nrescue maybe\n");
        Check("nonsense keeps the defaults", u.rangeM == 12.0f && u.count == 3 && u.on);
        const Settings v = rescue::Parse("rescue=off\nrescue_count: 1\n");
        Check("= and : work too", !v.on && v.count == 1, v.count);
    }
    {
        // The attackers' numbers never read the rescue's.
        const attackers::Settings a =
            attackers::Parse("8 8 0 1 8 3 6 4\nrescue on\nrescue_count 2\nrescue_range 9\n");
        Check("attackers: the numbers as before", a.melee == 8.0f && a.atOnce == 6 && a.often == 4.0f,
              a.melee);
        Check("attackers: the archer gap stays the default (not the rescue's 2)",
              a.archerGap == attackers::kDefaultArcherGap, a.archerGap);
        Check("attackers: ranged stays on (not the rescue's 9)", a.ranged);
        const attackers::Settings b = attackers::Parse("rescue_count 5\n3 2");
        Check("attackers: a rescue line first", b.melee == 3.0f && b.archers == 2.0f, b.melee);
        const attackers::Settings c = attackers::Parse("melee 2.5\narchers 1\n");
        Check("attackers: other words still skipped as before", c.melee == 2.5f && c.archers == 1.0f);
    }

    {
        const Settings d = rescue::Parse("");
        Check("interrupt and lift on by default", d.interrupt && d.lift);
        const Settings s = rescue::Parse("rescue_interrupt off\nrescue_lift off\n");
        Check("interrupt off", !s.interrupt);
        Check("lift off", !s.lift);
        Check("the others untouched", s.on && s.alarm && s.count == 3);
        const attackers::Settings a = attackers::Parse("8 8 0 1 8 3 6 4\nrescue_interrupt on\n");
        Check("attackers ignore rescue_interrupt", a.melee == 8.0f && a.often == 4.0f);
    }

    // --- The interrupt ---
    {
        Settings s;
        Check("a rescuer began 300 ms before, in the move: interrupt",
              rescue::ShouldInterrupt(s, true, 10300, 10000));
        Check("no rescuer began: not (the victim's own swing)", !rescue::ShouldInterrupt(s, true, 10300, 0));
        Check("too long ago", !rescue::ShouldInterrupt(s, true, 10000 + rescue::kHitAfterStartMs + 1, 10000));
        Check("just within", rescue::ShouldInterrupt(s, true, 10000 + rescue::kHitAfterStartMs, 10000));
        Check("not in the tail (the move is over)", !rescue::ShouldInterrupt(s, false, 10300, 10000));
        Check("a start after the hit's reading is not it", !rescue::ShouldInterrupt(s, true, 9000, 10000));
        s.interrupt = false;
        Check("rescue_interrupt off", !rescue::ShouldInterrupt(s, true, 10300, 10000));
        s.interrupt = true;
        s.on = false;
        Check("rescue off", !rescue::ShouldInterrupt(s, true, 10300, 10000));
    }
    {
        const std::string began = rescue::GateText(5, 5, 1);
        const std::string never = rescue::GateText(0, 0, 0);
        const std::string refused = rescue::GateText(9, 9, 0);
        const std::string own = rescue::GateText(9, 0, 0);
        Check("gate: began", began.find("began") != std::string::npos);
        Check("gate: never reached", never.find("never reached") != std::string::npos);
        Check("gate: the ask refused", refused.find("refused (+0xA7B830") != std::string::npos);
        Check("gate: his own checks", own.find("own checks") != std::string::npos);
    }

    // --- The kills ---
    {
        using gamemove::Kind;
        Check("finisher", rescue::KillName(Kind::Finisher) != nullptr);
        Check("assassination", rescue::KillName(Kind::Assassination) != nullptr);
        Check("backstab, execution, suffering, Kage-Kubi",
              rescue::KillName(Kind::Backstab) && rescue::KillName(Kind::Execution) &&
                  rescue::KillName(Kind::EndSuffering) && rescue::KillName(Kind::KageKubi));
        Check("not a counter, dash, Mushin or standoff",
              !rescue::KillName(Kind::Counter) && !rescue::KillName(Kind::DodgeDash) &&
                  !rescue::KillName(Kind::Mushin) && !rescue::KillName(Kind::MushinDive) &&
                  !rescue::KillName(Kind::Standoff) && !rescue::KillName(Kind::IaiCounter));
        Check("a finisher is in the open", rescue::OpenKill(Kind::Finisher));
        Check("an assassination may be quiet", !rescue::OpenKill(Kind::Assassination) &&
                                                   !rescue::OpenKill(Kind::Backstab));
        // 2026-12-11: a Kage-Kubi cut is a stab from the smoke, quiet like a backstab.
        Check("a Kage-Kubi cut may be quiet", !rescue::OpenKill(Kind::KageKubi));
        Check("a quiet kill nobody is aware of sends nobody",
              !rescue::SendsRescuers(Kind::Backstab, false) &&
                  !rescue::SendsRescuers(Kind::Assassination, false) &&
                  !rescue::SendsRescuers(Kind::KageKubi, false));
        Check("a quiet kill with someone aware sends them",
              rescue::SendsRescuers(Kind::Backstab, true) &&
                  rescue::SendsRescuers(Kind::KageKubi, true));
        Check("a finisher always sends them", rescue::SendsRescuers(Kind::Finisher, false) &&
                                                  rescue::SendsRescuers(Kind::Execution, false));
    }

    // --- Who is sent in ---
    {
        const uintptr_t victim = 0x100;
        const Foe foes[] = {
            {0x100, 50.0f, 0.0f, true},     // the victim: never
            {0x200, 900.0f, 0.0f, true},    // 9 m
            {0x300, 0.0f, 300.0f, false},   // 3 m
            {0x400, 1300.0f, 0.0f, true},   // 13 m: out of 12
            {0x500, 400.0f, 300.0f, true},  // 5 m
            {0x300, 100.0f, 0.0f, true},    // the same person twice
            {0, 10.0f, 0.0f, true},         // null
            {0x600, 600.0f, 800.0f, true},  // 10 m
        };
        Foe out[rescue::kMostRescuers];
        const int n = rescue::Choose(foes, 8, victim, 3, 12.0f, out);
        Check("three chosen", n == 3, n);
        Check("nearest first", n == 3 && out[0].who == 0x300 && out[1].who == 0x500 && out[2].who == 0x200);
        bool victimOut = true, farOut = true;
        for (int i = 0; i < n; ++i) {
            victimOut = victimOut && out[i].who != victim;
            farOut = farOut && out[i].who != 0x400;
        }
        Check("never the victim", victimOut);
        Check("never past the range", farOut);
        const int all = rescue::Choose(foes, 8, victim, 8, 12.0f, out);
        Check("all within range, once each", all == 4, all);
        Check("none asked", rescue::Choose(foes, 8, victim, 0, 12.0f, out) == 0);
        Check("nobody near", rescue::Choose(foes, 0, victim, 3, 12.0f, out) == 0);
        const int wide = rescue::Choose(foes, 8, victim, 8, 40.0f, out);
        Check("a wider range takes the 13 m one", wide == 5, wide);
    }

    // --- The alarm ---
    {
        using gamemove::Kind;
        Settings s;
        Check("a finisher alarms", rescue::ShouldAlarm(s, Kind::Finisher, false));
        Check("a quiet assassination does not", !rescue::ShouldAlarm(s, Kind::Assassination, false));
        Check("an assassination in a fight does", rescue::ShouldAlarm(s, Kind::Assassination, true));
        s.alarm = false;
        Check("rescue_alarm off: never", !rescue::ShouldAlarm(s, Kind::Finisher, true));
        s.alarm = true;
        s.on = false;
        Check("rescue off: never", !rescue::ShouldAlarm(s, Kind::Finisher, true));
    }

    // --- The wave and the cap ---
    {
        Check("a melee wave missing rescuers gets one", rescue::SetsWave(Wave::Melee, 2));
        Check("not when all are in it", !rescue::SetsWave(Wave::Melee, 0));
        Check("a ranged wave is replaced", rescue::SetsWave(Wave::Ranged, 1));
        Check("no wave: one is set", rescue::SetsWave(Wave::None, 1));
        Check("another kind (a standoff, a duel) never", !rescue::SetsWave(Wave::Other, 3));
        Check("a rescuer with an attack is told now", rescue::TellNow(true, 2, 1000));
        Check("also when held back (1) or not an attacker yet (0)",
              rescue::TellNow(true, 1, 5) && rescue::TellNow(true, 0, 5));
        Check("not without an attack picked", !rescue::TellNow(true, 2, INT32_MAX));
        Check("not in instruction 5", !rescue::TellNow(true, 5, 10));
        Check("not someone else", !rescue::TellNow(false, 2, 10));
    }

    // --- The kill's window ---
    {
        using gamemove::Kind;
        Window w;
        Check("nothing yet", w.Update(false, Kind::Finisher, 0, 1000) == Window::Step::None && !w.active());
        Check("a kill starts it", w.Update(true, Kind::Finisher, 0x100, 2000) == Window::Step::Started);
        const uint32_t g1 = w.generation();
        Check("it goes on", w.Update(true, Kind::Finisher, 0x100, 2500) == Window::Step::None && w.inMove());
        Check("the tail after it", w.Update(false, Kind::Finisher, 0, 3000) == Window::Step::None &&
                                       w.active() && !w.inMove());
        Check("the same kill again in the tail is not a new one",
              w.Update(true, Kind::Finisher, 0x100, 3200) == Window::Step::None && w.generation() == g1);
        Check("still in the tail", w.Update(false, Kind::Finisher, 0, 3200 + rescue::kTailMs - 1) ==
                                       Window::Step::None);
        Check("over after the tail", w.Update(false, Kind::Finisher, 0, 3200 + rescue::kTailMs) ==
                                         Window::Step::Ended && !w.active());
        Check("no summary owed", !w.TakeReplaced());
        Check("the next kill", w.Update(true, Kind::Assassination, 0x200, 9000) == Window::Step::Started &&
                                   w.generation() == g1 + 1 && w.kind() == Kind::Assassination &&
                                   w.victim() == 0x200 && !w.TakeReplaced());
        w.Update(false, Kind::Finisher, 0, 9100);
        Check("a chained kill in the tail is a new one",
              w.Update(true, Kind::Assassination, 0x300, 9200) == Window::Step::Started &&
                  w.generation() == g1 + 2 && w.victim() == 0x300);
        Check("and the last one's summary is owed", w.TakeReplaced() && !w.TakeReplaced());
    }

    // --- Jin's hits ---
    {
        rescue::Hits h;
        h.Start(100.0f);
        Check("no fall, no hit", !h.Read(100.0f) && h.hits() == 0);
        Check("a fall is a hit", h.Read(80.0f) && h.hits() == 1);
        Check("a heal is not", !h.Read(90.0f) && h.hits() == 1);
        Check("another", h.Read(70.0f) && h.hits() == 2 && h.first() == 100.0f && h.last() == 70.0f);
        Check("unread health is skipped", !h.Read(-1.0f) && !h.Read(NAN) && h.hits() == 2);
        rescue::Hits late;
        late.Start(-1.0f);
        Check("unknown at the start: the first reading is the start", !late.Read(50.0f) && late.Read(40.0f) &&
                                                                         late.first() == 50.0f);
    }

    std::printf("rescue_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
