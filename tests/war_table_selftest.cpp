// Offline checks for Big Crunch 0.2d's war table (src/game/WarTable.h, src/game/WarUpgrades.h):
// the tally from a local territory book, upgrades held and lost, the loadouts' unlocks and picks,
// the buffs handed to Jin, the switch, the war table's save, and the page's layout.
//   build\bin\war_table_selftest.exe

#include <cstdio>
#include <string>
#include <vector>

#include "game/InGameMenu.h"
#include "game/Territory.h"
#include "game/WarTable.h"
#include "game/WarUpgrades.h"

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

namespace tt = tsv::territory;
namespace im = tsv::ingamemenu;
using namespace tsv::war;

// x east, y north (the game's ground plane; z is the height).
tt::Place MakePlace(uint64_t id, tt::Kind k, float x, float y) {
    tt::Place p;
    p.id = id;
    p.name = "place " + std::to_string(id);
    p.kind = k;
    p.x = x;
    p.y = y;
    p.z = 500.0f;
    return p;
}

// A book: 3 villages, 1 fortress, 4 camps.
void MakeBook(tt::Book& b) {
    b.Know(MakePlace(1, tt::Kind::Village, 0, 0));
    b.Know(MakePlace(2, tt::Kind::Village, 1000, 0));
    b.Know(MakePlace(3, tt::Kind::Village, 0, 2000));
    b.Know(MakePlace(4, tt::Kind::Fortress, -1000, -2000));
    for (uint64_t id = 10; id < 14; ++id) b.Know(MakePlace(id, tt::Kind::Camp, 100.0f * id, 50));
}

void TestUpgrades() {
    tt::Book b;
    MakeBook(b);
    int raids = 0;
    b.Listen([&](const tt::Change& c) { raids += RaidHeld(c); });
    Tally t = Count(b.Snapshot());
    Check("tally: all occupied", t.known == 8 && t.occupied == 8 && t.villagesHeld == 0 && t.everFreed == 0);
    Upgrades u = UpgradesFor(t, 0);
    Check("upgrades: none at first", !u.Any() && u.damageTaken == 1.0f && u.maxHealth == 1.0f);
    Check("buffs: nothing worn, nothing held: off", !BuffsFor(u, Class::None, true).on);

    b.Move(1, tt::State::Freed, "camp cleared", 1000);
    b.Move(2, tt::State::Freed, "camp cleared", 1000);
    b.Move(4, tt::State::Freed, "camp cleared", 1000);
    b.Move(10, tt::State::Freed, "camp cleared", 1000);
    t = Count(b.Snapshot());
    Check("tally: freed", t.freed == 4 && t.villagesHeld == 2 && t.fortressesHeld == 1 && t.everFreed == 3);
    u = UpgradesFor(t, raids);
    Check("upgrades: a point a village, two a fortress", u.points == 4);
    Check("upgrades: damage and health", u.damageTaken > 0.879f && u.damageTaken < 0.881f &&
                                              u.maxHealth > 1.159f && u.maxHealth < 1.161f);
    Check("upgrades: text", UpgradesText(u).rfind("+4 from 2 villages", 0) == 0);

    // A raid held keeps the village and counts; a raid lost loses its point.
    b.Move(1, tt::State::Raided, "raid", 2000);
    Check("tally: a raided village is still held", Count(b.Snapshot()).villagesHeld == 2);
    b.Move(1, tt::State::Freed, "raid beaten", 3000);
    Check("listener: a raid held counted", raids == 1);
    u = UpgradesFor(Count(b.Snapshot()), raids);
    Check("upgrades: Resolve from a raid held", u.resolveGain > 1.049f && u.resolveGain < 1.051f);
    b.Move(2, tt::State::Raided, "raid", 4000);
    b.Move(2, tt::State::Lost, "raid lost", 5000);
    t = Count(b.Snapshot());
    Check("listener: a raid lost not counted", raids == 1);
    Check("tally: a lost village is not held, still ever freed", t.villagesHeld == 1 && t.everFreed == 3 && t.lost == 1);
    Check("upgrades: its point gone", UpgradesFor(t, raids).points == 3);

    // The cap.
    Tally big;
    big.villagesHeld = 40;
    big.fortressesHeld = 5;
    const Upgrades capped = UpgradesFor(big, 500);
    Check("upgrades: capped", capped.points == kMostPoints && capped.damageTaken > 0.63f &&
                                  capped.resolveGain > 1.49f && capped.resolveGain < 1.51f);
}

void TestLoadouts() {
    Check("unlock: samurai free", Unlocked(Class::Samurai, 0, false));
    Check("unlock: hunter at 1", !Unlocked(Class::Hunter, 0, false) && Unlocked(Class::Hunter, 1, false));
    Check("unlock: assassin at 5", !Unlocked(Class::Assassin, 4, false) && Unlocked(Class::Assassin, 5, false));
    Check("unlock: unlock_all", Unlocked(Class::Assassin, 0, true));
    Class c = Class::None;
    Check("pick: samurai", Pick(Class::Samurai, Class::None, 0, false, &c) && c == Class::Samurai);
    Check("pick: again takes it off", Pick(Class::Samurai, Class::Samurai, 0, false, &c) && c == Class::None);
    c = Class::Samurai;
    Check("pick: locked refused", !Pick(Class::Ronin, Class::Samurai, 2, false, &c) && c == Class::Samurai);
    for (int i = 0; i < kClasses; ++i) {
        Class back = Class::None;
        const Class k = static_cast<Class>(i);
        Check("class: name round trip", ClassFromName(ClassName(k), &back) && back == k);
        const tsv::jinbuffs::Settings s = BuffsFor(Upgrades{}, k, true);
        Check("class: gives something", s.on && s.Changes());
        Check("class: brief fits a row", std::string(ClassTitle(k)).size() + 2 + std::string(ProfileOf(k).brief).size() <= kMostRowChars);
    }
    Tally t;
    t.villagesHeld = 2;
    const Upgrades u = UpgradesFor(t, 0);
    const tsv::jinbuffs::Settings s = BuffsFor(u, Class::Samurai, true);
    Check("buffs: samurai with upgrades", s.damageTaken > 0.85f * 0.94f - 0.001f && s.damageTaken < 0.85f * 0.94f + 0.001f &&
                                               s.guardTaken == 0.75f);
    Check("buffs: max health stat", tsv::jinbuffs::RuleFor(s, kMaximumHealthStat) &&
                                        tsv::jinbuffs::RuleFor(s, kMaximumHealthStat)->op == 'x');
    Check("buffs: no_upgrades leaves the class only", BuffsFor(u, Class::Samurai, false).damageTaken == 0.85f);
    const tsv::jinbuffs::Settings a = BuffsFor(u, Class::Assassin, true);
    Check("buffs: assassin's stats and the health stat", a.statCount == 3);
}

void TestSwitchAndSave() {
    Switch s = ParseSwitch("", false);
    Check("switch: no file off", !s.on);
    s = ParseSwitch("", true);
    Check("switch: empty file on", s.on && s.buffs && s.upgrades && !s.unlockAll && !s.forcedSet);
    s = ParseSwitch("on\nno_buffs # the page only\nno_upgrades\nunlock_all\nLOADOUT Ronin\n", true);
    Check("switch: words", s.on && !s.buffs && !s.upgrades && s.unlockAll && s.forcedSet && s.forced == Class::Ronin);
    Check("switch: off", !ParseSwitch("off\n", true).on);
    Check("switch: a bad loadout ignored", !ParseSwitch("loadout ninja\n", true).forcedSet);

    Saved saved;
    saved.loadout = Class::Hunter;
    saved.raidsHeld = 7;
    int bad = -1;
    const Saved back = LoadText(SaveText(saved), &bad);
    Check("save: round trip", back.loadout == Class::Hunter && back.raidsHeld == 7 && bad == 0);
    const Saved junk = LoadText("wartable 1\r\nloadout ninja\r\nraids_held -3\r\nnonsense\r\n", &bad);
    Check("save: junk skipped", junk.loadout == Class::None && junk.raidsHeld == 0 && bad == 3);
    Check("save: empty", LoadText("", &bad).loadout == Class::None && bad == 0);
}

void TestPage() {
    tt::Book b;
    MakeBook(b);
    b.Move(1, tt::State::Freed, "camp cleared", 1000);
    b.Move(1, tt::State::Raided, "raid", 60000);
    b.Move(2, tt::State::Freed, "camp cleared", 1000);
    TableIn in;
    in.places = b.Snapshot();
    in.sw = ParseSwitch("", true);
    in.worn = Class::Samurai;
    in.nowMs = 60000 + 3 * 60000;
    const im::PageContent map = MapPage(in);
    Check("map: title", map.title == "War table");
    Check("map: lines fill to the map's foot", map.lines.size() == kMapLines);
    Check("map: two rows, under the map", map.rows.size() == 2 && im::RowsTop(map.lines.size()) >= im::kMapY1 &&
                                              im::RowsShown(map.lines.size(), map.rows.size()) == 2);
    Check("map: the second row marks a zone", map.rows[1].id == "zone:mark" &&
                                                  AskOf("zone:mark").what == RowAsk::What::MarkZone);
    // The phases (docs/MACRO-LOOP.md 2.1): the Mongols' places, then yours.
    Check("map: the Mongols' phases", map.lines[0] == "Mongols: held 6, dug in 0 (0/0/0)");
    Check("map: your phases", map.lines[1] == "Yours: freed 1, restored 0, thriving 0");
    bool raid = false, freed = false, risk = false;
    for (const std::string& l : map.lines) {
        raid = raid || l == "! place 1: Under threat 3 min";
        freed = freed || l == "  place 2: Freed";
        risk = risk || l == "Raid risk: Place 2 (threat 6)";
        Check("map: lines short (left of the map)", l.size() <= 48);
    }
    Check("map: the raid listed first, with its time", raid);
    Check("map: a held village listed", freed);
    Check("map: the place a raid would pick, with its threat", risk);

    // fortress_react.txt's levels and stages on the map's lines.
    {
        tt::Book f;
        MakeBook(f);
        f.Fortify(3, 3);
        f.Fortify(3, 3);
        f.Move(2, tt::State::Freed, "camp cleared", 1000);
        f.SetRestore(2, 3);
        TableIn fi = in;
        fi.places = f.Snapshot();
        const im::PageContent fm = MapPage(fi);
        bool fortLine = false, shopLine = false;
        for (const std::string& l : fm.lines) {
            fortLine = fortLine || l == "  place 3: Dug in 2";
            shopLine = shopLine || l == "  place 2: Thriving";
            Check("map (fortress_react): lines short", l.size() <= 48);
        }
        Check("map (fortress_react): a fortified place listed with its level", fortLine);
        Check("map (fortress_react): a restored village with its shops", shopLine);
        Check("map (fortress_react): the phases", fm.lines[0] == "Mongols: held 6, dug in 1 (0/1/0)" &&
                                                      fm.lines[1] == "Yours: freed 0, restored 0, thriving 1");
        Check("map (fortress_react): a thriving village is the richer target",
              fm.lines[4] == "Raid risk: Place 2 (threat 28)");
    }
    // A level 1 place listed too (the highest level first); the dev line and rows only with `dev`.
    {
        tt::Book f;
        MakeBook(f);
        f.Fortify(10, 3);           // camp 10: level 1
        f.SetFort(11, 3);           // camp 11: level 3
        TableIn fi = in;
        fi.places = f.Snapshot();
        im::PageContent fm = MapPage(fi);
        int l1 = -1, l3 = -1;
        for (size_t i = 0; i < fm.lines.size(); ++i) {
            if (fm.lines[i] == "  place 10: Dug in 1") l1 = static_cast<int>(i);
            if (fm.lines[i] == "  place 11: Dug in 3") l3 = static_cast<int>(i);
        }
        Check("map (fortress_react): level 1 listed, after level 3", l1 > 0 && l3 > 0 && l3 < l1);
        bool rows = false;
        for (const im::PageRow& r : fm.rows) rows = rows || r.id.rfind("fort:", 0) == 0;
        Check("map: no test rows without dev", !rows && fm.lines.size() == kMapLines);
        fi.fortDev = true;
        fi.you.known = true;
        fi.you.x = 1100.0f;  // camp 11 at (1100, 50): 0.5 m away
        fi.you.y = 0.0f;
        fm = MapPage(fi);
        bool lvl = false, won = false;
        for (const im::PageRow& r : fm.rows) {
            lvl = lvl || (r.id == "fort:level" && AskOf(r.id).what == RowAsk::What::FortLevel);
            won = won || (r.id == "fort:won" && AskOf(r.id).what == RowAsk::What::FortWon);
        }
        Check("map (dev): the two test rows", lvl && won);
        Check("map (dev): the test rows first, both shown", fm.rows.size() >= 2 && fm.rows[0].id == "fort:level" &&
                                                             fm.rows[1].id == "fort:won" &&
                                                             im::RowsShown(fm.lines.size(), fm.rows.size()) >= 2);
        // The rows after the test rows (Loadouts, Tales or Mark a zone) stay in reach: every row
        // shown (two columns, tight), under the map's box (2026-12-15: they were cut off).
        Check("map (dev): every row shown", im::RowsShown(fm.lines.size(), fm.rows.size()) == fm.rows.size() &&
                                                fm.rows.size() >= 3 && im::RowsTop(fm.lines.size()) >= im::kMapY1);
        Check("map (dev): the nearest place's line", fm.lines.size() == kMapLines && fm.lines[2] == "Test: place 11 0 m L3");
        fi.you.known = false;
        Check("map (dev): not known where you are", MapPage(fi).lines[2] == "Test: where you are is not known yet");
    }
    Check("map: a dot a place", map.dots.size() == 8);
    bool inside = true;
    for (const im::MapDot& d : map.dots) inside = inside && d.u >= 0.0f && d.u <= 1.0f && d.v >= 0.0f && d.v <= 1.0f;
    Check("map: dots inside the box", inside);
    Check("map: dot colours by state", map.dots[0].kind == static_cast<int>(tt::State::Raided) && map.dots[0].big &&
                                           !map.dots[5].big);
    Check("map: same scale both ways (y spans 4000, x 2300), north up",
          map.dots[3].v == 1.0f && map.dots[2].v == 0.0f);
    Check("map: the legend is the last line", map.lines.back() == kLegend && std::string(kLegend).size() <= 48);
    Check("map: no ring when where you are is not known", map.dots.size() == 8);

    // The orientation, from the game's own places (docs/WAR-TABLE.md): Komoda town's square in
    // the south-west, the Omi flashback's village north of it, the washed-ashore shore east.
    {
        std::vector<tt::Place> real;
        real.push_back(MakePlace(100, tt::Kind::Village, -119000, -329500));  // Komoda town (south-west)
        real.push_back(MakePlace(101, tt::Kind::Village, -75000, 183000));    // Omi (north)
        real.push_back(MakePlace(102, tt::Kind::Camp, 60334, -266742));       // the shore (east)
        const std::vector<im::MapDot> d = Dots(real);
        Check("orientation: the south plots below the north", d[0].v > d[1].v);
        Check("orientation: the east plots right of the west", d[2].u > d[0].u);
        Check("orientation: the height (z) is not an axis", [&] {
            std::vector<tt::Place> hi = real;
            for (tt::Place& p : hi) p.z += 20000.0f;
            const std::vector<im::MapDot> e = Dots(hi);
            return e[0].u == d[0].u && e[0].v == d[0].v && e[1].v == d[1].v;
        }());
        You you;
        you.known = true;
        you.x = 50000;
        you.y = -280000;
        you.facing = true;
        you.yaw = 1.5708f;  // north
        const std::vector<im::MapDot> y = Dots(real, you);
        Check("you: a ring after the places", y.size() == 4 && y[3].you && !y[0].you && y[3].facing);
        Check("you: near the shore, east of Komoda, south of Omi", y[3].u > y[0].u && y[3].v > y[1].v &&
                                                                     y[3].u >= 0.0f && y[3].u <= 1.0f);
        You far = you;
        far.y = 900000;  // past every place: the box grows round you
        const std::vector<im::MapDot> f = Dots(real, far);
        Check("you: kept inside the box when past every place", f[3].v == 0.0f && f[3].u >= 0.0f && f[3].u <= 1.0f);
        Check("you: alone, the centre", Dots({}, you).size() == 1 && Dots({}, you)[0].u == 0.5f);
        TableIn yi = in;
        yi.you = you;
        Check("you: on the page", MapPage(yi).dots.size() == 9 && MapPage(yi).dots.back().you);
    }

    TableIn empty;
    empty.sw = in.sw;
    const im::PageContent none = MapPage(empty);
    Check("map: empty book says so", none.lines.size() == kMapLines && none.lines[4].rfind("No places known", 0) == 0 &&
                                         !none.dots.empty());
    Check("map: nothing freed, no risk line", RiskLine({}, 0).empty());
    {
        // Every Mongol place gone: the freed place is left alone.
        tt::Book q;
        q.Know(MakePlace(1, tt::Kind::Village, 0, 0));
        q.Move(1, tt::State::Freed, "x", 1);
        Check("map: lands clear, no risk", RiskLine(q.Snapshot(), 0) == "Raid risk: none, their lands are clear");
    }
    {
        // Another package's rows (the economy's Collect, WP4): before Loadouts.
        TableIn xi = in;
        xi.extraRows.push_back({"econ:collect", "Collect", true, false, false});
        const im::PageContent xm = MapPage(xi);
        int collect = -1, loadouts = -1;
        for (size_t i = 0; i < xm.rows.size(); ++i) {
            if (xm.rows[i].id == "econ:collect") collect = static_cast<int>(i);
            if (xm.rows[i].id == "view:loadouts") loadouts = static_cast<int>(i);
        }
        Check("map: another part's row, before Loadouts", collect >= 0 && loadouts == collect + 1 &&
                                                            im::RowsShown(xm.lines.size(), xm.rows.size()) == xm.rows.size());
        Check("map: its id is not the table's", AskOf("econ:collect").what == RowAsk::What::Nothing);
        // Their lines: first under the title, one more line on the page, the raided place still listed.
        xi.extraLines = {{"Chapter 1: Izuhara. 3 of 6 places free. Gear cap 120.", "map"},
                         {"Azamo: 34 Supplies waiting", "supplies"},
                         {"Azamo: Wary. Water cloudy", "folk"},
                         {"one too many", ""}};
        for (const bool dev : {false, true}) {
            for (const bool journal : {false, true}) {
                xi.fortDev = dev;
                xi.journal.on = journal;
                const im::PageContent lm = MapPage(xi);
                Check("map: the other parts' lines first, three at most",
                      lm.lines[0] == xi.extraLines[0].text && lm.lines[1] == xi.extraLines[1].text &&
                          lm.lineIcons[0] == "map" && lm.lineIcons[1] == "supplies" && lm.lines[2] == xi.extraLines[2].text &&
                          lm.lineIcons[2] == "folk" && lm.lines[3].rfind("Mongols:", 0) == 0);
                Check("map: with them the page is as long as the panel draws",
                      lm.lines.size() == kMapLinesMost && lm.lines.size() <= static_cast<size_t>(im::kMaxLines) &&
                          lm.lines.back() == kLegend);
                bool raided = false, loads = false, win = false, coll = false, tales = false, mark = false;
                for (const std::string& l : lm.lines) raided = raided || l == "! place 1: Under threat 3 min";
                Check("map: the place under threat keeps its line", raided);
                for (const im::PageRow& r : lm.rows) {
                    loads = loads || r.id == "view:loadouts";
                    win = win || r.id == "fort:won";
                    coll = coll || r.id == "econ:collect";
                    tales = tales || r.id == "view:tales";
                    mark = mark || r.id == "zone:mark";
                }
                Check("map: every player's row is there, and drawn",
                      loads && coll && (journal ? tales : mark) && win == dev &&
                          im::RowsShown(lm.lines.size(), lm.rows.size()) == lm.rows.size());
            }
        }
    }
    Check("map: the phase label of a retaken place has its minutes",
          [] {
              tt::Place p = MakePlace(9, tt::Kind::Camp, 0, 0);
              p.state = tt::State::Lost;
              p.changedMs = 60000;
              return PhaseLabel(p, 60000 + 5 * 60000) == "Retaken 5 min";
          }());

    const im::PageContent lo = LoadoutPage(in);
    Check("loadouts: 4 classes and back", lo.rows.size() == 5 && lo.rows[4].id == "view:map");
    Check("loadouts: all shown", im::RowsShown(lo.lines.size(), lo.rows.size()) == 5);
    Check("loadouts: samurai ticked", lo.rows[0].toggle && lo.rows[0].ticked && lo.rows[0].enabled);
    // Ever freed: villages 1 and 2 -> Hunter open, Ronin (3) and Assassin (5) locked.
    Check("loadouts: hunter open", lo.rows[1].enabled && !lo.rows[1].ticked);
    Check("loadouts: ronin locked", !lo.rows[2].enabled && lo.rows[2].label == "Ronin: free 3 villages");
    for (const im::PageRow& r : lo.rows) Check("loadouts: labels fit", r.label.size() <= kMostRowChars);
    Check("row ask: loadouts", AskOf("view:loadouts").what == RowAsk::What::ShowLoadouts);
    Check("row ask: map", AskOf("view:map").what == RowAsk::What::ShowMap);
    Check("row ask: a class", AskOf(lo.rows[1].id).what == RowAsk::What::Wear && AskOf(lo.rows[1].id).cls == Class::Hunter);
    Check("row ask: none", AskOf("class:none").what == RowAsk::What::Nothing && AskOf("x").what == RowAsk::What::Nothing);

    // Through the menu's machine: the War page's row clicked by A.
    im::Machine m;
    m.Open({"Equipment", im::kPageWar});
    m.SetContent(map);
    Check("machine: the War page on the first page", m.Buttons().size() == 6 && m.pages()[1] == "War");

    // One word per button (InGameMenu.h OneWord): every row of the three views but the classes'
    // and the tales' own (their names), with and without the dev rows and the journal.
    TableIn all = in;
    all.fortDev = true;
    std::vector<im::PageContent> pages = {MapPage(in), MapPage(all), LoadoutPage(in), TalesPage(in)};
    all.journal.on = true;
    pages.push_back(MapPage(all));
    pages.push_back(TalesPage(all));
    for (const im::PageContent& p : pages) {
        for (const im::PageRow& r : p.rows) {
            if (r.id.rfind("class:", 0) == 0 || r.id.rfind("tale:", 0) == 0) continue;
            if (!im::OneWord(r.label)) std::printf("  \"%s\" (%s) is not one word\n", r.label.c_str(), r.id.c_str());
            Check("one word: a War row", im::OneWord(r.label));
        }
    }
    Check("one word: Mark, Back, Fortify, Win", MapPage(in).rows[1].label == "Mark" && lo.rows[4].label == "Back" &&
                                                  MapPage(all).rows.size() >= 2 && pages[1].rows[0].label == "Fortify" &&
                                                  pages[1].rows[1].label == "Win");
}

}  // namespace

int main() {
    TestUpgrades();
    TestLoadouts();
    TestSwitchAndSave();
    TestPage();
    std::printf("war_table_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
