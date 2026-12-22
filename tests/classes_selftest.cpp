// Offline checks for the onryō's paths (src/game/Classes.h, docs/CLASSES.md): the table (one class a
// school, its look and voice keys real options), classes.txt, the costs each class scales, the power,
// the passives' ki.txt and sneak.txt words (read back through ki::Parse and sneak::Parse), and the
// Samurai page's Class row (SamuraiCreator.h: the click, the look and voice it sets, the save) and its
// lines (ClassLines: the school, the passive, the starting jutsu and whether it was given). The gift
// itself (once a save, free, through the tree): skill_tree_selftest TestClassGift.
//   build\bin\classes_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "game/Classes.h"
#include "game/HeroineLooks.h"
#include "game/InGameMenu.h"
#include "game/MenuArt.h"
#include "game/SamuraiCreator.h"
#include "game/SpiritCreator.h"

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

bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

using namespace tsv::classes;
namespace cr = tsv::creator;
namespace ki = tsv::ki;
namespace jt = tsv::jutsu;

Settings OnSettings() { return Parse(true, ""); }

void Table() {
    bool schools[static_cast<int>(jt::School::Count)] = {};
    for (int i = 1; i < kClasses; ++i) {
        const ClassInfo& c = InfoOf(static_cast<Class>(i));
        Check("table: in order", static_cast<int>(c.cls) == i);
        Check("table: a school", c.school != jt::School::None);
        Check("table: one class a school", !schools[static_cast<int>(c.school)]);
        schools[static_cast<int>(c.school)] = true;
        Class back = Class::None;
        Check("table: its id reads back", OfId(c.id, &back) && back == c.cls);
        Check("table: its name is one word", std::string(c.name).find(' ') == std::string::npos && *c.name);
        Check("table: the hero's look is an option", cr::ClassOption(cr::Look{}, cr::Row::Look, c.lookHero) > 0);
        cr::Look her;
        her.body = "heroine";
        Check("table: the heroine's look is an option", cr::ClassOption(her, cr::Row::Look, c.lookHer) > 0);
        Check("table: the voice is an option", cr::ClassOption(cr::Look{}, cr::Row::Sounds, c.voice) > 0);
        Check("table: its icon is a picture", tsv::menuart::Has(c.icon));
        Check("table: its row's button is one word",
              tsv::ingamemenu::OneWord(std::string("Class: ") + c.name));
    }
    Check("table: none's icon", tsv::menuart::Has(InfoOf(Class::None).icon));
    Class c = Class::Yaiba;
    Check("ids: empty is none", OfId("", &c) && c == Class::None);
    Check("ids: none", OfId("none", &c) && c == Class::None);
    Check("ids: unknown refused", !OfId("samurai", &c));
    Check("next: round", Next(Class::None) == Class::Yaiba && Next(Class::Kagero) == Class::None);
}

void Config() {
    Settings s = Parse(false, "");
    Check("parse: no file is off", !s.on);
    s = Parse(true, "");
    Check("parse: a file is on", s.on && Near(s.cost, 0.75f) && Near(s.power, 1.25f) && Near(s.other, 1.0f) &&
                                     s.passive && s.look && s.unknown == 0);
    s = Parse(true, "off\n");
    Check("parse: off", !s.on);
    s = Parse(true, "cost 0.5\npower 1.5 # more\nother 1.25\npassive off\nlook off\n");
    Check("parse: words", s.on && Near(s.cost, 0.5f) && Near(s.power, 1.5f) && Near(s.other, 1.25f) && !s.passive &&
                              !s.look && s.unknown == 0);
    s = Parse(true, "cost 2\npower 0.5\nwhat\n");
    Check("parse: out of range refused", Near(s.cost, 0.75f) && Near(s.power, 1.25f) && s.unknown == 3);
}

void Costs() {
    const Settings s = OnSettings();
    Check("costs: no class, nothing", Near(CostTimes(Class::None, s, ki::Ability::Onibi), 1.0f));
    Check("costs: off, nothing", Near(CostTimes(Class::Raika, Parse(false, ""), ki::Ability::Onibi), 1.0f));
    // Each class's school.
    Check("costs: Yaiba Urami", Near(CostTimes(Class::Yaiba, s, ki::Ability::Urami), 0.75f));
    Check("costs: Yaiba Mushin, Iai, Raiken", Owns(Class::Yaiba, ki::Ability::Mushin) &&
                                                 Owns(Class::Yaiba, ki::Ability::Iai) &&
                                                 Owns(Class::Yaiba, ki::Ability::Raiken));
    Check("costs: Raika Onibi, Ikazuchi, arrow, bomb",
          Owns(Class::Raika, ki::Ability::Onibi) && Owns(Class::Raika, ki::Ability::Ikazuchi) &&
              Owns(Class::Raika, ki::Ability::Arrow) && Owns(Class::Raika, ki::Ability::Bomb));
    Check("costs: Kannagi Spirit", Owns(Class::Kannagi, ki::Ability::Gofu) && Owns(Class::Kannagi, ki::Ability::Hitodama) &&
                                       Owns(Class::Kannagi, ki::Ability::Tsukumo) &&
                                       Owns(Class::Kannagi, ki::Ability::GhostHost) &&
                                       Owns(Class::Kannagi, ki::Ability::Genjutsu) &&
                                       Owns(Class::Kannagi, ki::Ability::Gourd));
    Check("costs: Kagero Stealth", Owns(Class::Kagero, ki::Ability::Sumigakure) &&
                                       Owns(Class::Kagero, ki::Ability::Kagefumi) &&
                                       Owns(Class::Kagero, ki::Ability::KageKubi) &&
                                       Owns(Class::Kagero, ki::Ability::Smoke) && Owns(Class::Kagero, ki::Ability::Kunai));
    Check("costs: not another's", !Owns(Class::Raika, ki::Ability::Gofu) && !Owns(Class::Yaiba, ki::Ability::KageKubi) &&
                                      !Owns(Class::Kagero, ki::Ability::Mushin));
    Check("costs: the secret is no school's", !Owns(Class::Kannagi, ki::Ability::Kanashibari) &&
                                                  Near(CostTimes(Class::Kannagi, Parse(true, "other 1.5"),
                                                                 ki::Ability::Kanashibari),
                                                       1.0f));
    Check("costs: other is 1", Near(CostTimes(Class::Raika, s, ki::Ability::Gofu), 1.0f));
    const Settings other = Parse(true, "other 1.5");
    Check("costs: other's jutsu", Near(CostTimes(Class::Raika, other, ki::Ability::Gofu), 1.5f));
    Check("costs: other leaves gadgets", Near(CostTimes(Class::Raika, other, ki::Ability::Gourd), 1.0f) &&
                                             Near(CostTimes(Class::Raika, other, ki::Ability::Mushin), 1.0f));
}

void Power() {
    const Settings s = OnSettings();
    Check("power: Raika Onibi", Near(PowerFor(Class::Raika, s, jt::Spell::Onibi), 1.25f));
    Check("power: Raika Ikazuchi", Near(PowerFor(Class::Raika, s, jt::Spell::Ikazuchi), 1.25f));
    Check("power: Raika Gofu none", Near(PowerFor(Class::Raika, s, jt::Spell::Gofu), 1.0f));
    Check("power: Kannagi Bunshin", Near(PowerFor(Class::Kannagi, s, jt::Spell::GhostHost), 1.25f));
    Check("power: Kagero Sumigakure", Near(PowerFor(Class::Kagero, s, jt::Spell::Sumigakure), 1.25f));
    Check("power: the secret none", Near(PowerFor(Class::Kannagi, s, jt::Spell::Kanashibari), 1.0f));
    Check("power: the guide none", Near(PowerFor(Class::Yaiba, s, jt::Spell::Guide), 1.0f));
    Check("power: no class", Near(PowerFor(Class::None, s, jt::Spell::Onibi), 1.0f));
    Check("power: off", Near(PowerFor(Class::Raika, Parse(false, ""), jt::Spell::Onibi), 1.0f));
}

void KiWords_() {
    const Settings s = OnSettings();
    // The defaults, read back: the class's words after them win.
    const std::string base = "";
    std::string w = KiWords(Class::Raika, s, ki::Parse(base));
    ki::Config c = ki::Parse(base + "\n" + w);
    Check("ki: Raika Onibi 0.75", Near(c.cost(ki::Ability::Onibi).ki, 0.75f));
    Check("ki: Raika Ikazuchi 1.5", Near(c.cost(ki::Ability::Ikazuchi).ki, 1.5f));
    Check("ki: Raika arrow 0.75", Near(c.cost(ki::Ability::Arrow).ki, 0.75f));
    Check("ki: Raika Gofu kept", Near(c.cost(ki::Ability::Gofu).ki, 1.0f));
    Check("ki: Raika kills x1.5", Near(c.gain(ki::Source::Kill), 0.375f) && Near(c.gain(ki::Source::CleanKill), 0.375f));
    Check("ki: Raika parries kept", Near(c.gain(ki::Source::PerfectParry), 0.5f));
    Check("ki: every word understood", c.badLines == 0);
    // A player's own cost is scaled, not replaced.
    const std::string mine = "cost ikazuchi 3\n";
    w = KiWords(Class::Raika, s, ki::Parse(mine));
    c = ki::Parse(mine + "\n" + w);
    Check("ki: the player's cost scaled", Near(c.cost(ki::Ability::Ikazuchi).ki, 2.25f));
    // A free ability stays free (no word).
    w = KiWords(Class::Raika, s, ki::Parse("cost onibi 0\n"));
    Check("ki: a free cost left alone", w.find("cost onibi") == std::string::npos);
    // Yaiba.
    w = KiWords(Class::Yaiba, s, ki::Parse(""));
    c = ki::Parse(w);
    Check("ki: Yaiba Mushin 0.75", Near(c.cost(ki::Ability::Mushin).ki, 0.75f));
    Check("ki: Yaiba Iai 0.75", Near(c.cost(ki::Ability::Iai).ki, 0.75f));
    Check("ki: Yaiba standoffs x1.5", Near(c.gain(ki::Source::StandoffWin), 1.5f) &&
                                          Near(c.gain(ki::Source::Decapitation), 0.75f));
    // Kannagi: regen x2, Tsukumo 1.5.
    c = ki::Parse(KiWords(Class::Kannagi, s, ki::Parse("")));
    Check("ki: Kannagi regen x2", Near(c.regen(), 0.1f));
    Check("ki: Kannagi Tsukumo 1.5", Near(c.cost(ki::Ability::Tsukumo).ki, 1.5f));
    Check("ki: Kannagi Bunshin 1.5", Near(c.cost(ki::Ability::GhostHost).ki, 1.5f));
    // Kagerō: Kage-Kubi and the kunai.
    c = ki::Parse(KiWords(Class::Kagero, s, ki::Parse("")));
    Check("ki: Kagero Kage-Kubi 0.75", Near(c.cost(ki::Ability::KageKubi).ki, 0.75f));
    Check("ki: Kagero kunai 0.15", Near(c.cost(ki::Ability::Kunai).ki, 0.15f));
    Check("ki: Kagero no gain words", KiWords(Class::Kagero, s, ki::Parse("")).find("gain") == std::string::npos);
    // passive off: no gains; none and off: nothing.
    w = KiWords(Class::Raika, Parse(true, "passive off"), ki::Parse(""));
    Check("ki: passive off", w.find("gain") == std::string::npos && w.find("cost onibi") != std::string::npos);
    Check("ki: none", KiWords(Class::None, s, ki::Parse("")).empty());
    Check("ki: off", KiWords(Class::Raika, Parse(false, ""), ki::Parse("")).empty());
    // A cost never passes the table's most.
    c = ki::Parse(KiWords(Class::Raika, Parse(true, "other 2"), ki::Parse("cost gofu 8\n")));
    Check("ki: capped at the most", Near(c.cost(ki::Ability::Gofu).ki, ki::kMostCost));
}

void SneakWords_() {
    const Settings s = OnSettings();
    const std::string tree = "notice_creep 0.32\nnotice 0.25\n";  // the tree's Nukiashi 1
    const std::string w = SneakWords(Class::Kagero, s, tsv::sneak::Parse(tree));
    const tsv::sneak::Settings n = tsv::sneak::Parse(tree + w);
    Check("sneak: crouched x0.85 of the tree's", Near(n.notice, 0.2125f));
    Check("sneak: creeping x0.85 of the tree's", Near(n.noticeCreep, 0.272f));
    Check("sneak: walking x0.85", Near(n.noticeStand, 0.425f));
    Check("sneak: running x0.85", Near(n.noticeRun, 0.68f));
    Check("sneak: others none", SneakWords(Class::Yaiba, s, tsv::sneak::Parse("")).empty() &&
                                   SneakWords(Class::Kannagi, s, tsv::sneak::Parse("")).empty());
    Check("sneak: passive off", SneakWords(Class::Kagero, Parse(true, "passive off"), tsv::sneak::Parse("")).empty());
    const tsv::sneak::Settings low = tsv::sneak::Parse("notice 0.1\n" + SneakWords(Class::Kagero, s, tsv::sneak::Parse("notice 0.1\n")));
    Check("sneak: never under 0.1", Near(low.notice, 0.1f));
}

void Lines() {
    const Settings s = OnSettings();
    Check("lines: summary names the costs", Summary(Class::Raika, s).find("Ikazuchi, Onibi, arrow, bomb cost x0.75") == 0);
    Check("lines: summary names the passive", Summary(Class::Raika, s).find("Hinoko: Ki from every kill x1.5") !=
                                                  std::string::npos);
    Check("lines: page line", PageLine(Class::Yaiba) == "Class: Yaiba \xE5\x88\x83, the blade (Combat)");
    Check("lines: page line none", PageLine(Class::None).find("Class: none") == 0);
    Check("lines: status", StatusLine(Class::Kannagi, s) == "Kannagi: Spirit arts Ki x0.75; Tamayobi");
    for (int i = 0; i < kClasses; ++i) {
        const std::string line = PageLine(static_cast<Class>(i));
        Check("lines: the page line fits", line.size() < 48);
    }
}

void Row() {
    const Settings s = OnSettings();
    cr::Look l;
    std::string status;
    Check("row: other ids are not the Class row", !cr::ClassClick("next:look", &l, true, s, &status));
    Check("row: click 1", cr::ClassClick(cr::kClassRow, &l, true, s, &status) && l.cls == "yaiba");
    Check("row: Yaiba's look", std::string(cr::PickedOption(l, cr::Row::Look).key) == "samurai_blood");
    Check("row: Yaiba's voice", std::string(cr::PickedOption(l, cr::Row::Sounds).key) == "samurai");
    Check("row: status", status.find("Yaiba: Combat") == 0);
    cr::ClassClick(cr::kClassRow, &l, true, s, &status);
    cr::ClassClick(cr::kClassRow, &l, true, s, &status);
    cr::ClassClick(cr::kClassRow, &l, true, s, &status);
    Check("row: Kagero", l.cls == "kagero" && std::string(cr::PickedOption(l, cr::Row::Look).key) == "assassin" &&
                             std::string(cr::PickedOption(l, cr::Row::Sounds).key) == "assassin");
    // The player changes the look afterwards: kept until another class is picked.
    cr::Click("next:look", &l, nullptr);
    Check("row: the look still changes", std::string(cr::PickedOption(l, cr::Row::Look).key) != "assassin");
    // Reset (the looks') keeps the class.
    cr::Click(cr::kResetRow, &l, nullptr);
    Check("row: Reset keeps the class", l.cls == "kagero" && l.at(cr::Row::Look) == 0);
    cr::ClassClick(cr::kClassRow, &l, true, s, &status);
    Check("row: back to none", l.cls.empty() && cr::ClassOf(l) == Class::None);
    // look off: the class alone.
    cr::Look m;
    cr::ClassClick(cr::kClassRow, &m, false, s, &status);
    Check("row: look off leaves the look", m.cls == "yaiba" && m.at(cr::Row::Look) == 0 && m.at(cr::Row::Sounds) == 0);
    // On the heroine's body: her own sets.
    cr::Look her;
    her.body = "heroine";
    for (int i = 0; i < 4; ++i) cr::ClassClick(cr::kClassRow, &her, true, s, &status);
    Check("row: Kagero on her", her.cls == "kagero" &&
                                    std::string(cr::PickedOption(her, cr::Row::Look).key) == "samurai_ink");
    // A body change keeps the class's own look.
    cr::Look him;
    for (int i = 0; i < 4; ++i) cr::ClassClick(cr::kClassRow, &him, true, s, &status);
    cr::Look moved = him;
    tsv::heroine::ChangeBody(&moved, tsv::heroine::Body::Heroine);
    Check("body: the class kept", moved.cls == "kagero");
    Check("body: the class's look moved", cr::KeepClassLook(him, &moved, true) &&
                                              std::string(cr::PickedOption(moved, cr::Row::Look).key) == "samurai_ink");
    cr::Look other = him;
    cr::Click("next:look", &other, nullptr);  // not the class's look any more
    cr::Look movedOther = other;
    tsv::heroine::ChangeBody(&movedOther, tsv::heroine::Body::Heroine);
    Check("body: a look of the player's own is not moved", !cr::KeepClassLook(other, &movedOther, true));
}

void Page() {
    cr::Look l;
    cr::Config c;
    cr::PageState st;
    tsv::ingamemenu::PageContent p = cr::Page(l, c, st);
    bool row = false;
    for (const auto& r : p.rows) row |= r.id == cr::kClassRow;
    Check("page: no Class row while off", !row);
    st.classes = true;
    l.cls = "raika";
    p = cr::Page(l, c, st);
    const tsv::ingamemenu::PageRow* cls = nullptr;
    for (const auto& r : p.rows) {
        if (r.id == cr::kClassRow) cls = &r;
    }
    Check("page: the Class row", cls && cls->label == "Class: Raika" && cls->icon == "school_elements");
    Check("page: third, after Body and Head", p.rows.size() >= 3 && p.rows[0].id == cr::kBodyRow &&
                                                  p.rows[2].id == cr::kClassRow);
    Check("page: rows fit", p.rows.size() <= static_cast<size_t>(tsv::ingamemenu::kSideRows));
    {
        // The column is full with Body on it (2026-12-22): at the spirit start Rise takes the last place,
        // and the only row that gives way is Reset (nothing to reset on a samurai being made).
        tsv::ingamemenu::PageContent rise = p;
        tsv::spiritcreator::Decorate(&rise);
        const size_t most = static_cast<size_t>(tsv::ingamemenu::kSideRows);
        Check("page: at the spirit start only Reset gives way to Rise",
              rise.rows.size() == most + 1 && rise.rows[most - 1].id == tsv::spiritcreator::kRiseRow &&
                  rise.rows[most].id == cr::kResetRow);
    }
    bool line = false;
    for (const std::string& s : p.lines) line |= s.find("Class: Raika") == 0;
    Check("page: the Class line", line);
    for (const auto& r : p.rows) Check("page: one word a button", tsv::ingamemenu::OneWord(r.label));
}

// The Class row's lines (ClassLines): name and kanji, school, what the school's jutsu get, the passive in
// plain words, the starting jutsu and what the tree says of it; each fits the page.
bool Has(const std::vector<std::string>& lines, const std::string& line) {
    for (const std::string& l : lines) {
        if (l == line) return true;
    }
    return false;
}
bool HasStart(const std::vector<std::string>& lines, const std::string& head) {
    for (const std::string& l : lines) {
        if (l.rfind(head, 0) == 0) return true;
    }
    return false;
}

void ClassPage() {
    const Settings s = OnSettings();
    GiftNow fresh;
    // Every class (and none), every state of its gift: the lines fit, with room for the spirit start's line.
    for (int i = 0; i < kClasses; ++i) {
        const Class c = static_cast<Class>(i);
        const ClassInfo& info = InfoOf(c);
        Check("gift: a starting jutsu for every class", c == Class::None || (*info.gift && info.giftRank >= 1 && *info.giftName));
        Check("gift: a passive in plain words", c == Class::None || *info.passivePlain);
        GiftNow states[5];
        states[1].givenTo = info.id;
        states[2].givenTo = c == Class::Yaiba ? "raika" : "yaiba";
        states[3].owned = true;
        states[4].tree = false;
        for (const GiftNow& g : states) {
            const std::vector<std::string> lines = ClassLines(c, s, g);
            bool fit = !lines.empty() && lines.size() + 1 <= static_cast<size_t>(tsv::ingamemenu::kMaxLines);
            for (const std::string& l : lines) {
                fit = fit && !l.empty() && l.size() <= kPageChars && l.find("Jin") == std::string::npos &&
                      l.find(" he ") == std::string::npos && l.find(" his ") == std::string::npos;
            }
            Check((std::string("lines fit: ") + info.id).c_str(), fit);
            Check((std::string("lines: the next path: ") + info.id).c_str(), lines.back() == "Click Class for the next path.");
        }
    }
    const std::vector<std::string> y = ClassLines(Class::Yaiba, s, fresh);
    Check("lines: Yaiba's name", y[0] == "Yaiba \xE5\x88\x83, the blade: the duelist.");
    Check("lines: Yaiba's school", Has(y, "School: Combat \xE6\xAD\xA6."));
    Check("lines: the school's jutsu", Has(y, "School jutsu: 25% less Ki, 25% stronger."));
    Check("lines: the passive in plain words", HasStart(y, "Ichigeki \xE4\xB8\x80\xE6\x92\x83: 50% more Ki from standoffs"));
    Check("lines: the starting jutsu", Has(y, "Starting jutsu: Urami II (Tatari)."));
    Check("lines: not given yet", Has(y, "Free, once a save: yours when the menu closes."));
    const std::vector<std::string> r = ClassLines(Class::Raika, s, fresh);
    Check("lines: Raika's", r[0] == "Raika \xE9\x9B\xB7\xE7\x81\xAB, lightning fire: the storm caster." &&
                                Has(r, "Starting jutsu: Ikazuchi II (Inazuma)."));
    Check("lines: Kannagi's", Has(ClassLines(Class::Kannagi, s, fresh), "Starting jutsu: Hitodama II (Shiry\xC5\x8D)."));
    Check("lines: Kagero's", Has(ClassLines(Class::Kagero, s, fresh), "Starting jutsu: Reigan."));
    GiftNow given;
    given.givenTo = "kagero";
    Check("lines: given", Has(ClassLines(Class::Kagero, s, given), "Starting jutsu: Reigan, given.") &&
                              Has(ClassLines(Class::Kagero, s, given), "Learned: it is on the Skills page."));
    Check("lines: one a save", Has(ClassLines(Class::Raika, s, given), "Starting jutsu: Ikazuchi II (Inazuma).") &&
                                   Has(ClassLines(Class::Raika, s, given), "Not given: one a save; Kager\xC5\x8D's came first."));
    GiftNow owned;
    owned.owned = true;
    Check("lines: already learned", Has(ClassLines(Class::Yaiba, s, owned), "Already learned: nothing more to give."));
    GiftNow off;
    off.tree = false;
    Check("lines: no tree", Has(ClassLines(Class::Yaiba, s, off), "Every art is yours already: nothing to give."));
    // classes.txt's numbers, as they are.
    Check("lines: cost and power from classes.txt",
          SchoolJutsuLine(Parse(true, "cost 0.5\npower 1.5\n")) == "School jutsu: 50% less Ki, 50% stronger." &&
              SchoolJutsuLine(Parse(true, "cost 1\npower 1\n")) == "School jutsu: as any other school's." &&
              SchoolJutsuLine(Parse(true, "cost 1\n")) == "School jutsu: 25% stronger.");
    Check("lines: other schools' cost", Has(ClassLines(Class::Yaiba, Parse(true, "other 1.25\n"), fresh),
                                            "Other schools' jutsu: 25% more Ki."));
    Check("lines: passive off", HasStart(ClassLines(Class::Raika, Parse(true, "passive off\n"), fresh),
                                         "Hinoko \xE7\x81\xAB\xE3\x81\xAE\xE7\xB2\x89: off"));
    Check("lines: none", ClassLines(Class::None, s, fresh)[0] == "Class: none.");

    // The Samurai page: after a Class click its left side is the class's; the rows stay one word each.
    cr::Look l;
    cr::Config c;
    cr::PageState st;
    st.classes = true;
    st.classSettings = s;
    l.cls = "kannagi";
    tsv::ingamemenu::PageContent p = cr::Page(l, c, st);
    Check("page: the look's lines before a Class click", HasStart(p.lines, "Class: Kannagi") && !HasStart(p.lines, "Starting jutsu"));
    st.classFocus = true;
    st.classGift.givenTo = "kannagi";
    p = cr::Page(l, c, st);
    Check("page: the class's lines after a Class click", p.lines == ClassLines(Class::Kannagi, s, st.classGift));
    Check("page: says it was given", Has(p.lines, "Starting jutsu: Hitodama II (Shiry\xC5\x8D), given."));
    bool words = true;
    for (const auto& row : p.rows) words = words && tsv::ingamemenu::OneWord(row.label);
    Check("page: one word a button with the class's lines", words);
    st.classes = false;
    p = cr::Page(l, c, st);
    Check("page: no class lines while classes.txt is off", !HasStart(p.lines, "Starting jutsu"));
}

void Save() {
    cr::Saved saved;
    saved.current.cls = "kannagi";
    cr::SlotWritten(&saved, "manual_0001.sav");
    saved.current.cls = "";
    const std::string text = cr::ToJson(saved);
    Check("save: the key written", text.find("\"class\": \"kannagi\"") != std::string::npos);
    cr::Saved back;
    std::string error;
    int skipped = 0;
    Check("save: read", cr::FromJson(text, &back, &error, &skipped) && skipped == 0);
    Check("save: none now", back.current.cls.empty());
    Check("save: the slot's class", back.slots.size() == 1 && back.slots[0].look.cls == "kannagi");
    Check("save: the slot brings it back", cr::SlotRead(&back, "manual_0001.sav") && back.current.cls == "kannagi");
    // An unknown class: left out, counted.
    const std::string odd = "{ \"version\": 1, \"current\": { \"body\": \"hero\", \"class\": \"shogun\" }, \"slots\": {} }";
    Check("save: unknown class skipped", cr::FromJson(odd, &back, &error, &skipped) && back.current.cls.empty() &&
                                             skipped == 1);
    // An old file (no key): no class.
    const std::string old = "{ \"version\": 1, \"current\": { \"body\": \"hero\", \"look\": \"hunter\" }, \"slots\": {} }";
    Check("save: an old file", cr::FromJson(old, &back, &error, &skipped) && back.current.cls.empty());
    // The class is part of the look's equality (a slot with another class is a change).
    cr::Look a, b;
    b.cls = "yaiba";
    Check("save: equality", a != b);
    Check("save: describe", cr::Describe(b).find("class yaiba") != std::string::npos);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--lines") {  // the Class row's lines, for the docs
        for (int i = 0; i < kClasses; ++i) {
            for (const std::string& l : ClassLines(static_cast<Class>(i), OnSettings(), GiftNow{})) std::printf("%s\n", l.c_str());
            std::printf("\n");
        }
        return 0;
    }
    Table();
    Config();
    Costs();
    Power();
    KiWords_();
    SneakWords_();
    Lines();
    Row();
    Page();
    ClassPage();
    Save();
    std::printf("classes_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
