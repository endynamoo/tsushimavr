// Offline checks for flat_ui.txt (src/xr/FlatUi.h): the words, the modal screens, and when the
// game's flat image goes on the floating screen in play and when it leaves.
//
//   build\bin\flat_ui_selftest.exe

#include <cstdio>
#include <cstring>
#include <string>

#include "xr/FlatUi.h"

using namespace tsv;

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

void TestParse() {
    using flatui::Mode;
    Check("parse: no text is auto", flatui::Parse("").mode == Mode::Auto);
    Check("parse: auto", flatui::Parse("auto\n").mode == Mode::Auto);
    Check("parse: always", flatui::Parse("always\r\n").mode == Mode::Always);
    Check("parse: never", flatui::Parse("never").mode == Mode::Never);
    Check("parse: upper case", flatui::Parse("ALWAYS").mode == Mode::Always);
    Check("parse: a comment", flatui::Parse("# never\nalways # never\n").mode == Mode::Always);
    Check("parse: the last word wins", flatui::Parse("never\nauto\n").mode == Mode::Auto);
    const flatui::Config odd = flatui::Parse("sometimes\n");
    Check("parse: an unknown word is flagged", odd.unknown);
    Check("parse: and leaves it auto", odd.mode == Mode::Auto);
    Check("parse: known words are not flagged", !flatui::Parse("never\n").unknown);
    Check("names", std::strcmp(flatui::Name(Mode::Auto), "auto") == 0 &&
                       std::strcmp(flatui::Name(Mode::Always), "always") == 0 &&
                       std::strcmp(flatui::Name(Mode::Never), "never") == 0);
}

gamemenu::Screen Cmenu(bool active) {
    gamemenu::Screen s;
    s.present = true;
    s.menu = true;
    s.menuActive = active;
    return s;
}

void TestScreens() {
    // The ids by name, so the list cannot drift from the game's enum.
    for (const char* name : {"HaikuMenu", "PlayerChoiceMenu", "StartMissionMenu", "SurveyLandscapeMenu",
                             "MissionFail", "ConfirmationPopup", "RewardCelebration",
                             "ToolUnlockFullscreen", "UpsellNotification", "LegendsInvite"}) {
        Check(name, flatui::IsModalScreen(gamemenu::ScreenId(name)));
    }
    for (const char* name : {"HeroHealth", "SaveNotification", "PauseMenu", "WorldMap", "Letterbox",
                             "SkipCutscene", "BlackScreen", "MovieText"}) {
        Check(name, !flatui::IsModalScreen(gamemenu::ScreenId(name)));
    }
    const int tool = gamemenu::ScreenId("ToolUnlockFullscreen");
    Check("a card waits: menu active", flatui::ModalScreenUp(tool, Cmenu(true)));
    Check("a card hidden, menu inactive: no", !flatui::ModalScreenUp(tool, Cmenu(false)));
    gamemenu::Screen shownCard = Cmenu(false);
    shownCard.shown = true;
    shownCard.active = true;
    Check("a CMenu goes by its menu, not shown", !flatui::ModalScreenUp(tool, shownCard));
    gamemenu::Screen plain;
    plain.present = true;
    plain.shown = true;
    plain.active = true;
    const int choice = gamemenu::ScreenId("PlayerChoiceMenu");
    Check("a plain screen shown and active", flatui::ModalScreenUp(choice, plain));
    plain.active = false;
    Check("a plain screen shown, not active: no", !flatui::ModalScreenUp(choice, plain));
    Check("not registered: no", !flatui::ModalScreenUp(choice, gamemenu::Screen{}));
    Check("not a modal screen: no", !flatui::ModalScreenUp(gamemenu::ScreenId("PauseMenu"), Cmenu(true)));
}

flatui::Inputs Play() {
    flatui::Inputs in;
    in.play = true;
    return in;
}

// Runs the gate from `from` to `to` ms in 11 ms steps; returns the last decision, and whether
// any step started or ended it.
flatui::Decision Run(flatui::Gate& g, flatui::Mode m, const flatui::Inputs& in, uint64_t from,
                     uint64_t to, bool* started = nullptr, bool* ended = nullptr) {
    flatui::Decision d;
    for (uint64_t t = from; t <= to; t += 11) {
        d = g.Update(m, in, t);
        if (started && d.started) *started = true;
        if (ended && d.ended) *ended = true;
    }
    return d;
}

void TestTriggers() {
    using flatui::Mode;
    flatui::Inputs in = Play();
    Check("nothing waits: nothing", flatui::Triggers(Mode::Auto, in, false) == 0);
    in.timeStop = true;
    Check("a time stop", flatui::Triggers(Mode::Auto, in, false) == flatui::kTimeStop);
    in.timeStop = false;
    in.promptStops = 2;
    Check("a prompt stop", flatui::Triggers(Mode::Auto, in, false) == flatui::kPromptStop);
    in.promptStops = 0;
    in.modalScreen = 85;
    Check("a modal screen", flatui::Triggers(Mode::Auto, in, false) == flatui::kScreen);
    in.modalScreen = -1;
    in.gameMenu = true;
    Check("a game menu screen", flatui::Triggers(Mode::Auto, in, false) == flatui::kGameMenu);
    in.gameMenu = false;
    in.card = true;
    Check("auto: a card alone does not start it", flatui::Triggers(Mode::Auto, in, false) == 0);
    Check("auto: a card keeps it up", flatui::Triggers(Mode::Auto, in, true) == flatui::kCard);
    Check("always: a card alone", flatui::Triggers(Mode::Always, in, false) == flatui::kCard);
    in.hud = gamehud::Mode::Off;
    Check("always, game_hud off: a card alone does not", flatui::Triggers(Mode::Always, in, false) == 0);
    in.timeStop = true;
    Check("game_hud off: a time stop still does, with its card",
          flatui::Triggers(Mode::Always, in, false) == (flatui::kTimeStop | flatui::kCard));
    Check("never: nothing", flatui::Triggers(Mode::Never, in, false) == 0);
    in.play = false;
    Check("out of play: nothing (the screen is up anyway)", flatui::Triggers(Mode::Auto, in, false) == 0);
    in.play = true;
    in.ownMenu = true;
    Check("the mod's own menu: nothing", flatui::Triggers(Mode::Auto, in, false) == 0);
}

void TestGate() {
    using flatui::Mode;
    {
        flatui::Gate g;
        flatui::Inputs in = Play();
        Check("idle: hidden", !Run(g, Mode::Auto, in, 1000, 3000).show);
        in.timeStop = true;
        bool started = false;
        flatui::Decision d = Run(g, Mode::Auto, in, 3011, 3011 + flatui::kSettleMs - 20, &started);
        Check("settling: not yet", !d.show && !started);
        d = Run(g, Mode::Auto, in, 3011 + flatui::kSettleMs, 3011 + flatui::kSettleMs + 50, &started);
        Check("settled: shown", d.show && started);
        d = Run(g, Mode::Auto, in, 3500, 9000);
        Check("held while the time is stopped", d.show && d.why == flatui::kTimeStop);
        in.timeStop = false;
        bool ended = false;
        d = Run(g, Mode::Auto, in, 9011, 9011 + flatui::kHoldMs - 20, nullptr, &ended);
        Check("dismissed: held a moment (no flicker)", d.show && !ended);
        d = Run(g, Mode::Auto, in, 9011 + flatui::kHoldMs, 9011 + flatui::kHoldMs + 50, nullptr, &ended);
        Check("dismissed: then hidden", !d.show && ended);
    }
    {
        // A card the mod stamps out (item_banner.txt: 100-150 ms) never shows it.
        flatui::Gate g;
        flatui::Inputs in = Play();
        in.promptStops = 1;
        in.modalScreen = 83;
        bool started = false;
        Run(g, Mode::Auto, in, 1000, 1150, &started);
        in.promptStops = 0;
        in.modalScreen = -1;
        Run(g, Mode::Auto, in, 1161, 3000, &started);
        Check("a stamped-out card never shows it", !started);
    }
    {
        // A flicker between two triggers keeps it up.
        flatui::Gate g;
        flatui::Inputs in = Play();
        in.modalScreen = 85;
        Run(g, Mode::Auto, in, 0, 1000);
        in.modalScreen = -1;
        bool ended = false;
        Run(g, Mode::Auto, in, 1011, 1300, nullptr, &ended);
        in.timeStop = true;
        const flatui::Decision d = Run(g, Mode::Auto, in, 1311, 2000, nullptr, &ended);
        Check("a gap shorter than the hold: kept up", d.show && !ended);
    }
    {
        // Auto: the card keeps it up after the stop goes, at most kCardKeepMs.
        flatui::Gate g;
        flatui::Inputs in = Play();
        in.promptStops = 1;
        in.card = true;
        Run(g, Mode::Auto, in, 0, 1000);
        in.promptStops = 0;
        flatui::Decision d = Run(g, Mode::Auto, in, 1011, 1011 + flatui::kCardKeepMs - 100);
        Check("auto: the card keeps it", d.show && d.why == flatui::kCard);
        bool ended = false;
        d = Run(g, Mode::Auto, in, 1011 + flatui::kCardKeepMs - 89,
                1011 + flatui::kCardKeepMs + flatui::kHoldMs + 100, nullptr, &ended);
        Check("auto: not for ever (a stuck card does not cover play)", !d.show && ended);
        d = Run(g, Mode::Auto, in, 20000, 30000);
        Check("auto: the stuck card alone does not bring it back", !d.show);
    }
    {
        // Always: a card alone shows it, and keeps it while it is held.
        flatui::Gate g;
        flatui::Inputs in = Play();
        in.card = true;
        flatui::Decision d = Run(g, Mode::Always, in, 0, 20000);
        Check("always: a card alone, held", d.show && d.why == flatui::kCard);
        in.card = false;
        d = Run(g, Mode::Always, in, 20011, 22000);
        Check("always: gone with the card", !d.show);
    }
    {
        // Out of play, or the mod's menu, ends it at once.
        flatui::Gate g;
        flatui::Inputs in = Play();
        in.timeStop = true;
        Run(g, Mode::Auto, in, 0, 1000);
        in.play = false;
        bool ended = false;
        flatui::Decision d = Run(g, Mode::Auto, in, 1011, 1011, nullptr, &ended);
        Check("out of play: ended at once", !d.show && ended);
        in.play = true;
        Run(g, Mode::Auto, in, 1022, 2000);
        in.ownMenu = true;
        ended = false;
        d = Run(g, Mode::Auto, in, 2011, 2011, nullptr, &ended);
        Check("the mod's menu: ended at once", !d.show && ended);
    }
    {
        flatui::Gate g;
        flatui::Inputs in = Play();
        in.timeStop = true;
        in.modalScreen = 82;
        Check("never: nothing shown", !Run(g, Mode::Never, in, 0, 5000).show);
    }
    {
        // A game menu screen alone (its watch already waited for its signs to go): no hold after
        // it, back to the eyes at once (each pause menu closed with 0.6 s more of the flat screen).
        flatui::Gate g;
        flatui::Inputs in = Play();
        in.gameMenu = true;
        flatui::Decision d = Run(g, Mode::Auto, in, 0, 2000);
        Check("game menu: shown", d.show && d.why == flatui::kGameMenu);
        in.gameMenu = false;
        bool ended = false;
        d = Run(g, Mode::Auto, in, 2011, 2011, nullptr, &ended);
        Check("game menu alone: ended at once, no hold", !d.show && ended);
        // With a time stop as well, the hold stays.
        in.gameMenu = true;
        in.timeStop = true;
        Run(g, Mode::Auto, in, 3000, 5000);
        in.gameMenu = false;
        in.timeStop = false;
        ended = false;
        d = Run(g, Mode::Auto, in, 5011, 5011 + flatui::kHoldMs - 20, nullptr, &ended);
        Check("game menu and a time stop: held a moment", d.show && !ended);
    }
}

void TestDescribe() {
    const std::string s = flatui::Describe(flatui::kScreen | flatui::kTimeStop, 85, -1);
    Check("describe: the screen's name", s.find("ToolUnlockFullscreen") != std::string::npos);
    Check("describe: the time stop", s.find("time stopped") != std::string::npos);
    Check("describe: a game menu not read",
          flatui::Describe(flatui::kGameMenu, -1, -1).find("not read") != std::string::npos);
    Check("describe: nothing", flatui::Describe(0, -1, -1) == "nothing");
    Check("describe: the card", flatui::Describe(flatui::kCard | flatui::kPromptStop, -1, -1).find("card on the HUD") !=
                                    std::string::npos);
}

}  // namespace

int main() {
    TestParse();
    TestScreens();
    TestTriggers();
    TestGate();
    TestDescribe();
    std::printf("flat_ui_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
