// Offline checks for the in-game VR menu on the menu button (docs/VR-MAIN-MENU.md section 4.6):
// menu_button.txt, where each press of the button goes, the let-go after closing, the game menu
// watch (bout 251), the pages and the state machine (game/InGameMenu.h), the Equipment
// placeholder (InGameMenuEquipment.h) and the picture (InGameMenuPanel.h).
//
//   build/bin/in_game_menu_selftest.exe

#include <cstdio>
#include <string>
#include <vector>

#include "game/InGameMenu.h"
#include "game/InGameMenuEquipment.h"
#include "game/InGameMenuPanel.h"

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

namespace ig = tsv::ingamemenu;

void TestSwitch() {
    ig::Settings s = ig::SettingsFromText("");
    Check("no file: vr", s.mode == ig::ButtonMode::Vr);
    Check("no file: pause on", s.pause);
    Check("no file: screen on", s.screen);
    s = ig::SettingsFromText("game\n");
    Check("game", s.mode == ig::ButtonMode::Game);
    s = ig::SettingsFromText("  GAME  # the old way\r\nvr\n");
    Check("the last line wins", s.mode == ig::ButtonMode::Vr);
    s = ig::SettingsFromText("# game\n");
    Check("a comment is nothing", s.mode == ig::ButtonMode::Vr);
    s = ig::SettingsFromText("pause off\nscreen off\n");
    Check("pause off", !s.pause);
    Check("screen off", !s.screen);
    s = ig::SettingsFromText("pauses off\ngamer\n");
    Check("other words are nothing: pause", s.pause);
    Check("other words are nothing: mode", s.mode == ig::ButtonMode::Vr);
}

ig::RouteIn Press(bool down, ig::ButtonMode mode = ig::ButtonMode::Vr) {
    ig::RouteIn in;
    in.button = down;
    in.mode = mode;
    return in;
}

void TestRouting() {
    {
        ig::Router r;
        ig::RouteOut o = r.Update(Press(true));
        Check("vr: a press opens", o.open && o.press && !o.startToGame);
        o = r.Update(Press(true));
        Check("vr: held, nothing more", !o.open && !o.press && !o.startToGame);
        o = r.Update(Press(false));
        ig::RouteIn in = Press(true);
        in.open = true;
        o = r.Update(in);
        Check("vr: a press with it open closes", o.close && !o.open && !o.startToGame);
    }
    {
        ig::Router r;
        bool start = false;
        for (int i = 0; i < 10; ++i) start = start || r.Update(Press(i % 2 == 0)).startToGame;
        Check("vr: START never reaches the game", !start);
    }
    {
        ig::Router r;
        ig::RouteOut o = r.Update(Press(true, ig::ButtonMode::Game));
        Check("game: the button is START", o.startToGame && !o.open);
        o = r.Update(Press(true, ig::ButtonMode::Game));
        Check("game: held, START held", o.startToGame);
        o = r.Update(Press(false, ig::ButtonMode::Game));
        Check("game: let go, START let go", !o.startToGame);
    }
    {
        ig::Router r;
        ig::RouteIn in = Press(true);
        in.gameMenu = true;
        ig::RouteOut o = r.Update(in);
        Check("game menu up: the press is the game's", o.startToGame && !o.open);
        in.gameMenu = false;  // its menu closed while the button is still held
        o = r.Update(in);
        Check("game menu: held to the end", o.startToGame && !o.open);
        o = r.Update(Press(false));
        Check("game menu: let go", !o.startToGame);
        o = r.Update(Press(true));
        Check("then a press opens ours again", o.open && !o.startToGame);
    }
    {
        ig::Router r;
        ig::RouteIn in = Press(true);
        in.bootMenu = true;
        ig::RouteOut o = r.Update(in);
        Check("boot menu: nothing", !o.open && !o.startToGame && o.press);
        r.Update(Press(false));
        in = Press(true);
        in.guideOpen = true;
        o = r.Update(in);
        Check("guide open: nothing", !o.open && !o.startToGame);
    }
}

void TestLetGo() {
    ig::LetGo l;
    Check("not armed: free", !l.Update(true));
    l.Arm();
    Check("armed and held: neutral", l.Update(true));
    Check("still held", l.Update(true));
    Check("let go: free", !l.Update(false));
    Check("pressed again: free", !l.Update(true));
}

void TestGameMenuWatch() {
    ig::GameMenuWatch w;
    Check("nothing at first", w.Update(false, 1000) == ig::MenuEvent::None && !w.up());
    Check("signs: opened at once", w.Update(true, 1100) == ig::MenuEvent::Opened && w.up());
    Check("still up", w.Update(true, 1200) == ig::MenuEvent::None);
    Check("a flicker keeps it up", w.Update(false, 1300) == ig::MenuEvent::None && w.up());
    Check("back", w.Update(true, 1400) == ig::MenuEvent::None && w.up());
    w.Update(false, 2000);
    Check("not yet closed", w.Update(false, 2000 + ig::kGameMenuCloseMs - 1) == ig::MenuEvent::None);
    Check("closed after the wait", w.Update(false, 2000 + ig::kGameMenuCloseMs) == ig::MenuEvent::Closed && !w.up());
    Check("since", w.since() == 1100);
}

ig::Input Idle() { return ig::Input{}; }

// Clicks with the stick's A: arms first (a frame without A), then A down.
ig::Output ClickA(ig::Machine& m) {
    m.Update(Idle());
    ig::Input in;
    in.a = true;
    return m.Update(in);
}

ig::Output Flick(ig::Machine& m, float y) {
    m.Update(Idle());
    ig::Input in;
    in.stickY = y;
    return m.Update(in);
}

ig::Output PressB(ig::Machine& m) {
    m.Update(Idle());
    ig::Input in;
    in.b = true;
    return m.Update(in);
}

int FindButton(const ig::Machine& m, ig::Item item, int index = -1) {
    const auto b = m.Buttons();
    for (size_t i = 0; i < b.size(); ++i) {
        if (b[i].item == item && (index < 0 || b[i].index == index)) return static_cast<int>(i);
    }
    return -1;
}

// A laser click on a button: on it with the trigger let go, then pulled.
ig::Output LaserClick(ig::Machine& m, ig::Item item, int index = -1) {
    const int i = FindButton(m, item, index);
    const auto b = m.Buttons()[static_cast<size_t>(i)];
    ig::Input in;
    in.hand[1].onPanel = true;
    in.hand[1].u = (b.x0 + b.x1) * 0.5f / ig::kWidth;
    in.hand[1].v = (b.y0 + b.y1) * 0.5f / ig::kHeight;
    m.Update(in);
    in.hand[1].trigger = 1.0f;
    return m.Update(in);
}

void TestMachine() {
    ig::Machine m;
    m.Open({"Equipment", "Settings"});
    Check("opens on the first page", m.page() == ig::Page::Main);
    Check("Resume first", m.focus() == FindButton(m, ig::Item::Resume));
    Check("buttons: 3 + 2 pages + quit", m.Buttons().size() == 6);
    {
        // The trigger held from before the opening never clicks.
        ig::Input in;
        const auto b = m.Buttons()[0];
        in.hand[0].onPanel = true;
        in.hand[0].u = (b.x0 + b.x1) * 0.5f / ig::kWidth;
        in.hand[0].v = (b.y0 + b.y1) * 0.5f / ig::kHeight;
        in.hand[0].trigger = 1.0f;
        const ig::Output o = m.Update(in);
        Check("a held trigger does not click", o.action == ig::Action::None && o.clicked == ig::Item::None);
        Check("the hover ticks", o.hoverTick[0]);
    }
    {
        ig::Machine r;
        r.Open({});
        ig::Input in;
        in.a = true;
        Check("an A held from the opening does not click", r.Update(in).action == ig::Action::None);
        Check("A clicks Resume", ClickA(r).action == ig::Action::Resume);
    }
    Check("laser: Game menu", LaserClick(m, ig::Item::GameMenu).action == ig::Action::GameMenu);
    Check("laser: Map", LaserClick(m, ig::Item::Map).action == ig::Action::Map);
    Check("B on the first page closes", PressB(m).action == ig::Action::Close);
    {
        const ig::Output o = LaserClick(m, ig::Item::OpenPage, 1);
        Check("a page opens", o.action == ig::Action::OpenPage && o.page == 1 && m.page() == ig::Page::Added &&
                                  m.added() == 1);
        ig::PageContent c;
        c.title = "Settings";
        c.lines = {"line"};
        c.rows.push_back({"guide", "Controls guide", true, false, false});
        c.rows.push_back({"off", "Greyed", false, false, false});
        m.SetContent(c);
        Check("its rows and Back", m.Buttons().size() == 3);
        const ig::Output r = LaserClick(m, ig::Item::Row, 0);
        Check("a row", r.action == ig::Action::Row && r.rowId == "guide" && r.page == 1);
        const ig::Output g = LaserClick(m, ig::Item::Row, 1);
        Check("a greyed row: refused", g.refused && g.action == ig::Action::None);
        Check("the stick skips the greyed row", (Flick(m, -1.0f), m.focus()) != FindButton(m, ig::Item::Row, 1));
        const ig::Output b = PressB(m);
        Check("B on a page goes back", b.action == ig::Action::None && m.page() == ig::Page::Main);
    }
    {
        LaserClick(m, ig::Item::Quit);
        Check("Quit asks first", m.page() == ig::Page::ConfirmQuit);
        Check("No goes back", LaserClick(m, ig::Item::No).action == ig::Action::None && m.page() == ig::Page::Main);
        LaserClick(m, ig::Item::Quit);
        Check("Yes quits", LaserClick(m, ig::Item::Yes).action == ig::Action::Quit);
    }
    {
        ig::Machine s;
        s.Open({});
        Flick(s, -1.0f);
        Check("stick down: Game menu", s.focus() == FindButton(s, ig::Item::GameMenu));
        Flick(s, 1.0f);
        Flick(s, 1.0f);
        Check("stick up wraps to Quit", s.focus() == FindButton(s, ig::Item::Quit));
    }
    {
        ig::Machine many;
        many.Open({"a", "b", "c", "d", "e", "f", "g"});
        Check("at most kMaxPages pages", many.pages().size() == static_cast<size_t>(ig::kMaxPages));
        for (const auto& b : many.Buttons()) {
            Check("every button on the panel", b.x0 >= 0 && b.y0 >= 0 && b.x1 <= ig::kWidth && b.y1 <= ig::kHeight);
        }
    }
    Check("rows under many lines fit", ig::RowsShown(ig::kMaxLines, 6) <= 6 &&
                                           ig::RowsTop(ig::kMaxLines) + static_cast<int>(ig::RowsShown(ig::kMaxLines, 6)) * 70 <=
                                               ig::kRowsBottom + 10);
    Check("no lines: 5 rows", ig::RowsShown(0, 9) == 5);
}

void TestEquipment() {
    tsv::gear::Inventory inv;
    ig::PageContent p = ig::EquipmentPage(inv, false, "");
    bool katana = false, tanto = false, none = false;
    for (const auto& l : p.lines) {
        katana = katana || l == "Katana: Jin's own";
        tanto = tanto || l == "Tanto: Jin's own";
        none = none || l.find("No gear") != std::string::npos;
    }
    Check("equipment: Jin's own katana", katana);
    Check("equipment: Jin's own tanto", tanto);
    Check("equipment: no save said", none);
    Check("equipment: no rows yet", p.rows.empty());
    tsv::gear::Item k;
    k.id = 7;
    k.kind = tsv::gear::Kind::Katana;
    k.rarity = tsv::gear::Rarity::Legendary;
    k.level = 60;
    k.name = "Masamune's Edge";
    inv.equipped[static_cast<int>(tsv::gear::Slot::Katana)] = k;
    p = ig::EquipmentPage(inv, true, "");
    bool named = false;
    for (const auto& l : p.lines) named = named || l == "Katana: Legendary katana, Masamune's Edge (Ki 60)";
    Check("equipment: the worn katana", named);
    Check("equipment: fits", p.lines.size() <= static_cast<size_t>(ig::kMaxLines));
    p = ig::EquipmentPage(tsv::gear::Inventory{}, true, "bad json");
    Check("equipment: the error first", !p.lines.empty() && p.lines[0].find("bad json") != std::string::npos);
}

void TestDraw() {
    ig::Machine m;
    m.Open({"Equipment", "Settings"});
    tsv::debugpanel::Canvas c(ig::kWidth, ig::kHeight, false);
    ig::Hand hands[2];
    hands[1].onPanel = true;
    hands[1].u = 0.5f;
    hands[1].v = 0.5f;
    ig::Draw(&c, m, hands, true);
    Check("drawn", c.pixels.size() == static_cast<size_t>(ig::kWidth * ig::kHeight) && c.pixels[0] != 0);
    Check("title", ig::Title(m) == "Paused");
    LaserClick(m, ig::Item::OpenPage, 0);
    m.SetContent(ig::EquipmentPage(tsv::gear::Inventory{}, false, ""));
    Check("page title", ig::Title(m) == "Equipment");
    ig::Draw(&c, m, hands, false);
    LaserClick(m, ig::Item::Back);
    LaserClick(m, ig::Item::Quit);
    Check("quit title", ig::Title(m) == "Quit game");
    ig::Draw(&c, m, hands, false);
}

}  // namespace

int main() {
    TestSwitch();
    TestRouting();
    TestLetGo();
    TestGameMenuWatch();
    TestMachine();
    TestEquipment();
    TestDraw();
    std::printf("in_game_menu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
