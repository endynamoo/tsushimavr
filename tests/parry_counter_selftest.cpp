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

void TestFile() {
    const Config d = Parse("");
    Check("file: own by default", d.parryCounter == ParryCounter::Own && d.dodgeDash == ParryCounter::Own);
    Check("file: defaults", d.counterSpeed == 400.0f && d.parryCounterReach == 500.0f &&
                                d.parryCounterDamage == 4.0f);
    Check("file: parry_counter game", Parse("parry_counter game").parryCounter == ParryCounter::Game);
    Check("file: parry_counter off is game", Parse("parry_counter off").parryCounter == ParryCounter::Game);
    Check("file: dodge_dash game", Parse("dodge_dash game").dodgeDash == ParryCounter::Game &&
                                       Parse("dodge_dash game").parryCounter == ParryCounter::Own);
    Check("file: their word is not the dash strike's", Parse("parry_counter off dodge_dash off").on &&
                                                           !Parse("off parry_counter on").on);
    Check("file: an unknown word keeps own", Parse("parry_counter maybe").parryCounter == ParryCounter::Own);
    Check("file: counter_speed", Parse("counter_speed 500").counterSpeed == 500.0f);
    Check("file: counter_speed clamped", Parse("counter_speed 1").counterSpeed == 100.0f &&
                                             Parse("counter_speed 99999").counterSpeed == 3000.0f);
    Check("file: the dive's speed apart", Parse("counter_speed 500").speed == Config{}.speed);
    Check("file: reach", Parse("parry_counter_reach 250").parryCounterReach == 250.0f);
    Check("file: reach clamped", Parse("parry_counter_reach 5").parryCounterReach == 100.0f &&
                                     Parse("parry_counter_reach 5000").parryCounterReach == 1000.0f);
    Check("file: damage clamped", Parse("parry_counter_damage 0").parryCounterDamage == 0.5f &&
                                      Parse("parry_counter_damage 99").parryCounterDamage == 20.0f);
    Check("file: changes the config", !(Parse("dodge_dash game") == Parse("")) &&
                                          !(Parse("counter_speed 450") == Parse("")));
    char text[768];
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
    const Config own = Parse("");
    const Config game = Parse("parry_counter game dodge_dash game");
    pc::Window w;
    Check("window: nothing before a parry", w.Live(100, own, false, false, 1) == pc::Source::None);
    Check("window: the game's parry window", w.Live(100, own, true, false, 1) == pc::Source::GameParry);
    Check("window: the game's dodge window", w.Live(100, own, true, true, 1) == pc::Source::GameDodge);
    Check("window: game leaves the game's", w.Live(100, game, true, false, 1) == pc::Source::None &&
                                                w.Live(100, game, true, true, 1) == pc::Source::None);
    Check("window: dodge_dash game alone", w.Live(100, Parse("dodge_dash game"), true, true, 1) == pc::Source::None &&
                                               w.Live(100, Parse("dodge_dash game"), true, false, 1) ==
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
    TestTarget();
    TestGate();
    TestAmount();
    TestCut();
    TestHold();
    std::printf("parry_counter_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
