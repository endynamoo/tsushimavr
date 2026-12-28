// Offline checks for the in-game VR menu on the menu button (docs/VR-MAIN-MENU.md section 4.6):
// menu_button.txt, where each press of the button goes, the let-go after closing, the game menu
// watch (bout 251), the pages and the state machine (game/InGameMenu.h), the Equipment page
// (InGameMenuEquipment.h: the VR inventory's views), the picture (InGameMenuPanel.h), and the
// one-word rule (every page name and button of the mod's menus, and every literal label in src/).
//
//   build/bin/in_game_menu_selftest.exe [repo root]

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>
#include <vector>

#include "game/InGameMenu.h"
#include "game/InGameMenuEquipment.h"
#include "game/InGameMenuInventory.h"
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
    ig::Buttons all;
    all.a = all.b = true;
    all.trigger[0] = all.trigger[1] = all.grip[0] = all.grip[1] = true;
    const ig::Buttons none;
    ig::LetGo l;
    Check("not armed: free", !l.Update(all).any());
    l.Arm();
    Check("armed and held: kept", l.Update(all).any());
    Check("still held", l.Update(all).any());
    Check("let go: free", !l.Update(none).any());
    Check("pressed again: free", !l.Update(all).any());
    // The owner, 2026-12-14: out of the War table with a grip held, Jin could not walk until it
    // was let go. Only that grip is kept; the others are the game's, and each frees on its own.
    ig::LetGo g;
    ig::Buttons grip;
    grip.grip[1] = true;
    g.Arm();
    ig::Buttons held = g.Update(grip);
    Check("war table: only the held grip is kept", held.grip[1] && !held.grip[0] && !held.a && !held.b &&
                                                       !held.trigger[0] && !held.trigger[1]);
    ig::Buttons more = grip;
    more.a = true;
    more.trigger[0] = true;
    held = g.Update(more);
    Check("war table: a new press after the close is the game's", held.grip[1] && !held.a && !held.trigger[0]);
    ig::Buttons two = all;
    ig::LetGo t;
    t.Arm();
    t.Update(two);
    two.grip[0] = false;
    held = t.Update(two);
    Check("each button frees on its own release", !held.grip[0] && held.grip[1] && held.a);
    Check("free once the last is let go", !g.Update(none).any() && !g.holding());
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
        c.rows.push_back({"guide", ig::kSettingsControls, true, false, false});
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
        // The Talk page is added last, after the seven (DialogueGame.cpp): it is not the one cut, wherever it
        // stands, and the game side's own list (InGameMenuGame.cpp OpenLocked) is this one, place by place.
        for (const size_t place : {size_t{0}, size_t{3}, size_t{7}, size_t{9}}) {
            std::vector<std::string> names = {"a", "b", "c", "d", "e", "f", "g", "h", "i"};
            names.insert(names.begin() + static_cast<std::ptrdiff_t>(place), ig::kPageTalk);
            const std::vector<size_t> kept = ig::OpenedPages(names);
            many.Open(names);
            bool same = kept.size() == many.pages().size() && kept.size() == static_cast<size_t>(ig::kMaxPages) + 1;
            int talk = -1;
            for (size_t i = 0; same && i < kept.size(); ++i) {
                same = names[kept[i]] == many.pages()[i];
                if (many.pages()[i] == ig::kPageTalk) talk = static_cast<int>(i);
            }
            Check("a hidden page is kept besides the kMaxPages", same && talk >= 0);
            Check("a hidden page opens by its place", many.ShowPage(talk) && many.OnHidden() && many.added() == talk);
        }
        Check("nothing added, nothing opened", ig::OpenedPages({}).empty());
        many.Open({"a", "b", "c", "d", "e", "f", "g"});
        for (const auto& b : many.Buttons()) {
            Check("every button on the panel", b.x0 >= 0 && b.y0 >= 0 && b.x1 <= ig::kWidth && b.y1 <= ig::kHeight);
        }
    }
    Check("no lines: 5 rows at full size", ig::RowsShown(0, 5) == 5 && !ig::RowsLayout(0, 5).Tight());
    Check("no lines: 6 rows tight", ig::RowsShown(0, 6) == 6 && ig::RowsLayout(0, 6).Tight() &&
                                        ig::RowsLayout(0, 6).columns == 1);
    Check("no lines: 9 rows in two columns", ig::RowsShown(0, 9) == 9 && ig::RowsLayout(0, 9).columns == 2);
    // Every layout's boxes: on the panel, above the status line, apart from each other and Back.
    for (size_t lines = 0; lines <= static_cast<size_t>(ig::kMaxLines); ++lines) {
        for (size_t rows = 0; rows <= 14; ++rows) {
            const ig::RowGrid g = ig::RowsLayout(lines, rows);
            bool ok = g.shown <= rows;
            // Everything shown whenever two tight columns hold it.
            const size_t tight = ig::RowsFitting(ig::RowsTop(lines), ig::kTightStep, ig::kTightH);
            const size_t cap = tight < static_cast<size_t>(ig::kMaxRows) ? tight : ig::kMaxRows;
            ok = ok && (g.shown == rows || g.shown == 2 * cap);
            for (size_t i = 0; i < g.shown; ++i) {
                int x0, y0, x1, y1;
                g.Box(i, &x0, &y0, &x1, &y1);
                ok = ok && x0 >= 0 && x1 <= ig::kWidth && x1 - x0 >= 400 && y0 >= ig::RowsTop(lines) &&
                     y1 <= ig::kRowsBottom && y1 - y0 >= ig::kTightH;
                for (size_t j = 0; j < i; ++j) {
                    int a0, b0, a1, b1;
                    g.Box(j, &a0, &b0, &a1, &b1);
                    ok = ok && (x1 <= a0 || a1 <= x0 || y1 <= b0 || b1 <= y0);
                }
            }
            if (!ok) {
                std::printf("  layout %zu lines, %zu rows: %zu shown, %d columns\n", lines, rows, g.shown, g.columns);
            }
            Check("rows: every layout fits the panel, nothing overlaps", ok);
        }
    }
    // The map page's case (9 lines, kMapY1 at 356): four rows (the dev test rows, Tales, Loadouts).
    {
        ig::Machine m;
        m.Open({ig::kPageWar});
        LaserClick(m, ig::Item::OpenPage);
        ig::PageContent c;
        c.lines.assign(9, "line");
        c.dots.push_back({0.5f, 0.5f, 0, false});
        for (const char* id : {"fort:level", "fort:won", "view:tales", "view:loadouts"}) c.rows.push_back({id, id});
        m.SetContent(c);
        int rows = 0;
        bool under = true;
        for (const auto& b : m.Buttons()) {
            if (b.item != ig::Item::Row) continue;
            ++rows;
            under = under && b.y0 >= ig::kMapY1;
        }
        Check("map page: all four rows reachable", rows == 4);
        Check("map page: rows under the map", under);
        // The laser reaches the last row (Loadouts).
        const auto buttons = m.Buttons();
        const ig::Button* last = nullptr;
        for (const auto& b : buttons) {
            if (b.item == ig::Item::Row && b.index == 3) last = &b;
        }
        bool hit = false;
        if (last) {
            ig::Input in;
            in.hand[1].onPanel = true;
            in.hand[1].u = (last->x0 + last->x1) * 0.5f / ig::kWidth;
            in.hand[1].v = (last->y0 + last->y1) * 0.5f / ig::kHeight;
            in.hand[1].trigger = 0.0f;
            m.Update(in);
            in.hand[1].trigger = 1.0f;
            const ig::Output o = m.Update(in);
            hit = o.action == ig::Action::Row && o.rowId == "view:loadouts";
        }
        Check("map page: a laser clicks Loadouts", hit);
    }
    // FitText: whole when it fits, cut with ".." when not, never past the width.
    Check("fit: short kept", ig::FitText("Tales", 2, 200) == "Tales");
    {
        const std::string longLine(80, 'x');
        const std::string cut = ig::FitText(longLine, 2, 584);
        const int letters = static_cast<int>(cut.size());
        Check("fit: long cut with ..", cut.size() < longLine.size() && cut.substr(cut.size() - 2) == "..");
        Check("fit: the cut fits", 40 + (letters - 1) * tsv::debugpanel::kCellW * 2 + tsv::debugpanel::kGlyphW * 2 <= 40 + 584);
        Check("fit: exactly full kept", ig::FitText(std::string(48, 'y'), 2, 584) == std::string(48, 'y'));
        Check("fit: utf-8 counted by letter", ig::FitText("onry\xC5\x8D", 2, 584) == "onry\xC5\x8D");
    }
}

bool Has(const ig::PageContent& p, const std::string& text) {
    for (const auto& l : p.lines) {
        if (l.find(text) != std::string::npos) return true;
    }
    return false;
}

const ig::PageRow* RowNamed(const ig::PageContent& p, const std::string& id) {
    for (const auto& r : p.rows) {
        if (r.id == id) return &r;
    }
    return nullptr;
}

void NoJin(const ig::PageContent& p, const char* name) {
    bool jin = p.title.find("Jin") != std::string::npos;
    for (const auto& l : p.lines) jin = jin || l.find("Jin") != std::string::npos;
    for (const auto& r : p.rows) jin = jin || r.label.find("Jin") != std::string::npos;
    Check(name, !jin);
}

void Fits(const ig::PageContent& p, const char* name) {
    Check(name, p.lines.size() <= static_cast<size_t>(ig::kMaxLines) && p.rows.size() <= static_cast<size_t>(ig::kSideRows));
}

// equip-loot (docs/EQUIPMENT-LOOT.md 7): the paper doll with a kept weapon and charms, the sorted
// inventory in parts with NEW marks, the kept weapon's rule, the stats.
void TestEquipmentLoot() {
    namespace eq = ig::equip;
    namespace gr = tsv::gear;
    namespace gi = tsv::gameinv;
    gr::Inventory inv;
    const auto make = [&](gr::Kind kind, gr::Rarity r, gr::Stat stat, float v, const char* name) {
        gr::Item i;
        i.id = inv.NewId();
        i.kind = kind;
        i.rarity = r;
        i.level = 30 + static_cast<int>(r);
        i.stat = stat;
        i.value = v;
        i.name = name;
        if (kind == gr::Kind::Taken) i.type = 15;
        return i;
    };
    gr::Item old;
    gr::Equip(inv, make(gr::Kind::Charm, gr::Rarity::Rare, gr::Stat::Defence, 0.1f, "Iron charm"), &old);
    gr::Equip(inv, make(gr::Kind::Charm, gr::Rarity::Common, gr::Stat::MeleeDamageScale, 0.05f, "Blade charm"), &old);
    gr::Equip(inv, make(gr::Kind::Taken, gr::Rarity::Epic, gr::Stat::TakenHit, 0.15f, "enemy's spear"), &old);
    for (int i = 0; i < 12; ++i) {
        gr::Item it = make(i % 2 ? gr::Kind::Charm : gr::Kind::Taken, static_cast<gr::Rarity>(i % 5),
                           i % 2 ? gr::Stat::ResolveGain : gr::Stat::TakenLight, 0.1f, i % 2 ? "Resolve charm" : "enemy's spear");
        it.fresh = i >= 10;
        gr::Stash(inv, it);
    }
    eq::In in;
    in.inv = &inv;
    in.gearOn = true;
    in.mode = gi::Mode::On;
    in.onBack = "an enemy's spear slung";
    eq::State st;
    ig::PageContent p = eq::Build(st, in);
    Check("loot doll: the back's kept weapon and what is carried",
          Has(p, "Back: Epic enemy's spear (Ki 33); carrying an enemy's spear slung"));
    Check("loot doll: the charms", Has(p, "Charms: Rare Iron charm; Common Blade charm"));
    Check("loot doll: the stats", Has(p, "Stats: +5.0% hit, 10.0% less damage taken"));
    Check("loot doll: the new count", RowNamed(p, "view:inventory") && RowNamed(p, "view:inventory")->label == "Inventory" &&
                                          RowNamed(p, "view:inventory")->badge == "New" && Has(p, "Satchel: 12 of 24 carried (2 new)"));
    Fits(p, "loot doll: fits");
    NoJin(p, "loot doll: gender-neutral");
    eq::Navigate(&st, eq::ParseRow("view:inventory"));
    p = eq::Build(st, in);
    Check("loot inventory: five a part, the new ones first", Has(p, "1. NEW ") && Has(p, "2. NEW ") && !Has(p, "6. "));
    Check("loot inventory: Sort, Next, Back", RowNamed(p, "sort") && RowNamed(p, "sort")->enabled &&
                                                  RowNamed(p, "next") && RowNamed(p, "view:worn"));
    Check("loot inventory: a new row marked", RowNamed(p, "open:" + std::to_string(inv.satchel[11].id)) &&
                                                  RowNamed(p, "open:" + std::to_string(inv.satchel[11].id))->label ==
                                                      "Item 1 (new)");
    Fits(p, "loot inventory: fits");
    eq::Navigate(&st, eq::ParseRow("next"));
    p = eq::Build(st, in);
    Check("loot inventory: the next part", Has(p, "6. ") && !Has(p, "1. NEW"));
    eq::Navigate(&st, eq::ParseRow("sort"));
    Check("loot inventory: sort by slot, back to the first part", st.sort == gr::SortBy::Slot && st.part == 0);
    p = eq::Build(st, in);
    Check("loot inventory: sorted by slot says so", Has(p, "by slot") && RowNamed(p, "sort")->label == "Sort: slot");
    eq::Navigate(&st, eq::ParseRow("sort"));
    eq::Navigate(&st, eq::ParseRow("sort"));
    Check("loot inventory: the sort wraps round", st.sort == gr::SortBy::Newest);
    // A kept weapon: refused without one of its type on you.
    const gr::Item spear = inv.satchel[0];
    eq::Navigate(&st, eq::ParseRow("open:" + std::to_string(spear.id)));
    p = eq::Build(st, in);
    Check("loot item: a kept weapon says what it acts on", Has(p, "Acts when you hold an enemy's spear."));
    Check("loot item: none on you: greyed", RowNamed(p, "wear:" + std::to_string(spear.id)) &&
                                               !RowNamed(p, "wear:" + std::to_string(spear.id))->enabled &&
                                               Has(p, "None on you"));
    in.present = {15};
    p = eq::Build(st, in);
    Check("loot item: one on you: it may", RowNamed(p, "wear:" + std::to_string(spear.id))->enabled &&
                                               !Has(p, "None on you"));
    Check("loot item: what it replaces", Has(p, "now: Epic enemy's spear (into the inventory)."));
    Check("loot item: its perk in words", Has(p, "Perk: 10.0% lighter weapons of its kind"));
    Fits(p, "loot item: fits");
    NoJin(p, "loot item: gender-neutral");
    // A charm: all three full: the first is swapped.
    const gr::Item resolve = inv.satchel[1];
    gr::Equip(inv, make(gr::Kind::Charm, gr::Rarity::Common, gr::Stat::ResolveGain, 0.05f, "Resolve charm"), &old);
    st.id = resolve.id;
    p = eq::Build(st, in);
    Check("loot item: a charm, the slots full: swaps the first", Has(p, "Goes on as your Charm 1;") &&
                                                                   Has(p, "A charm: its perk acts while worn."));
    Check("loot item: no Ki slot, no line", !Has(p, "Ki slot"));
    // ki levels (docs/KI-LEVELS.md 2 and 6): your Ki on the stats' line; the Ki-slot perk on the item.
    gr::Item slotted = make(gr::Kind::Charm, gr::Rarity::Epic, gr::Stat::Defence, 0.12f, "Breath charm");
    slotted.kiSlots = 1;
    gr::Stash(inv, slotted);
    st.id = slotted.id;
    p = eq::Build(st, in);
    Check("ki levels item: the Ki-slot perk said", Has(p, "Ki slot: you hold one more Ki while it is worn"));
    Fits(p, "ki levels item: fits");
    eq::State doll;
    p = eq::Build(doll, in);
    Check("ki levels doll: no Ki line while off", Has(p, "Stats: ") && !Has(p, "Your Ki"));
    in.kiLine = "Your Ki 34 (gear 32.4, Hara +2)";
    p = eq::Build(doll, in);
    Check("ki levels doll: your Ki before the stats", Has(p, "Your Ki 34 (gear 32.4, Hara +2). Stats: "));
    Fits(p, "ki levels doll: fits");
    NoJin(p, "ki levels doll: gender-neutral");
}

void OneWordRows(const char* where, const ig::PageContent& p);

// Equipment v2 (perks.txt; InGameMenuEquipment.h Smith and Reroll, docs/MACRO-LOOP.md 4.6): every
// perk on the item's page, the Smith row, its costs and the purse, Salvage asking twice, the reroll
// rows, the forge's ids on both pages.
void TestSmith() {
    namespace eq = ig::equip;
    namespace ip = ig::invpage;
    namespace gr = tsv::gear;
    namespace gi = tsv::gameinv;
    gr::Inventory inv;
    gr::Item k;
    k.id = inv.NewId();
    k.kind = gr::Kind::Katana;
    k.rarity = gr::Rarity::Rare;
    k.level = 52;
    k.augment = "MeleeStone";
    k.stat = gr::Stat::MeleeDamageScale;
    k.value = 0.094f;
    k.extra[0] = {gr::Stat::Opening, 0.6f};
    k.extras = 1;
    gr::Stash(inv, k);
    gr::Item worn = k;
    worn.id = inv.NewId();
    worn.extras = 0;
    gr::Item old;
    gr::Equip(inv, worn, &old);
    eq::In in;
    in.inv = &inv;
    in.gearOn = true;
    in.mode = gi::Mode::On;
    in.forge = true;
    in.purseKnown = true;
    eq::State st;
    eq::Navigate(&st, eq::ParseRow("open:" + std::to_string(k.id)));
    ig::PageContent p = eq::Build(st, in);
    Check("smith item: both perks, a line each", Has(p, "Perk: 1. +9.4% hit") &&
                                                    Has(p, "Perk: 2. +0.6 s opening after a perfect parry or dodge (coming)"));
    Check("smith item: the Smith row", RowNamed(p, "smith:" + std::to_string(k.id)) &&
                                          RowNamed(p, "smith:" + std::to_string(k.id))->label == "Smith" &&
                                          RowNamed(p, "smith:" + std::to_string(k.id))->enabled);
    Fits(p, "smith item: fits");
    OneWordRows("Equipment, an item with perks", p);
    in.models = true;
    p = eq::Build(st, in);
    Check("smith item v2: a perk a line under the hero, its model there", Has(p, "Perk: 1. +9.4% hit") &&
                                                                              Has(p, "Perk: 2. +0.6 s opening") && p.hero &&
                                                                              ig::HeroModelled(p));
    Fits(p, "smith item v2: fits");
    in.models = false;
    eq::Navigate(&st, eq::ParseRow("smith:" + std::to_string(k.id)));
    Check("smith: the view", st.view == eq::View::Smith && st.id == k.id);
    p = eq::Build(st, in);
    Check("smith: the upgrade's cost", Has(p, "Upgrade: Ki 52 -> 57 for 36 Supplies, 2 Steel."));
    Check("smith: the reroll's cost", Has(p, "Reroll a perk: 120 Supplies.") && Has(p, "Reroll its value only: 60 Supplies."));
    Check("smith: salvage's yield", Has(p, "Salvage: gives 15 Supplies and 1 to 3 Steel."));
    Check("smith: an empty stock says how to fill it", Has(p, "Your stock (the ledger): none yet"));
    Check("smith: short: Upgrade greyed", RowNamed(p, "upgrade:" + std::to_string(k.id)) &&
                                             !RowNamed(p, "upgrade:" + std::to_string(k.id))->enabled);
    Check("smith: Reroll and Salvage", RowNamed(p, "rerolls:" + std::to_string(k.id)) &&
                                           RowNamed(p, "salvage:" + std::to_string(k.id)) &&
                                           RowNamed(p, "salvage:" + std::to_string(k.id))->enabled);
    Check("smith: Back to the piece", RowNamed(p, "open:" + std::to_string(k.id)));
    Fits(p, "smith: fits");
    OneWordRows("Equipment, the smith", p);
    NoJin(p, "smith: gender-neutral");
    in.purse.have[static_cast<int>(gr::Material::Supplies)] = 200;
    in.purse.have[static_cast<int>(gr::Material::Steel)] = 5;
    p = eq::Build(st, in);
    Check("smith: enough: Upgrade lit, the stock said", RowNamed(p, "upgrade:" + std::to_string(k.id))->enabled &&
                                                           Has(p, "Your stock (the ledger): 200 Supplies, 5 Steel."));
    in.gearCap = 52;
    p = eq::Build(st, in);
    Check("smith: at the chapter's cap: greyed, said", !RowNamed(p, "upgrade:" + std::to_string(k.id))->enabled &&
                                                          Has(p, "Upgrade: not now, it is at this chapter's gear cap"));
    in.gearCap = gr::kMostLevel;
    // Salvage asks twice.
    eq::Navigate(&st, eq::ParseRow("salvage:" + std::to_string(k.id)));
    Check("smith: Salvage once: Confirm", st.confirm == k.id && st.view == eq::View::Smith);
    p = eq::Build(st, in);
    Check("smith: the Confirm row and its question", RowNamed(p, "scrap:" + std::to_string(k.id)) &&
                                                        RowNamed(p, "scrap:" + std::to_string(k.id))->label == "Confirm" &&
                                                        !RowNamed(p, "salvage:" + std::to_string(k.id)) &&
                                                        Has(p, "Break Rare katana down? Press Confirm."));
    OneWordRows("Equipment, the smith's Confirm", p);
    const eq::RowAsk scrap = eq::ParseRow("scrap:" + std::to_string(k.id));
    Check("smith: Confirm asks the salvage", scrap.what == eq::RowAsk::What::Scrap && scrap.id == k.id);
    eq::Navigate(&st, eq::ParseRow("rerolls:" + std::to_string(k.id)));
    Check("smith: anything else forgets the Confirm", st.confirm == 0 && st.view == eq::View::Reroll);
    p = eq::Build(st, in);
    Check("reroll: a row a perk, and its value", RowNamed(p, "reroll:" + std::to_string(k.id) + ":0") &&
                                                    RowNamed(p, "reroll:" + std::to_string(k.id) + ":1") &&
                                                    RowNamed(p, "revalue:" + std::to_string(k.id) + ":0") &&
                                                    RowNamed(p, "reroll:" + std::to_string(k.id) + ":0")->label == "Reroll 1" &&
                                                    RowNamed(p, "revalue:" + std::to_string(k.id) + ":1")->label == "Value 2");
    Check("reroll: Opening's value is fixed: greyed", !RowNamed(p, "revalue:" + std::to_string(k.id) + ":1")->enabled &&
                                                         RowNamed(p, "revalue:" + std::to_string(k.id) + ":0")->enabled);
    Check("reroll: the cost said", Has(p, "Cost: 120 Supplies a new perk.") && Has(p, "Its value only: 60 Supplies."));
    Check("reroll: Back to the smith", RowNamed(p, "smith:" + std::to_string(k.id)));
    Fits(p, "reroll: fits");
    OneWordRows("Equipment, the reroll", p);
    const eq::RowAsk rr = eq::ParseRow("reroll:" + std::to_string(k.id) + ":1");
    Check("reroll: its id parsed", rr.what == eq::RowAsk::What::Reroll && rr.id == k.id && rr.perk == 1);
    Check("reroll: bad ids", eq::ParseRow("reroll:5").what == eq::RowAsk::What::None &&
                                 eq::ParseRow("reroll:5:7").what == eq::RowAsk::What::None &&
                                 eq::ParseRow("upgrade:x").what == eq::RowAsk::What::None);
    // A worn piece: no salvage.
    eq::State ws;
    eq::Navigate(&ws, eq::ParseRow("smith:" + std::to_string(worn.id)));
    p = eq::Build(ws, in);
    Check("smith worn: salvage greyed, said", !RowNamed(p, "salvage:" + std::to_string(worn.id))->enabled &&
                                                 Has(p, "Salvage: not now, take it off first."));
    // perks.txt off: the row greyed, and the view says why.
    in.forge = false;
    p = eq::Build(st, in);
    eq::State item;
    eq::Navigate(&item, eq::ParseRow("open:" + std::to_string(k.id)));
    Check("smith off: the Smith row greyed", !RowNamed(eq::Build(item, in), "smith:" + std::to_string(k.id))->enabled);
    Check("smith off: rows greyed", !RowNamed(p, "reroll:" + std::to_string(k.id) + ":0")->enabled);
    in.forge = true;
    // The Materials view: the forge's own stock beside the game's.
    eq::State mats;
    eq::Navigate(&mats, eq::ParseRow("view:materials"));
    Check("materials: the forge's stock", Has(eq::Build(mats, in), "Your stock (the ledger): 200 Supplies, 5 Steel."));
    // The Inventory page: the same rows.
    ip::State is;
    ip::Navigate(&is, ip::ParseRow("open:" + std::to_string(k.id)));
    p = ip::Build(is, in);
    Check("inv smith: the Smith row", RowNamed(p, "smith:" + std::to_string(k.id)) != nullptr);
    OneWordRows("Inventory, an item with perks", p);
    ip::Navigate(&is, ip::ParseRow("smith:" + std::to_string(k.id)));
    Check("inv smith: the view", is.view == ip::View::Smith);
    p = ip::Build(is, in);
    Check("inv smith: the costs", Has(p, "Upgrade: Ki 52 -> 57"));
    OneWordRows("Inventory, the smith", p);
    ip::Navigate(&is, ip::ParseRow("salvage:" + std::to_string(k.id)));
    Check("inv smith: Salvage once: Confirm", is.confirm == k.id && RowNamed(ip::Build(is, in), "scrap:" + std::to_string(k.id)));
    const ip::RowAsk iu = ip::ParseRow("upgrade:" + std::to_string(k.id));
    const ip::RowAsk iv = ip::ParseRow("revalue:" + std::to_string(k.id) + ":0");
    Check("inv smith: the asks parsed", iu.what == ip::RowAsk::What::Upgrade && iu.id == k.id &&
                                            iv.what == ip::RowAsk::What::Revalue && iv.perk == 0);
    ip::Navigate(&is, ip::ParseRow("rerolls:" + std::to_string(k.id)));
    p = ip::Build(is, in);
    Check("inv reroll: the view", is.view == ip::View::Reroll && RowNamed(p, "reroll:" + std::to_string(k.id) + ":0"));
    OneWordRows("Inventory, the reroll", p);
    Fits(p, "inv reroll: fits");
    ip::AfterAction(&is);
    Check("inv smith: after a salvage, the group", is.view == ip::View::Group && is.confirm == 0);
}

// The Inventory page (InGameMenuInventory.h, 2026-12-15): its groups, counts, rows and actions.
void TestInventoryPage() {
    namespace ip = ig::invpage;
    namespace gr = tsv::gear;
    namespace gi = tsv::gameinv;
    gr::Inventory inv;
    const auto make = [&](gr::Kind kind, gr::Rarity r, gr::Stat stat, float v, const char* name) {
        gr::Item i;
        i.id = inv.NewId();
        i.kind = kind;
        i.rarity = r;
        i.level = 30;
        i.stat = stat;
        i.value = v;
        i.name = name;
        if (kind == gr::Kind::Taken) i.type = 15;
        if (kind == gr::Kind::Armour) i.gearKind = 3;
        return i;
    };
    gr::Item old;
    gr::Equip(inv, make(gr::Kind::Charm, gr::Rarity::Rare, gr::Stat::Defence, 0.1f, "Iron charm"), &old);
    gr::Equip(inv, make(gr::Kind::KunaiPouch, gr::Rarity::Common, gr::Stat::KunaiClipSize, 1.0f, ""), &old);
    // The satchel: 2 weapons (a katana, a kept spear), 2 pouches, 3 armour/charms (one new).
    gr::Stash(inv, make(gr::Kind::Katana, gr::Rarity::Epic, gr::Stat::MeleeDamageScale, 0.1f, ""));
    const gr::Item spear = make(gr::Kind::Taken, gr::Rarity::Rare, gr::Stat::TakenHit, 0.1f, "enemy's spear");
    gr::Stash(inv, spear);
    gr::Stash(inv, make(gr::Kind::KunaiPouch, gr::Rarity::Rare, gr::Stat::KunaiClipSize, 2.0f, ""));
    gr::Stash(inv, make(gr::Kind::SmokePouch, gr::Rarity::Common, gr::Stat::SmokeBombClipSize, 1.0f, ""));
    gr::Stash(inv, make(gr::Kind::Armour, gr::Rarity::Common, gr::Stat::Defence, 0.05f, "Helmet"));
    gr::Item fresh = make(gr::Kind::Charm, gr::Rarity::Legendary, gr::Stat::ResolveGain, 0.2f, "Resolve charm");
    fresh.fresh = true;
    gr::Stash(inv, fresh);
    gr::Stash(inv, make(gr::Kind::Charm, gr::Rarity::Common, gr::Stat::TakenLight, 0.05f, "Feather charm"));
    gi::Snapshot snap;
    snap.read = true;
    snap.countsRead = true;
    snap.slot[gi::kSlotKatana] = 294;
    snap.slot[gi::kSlotTanto] = 306;
    for (int a = 0; a <= 18; ++a) {
        snap.count[a] = a == gr::kCraftKunai ? 3 : 0;
        snap.most[a] = a == gr::kCraftKunai || a == gr::kCraftSmoke ? 5 : 0;
    }
    snap.count[gi::kSupplies] = 140;
    snap.count[gi::kFlowers] = 12;
    snap.count[20] = 7;
    ip::In in;
    in.inv = &inv;
    in.gearOn = true;
    in.game = &snap;
    in.mode = gi::Mode::On;
    in.onBack = "an enemy's spear slung";

    // Grouping.
    Check("inv group: a katana and a kept weapon are weapons",
          ip::GroupOfItem(inv.satchel[0]) == ip::Group::Weapons && ip::GroupOfItem(spear) == ip::Group::Weapons);
    Check("inv group: pouches are gadgets", ip::GroupOfItem(inv.satchel[2]) == ip::Group::Gadgets &&
                                                ip::GroupOfItem(inv.satchel[3]) == ip::Group::Gadgets);
    Check("inv group: armour and charms in the satchel group", ip::GroupOfItem(inv.satchel[4]) == ip::Group::Satchel &&
                                                                    ip::GroupOfItem(fresh) == ip::Group::Satchel);
    // Counts.
    const ip::Counts c = ip::CountsOf(in);
    Check("inv counts: carried, worn, new", c.carried == 7 && c.worn == 2 && c.fresh == 1);
    Check("inv counts: pieces by group", c.pieces[0] == 2 && c.pieces[1] == 2 && c.pieces[2] == 2 &&
                                            c.pieces[3] == 3 && c.pieces[4] == 0);
    Check("inv counts: every satchel piece in one group", c.pieces[1] + c.pieces[2] + c.pieces[3] == c.carried);
    Check("inv counts: worn + carried line, weapons + the game's katana and tanto",
          c.entries[0] == 3 && c.entries[1] == 2 + 1 + 2);
    Check("inv counts: gadgets: pouches + kunai and smoke counts", c.entries[2] == 2 + 2);
    Check("inv counts: materials: supplies, flowers, one material", c.entries[4] == 3);

    // The top view.
    ip::State st;
    ig::PageContent p = ip::Build(st, in);
    Check("inv top: titled, side layout", p.title == "Inventory" && p.side);
    Check("inv top: the satchel line", Has(p, "Satchel: 7 of 24 carried (1 new)"));
    Check("inv top: worn and the back", Has(p, "Worn: 2 pieces of yours") && Has(p, "carrying an enemy's spear slung"));
    Check("inv top: the game's kunai count", Has(p, "Kunai 3 of 5"));
    Check("inv top: supplies", Has(p, "Supplies 140, flowers 12"));
    Check("inv top: the five groups with counts",
          RowNamed(p, "group:worn") && RowNamed(p, "group:worn")->label == "Worn (2)" &&
              RowNamed(p, "group:weapons")->label == "Weapons (2)" &&
              RowNamed(p, "group:gadgets")->label == "Gadgets (2)" &&
              RowNamed(p, "group:satchel")->label == "Satchel (3)" && RowNamed(p, "group:materials")->label == "Materials (3)");
    Check("inv top: sort and the Equipment link", RowNamed(p, "sort") && RowNamed(p, "link:Equipment"));
    Fits(p, "inv top: fits");
    NoJin(p, "inv top: gender-neutral");

    // A group: its pieces numbered with Inspect rows, the read-only lines without.
    ip::Navigate(&st, ip::ParseRow("group:weapons"));
    Check("inv nav: into a group", st.view == ip::View::Group && st.group == ip::Group::Weapons);
    p = ip::Build(st, in);
    Check("inv weapons: the kept spear listed", Has(p, "Rare enemy's spear (Ki 30)"));
    Check("inv weapons: what is carried and the game's own", Has(p, "Carried: an enemy's spear slung") &&
                                                                 Has(p, "Katana: ") && Has(p, "Tanto: "));
    Check("inv weapons: two Inspect rows and Back", RowNamed(p, "open:" + std::to_string(spear.id)) &&
                                                        RowNamed(p, "back") && p.rows.size() == 3);
    Fits(p, "inv weapons: fits");
    ip::Navigate(&st, ip::ParseRow("back"));
    Check("inv nav: Back from a group to the top", st.view == ip::View::Top);
    ip::Navigate(&st, ip::ParseRow("group:satchel"));
    p = ip::Build(st, in);
    Check("inv satchel: the new one first and marked", Has(p, "1. NEW Legendary Resolve charm") &&
                                                           RowNamed(p, "open:" + std::to_string(fresh.id))->label ==
                                                               "Inspect 1 (new)");
    ip::Navigate(&st, ip::ParseRow("back"));
    ip::Navigate(&st, ip::ParseRow("group:materials"));
    p = ip::Build(st, in);
    Check("inv materials: read only lines, no piece rows", Has(p, "Supplies 140") && p.rows.size() == 1);
    ip::Navigate(&st, ip::ParseRow("back"));
    ip::Navigate(&st, ip::ParseRow("group:gadgets"));
    p = ip::Build(st, in);
    Check("inv gadgets: pouches and the game's counts", Has(p, "kunai pouch") && Has(p, "Kunai 3 of 5") &&
                                                           p.rows.size() == 3);

    // Inspect a satchel piece: Equip and Drop.
    ip::Navigate(&st, ip::ParseRow("open:" + std::to_string(inv.satchel[2].id)));
    Check("inv nav: inspect", st.view == ip::View::Item && st.id == inv.satchel[2].id);
    p = ip::Build(st, in);
    const std::string pid = std::to_string(inv.satchel[2].id);
    Check("inv item: its perk", Has(p, "Perk: +2 kunai"));
    Check("inv item: Equip and Drop live", RowNamed(p, "wear:" + pid) && RowNamed(p, "wear:" + pid)->enabled &&
                                               RowNamed(p, "drop:" + pid) && RowNamed(p, "drop:" + pid)->enabled &&
                                               !RowNamed(p, "stash:" + pid));
    Fits(p, "inv item: fits");
    NoJin(p, "inv item: gender-neutral");
    ip::Navigate(&st, ip::ParseRow("back"));
    Check("inv nav: Back from a piece to its group", st.view == ip::View::Group && st.group == ip::Group::Gadgets);
    // A kept weapon without one on you: Equip greyed.
    st.view = ip::View::Item;
    st.id = spear.id;
    in.present.clear();
    p = ip::Build(st, in);
    Check("inv item: a kept weapon with none on you: Equip greyed",
          RowNamed(p, "wear:" + std::to_string(spear.id)) && !RowNamed(p, "wear:" + std::to_string(spear.id))->enabled);
    // A worn piece: Unequip and Drop.
    const uint32_t charm = inv.In(gr::Slot::Charm1).id;
    st.id = charm;
    p = ip::Build(st, in);
    Check("inv item: worn: Unequip to the satchel", RowNamed(p, "stash:" + std::to_string(charm)) &&
                                                        RowNamed(p, "stash:" + std::to_string(charm))->enabled &&
                                                        !RowNamed(p, "wear:" + std::to_string(charm)));
    // The satchel full: Unequip greyed.
    gr::Inventory full = inv;
    while (full.satchel.size() < static_cast<size_t>(gr::kSatchelSize)) full.satchel.push_back(full.satchel[0]);
    ip::In fullIn = in;
    fullIn.inv = &full;
    p = ip::Build(st, fullIn);
    Check("inv item: worn, the satchel full: Unequip greyed", !RowNamed(p, "stash:" + std::to_string(charm))->enabled);
    // Read only.
    ip::In ro = in;
    ro.mode = gi::Mode::Off;
    p = ip::Build(st, ro);
    Check("inv item: read only: no live action", !RowNamed(p, "stash:" + std::to_string(charm))->enabled &&
                                                    !RowNamed(p, "drop:" + std::to_string(charm))->enabled);
    // Actions: parsed, then back to the group.
    const ip::RowAsk drop = ip::ParseRow("drop:" + std::to_string(charm));
    Check("inv parse: the actions", drop.what == ip::RowAsk::What::Drop && drop.id == charm &&
                                        ip::ParseRow("wear:5").what == ip::RowAsk::What::Wear &&
                                        ip::ParseRow("stash:5").what == ip::RowAsk::What::Stash &&
                                        ip::ParseRow("wear:x").what == ip::RowAsk::What::None &&
                                        ip::ParseRow("group:nope").what == ip::RowAsk::What::None &&
                                        ip::ParseRow("link:Equipment").page == "Equipment");
    st.group = ip::Group::Worn;
    ip::AfterAction(&st);
    Check("inv action: back to the group", st.view == ip::View::Group && st.group == ip::Group::Worn && st.id == 0);
    // A piece gone (dropped meanwhile).
    st.view = ip::View::Item;
    st.id = 999;
    p = ip::Build(st, in);
    Check("inv item: gone", Has(p, "That piece is no longer there.") && RowNamed(p, "back"));
    // Long groups in parts.
    gr::Inventory many;
    for (int i = 0; i < 14; ++i) {
        gr::Item it;
        it.id = many.NewId();
        it.kind = gr::Kind::Charm;
        it.stat = gr::Stat::Defence;
        it.value = 0.01f;
        it.name = "Iron charm";
        gr::Stash(many, it);
    }
    ip::In manyIn = in;
    manyIn.inv = &many;
    ip::State ms;
    ip::Navigate(&ms, ip::ParseRow("group:satchel"));
    p = ip::Build(ms, manyIn);
    Check("inv parts: six a part, Next", Has(p, "6. ") && !Has(p, "7. ") && RowNamed(p, "next") &&
                                             RowNamed(p, "next")->label == "Next (1 of 3)");
    Fits(p, "inv parts: fits");
    ip::Navigate(&ms, ip::ParseRow("next"));
    ip::Navigate(&ms, ip::ParseRow("next"));
    p = ip::Build(ms, manyIn);
    Check("inv parts: the last part numbered on", Has(p, "13. ") && Has(p, "14. ") && !Has(p, "1. "));
    // Nothing read: the page still says so.
    ip::In bare;
    bare.mode = gi::Mode::On;
    bare.gameWhy = "not readable now";
    p = ip::Build(ip::State{}, bare);
    Check("inv bare: the game's counts not read", Has(p, "The game's inventory is not read"));
    Check("inv bare: empty groups greyed", RowNamed(p, "group:satchel") && !RowNamed(p, "group:satchel")->enabled);
    // The first page: the Inventory page first, all seven fit.
    ig::Machine m;
    m.Open(std::vector<std::string>(std::begin(ig::kPageNames), std::end(ig::kPageNames)));
    Check("inv menu: seven pages fit", m.pages().size() == 7 && m.pages()[0] == "Inventory");
}

void TestEquipment() {
    namespace eq = ig::equip;
    namespace gr = tsv::gear;
    namespace gi = tsv::gameinv;
    // The read-only page (inventory.txt off, and before the VR inventory's part is set up).
    gr::Inventory inv;
    ig::PageContent p = ig::EquipmentPage(inv, false, "");
    Check("equipment: your own katana", Has(p, "Katana: your own katana"));
    Check("equipment: your own tanto", Has(p, "Tanto: your own tanto"));
    Check("equipment: no save said", Has(p, "No gear"));
    Check("equipment: read only (off): no rows", p.rows.empty());
    NoJin(p, "equipment: gender-neutral (off)");
    gr::Item k;
    k.id = 7;
    k.kind = gr::Kind::Katana;
    k.rarity = gr::Rarity::Legendary;
    k.level = 60;
    k.name = "Masamune's Edge";
    k.stat = gr::Stat::MeleeDamageScale;
    k.value = 0.1f;
    inv.equipped[static_cast<int>(gr::Slot::Katana)] = k;
    p = ig::EquipmentPage(inv, true, "");
    Check("equipment: the worn katana", Has(p, "Katana: Legendary katana, Masamune's Edge (Ki 60)"));
    Fits(p, "equipment: fits");
    p = ig::EquipmentPage(gr::Inventory{}, true, "bad json");
    Check("equipment: the error first", !p.lines.empty() && p.lines[0].find("bad json") != std::string::npos);

    // The VR inventory's page.
    gr::Item pouch;
    pouch.id = 9;
    pouch.kind = gr::Kind::KunaiPouch;
    pouch.rarity = gr::Rarity::Rare;
    pouch.level = 30;
    pouch.stat = gr::Stat::KunaiClipSize;
    pouch.value = 2.0f;
    inv.satchel.push_back(pouch);
    gr::Item helm;
    helm.id = 11;
    helm.kind = gr::Kind::Armour;
    helm.gearKind = 3;
    helm.name = "Helmet";
    inv.equipped[static_cast<int>(gr::Slot::Head)] = helm;
    gi::Snapshot snap;
    snap.read = true;
    snap.countsRead = true;
    snap.slot[gi::kSlotKatana] = 294;
    snap.slot[gi::kSlotTanto] = 306;
    snap.slot[gi::kSlotBow] = 307;
    snap.tier[gi::kSlotBow] = 2;
    snap.count[gi::kSupplies] = 140;
    snap.count[gi::kFlowers] = 12;
    for (int a = 0; a <= 18; ++a) {
        snap.count[a] = a;
        snap.most[a] = 20;
    }
    for (int m = 19; m <= 41; ++m) snap.count[m] = m;
    eq::In in;
    in.inv = &inv;
    in.gearOn = true;
    in.game = &snap;
    in.mode = gi::Mode::On;
    in.loadoutPage = ig::kPageWar;
    eq::State st;
    p = eq::Build(st, in);
    Check("worn: the side layout", p.side && p.title == "Equipment");
    Check("worn: the mod's katana wins", Has(p, "Katana: Legendary katana"));
    Check("worn: the game's tanto", Has(p, "Tanto: your own tanto"));
    Check("worn: the game's bow", Has(p, "Bow: your half bow (tier 2)"));
    Check("worn: the helmet on the head line", Has(p, "Head: Common armour, Helmet"));
    Check("worn: the paper doll's slots", Has(p, "Back: empty") && Has(p, "Armour: your own") &&
                                              Has(p, "Belt: your own gadgets") && Has(p, "Charms: none"));
    Check("worn: the stats line", Has(p, "Stats: your own"));
    Check("worn: the money", Has(p, "Supplies 140, flowers 12"));
    Check("worn: the inventory row", RowNamed(p, "view:inventory") && RowNamed(p, "view:inventory")->label == "Inventory" &&
                                         RowNamed(p, "view:inventory")->badge.empty() && Has(p, "Satchel: 1 of 24 carried"));
    Check("worn: the worn list", RowNamed(p, "view:take off") && RowNamed(p, "view:take off")->enabled);
    Check("worn: gadgets, materials, the game's gear", RowNamed(p, "view:gadgets & ammo") && RowNamed(p, "view:materials") &&
                                                         RowNamed(p, "view:the game's gear"));
    Check("worn: no jutsu page yet: greyed", RowNamed(p, "link:") && !RowNamed(p, "link:")->enabled);
    Check("worn: the loadout link", RowNamed(p, "link:War") && RowNamed(p, "link:War")->enabled);
    Check("worn: no skills page yet: the word greyed, no (soon)", RowNamed(p, "link:")->label == "Jutsu");
    Check("worn: the game's gear and gadgets, one word", RowNamed(p, "view:the game's gear")->label == "Gear" &&
                                                          RowNamed(p, "view:gadgets & ammo")->label == "Gadgets");
    Fits(p, "worn: fits");
    NoJin(p, "worn: gender-neutral");
    in.jutsuPage = "Jutsu";
    p = eq::Build(st, in);
    Check("worn: the Jutsu link once its page is there", RowNamed(p, "link:Jutsu") && RowNamed(p, "link:Jutsu")->enabled);

    // Navigation by row ids.
    eq::Navigate(&st, eq::ParseRow("view:inventory"));
    Check("rows: to the inventory", st.view == eq::View::Inventory);
    p = eq::Build(st, in);
    Check("inventory: its item", Has(p, "1. Rare kunai pouch") && RowNamed(p, "open:9"));
    Check("inventory: kept with each save", Has(p, "Kept with each save"));
    Check("inventory: back", RowNamed(p, "view:worn") != nullptr);
    Check("inventory: one piece: no sort", RowNamed(p, "sort") && !RowNamed(p, "sort")->enabled);
    Fits(p, "inventory: fits");
    eq::Navigate(&st, eq::ParseRow("open:9"));
    Check("rows: an item", st.view == eq::View::Item && st.id == 9);
    p = eq::Build(st, in);
    Check("item: wear and drop", RowNamed(p, "wear:9") && RowNamed(p, "wear:9")->enabled && RowNamed(p, "drop:9"));
    Check("item: its perk", Has(p, "Perk: +2 kunai"));
    Check("item: its source", Has(p, "Source: dropped"));
    Check("item: back to the inventory", RowNamed(p, "view:inventory") != nullptr);
    NoJin(p, "item: gender-neutral");
    in.mode = gi::Mode::Probe;
    p = eq::Build(st, in);
    Check("item: probe: read only", RowNamed(p, "wear:9") && !RowNamed(p, "wear:9")->enabled &&
                                        !RowNamed(p, "drop:9")->enabled);
    in.mode = gi::Mode::On;
    in.gearOn = false;
    p = eq::Build(st, in);
    Check("item: gear off: read only", RowNamed(p, "wear:9") && !RowNamed(p, "wear:9")->enabled);
    in.gearOn = true;
    st.id = 11;
    p = eq::Build(st, in);
    Check("item: worn: to the inventory", RowNamed(p, "stash:11") && RowNamed(p, "stash:11")->enabled &&
                                              RowNamed(p, "view:take off"));
    st.id = 99;
    p = eq::Build(st, in);
    Check("item: gone", Has(p, "no longer there"));
    eq::Navigate(&st, eq::ParseRow("view:take off"));
    p = eq::Build(st, in);
    Check("take off: the worn pieces", RowNamed(p, "open:7") && RowNamed(p, "open:11") && RowNamed(p, "view:worn"));
    eq::Navigate(&st, eq::ParseRow("view:gadgets & ammo"));
    p = eq::Build(st, in);
    Check("ammo: with their most", Has(p, "Arrows 0 of 20"));
    Check("ammo: more than one part", RowNamed(p, "next") != nullptr);
    Fits(p, "ammo: fits");
    eq::Navigate(&st, eq::ParseRow("next"));
    p = eq::Build(st, in);
    Check("ammo: the next part", st.part == 1 && Has(p, "Kunai 15 of 20"));
    eq::Navigate(&st, eq::ParseRow("view:materials"));
    p = eq::Build(st, in);
    Check("materials: counts and money", Has(p, "Bamboo 19") && st.part == 0);
    Fits(p, "materials: fits");
    eq::Navigate(&st, eq::ParseRow("view:the game's gear"));
    p = eq::Build(st, in);
    Check("the game's gear: its slots", Has(p, "Katana: your own katana") && Has(p, "Bow: your half bow"));
    in.game = nullptr;
    in.gameWhy = "not found in this game build";
    p = eq::Build(st, in);
    Check("the game's gear: not read said", Has(p, "not found in this game build"));
    eq::State w;
    p = eq::Build(w, in);
    Check("worn: without the game's: greyed views", RowNamed(p, "view:materials") && !RowNamed(p, "view:materials")->enabled);
    Check("worn: without the game's: your own tanto", Has(p, "Tanto: your own tanto"));

    // Row ids.
    Check("parse: wear", eq::ParseRow("wear:12").what == eq::RowAsk::What::Wear && eq::ParseRow("wear:12").id == 12);
    Check("parse: stash", eq::ParseRow("stash:3").what == eq::RowAsk::What::Stash);
    Check("parse: drop", eq::ParseRow("drop:4").what == eq::RowAsk::What::Drop);
    Check("parse: sort", eq::ParseRow("sort").what == eq::RowAsk::What::Sort);
    Check("parse: link", eq::ParseRow("link:War table").what == eq::RowAsk::What::Link &&
                             eq::ParseRow("link:War table").page == "War table");
    Check("parse: nonsense", eq::ParseRow("wear:x").what == eq::RowAsk::What::None &&
                                 eq::ParseRow("wear:").what == eq::RowAsk::What::None &&
                                 eq::ParseRow("view:item").what == eq::RowAsk::What::None &&
                                 eq::ParseRow("link:").what == eq::RowAsk::What::None);
    TestEquipmentLoot();
}

void TestPagesAndAsks() {
    // Seven pages: none overlaps another or Quit.
    ig::Machine m;
    m.Open({"Equipment", "War", "Settings", "Jutsu", "Creator", "f", "g", "h"});
    Check("seven pages", m.pages().size() == 7);
    const auto b = m.Buttons();
    bool overlap = false;
    for (size_t i = 0; i < b.size(); ++i) {
        for (size_t j = i + 1; j < b.size(); ++j) {
            overlap = overlap || (b[i].x0 < b[j].x1 && b[j].x0 < b[i].x1 && b[i].y0 < b[j].y1 && b[j].y0 < b[i].y1);
        }
        Check("seven pages: on the panel", b[i].x0 >= 0 && b[i].y0 >= 0 && b[i].x1 <= ig::kWidth && b[i].y1 <= ig::kHeight);
    }
    Check("seven pages: no overlap", !overlap);
    // ShowPage: straight onto a page.
    Check("show page: a page", m.ShowPage(3) && m.page() == ig::Page::Added && m.added() == 3);
    Check("show page: no such page", !m.ShowPage(9) && m.added() == 3);
    // Side rows.
    ig::PageContent c;
    c.side = true;
    c.lines = {"a", "b", "c", "d", "e", "f", "g", "h", "i", "j"};
    for (int i = 0; i < 10; ++i) c.rows.push_back({"r" + std::to_string(i), "Row", true, false, false});
    m.SetContent(c);
    const auto sb = m.Buttons();
    Check("side: kSideRows rows and Back", sb.size() == static_cast<size_t>(ig::kSideRows) + 1);
    overlap = false;
    for (size_t i = 0; i < sb.size(); ++i) {
        for (size_t j = i + 1; j < sb.size(); ++j) {
            overlap = overlap || (sb[i].x0 < sb[j].x1 && sb[j].x0 < sb[i].x1 && sb[i].y0 < sb[j].y1 && sb[j].y0 < sb[i].y1);
        }
        if (sb[i].item == ig::Item::Row) Check("side: rows in the right column", sb[i].x0 == ig::kSideX0 && sb[i].y1 <= 540);
    }
    Check("side: no overlap", !overlap);
    const ig::Output o = LaserClick(m, ig::Item::Row, 2);
    Check("side: a row clicks", o.action == ig::Action::Row && o.rowId == "r2" && o.page == 3);
    // The page ask.
    ig::PageAsk ask;
    std::string name;
    Check("ask: none", ask.Update(0, true, &name) == ig::AskResult::None);
    ask.Ask("Equipment", 100);
    Check("ask: waits while it cannot open", ask.Update(200, false, &name) == ig::AskResult::None && ask.pending());
    Check("ask: opens when it may", ask.Update(300, true, &name) == ig::AskResult::Open && name == "Equipment" &&
                                        !ask.pending());
    ask.Ask("Equipment", 1000);
    Check("ask: dropped after a while", ask.Update(1000 + ig::kPageAskMs, false, &name) == ig::AskResult::Dropped &&
                                            !ask.pending());
    // Draw a side page with long labels.
    tsv::debugpanel::Canvas canvas(ig::kWidth, ig::kHeight, false);
    ig::Hand hands[2];
    c.rows[0].label = "A label far too long for the side column";
    m.SetContent(c);
    m.SetStatus("A status line");
    ig::Draw(&canvas, m, hands, true);
    // Drawn (the ink look's panel is soft at its corners: its middle).
    Check("side: drawn", canvas.pixels[static_cast<size_t>(ig::kHeight / 2) * ig::kWidth + ig::kWidth / 2] != 0);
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
    Check("drawn", c.pixels.size() == static_cast<size_t>(ig::kWidth * ig::kHeight) &&
                       c.pixels[static_cast<size_t>(ig::kHeight / 2) * ig::kWidth + ig::kWidth / 2] != 0);
    // The old look (vr_ui.txt style shared|old) still draws, edge to edge.
    tsv::debugpanel::Canvas old(ig::kWidth, ig::kHeight, false);
    ig::Draw(&old, m, hands, true, nullptr, nullptr, false);
    Check("drawn: the old look", old.pixels[0] != 0);
    Check("title", ig::Title(m) == "Paused");
    LaserClick(m, ig::Item::OpenPage, 0);
    m.SetContent(ig::EquipmentPage(tsv::gear::Inventory{}, false, ""));
    ig::Draw(&c, m, hands, false);
    Check("page title", ig::Title(m) == "Equipment");
    ig::Draw(&c, m, hands, false);
    LaserClick(m, ig::Item::Back);
    LaserClick(m, ig::Item::Quit);
    Check("quit title", ig::Title(m) == "Quit game");
    ig::Draw(&c, m, hands, false);
}

// --- One word per button (the owner, 2026-12-16; InGameMenu.h OneWord) ------------------------
// Every page name and button the mod's menus offer is one word: the word check, the page names,
// the in-game menu's and the VR main menu's own buttons, the Equipment and Inventory pages' rows
// in every view, the old names' fallbacks, and every literal page name and row label in src/.

// The rows that name the player's own things (a piece of gear): their names, not buttons.
bool OwnThing(const ig::PageRow& r) { return r.id.rfind("open:", 0) == 0; }

void OneWordRows(const char* where, const ig::PageContent& p) {
    for (const ig::PageRow& r : p.rows) {
        if (OwnThing(r) || ig::OneWord(r.label)) continue;
        std::printf("  %s: row \"%s\" (%s) is not one word\n", where, r.label.c_str(), r.id.c_str());
        Check("one word: a page's row", false);
    }
}

// Every literal page name and row label in the source (src/game, src/xr): a page or button added
// later follows the rule too. Line by line, after a cheap look for the call.
void OneWordInSource(const std::string& root) {
    namespace fs = std::filesystem;
    struct Pattern {
        const char* hint;
        std::regex re;
        bool page;  // a page's name: an old one (before the rule) is the new one (PageNameNow)
    };
    const Pattern patterns[] = {
        {"AddPage(", std::regex(R"re(AddPage\(\s*"([^"]*)")re"), true},
        {"OpenPage(", std::regex(R"re(OpenPage\(\s*"([^"]*)")re"), true},
        {"kPage", std::regex(R"re(\bkPage\w*\s*=\s*"([^"]*)")re"), true},
        {"rows.push_back({", std::regex(R"re(rows\.push_back\(\{\s*[^,{}]+,\s*"([^"]*)")re"), false},
        {"Row(&p,", std::regex(R"re(Row\(&p,\s*[^,]+,\s*"([^"]*)")re"), false},
        {".label", std::regex(R"re(\.label\s*=\s*"([^"]*)")re"), false},
    };
    int files = 0, found = 0;
    for (const char* sub : {"src/game", "src/xr"}) {
        const fs::path dir = fs::path(root) / sub;
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) {
            std::printf("  the source is not at %s (pass the repo's root as the first argument)\n", dir.string().c_str());
            Check("one word: the source found", false);
            return;
        }
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            const std::string ext = entry.path().extension().string();
            if (ext != ".h" && ext != ".cpp") continue;
            std::ifstream file(entry.path());
            ++files;
            std::string line;
            int at = 0;
            while (std::getline(file, line)) {
                ++at;
                for (const Pattern& p : patterns) {
                    if (line.find(p.hint) == std::string::npos) continue;
                    std::smatch m;
                    if (!std::regex_search(line, m, p.re)) continue;
                    ++found;
                    const std::string label = p.page ? ig::PageNameNow(m[1].str()) : m[1].str();
                    if (ig::OneWord(label)) continue;
                    std::printf("  %s:%d: \"%s\" is not one word\n", entry.path().filename().string().c_str(), at,
                                m[1].str().c_str());
                    Check("one word: a label in the source", false);
                }
            }
        }
    }
    Check("one word: the source read", files > 100 && found >= 20);
    std::printf("  one word: %d literal page names and labels in %d files\n", found, files);
}

void TestOneWord(const std::string& root) {
    // The word: a value after it is not a word.
    Check("word: one", ig::OneWord("Samurai") && ig::ButtonWord("Samurai") == "Samurai");
    Check("word: a setting's value", ig::OneWord("Hair: 3") && ig::OneWord("Sort: newest") && ig::OneWord("Next: 3 Parry"));
    Check("word: counts", ig::OneWord("Worn (3)") && ig::OneWord("Next (1 of 2)") && ig::OneWord("Tales (2 open)") &&
                              ig::OneWord("Inspect 2") && ig::OneWord("Inspect 2 (new)") && ig::OneWord("Inventory 3/24 (2 new)"));
    Check("word: two words", !ig::OneWord("Make your samurai") && !ig::OneWord("War table") &&
                                 !ig::OneWord("Training yard") && !ig::OneWord("Quit game"));
    Check("word: words in brackets are words", !ig::OneWord("Jutsu (soon)") && !ig::OneWord("Unequip (satchel full)") &&
                                                   !ig::OneWord("Training yard (needs a save)"));
    Check("word: two before the colon", !ig::OneWord("Next lesson: 3 Parry") && !ig::OneWord("Debug panel: show or hide"));
    Check("word: nothing is no word", !ig::OneWord("") && !ig::OneWord("  ") && !ig::OneWord(": 3"));
    Check("word: spaces round it", ig::ButtonWord("  Back ") == "Back");

    // The pages' names, and the old names' fallbacks.
    for (const char* name : ig::kPageNames) {
        if (!ig::OneWord(name)) std::printf("  page \"%s\" is not one word\n", name);
        Check("one word: a page's name", ig::OneWord(name));
    }
    Check("pages: seven, as the first page holds", std::size(ig::kPageNames) == static_cast<size_t>(ig::kMaxPages));
    Check("pages: the samurai creator is Samurai", std::string(ig::kPageSamurai) == "Samurai");
    Check("pages: the inventory's own name", std::string(ig::invpage::kPageName) == ig::kPageInventory);
    for (const ig::OldPageName& o : ig::kOldPageNames) {
        Check("old names: two words then", !ig::OneWord(o.old));
        Check("old names: one now", ig::OneWord(o.now) && ig::PageNameNow(o.old) == o.now);
    }
    Check("old names: War table is War", ig::PageNameNow("War table") == "War");
    Check("old names: Make your samurai is Samurai", ig::PageNameNow("Make your samurai") == "Samurai");
    Check("old names: Training yard is Training", ig::PageNameNow("Training yard") == "Training");
    Check("old names: a name now stays", ig::PageNameNow("Equipment") == "Equipment" && ig::PageNameNow("x y") == "x y");
    Check("one word: the Settings page's rows", ig::OneWord(ig::kSettingsControls) && ig::OneWord(ig::kSettingsDebug));

    // The in-game menu's own buttons: the first page, the quit's confirm, an added page's Back.
    {
        ig::Machine m;
        m.Open(std::vector<std::string>(std::begin(ig::kPageNames), std::end(ig::kPageNames)));
        const auto first = m.Buttons();
        for (const ig::Button& b : first) {
            const std::string label = ig::Label(b, m);
            if (!ig::OneWord(label)) std::printf("  first page: \"%s\" is not one word\n", label.c_str());
            Check("one word: the first page", ig::OneWord(label));
        }
        Check("first page: Game, Quit", ig::Label(first[static_cast<size_t>(FindButton(m, ig::Item::GameMenu))], m) == "Game" &&
                                            ig::Label(first[static_cast<size_t>(FindButton(m, ig::Item::Quit))], m) == "Quit");
        Check("first page: Samurai in the column", ig::Label(first[static_cast<size_t>(FindButton(m, ig::Item::OpenPage, 3))], m) ==
                                                       "Samurai");
        LaserClick(m, ig::Item::Quit);
        for (const ig::Button& b : m.Buttons()) Check("one word: the quit's confirm", ig::OneWord(ig::Label(b, m)));
        Check("quit: Yes", ig::Label(m.Buttons()[static_cast<size_t>(FindButton(m, ig::Item::Yes))], m) == "Yes");
        LaserClick(m, ig::Item::No);
        LaserClick(m, ig::Item::OpenPage, 0);
        Check("one word: Back", ig::Label(m.Buttons()[static_cast<size_t>(FindButton(m, ig::Item::Back))], m) == "Back");
    }

    // The VR main menu's buttons (VrMainMenuPanel.h Label), lit and greyed. Its saves are the
    // player's own (their names), its Auto load box a setting.
    {
        namespace vm = tsv::vrmainmenu;
        vm::Machine m;
        for (const vm::Page page : {vm::Page::Main, vm::Page::Load, vm::Page::ConfirmNew}) {
            for (const bool lit : {true, false}) {
                vm::View v;
                v.page = page;
                v.hasSave = lit;
                v.saves = 2;
                v.startFresh = lit;
                v.yard = lit;
                for (const vm::Button& b : vm::Buttons(v)) {
                    if (b.item == vm::Item::Save || b.item == vm::Item::AutoLoad) continue;
                    const std::string label = vm::Label(b, m);
                    if (!vm::Label(b, m).empty() && !ig::OneWord(label)) {
                        std::printf("  VR main menu: \"%s\" is not one word\n", label.c_str());
                    }
                    Check("one word: the VR main menu", ig::OneWord(label));
                }
            }
        }
        vm::View v;
        v.hasSave = false;
        for (const vm::Button& b : vm::Buttons(v)) {
            if (b.item == vm::Item::PracticeYard) Check("VR main menu: Training greyed, no (needs a save)", !b.enabled && vm::Label(b, m) == "Training");
            if (b.item == vm::Item::NewGame) Check("VR main menu: New", vm::Label(b, m) == "New");
            if (b.item == vm::Item::StartFresh) Check("VR main menu: Fresh", vm::Label(b, m) == "Fresh");
        }
    }

    // The Equipment and Inventory pages' rows, every view (the pieces' own rows apart).
    {
        namespace eq = ig::equip;
        namespace ip = ig::invpage;
        namespace gr = tsv::gear;
        namespace gi = tsv::gameinv;
        gr::Inventory inv;
        gr::Item helm;
        helm.id = inv.NewId();
        helm.kind = gr::Kind::Armour;
        helm.gearKind = 3;
        helm.name = "Helmet";
        inv.equipped[static_cast<int>(gr::Slot::Head)] = helm;
        while (inv.satchel.size() < static_cast<size_t>(gr::kSatchelSize)) {
            gr::Item c;
            c.id = inv.NewId();
            c.kind = gr::Kind::Charm;
            c.stat = gr::Stat::Defence;
            c.value = 0.01f;
            c.name = "Iron charm";
            c.fresh = inv.satchel.size() < 2;
            inv.satchel.push_back(c);
        }
        gi::Snapshot snap;
        snap.read = true;
        snap.countsRead = true;
        for (int a = 0; a <= 18; ++a) {
            snap.count[a] = a;
            snap.most[a] = 20;
        }
        eq::In in;
        in.inv = &inv;
        in.gearOn = true;
        in.game = &snap;
        in.mode = gi::Mode::On;
        for (const bool links : {false, true}) {
            in.jutsuPage = links ? ig::kPageSkills : "";
            in.loadoutPage = links ? ig::kPageWar : "";
            for (int v = 0; v <= static_cast<int>(eq::View::Game); ++v) {
                eq::State st;
                st.view = static_cast<eq::View>(v);
                st.id = st.view == eq::View::Item ? helm.id : 0;
                OneWordRows("Equipment", eq::Build(st, in));
                st.id = inv.satchel[0].id;
                if (st.view == eq::View::Item) OneWordRows("Equipment, a satchel piece", eq::Build(st, in));
            }
        }
        // A worn piece with the satchel full: Unequip greyed, and a line says why.
        eq::State worn;
        worn.view = eq::View::Item;
        worn.id = helm.id;
        ig::PageContent p = eq::Build(worn, in);
        Check("equipment: full: Unequip greyed", RowNamed(p, "stash:" + std::to_string(helm.id)) &&
                                                     RowNamed(p, "stash:" + std::to_string(helm.id))->label == "Unequip" &&
                                                     !RowNamed(p, "stash:" + std::to_string(helm.id))->enabled);
        Check("equipment: full: said", Has(p, "The satchel is full"));
        Check("equipment: Equip and Drop", RowNamed(p, "drop:" + std::to_string(helm.id))->label == "Drop");
        ip::State is;
        OneWordRows("Inventory, top", ip::Build(is, in));
        for (int g = 0; g < ip::kGroups; ++g) {
            ip::State gs;
            ip::Navigate(&gs, ip::ParseRow(ip::GroupId(static_cast<ip::Group>(g))));
            OneWordRows("Inventory, a group", ip::Build(gs, in));
            ip::Navigate(&gs, ip::ParseRow("next"));
            OneWordRows("Inventory, a group's next part", ip::Build(gs, in));
        }
        ip::State item;
        item.view = ip::View::Item;
        item.id = helm.id;
        p = ip::Build(item, in);
        OneWordRows("Inventory, a worn piece", p);
        Check("inventory: full: Unequip greyed, said", RowNamed(p, "stash:" + std::to_string(helm.id)) &&
                                                          RowNamed(p, "stash:" + std::to_string(helm.id))->label == "Unequip" &&
                                                          !RowNamed(p, "stash:" + std::to_string(helm.id))->enabled &&
                                                          Has(p, "The satchel is full"));
        item.id = inv.satchel[0].id;
        p = ip::Build(item, in);
        OneWordRows("Inventory, a satchel piece", p);
        Check("inventory: Equip, Drop", RowNamed(p, "wear:" + std::to_string(item.id))->label == "Equip" &&
                                            RowNamed(p, "drop:" + std::to_string(item.id))->label == "Drop");
        // The read-only page (inventory.txt off).
        OneWordRows("Equipment, read only", ig::EquipmentPage(inv, true, ""));
    }

    OneWordInSource(root);
}

}  // namespace

int main(int argc, char** argv) {
#ifdef TSUSHIMAVR_SOURCE_DIR
    const std::string root = argc > 1 ? argv[1] : TSUSHIMAVR_SOURCE_DIR;
#else
    const std::string root = argc > 1 ? argv[1] : ".";
#endif
    TestSwitch();
    TestRouting();
    TestLetGo();
    TestGameMenuWatch();
    TestMachine();
    TestEquipment();
    TestInventoryPage();
    TestSmith();
    TestPagesAndAsks();
    TestDraw();
    TestOneWord(root);
    std::printf("in_game_menu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
