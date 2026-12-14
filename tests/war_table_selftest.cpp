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

tt::Place MakePlace(uint64_t id, tt::Kind k, float x, float z) {
    tt::Place p;
    p.id = id;
    p.name = "place " + std::to_string(id);
    p.kind = k;
    p.x = x;
    p.z = z;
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
    Check("map: the counts", map.lines[0] == "Freed 1  Occupied 6  Raided 1  Lost 0");
    bool raid = false, freed = false;
    for (const std::string& l : map.lines) {
        raid = raid || l == "! place 1: raided 3 min";
        freed = freed || l == "  place 2: freed 3 min";
        Check("map: lines short (left of the map)", l.size() <= 48);
    }
    Check("map: the raid listed first, with its time", raid);
    Check("map: a held village listed", freed);
    Check("map: fortress_react's tally", map.lines[1] == "Dug in 0/0/0  Restored 0, 0 shops");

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
            fortLine = fortLine || l.find("place 3: occupied") != std::string::npos && l.find("L2 fortified") != std::string::npos;
            shopLine = shopLine || l.find("place 2: freed") != std::string::npos && l.find("+shops") != std::string::npos;
            Check("map (fortress_react): lines short", l.size() <= 48);
        }
        Check("map (fortress_react): a fortified place listed with its level", fortLine);
        Check("map (fortress_react): a restored village with its shops", shopLine);
        Check("map (fortress_react): the tally", fm.lines[1] == "Dug in 0/1/0  Restored 1, 1 shops");
    }
    Check("map: a dot a place", map.dots.size() == 8);
    bool inside = true;
    for (const im::MapDot& d : map.dots) inside = inside && d.u >= 0.0f && d.u <= 1.0f && d.v >= 0.0f && d.v <= 1.0f;
    Check("map: dots inside the box", inside);
    Check("map: dot colours by state", map.dots[0].kind == static_cast<int>(tt::State::Raided) && map.dots[0].big &&
                                           !map.dots[5].big);
    Check("map: same scale both ways (z spans 4000, x 2300)", map.dots[3].v == 0.0f && map.dots[2].v == 1.0f);

    TableIn empty;
    empty.sw = in.sw;
    const im::PageContent none = MapPage(empty);
    Check("map: empty book says so", none.lines.size() == kMapLines && none.lines[5].rfind("No places known", 0) == 0 &&
                                         !none.dots.empty());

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

    // Through the menu's machine: the War table page's row clicked by A.
    im::Machine m;
    m.Open({"Equipment", "War table"});
    m.SetContent(map);
    Check("machine: the War table page on the first page", m.Buttons().size() == 6 && m.pages()[1] == "War table");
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
