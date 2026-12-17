// Offline checks for the dash-kill after a perfect parry or dodge (src/game/ParryCounter.h,
// dodge_counter.txt `parry_counter`, `dodge_dash`, 2026-12-11).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

#include "game/DefenseEvents.h"
#include "game/DodgeCounter.h"
#include "game/ParryCounter.h"
#include "game/ParryWindow.h"
#include "game/PerfectSlow.h"

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", name);
    }
}

using tsv::dodgecounter::Config;
using tsv::dodgecounter::Parse;
using tsv::dodgecounter::ParryCounter;
namespace pc = tsv::parrycounter;
namespace defense = tsv::defense;
namespace pw = tsv::parrywindow;

// The tanto's own counter: the dash-kill after both, at any distance in reach; the katana's rules as they are.
void TestTanto() {
    const Config d = Parse("");
    Check("tanto: the dash-kill by default", d.tantoCounter == ParryCounter::Own && d.tantoSpeed == 450.0f);
    const Config t = pc::ForBlade(d, true);
    Check("tanto: after a parry and a dodge", t.parryCounter == ParryCounter::Own && t.dodgeDash == ParryCounter::Own);
    Check("tanto: the katana's are not touched", pc::ForBlade(d, false) == d);
    const Config g = pc::ForBlade(Parse("tanto_counter game parry_counter own"), true);
    Check("tanto: game turns both off", g.parryCounter == ParryCounter::Game && g.dodgeDash == ParryCounter::Game);
    Check("tanto: the file's speed", Parse("tanto_speed 700").tantoSpeed == 700.0f && !(Parse("tanto_speed 700") == d));
    pc::Window w;  // no katana's parry armed it: the slow motion alone opens it
    Check("tanto: the slow motion's window", w.Live(5000, t, true, false, 9) == pc::Source::GameParry &&
                                                 w.Live(5000, t, true, true, 9) == pc::Source::GameDodge &&
                                                 w.Live(5000, Parse("parry_counter game"), true, false, 9) == pc::Source::None);
    Check("tanto: always the dash, the katana's blade lands near", !pc::BladeLands(60.0f, true) &&
                                                                       pc::BladeLands(60.0f, false) && !pc::BladeLands(200.0f, false));
}

void TestFile() {
    const Config d = Parse("");
    Check("file: the dash-kill after a parry and after a dodge, a finisher, by default",
          d.parryCounter == ParryCounter::Own && d.dodgeDash == ParryCounter::Own && d.finisher);
    Check("file: counter_finisher", !Parse("counter_finisher own").finisher && Parse("counter_finisher game").finisher &&
                                        !(Parse("counter_finisher own") == d) && Parse("counter_finisher own").on);
    Check("file: parry_counter own", Parse("parry_counter own").parryCounter == ParryCounter::Own);
    Check("file: defaults", d.counterSpeed == 900.0f && d.counterRest == 300.0f && d.counterWait == 300 &&
                                d.parryCounterReach == 500.0f && d.parryCounterDamage == 4.0f);
    // The slow motion's words.
    Check("slow file: the game's numbers by default", d.slow.on && d.slow.depth == 0.1f &&
                                                          d.slow.holdMs == 1000 && d.slow.returnMs == 450);
    const Config s = Parse("perfect_slow game slow_depth 0.2 slow_time 1.5 slow_return 0.3 counter_rest 200 "
                           "counter_wait 600 dodge_least 0.1");
    Check("slow file: read", !s.slow.on && s.on && s.slow.depth == 0.2f && s.slow.holdMs == 1500 &&
                                 s.slow.returnMs == 300 && s.counterRest == 200.0f && s.counterWait == 600 &&
                                 s.dodgeLeast == 0.1f);
    Check("slow file: clamped", Parse("slow_depth 0").slow.depth == 0.05f && Parse("slow_time 99").slow.holdMs == 5000 &&
                                    Parse("slow_return 9").slow.returnMs == 2000 && Parse("dodge_least 3").dodgeLeast == 0.5f);
    Check("slow file: junk keeps it", Parse("slow_time soon").slow.holdMs == 1000 && Parse("counter_wait x").counterWait == 300);
    Check("slow file: changes the config", !(Parse("slow_time 2") == d) && !(Parse("dodge_least 0.2") == d) &&
                                               !(Parse("counter_wait 500") == d));
    // The owner's file of 2026-12-17.
    const Config owner = Parse("parry_window 1.8; dodge_window 1.5; perfect_speed 96");
    Check("slow file: the owner's keeps the defaults", owner.slow.on && owner.parryCounter == ParryCounter::Own &&
                                                           owner.window == 1.5f && owner.dodgeLeast == 0.25f);
    Check("file: parry_counter game", Parse("parry_counter game").parryCounter == ParryCounter::Game);
    Check("file: parry_counter off is game", Parse("parry_counter off").parryCounter == ParryCounter::Game);
    Check("file: dodge_dash game", Parse("dodge_dash game").dodgeDash == ParryCounter::Game &&
                                       Parse("dodge_dash game parry_counter own").parryCounter == ParryCounter::Own);
    Check("file: their word is not the dash strike's", Parse("parry_counter off dodge_dash off").on &&
                                                           !Parse("off parry_counter on").on);
    Check("file: an unknown word keeps own", Parse("parry_counter maybe").parryCounter == ParryCounter::Own);
    Check("file: counter_speed", Parse("counter_speed 500").counterSpeed == 500.0f);
    Check("file: counter_speed clamped", Parse("counter_speed 1").counterSpeed == 100.0f &&
                                             Parse("counter_speed 99999").counterSpeed == 5000.0f);
    Check("file: the dive's speed apart", Parse("counter_speed 500").speed == Config{}.speed);
    Check("file: reach", Parse("parry_counter_reach 250").parryCounterReach == 250.0f);
    Check("file: reach clamped", Parse("parry_counter_reach 5").parryCounterReach == 100.0f &&
                                     Parse("parry_counter_reach 5000").parryCounterReach == 1000.0f);
    Check("file: damage clamped", Parse("parry_counter_damage 0").parryCounterDamage == 0.5f &&
                                      Parse("parry_counter_damage 99").parryCounterDamage == 20.0f);
    Check("file: changes the config", !(Parse("dodge_dash game") == Parse("")) &&
                                          !(Parse("counter_speed 450") == Parse("")));
    char text[1024];
    tsv::dodgecounter::Describe(d, text, sizeof(text));
    Check("describe: the dash-kill", std::strstr(text, "dash-kill") != nullptr &&
                                         std::strstr(text, "dash strike") != nullptr);
    char tiny[16];
    tsv::dodgecounter::Describe(d, tiny, sizeof(tiny));
    Check("describe: a small buffer stays ended", std::strlen(tiny) < sizeof(tiny));
}

defense::Event Perfect(defense::Source source, defense::Weapon weapon) {
    defense::Event e;
    e.kind = defense::Kind::PerfectParry;
    e.source = source;
    e.weapon = weapon;
    return e;
}

void TestReads() {
    Check("reads: the mod's katana perfect", pc::Reads(Perfect(defense::Source::Mod, defense::Weapon::Katana)));
    Check("reads: not the tanto's", !pc::Reads(Perfect(defense::Source::Mod, defense::Weapon::Tanto)));
    Check("reads: not the hands'", !pc::Reads(Perfect(defense::Source::Mod, defense::Weapon::Hands)));
    Check("reads: not the game's (read live)", !pc::Reads(Perfect(defense::Source::Game, defense::Weapon::Katana)));
    defense::Event soft = Perfect(defense::Source::Mod, defense::Weapon::Katana);
    soft.kind = defense::Kind::Parry;
    Check("reads: not a soft parry", !pc::Reads(soft));
}

void TestWindow() {
    const Config own = Parse("parry_counter own");
    const Config game = Parse("parry_counter game dodge_dash game");
    pc::Window w;
    Check("window: nothing before a parry", w.Live(100, own, false, false, 1) == pc::Source::None);
    Check("window: the game's parry window", w.Live(100, own, true, false, 1) == pc::Source::GameParry);
    Check("window: the game's dodge window", w.Live(100, own, true, true, 1) == pc::Source::GameDodge);
    Check("window: game leaves the game's", w.Live(100, game, true, false, 1) == pc::Source::None &&
                                                w.Live(100, game, true, true, 1) == pc::Source::None);
    Check("window: dodge_dash game alone", w.Live(100, Parse("parry_counter own dodge_dash game"), true, true, 1) == pc::Source::None &&
                                               w.Live(100, Parse("parry_counter own dodge_dash game"), true, false, 1) ==
                                                   pc::Source::GameParry);
    w.Arm(10000, 0xA77AC, 7);
    Check("window: not the parry's own swing", w.Live(10300, own, false, false, 7) == pc::Source::None &&
                                                   w.Live(10300, own, true, false, 7) == pc::Source::None);
    Check("window: not before the wait", w.Live(10000 + pc::kWaitMs - 1, own, false, false, 8) == pc::Source::None);
    Check("window: the mod's parry", w.Live(10000 + pc::kWaitMs, own, false, false, 8) == pc::Source::ModParry);
    Check("window: the refused case (537 ms)", w.Live(10537, own, false, false, 8) == pc::Source::ModParry);
    Check("window: the game's slow motion after it", w.Live(10200, own, true, false, 8) == pc::Source::GameParry);
    Check("window: game: no window of the mod's", w.Live(10300, game, false, false, 8) == pc::Source::None);
    Check("window: the attacker", w.AttackerFor(10300) == 0xA77AC);
    Check("window: the attacker forgotten after", w.AttackerFor(10000 + pc::kWindowMs + 1) == 0);
    Check("window: shut after its length", w.Live(10000 + pc::kWindowMs + 1, own, false, false, 8) == pc::Source::None);
    Check("window: expired", w.Expired(10000 + pc::kWindowMs + 1) && !w.Expired(10500));
    w.Use();
    Check("window: one counter", w.Live(10300, own, false, false, 9) == pc::Source::None && !w.Expired(20000));
}

namespace ps = tsv::perfectslow;
using Ev = ps::Event;

void TestSlowCurve() {
    Check("curve: the depth at once", ps::Scale(0, 0.1f, 1000, 450) == 0.1f && ps::Scale(999, 0.1f, 1000, 450) == 0.1f);
    const float half = ps::Scale(1225, 0.1f, 1000, 450);
    Check("curve: half way back", std::fabs(half - 0.55f) < 0.01f);
    Check("curve: over", ps::Scale(1450, 0.1f, 1000, 450) == 1.0f && ps::Scale(99999, 0.1f, 1000, 450) == 1.0f);
    Check("curve: no return", ps::Scale(1000, 0.1f, 1000, 0) == 1.0f);
    Check("curve: depth 1 is none", ps::Scale(10, 1.0f, 1000, 450) == 1.0f);
}

void TestSlowMod() {
    // Bout 370, 10:01:04.683: the mod met the hit, the game graded nothing.
    const ps::Settings s;
    ps::Slow w;
    Check("mod: nothing at first", w.Update(1000, s, 1.0f, false, false, 0, false) == Ev::None && !w.on());
    Check("mod: judged", w.Judge(2000, ps::Kind::Parry, 0xA, 0));
    Check("mod: opens at once", w.Update(2000, s, 1.0f, false, false, 0, false) == Ev::OpenedByMod && w.on() &&
                                    w.counter() && w.number() == 1 && w.by() == ps::By::Mod);
    Check("mod: as deep as the game's", w.ScaleNow(2010, s) == 0.1f);
    Check("mod: the same parry shown twice", !w.Judge(2100, ps::Kind::Parry, 0xA, 0) && w.number() == 1);
    Check("mod: the mod's own scale is not the game's", w.Update(2100, s, 1.0f, false, false, 0, false) == Ev::None);
    w.Use();
    Check("mod: one counter", w.on() && !w.counter());
    Check("mod: climbing back", w.Update(3200, s, 1.0f, false, false, 0, false) == Ev::None && w.ScaleNow(3200, s) > 0.1f);
    Check("mod: ends", w.Update(3450, s, 1.0f, false, false, 0, false) == Ev::Ended && !w.on() &&
                           w.ScaleNow(3451, s) == 1.0f);
    Check("mod: lately", w.Lately(3800, 400) && !w.Lately(3900, 400));
    Check("mod: another parry, another one", w.Judge(5000, ps::Kind::Parry, 0xA, 0) && w.number() == 2 && !w.used());
    w.Update(5000, s, 1.0f, false, false, 0, false);
    Check("mod: a second enemy's parry in it starts it again", w.Judge(5800, ps::Kind::Parry, 0xB, 0) &&
                                                                   w.Update(5800, s, 1.0f, false, false, 0, false) == Ev::OpenedByMod &&
                                                                   w.ScaleNow(6700, s) == 0.1f);
}

void TestSlowGame() {
    const ps::Settings s;
    {
        // Bout 369, 08:39:34: B at .624, graded at .633, the game's 0.10 at .870.
        ps::Slow w;
        Check("game: the dodge graded", w.Judge(633, ps::Kind::Dodge, 0, ps::GameWait(9)));
        Check("game: waits for it", w.Update(800, s, 1.0f, true, true, 624, false) == Ev::None && !w.on());
        Check("game: granted", w.Update(870, s, 0.1f, true, true, 624, false) == Ev::Granted && w.by() == ps::By::Game);
        Check("game: the game's own scale held", w.ScaleNow(900, s) == 0.1f);
        Check("game: the same dodge graded again", !w.Judge(900, ps::Kind::Dodge, 0, 100));
        w.Update(1900, s, 0.68f, false, false, 624, false);
        Check("game: follows it back", std::fabs(w.ScaleNow(1900, s) - 0.68f) < 0.001f);
        Check("game: ends with it, never doubled", w.Update(2100, s, 1.0f, false, false, 624, false) == Ev::Ended);
        Check("game: no second one", w.Update(2200, s, 1.0f, false, false, 624, false) == Ev::None && !w.on());
    }
    {
        ps::Slow w;
        w.Judge(1000, ps::Kind::Parry, 0xA, ps::GameWait(150));
        Check("late: not yet", w.Update(1190, s, 1.0f, true, false, 850, false) == Ev::None);
        Check("late: the mod's after the wait", w.Update(1200, s, 1.0f, true, false, 850, false) == Ev::OpenedLate);
        Check("late: the game's joins", w.Update(1300, s, 0.1f, true, false, 850, false) == Ev::Joined);
        Check("late: the least of the two, not their product", w.ScaleNow(1300, s) == 0.1f);
        w.Update(2500, s, 0.4f, true, false, 850, false);
        Check("late: the game's lower one counts", std::fabs(w.ScaleNow(2500, s) - 0.4f) < 0.001f);
    }
    {
        // The game's own before the blades met: one parry.
        ps::Slow w;
        Check("first: the game's own, unjudged", w.Update(1200, s, 0.1f, true, false, 1000, false) == Ev::Granted &&
                                                     w.kind() == ps::Kind::Parry && w.attacker() == 0);
        Check("first: the sparks are the same one", !w.Judge(1260, ps::Kind::Parry, 0xA, 0) && w.attacker() == 0xA &&
                                                        w.number() == 1 && w.judgedAt() == 1260);
    }
    {
        // Bout 370, 10:12:01: 0.83 to 0.5 just after B, a kill's slowdown: no perfect dodge.
        ps::Slow w;
        Check("shallow: no perfect", w.Update(1000, s, 0.83f, true, true, 930, false) == Ev::None &&
                                         w.Update(1100, s, 0.5f, true, true, 930, false) == Ev::None && !w.on());
        Check("deep with no press: not a perfect's (the bow's)", w.Update(5000, s, 0.1f, false, false, 930, false) == Ev::None);
    }
    Check("wait: from the press", ps::GameWait(0) == 350 && ps::GameWait(150) == 200 && ps::GameWait(340) == 60 &&
                                      ps::GameWait(5000) == 60);
}

void TestSlowBlocked() {
    const ps::Settings s;
    ps::Slow w;
    w.Judge(1000, ps::Kind::Parry, 0xA, 0);
    Check("blocked: Mushin has the time", w.Update(1000, s, 1.0f, false, false, 0, true) == Ev::Blocked && !w.on() &&
                                              w.ScaleNow(1000, s) == 1.0f);
    Check("blocked: said once", w.Update(1010, s, 1.0f, false, false, 0, true) == Ev::None);
    w.Judge(2000, ps::Kind::Parry, 0xA, 0);
    w.Update(2000, s, 1.0f, false, false, 0, false);
    Check("blocked: ends early", w.Update(2100, s, 1.0f, false, false, 0, true) == Ev::Blocked && !w.on());
    ps::Settings off;
    off.on = false;
    w.Judge(3000, ps::Kind::Parry, 0xA, 0);
    Check("off: none", w.Update(3000, off, 1.0f, false, false, 0, false) == Ev::Blocked && !w.on());
    ps::Slow p;
    p.Judge(1000, ps::Kind::Parry, 0xA, 0);
    p.Update(1000, s, 1.0f, false, false, 0, false);
    Check("pause: nothing changes", p.Update(1100, s, 0.0f, false, false, 0, false) == Ev::None && p.on());
    Check("no scale read: the mod's all the same", p.Update(1200, s, std::numeric_limits<float>::quiet_NaN(), false,
                                                            false, 0, false) == Ev::None && p.ScaleNow(1200, s) == 0.1f);
}

void TestFresh() {
    // Bout 370, 10:01:04.683 to .858: the parry's own follow-through at 1376 cm/s, 175 ms after it.
    ps::FreshSwing f;
    Check("fresh: not before a perfect", !f.Ready(1000, 5000.0f, 1500.0f, 400));
    f.Arm(1000);
    f.Feed(1100, 900.0f, 300.0f);
    Check("fresh: the follow-through is none", !f.Ready(1175, 1376.0f, 400.0f, 150) && !f.Ready(1500, 2500.0f, 1500.0f, 400));
    f.Feed(1250, 250.0f, 300.0f);
    Check("fresh: rested, but too soon", f.rested() && !f.Ready(1350, 2000.0f, 1500.0f, 400));
    Check("fresh: too slow", !f.Ready(1500, 1499.0f, 1500.0f, 400));
    Check("fresh: a new swing", f.Ready(1500, 1500.0f, 1500.0f, 400));
    f.Arm(2000);
    Check("fresh: the next perfect wants its own rest", !f.Ready(2600, 3000.0f, 1500.0f, 400));
    f.Feed(2600, std::numeric_limits<float>::quiet_NaN(), 300.0f);
    Check("fresh: an unread speed is no rest", !f.rested());
    const float him[2] = {100.0f, 0.0f};
    const float across[2] = {0.0f, 900.0f}, at[2] = {900.0f, 0.0f}, away[2] = {-900.0f, 0.0f}, down[2] = {0.0f, 0.0f};
    Check("toward: across him, at him, down", ps::NotAway(across, him) && ps::NotAway(at, him) && ps::NotAway(down, him));
    Check("toward: not away from him", !ps::NotAway(away, him));
}

void TestTarget() {
    Check("target: the attacker within reach", pc::Choose(250.0f, 500.0f, true) == pc::Target::Attacker);
    Check("target: the attacker at the reach", pc::Choose(500.0f, 500.0f, false) == pc::Target::Attacker);
    Check("target: the attacker too far: the nearest", pc::Choose(600.0f, 500.0f, true) == pc::Target::Nearest);
    Check("target: the attacker gone: the nearest", pc::Choose(-1.0f, 500.0f, true) == pc::Target::Nearest);
    Check("target: nobody", pc::Choose(-1.0f, 500.0f, false) == pc::Target::None);
}

void TestGate() {
    Check("gate: 400 cm/s strikes", pc::Gate(400.0f, 400.0f, false, false, false) == pc::Why::Strike);
    Check("gate: slow", pc::Gate(399.0f, 400.0f, false, false, false) == pc::Why::Slow);
    Check("gate: NaN is slow", pc::Gate(std::numeric_limits<float>::quiet_NaN(), 400.0f, false, false, false) ==
                                   pc::Why::Slow);
    Check("gate: the tanto's own", pc::Gate(900.0f, 400.0f, true, false, false) == pc::Why::TantoInHand);
    Check("gate: a game move", pc::Gate(900.0f, 400.0f, false, true, false) == pc::Why::Moving);
    Check("gate: a dash out", pc::Gate(900.0f, 400.0f, false, false, true) == pc::Why::DashOut);
}

void TestAmount() {
    // The live case: 50 into 56 health was no kill; now a sure kill.
    Check("amount: a normal enemy dies", pc::Amount(25.0f, 56.0f, 0, 4.0f) > 56.0f);
    Check("amount: any health", pc::Amount(25.0f, 980.0f, 0, 4.0f) > 980.0f);
    Check("amount: an elite takes heavy damage", pc::Amount(25.0f, 300.0f, 1, 4.0f) == 100.0f);
    Check("amount: a boss too", pc::Amount(25.0f, 900.0f, 2, 4.0f) == 100.0f);
    Check("amount: no weapon known", pc::Amount(0.0f, 300.0f, 1, 4.0f) == 100.0f);
    Check("amount: no health known", pc::Amount(25.0f, 0.0f, 0, 4.0f) == 25.0f);
}

void TestCut() {
    // Jin at the origin facing +x toward him; a level slash at 160 cm, 20 cm to Jin's right (-y).
    const float feet[3] = {0.0f, 0.0f, 0.0f};
    const float toward[2] = {300.0f, 0.0f};
    const float neck[3] = {60.0f, -20.0f, 160.0f};
    const pc::Cut c = pc::CutOf(neck, feet, toward);
    Check("cut: the height", std::fabs(c.height - 160.0f) < 0.01f);
    Check("cut: the side", std::fabs(c.side - 20.0f) < 0.01f);
    const float low[3] = {50.0f, 0.0f, -40.0f};
    Check("cut: kept above the ground", pc::CutOf(low, feet, toward).height == pc::kLowest);
    const float wide[3] = {50.0f, 200.0f, 100.0f};
    Check("cut: the side kept on his body", pc::CutOf(wide, feet, toward).side == -pc::kSideMost);
    const float noWay[2] = {0.0f, 0.0f};
    Check("cut: no way: no side", pc::CutOf(neck, feet, noWay).side == 0.0f);
    // On him: 300 cm ahead, his feet 10 cm higher.
    const float his[3] = {300.0f, 0.0f, 10.0f};
    float at[3];
    pc::PlaceOn(c, his, toward, at);
    Check("cut: on him, at the neck's height", std::fabs(at[2] - 170.0f) < 0.01f);
    Check("cut: on him, Jin's right", std::fabs(at[0] - 300.0f) < 0.01f && std::fabs(at[1] + 20.0f) < 0.01f);
    Check("cut: full power at least the need", pc::FullPower(0.2f, 0.8f) > 0.8f);
    Check("cut: a harder swing keeps its own", pc::FullPower(2.0f, 0.8f) == 2.0f);
    Check("cut: NaN power is full", pc::FullPower(std::numeric_limits<float>::quiet_NaN(), 0.8f) > 0.8f);
}

// The hold helper (ParryWindow.h) kept from the first counter.
void TestEnd() {
    namespace ps = tsv::perfectslow;
    ps::Settings s;
    ps::Slow w;
    w.Judge(1000, ps::Kind::Dodge, 0, 100);
    // The game's own comes and stays at 0.1 while the mod holds the same: one slow motion, not many.
    Check("end: granted once", w.Update(1050, s, 0.1f, true, true, 900, false) == ps::Event::Granted);
    for (uint64_t t = 1080; t < 1900; t += 30) {
        Check("end: it stays open", w.Update(t, s, 0.1f, true, true, 900, false) == ps::Event::None && w.counter());
    }
    w.End(1900);
    Check("end: over at once, its counter used", !w.on() && !w.counter() && w.used() && w.ScaleNow(1900, s) == 1.0f);
    Check("end: the game's slot still deep opens none", w.Update(1930, s, 0.1f, true, true, 1500, false) == ps::Event::None && !w.on());
}

void TestHold() {
    pw::Intents in;
    in.Note(0xB00, 1000);
    Check("hold: a judgment waiting holds nothing", !in.ForcedPending(1100, 1000));
    in.Mark(0xB00, 1010, pw::Outcome::Forced, true);
    Check("hold: forced holds", in.ForcedPending(1100, 1000));
    in.Mark(0xB00, 1020, pw::Outcome::Perfect);
    Check("hold: the game's perfect: no hold", !in.ForcedPending(1100, 1000));
}

}  // namespace

int main() {
    TestFile();
    TestReads();
    TestWindow();
    TestSlowCurve();
    TestSlowMod();
    TestSlowGame();
    TestSlowBlocked();
    TestFresh();
    TestTarget();
    TestGate();
    TestTanto();
    TestEnd();
    TestAmount();
    TestCut();
    TestHold();
    std::printf("parry_counter_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
