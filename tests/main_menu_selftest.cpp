// Offline checks for the title menu (src/game/MainMenu.h): main_menu.txt, the label rules and
// what is done to each label.
//
//   build\bin\main_menu_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "game/MainMenu.h"

using namespace tsv::mainmenu;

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

std::vector<std::string> None() { return {}; }

void TestKey() {
    Check("key: upper case", Key("New Game") == "NEW GAME");
    Check("key: outer spaces off", Key("  Options \t") == "OPTIONS");
    Check("key: inner spaces kept", Key("Load  Game") == "LOAD  GAME");
    Check("key: empty", Key("   ").empty());
}

void TestDefaults() {
    const Settings s = Defaults();
    Decision d = Decide(s, "Continue", None());
    Check("default: Continue renamed Start", d.action == Action::Rename && d.to == "Start");
    d = Decide(s, "New Game", None());
    Check("default: New Game is Start with no Continue", d.action == Action::Rename && d.to == "Start");
    d = Decide(s, "New Game", {Key("Continue")});
    Check("default: New Game blanked when Continue is in the menu", d.action == Action::Hide);
    d = Decide(s, "NEW GAME", None());
    Check("default: any case", d.action == Action::Rename);
    Check("default: Legends blanked", Decide(s, "Legends", None()).action == Action::Hide);
    Check("default: Enter Legends Mode blanked",
          Decide(s, "Enter Legends Mode", None()).action == Action::Hide);
    Check("default: Iki Island blanked", Decide(s, "Iki Island", None()).action == Action::Hide);
    Check("default: New Game+ blanked, not taken for New Game",
          Decide(s, "New Game+", None()).action == Action::Hide);
    d = Decide(s, "Options", None());
    Check("default: Options small", d.action == Action::Small && std::fabs(d.scale - 0.7f) < 1e-6f);
    Check("default: Load Game kept", Decide(s, "Load Game", None()).action == Action::Keep);
    Check("default: Quit Game kept", Decide(s, "Quit Game", None()).action == Action::Keep);
    Check("default: other text kept", Decide(s, "Hiyoshi Springs", None()).action == Action::Keep);
    Check("default: empty kept", Decide(s, "", None()).action == Action::Keep);
    Check("default: a label inside a longer text is not it",
          Decide(s, "Continue to the next area", None()).action == Action::Keep);
}

void TestParse() {
    int bad = -1;
    Settings s = Parse("", &bad);
    Check("parse: empty is the defaults", bad == 0 && s.rules.size() == Defaults().rules.size() && s.log);

    s = Parse("# nothing\n\n   \n", &bad);
    Check("parse: comments and blanks", bad == 0 && s.rules.size() == Defaults().rules.size());

    s = Parse("rename Continue = Begin\n", &bad);
    Decision d = Decide(s, "continue", None());
    Check("parse: rename replaces the default", bad == 0 && d.action == Action::Rename && d.to == "Begin");
    Check("parse: rename keeps the rule count", s.rules.size() == Defaults().rules.size());

    s = Parse("rename New Game = Play unless Continue  # comment\n", &bad);
    d = Decide(s, "New Game", None());
    Check("parse: rename with unless", bad == 0 && d.action == Action::Rename && d.to == "Play");
    Check("parse: unless blanks", Decide(s, "New Game", {Key("CONTINUE")}).action == Action::Hide);

    s = Parse("hide Load Game\nkeep Options\nkeep Legends\n", &bad);
    Check("parse: hide", bad == 0 && Decide(s, "Load Game", None()).action == Action::Hide);
    Check("parse: keep drops a default", Decide(s, "Options", None()).action == Action::Keep &&
                                             Decide(s, "Legends", None()).action == Action::Keep);

    s = Parse("small Quit Game 0.5\r\n", &bad);
    d = Decide(s, "Quit Game", None());
    Check("parse: small with a CR", bad == 0 && d.action == Action::Small && std::fabs(d.scale - 0.5f) < 1e-6f);

    s = Parse("defaults off\nhide Legends\n", &bad);
    Check("parse: defaults off", bad == 0 && s.rules.size() == 1 &&
                                     Decide(s, "Continue", None()).action == Action::Keep &&
                                     Decide(s, "Legends", None()).action == Action::Hide);
    s = Parse("defaults off\ndefaults on\n", &bad);
    Check("parse: defaults on again", bad == 0 && s.rules.size() == Defaults().rules.size());

    s = Parse("log 0\n", &bad);
    Check("parse: log 0", bad == 0 && !s.log);

    s = Parse("small Options 0.1\nsmall Options 2\nsmall Options\nrename Continue\nrename = x\n"
              "rename Continue =\nhide\nfly away\nlog 2\ndefaults maybe\n",
              &bad);
    Check("parse: bad lines counted", bad == 10);
    Check("parse: bad lines change nothing", s.rules.size() == Defaults().rules.size() && s.log &&
                                                 Decide(s, "Options", None()).scale == 0.7f);

    s = Parse("rename Continue = " + std::string(65, 'x') + "\n", &bad);
    Check("parse: a new text over 64 refused", bad == 1 && Decide(s, "Continue", None()).to == "Start");

    s = Parse("hide Legends", &bad);
    Check("parse: no last newline", bad == 0 && Decide(s, "Legends", None()).action == Action::Hide);
}

void TestActionText() {
    Check("action text", std::string(ActionText(Action::Hide)) == "blanked" &&
                             std::string(ActionText(Action::Keep)) == "kept");
    Check("blank is not empty", std::string(kBlank).size() == 1);
}

}  // namespace

int main() {
    TestKey();
    TestDefaults();
    TestParse();
    TestActionText();
    std::printf("main_menu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
