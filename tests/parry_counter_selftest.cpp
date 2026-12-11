// Offline checks for the katana's own counter after a perfect parry the game did not honour
// (src/game/ParryCounter.h, dodge_counter.txt `parry_counter`, 2026-12-11).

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
    Check("file: own by default", Config{}.parryCounter == ParryCounter::Own &&
                                      Parse("").parryCounter == ParryCounter::Own);
    Check("file: parry_counter game", Parse("parry_counter game").parryCounter == ParryCounter::Game);
    Check("file: parry_counter off is game", Parse("parry_counter off").parryCounter == ParryCounter::Game);
    Check("file: parry_counter off leaves the dash strike on", Parse("parry_counter off").on);
    Check("file: parry_counter on leaves the dash strike off", !Parse("off parry_counter on").on &&
                                                                  Parse("off parry_counter on").parryCounter ==
                                                                      ParryCounter::Own);
    Check("file: parry_counter own", Parse("parry_counter game\nparry_counter own").parryCounter == ParryCounter::Own);
    Check("file: an unknown word keeps own", Parse("parry_counter maybe").parryCounter == ParryCounter::Own);
    Check("file: reach", Parse("parry_counter_reach 250").parryCounterReach == 250.0f);
    Check("file: reach clamped", Parse("parry_counter_reach 5").parryCounterReach == 100.0f &&
                                     Parse("parry_counter_reach 5000").parryCounterReach == 600.0f);
    Check("file: damage", Parse("parry_counter_damage 3").parryCounterDamage == 3.0f);
    Check("file: damage clamped", Parse("parry_counter_damage 0").parryCounterDamage == 0.5f &&
                                      Parse("parry_counter_damage 99").parryCounterDamage == 10.0f);
    Check("file: changes the config", !(Parse("parry_counter game") == Parse("")));
    Check("file: the others stay", Parse("parry_counter game speed 700").speed == 700.0f &&
                                       Parse("parry_window 1.3 parry_counter game").parryWindow == 1.3f);
    char text[768];
    tsv::dodgecounter::Describe(Parse(""), text, sizeof(text));
    Check("describe: own", std::strstr(text, "parry_counter own") != nullptr &&
                               std::strstr(text, "dash strike") != nullptr);
    tsv::dodgecounter::Describe(Parse("parry_counter game"), text, sizeof(text));
    Check("describe: game", std::strstr(text, "parry_counter game") != nullptr);
    char tiny[16];
    tsv::dodgecounter::Describe(Parse(""), tiny, sizeof(tiny));
    Check("describe: a small buffer stays ended", std::strlen(tiny) < sizeof(tiny));
}

void TestRules() {
    const defense::Rules own = pc::RulesOf(Parse(""));
    Check("rules: own opens a window", own.modWindowMs == pc::kWindowMs && own.modWaitMs == pc::kWaitMs);
    Check("rules: the dodge counter's speed", own.counterSpeed == Config{}.speed);
    Check("rules: reach and damage", own.fallbackReach == 350.0f && own.fallbackDamage == 2.0f);
    Check("rules: game opens none", pc::RulesOf(Parse("parry_counter game")).modWindowMs == 0);
    Check("rules: the katana's grading untouched", own.swingScale == defense::kKatana.swingScale &&
                                                       own.angleScale == defense::kKatana.angleScale);
    Check("rules: the katana's table row untouched", defense::kKatana.modWindowMs == 0);
}

defense::Event Perfect(defense::Source source, defense::Weapon weapon, uint64_t time, uintptr_t attacker = 0) {
    defense::Event e;
    e.kind = defense::Kind::PerfectParry;
    e.source = source;
    e.weapon = weapon;
    e.time = time;
    e.attacker = attacker;
    return e;
}

void TestReads() {
    Check("reads: the mod's katana perfect", pc::Reads(Perfect(defense::Source::Mod, defense::Weapon::Katana, 1)));
    Check("reads: not the tanto's (its own window)",
          !pc::Reads(Perfect(defense::Source::Mod, defense::Weapon::Tanto, 1)));
    Check("reads: not the hands' (the parry kick)", !pc::Reads(Perfect(defense::Source::Mod, defense::Weapon::Hands, 1)));
    Check("reads: the game's perfect of any weapon",
          pc::Reads(Perfect(defense::Source::Game, defense::Weapon::Tanto, 1)));
    defense::Event soft = Perfect(defense::Source::Mod, defense::Weapon::Katana, 1);
    soft.kind = defense::Kind::Parry;
    Check("reads: not a soft parry", !pc::Reads(soft));
}

// The live case: a perfect the game refused (no slow motion): the window opens and one swing
// strikes; the swing that made the parry never does.
void TestWindow() {
    const defense::Rules r = pc::RulesOf(Parse(""));
    defense::ModWindow w;
    Check("window: armed by the mod's perfect",
          w.Feed(Perfect(defense::Source::Mod, defense::Weapon::Katana, 10000, 0xA77AC), r, 7) ==
              defense::ModWindow::Change::Armed);
    Check("window: the attacker kept", w.attacker() == 0xA77AC);
    Check("window: not before the wait", !w.Live(10000 + pc::kWaitMs - 1, r, false, 8));
    Check("window: live after the wait", w.Live(10000 + pc::kWaitMs, r, false, 8));
    Check("window: live at 537 ms (the attack the mod met late)", w.Live(10537, r, false, 8));
    Check("window: not for the parry's own swing", !w.Live(10600, r, false, 7));
    Check("window: not in the game's window", !w.Live(10600, r, true, 8));
    Check("window: shut after its length", !w.Live(10000 + pc::kWaitMs + pc::kWindowMs + 1, r, false, 8));
    Check("window: expired after its length", w.Expired(10000 + pc::kWaitMs + pc::kWindowMs + 1, r));
    w.Use();
    Check("window: one strike", !w.Live(10600, r, false, 9));
    // The game honoured it: its slow motion (published as the game's perfect) supersedes.
    defense::ModWindow g;
    g.Feed(Perfect(defense::Source::Mod, defense::Weapon::Katana, 20000), r, 1);
    Check("window: the game's perfect supersedes",
          g.Feed(Perfect(defense::Source::Game, defense::Weapon::Katana, 20177), r, 1) ==
              defense::ModWindow::Change::Superseded);
    Check("window: superseded, never live", !g.Live(20500, r, false, 2));
    // parry_counter game: never armed.
    defense::ModWindow off;
    const defense::Rules game = pc::RulesOf(Parse("parry_counter game"));
    Check("window: game arms nothing",
          off.Feed(Perfect(defense::Source::Mod, defense::Weapon::Katana, 1000), game, 1) ==
                  defense::ModWindow::Change::None &&
              !off.Live(1500, game, false, 2));
}

void TestTarget() {
    Check("target: the attacker within reach", pc::Choose(250.0f, 350.0f, true) == pc::Target::Attacker);
    Check("target: the attacker at the reach", pc::Choose(350.0f, 350.0f, false) == pc::Target::Attacker);
    Check("target: the attacker too far: the nearest", pc::Choose(400.0f, 350.0f, true) == pc::Target::Nearest);
    Check("target: the attacker not strikable: the nearest", pc::Choose(-1.0f, 350.0f, true) == pc::Target::Nearest);
    Check("target: nobody", pc::Choose(-1.0f, 350.0f, false) == pc::Target::None);
}

void TestGate() {
    Check("gate: a fast swing strikes", pc::Gate(700.0f, 600.0f, false, false) == pc::Why::Strike);
    Check("gate: at the speed strikes", pc::Gate(600.0f, 600.0f, false, false) == pc::Why::Strike);
    Check("gate: slow", pc::Gate(599.0f, 600.0f, false, false) == pc::Why::Slow);
    Check("gate: NaN is slow", pc::Gate(std::numeric_limits<float>::quiet_NaN(), 600.0f, false, false) ==
                                   pc::Why::Slow);
    Check("gate: the tanto's own", pc::Gate(900.0f, 600.0f, true, false) == pc::Why::TantoInHand);
    Check("gate: a game move", pc::Gate(900.0f, 600.0f, false, true) == pc::Why::Moving);
}

// The hold: a judged attack whose grade the game forces toward its perfect.
void TestHold() {
    pw::Intents in;
    in.Note(0xB00, 1000);
    Check("hold: a judgment waiting holds nothing", !in.ForcedPending(1100, 1000));
    in.Mark(0xB00, 1010, pw::Outcome::Forced, true);
    Check("hold: forced holds", in.ForcedPending(1100, 1000));
    Check("hold: not a judgment before the parry", !in.ForcedPending(1100, 50));
    in.Mark(0xB00, 1020, pw::Outcome::Perfect);
    Check("hold: the game's perfect: no hold (its slow motion supersedes)", !in.ForcedPending(1100, 1000));
    pw::Intents un;
    un.Note(0xC00, 1000);
    un.Mark(0xC00, 1010, pw::Outcome::GuardUp);
    Check("hold: unblockable holds nothing (the live case)", !un.ForcedPending(1100, 1000));
    pw::Intents late;
    late.Note(0xD00, 1000);
    late.Mark(0xD00, 1010, pw::Outcome::Forced);
    pw::Intents::Answer a;
    while (late.NextAnswer(1000 + pw::kIntentMs + 1, &a)) {
    }
    Check("hold: an answered judgment holds nothing", !late.ForcedPending(1000 + pw::kIntentMs + 1, 5000));
}

}  // namespace

int main() {
    TestFile();
    TestRules();
    TestReads();
    TestWindow();
    TestTarget();
    TestGate();
    TestHold();
    std::printf("parry_counter_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
