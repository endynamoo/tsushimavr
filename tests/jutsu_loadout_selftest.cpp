// Offline checks for the jutsu loadout (src/game/JutsuLoadout.h): jutsu_loadout.txt, the first-run
// loadout (only what can be cast, no secret; an art built later fills in, a loadout the player has
// changed is never touched), a v0.3.5 record read as the arts, the gate (equipped casts, not equipped is
// refused, the guide always goes, a secret's first cast finds it), equip and take off with the
// slots, the record's text both ways, the signs in words from the tables, and the VR menu's Jutsu
// page (the list, one jutsu, the secret's "???", everything fits the panel). Also the panel's
// UTF-8 letters (debug/DebugPanel.h NextLetter, the wide glyph source).

#include <cstdio>
#include <string>

#include "debug/DebugPanel.h"
#include "game/JutsuArts.h"
#include "game/JutsuLoadout.h"

#include "jutsu_registries.h"

namespace js = tsv::jutsu;
namespace lo = tsv::jutsu::loadout;
namespace hs = tsv::handsigns;
namespace im = tsv::ingamemenu;
namespace dp = tsv::debugpanel;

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

bool Has(const std::vector<std::string>& lines, const std::string& part) {
    for (const std::string& l : lines) {
        if (l.find(part) != std::string::npos) return true;
    }
    return false;
}

void TestSettings() {
    lo::Settings s = lo::ParseSettings(false, "");
    Check("switch: no file is off", !s.on && s.slots == lo::kDefaultSlots);
    s = lo::ParseSettings(true, "on\n");
    Check("switch: on", s.on && s.slots == 6 && s.unknown == 0);
    s = lo::ParseSettings(true, "");
    Check("switch: an empty file is on", s.on);
    s = lo::ParseSettings(true, "on\nslots 4 # fewer\n");
    Check("switch: slots 4", s.on && s.slots == 4 && s.unknown == 0);
    s = lo::ParseSettings(true, "off\n");
    Check("switch: off", !s.on);
    s = lo::ParseSettings(true, "slots 0\nwhat\n");
    Check("switch: bad words counted, the slots kept", s.on && s.slots == 6 && s.unknown == 3);
}

using js::Spell;

// The first-run loadout of today's build.
lo::Loadout Today(int slots = 6) { return lo::Default(slots, js::CastableMask(testarts::Today())); }

void TestDefault() {
    const lo::Loadout d = lo::Default();
    Check("default: the six basics",
          d.equipped == std::vector<Spell>({Spell::Gofu, Spell::Hitodama, Spell::Urami, Spell::Onibi, Spell::Ikazuchi,
                                            Spell::Tsukumo}));
    Check("default: not the guide", lo::SlotOf(d, Spell::Guide) < 0);
    for (int i = 0; i < js::kSpells; ++i) {
        const Spell s = static_cast<Spell>(i);
        if (lo::Secret(s)) Check("default: no secret equipped", lo::SlotOf(d, s) < 0 && !lo::Known(d, s));
    }
    Check("default: 4 slots take the first 4", lo::Default(4).equipped.size() == 4);
    for (Spell s : lo::Default(lo::kMostSlots).equipped) {
        Check("default: nothing earned, however many slots", js::InfoOf(s)->tier == 0);
    }
}

// The first run equips only what can be cast, and fills in the arts built later, until the player
// changes it.
void TestFirstRun() {
    const uint32_t today = js::CastableMask(testarts::Today());
    const lo::Loadout six = Today();
    Check("first run today: the six spells players have (the stand-ins count)",
          six.firstRun && six.equipped == std::vector<Spell>({Spell::Urami, Spell::Ikazuchi, Spell::Tsukumo,
                                                              Spell::Sumigakure, Spell::GhostHost, Spell::Genjutsu}));
    // At every stage: never an art with no code, the slots full.
    const js::Registry stages[] = {
        testarts::Today(),
        testarts::With({"urami", "sumigakure"}),
        testarts::With({"gofu", "hitodama"}),
        testarts::With({"onibi", "tsukumo", "ikazuchi"}),
        testarts::With({"gofu", "hitodama", "urami", "onibi", "ikazuchi", "tsukumo", "sumigakure"}),
        testarts::Full()};
    for (const js::Registry& arts : stages) {
        for (int slots : {1, 4, 6, 8}) {
            const lo::Loadout l = lo::Default(slots, js::CastableMask(arts));
            const int can = static_cast<int>(lo::Default(lo::kMostSlots, js::CastableMask(arts)).equipped.size());
            bool ok = static_cast<int>(l.equipped.size()) == (can < slots ? can : slots);
            for (Spell s : l.equipped) ok = ok && arts.Of(s) != nullptr;
            Check("first run: only what can be cast, as many as there are slots", ok);
        }
    }
    Check("first run: nothing can be cast: nothing equipped", lo::Default(6, 0).equipped.empty());

    // Kept in the record, and filled in when an art comes.
    lo::Loadout l;
    int bad = -1;
    Check("first run: the record says it",
          lo::LoadText(lo::SaveText(six), &l, &bad) && bad == 0 && l.firstRun && l.equipped == six.equipped);
    Check("first run: nothing new, nothing changes", !lo::Refresh(&l, 6, today) && l.equipped == six.equipped);
    const uint32_t a2 = js::CastableMask(testarts::With({"gofu", "hitodama"}));
    Check("first run: Gofu and Hitodama come and take their places",
          lo::Refresh(&l, 6, a2) && l.firstRun && l.equipped == lo::Default(6, a2).equipped &&
              lo::SlotOf(l, Spell::Gofu) == 0 && lo::SlotOf(l, Spell::Hitodama) == 1);
    Check("first run: more slots are filled", lo::Refresh(&l, 8, a2) && l.equipped.size() == 8);
    Check("first run: every art: the six basics",
          lo::Refresh(&l, 6, js::CastableMask(testarts::Full())) && l.equipped == lo::Default().equipped);

    // The player's change ends it, whichever it is; the record too.
    lo::Loadout off = six;
    lo::TakeOff(&off, Spell::GhostHost);
    const std::vector<Spell> kept = off.equipped;
    Check("changed: one taken off, nothing is filled in",
          !off.firstRun && !lo::Refresh(&off, 6, a2) && off.equipped == kept);
    lo::Loadout back;
    Check("changed: the record keeps that", lo::LoadText(lo::SaveText(off), &back, &bad) && bad == 0 && !back.firstRun &&
                                                !lo::Refresh(&back, 6, a2) && back.equipped == kept);
    Check("changed: put back by hand is still the player's",
          lo::Equip(&off, Spell::GhostHost, 6) == lo::Change::Equipped && !off.firstRun);
    lo::Loadout same = six;
    lo::Equip(&same, Spell::Urami, 6);  // already there
    lo::TakeOff(&same, Spell::Gofu);    // not there
    lo::Equip(&same, Spell::Gofu, 6);   // full
    Check("changed: a button that did nothing is no change", same.firstRun && same.equipped == six.equipped);
    // A secret that took a free slot is never dropped again; with no slot free the rest still follows.
    lo::Loadout secret = Today();
    secret.equipped.pop_back();
    bool equipped = false;
    lo::Found(&secret, Spell::Kanashibari, 6, &equipped);
    Check("secret: equipped by its cast, kept",
          equipped && !lo::Refresh(&secret, 6, a2) && lo::SlotOf(secret, Spell::Kanashibari) >= 0);
    lo::Loadout full = six;
    lo::Found(&full, Spell::Kanashibari, 6, &equipped);
    Check("secret: no free slot: found stays found through a refresh",
          !equipped && lo::Refresh(&full, 6, a2) && lo::Known(full, Spell::Kanashibari));
}

// A v0.3.5 player's own record (the one bout 370's log names: "the record of auto.sav: chi_homura,
// kemuri, hachiman, spirit_dog, genjutsu, kanashibari (found: kanashibari)"), and the first-run one of
// that version.
void TestMigration() {
    const std::string head = std::string(lo::kHeader) + "\n";
    const std::string own = head + "found kanashibari\nequip chi_homura\nequip kemuri\nequip hachiman\n"
                                   "equip spirit_dog\nequip genjutsu\nequip kanashibari\n";
    lo::Loadout l;
    int bad = -1, old = -1;
    Check("v0.3.5: the player's record is read", lo::LoadText(own, &l, &bad, &old) && bad == 0 && old == 4);
    const std::vector<Spell> want = {Spell::Urami,   Spell::Sumigakure, Spell::Ikazuchi,
                                     Spell::Tsukumo, Spell::Genjutsu,   Spell::Kanashibari};
    Check("v0.3.5: each in its slot, as the art that takes its place",
          l.equipped == want && lo::Known(l, Spell::Kanashibari) && !l.firstRun);
    for (const js::Registry& arts : {testarts::Today(), testarts::With({"gofu", "hitodama"}), testarts::Full()}) {
        lo::Loadout now = l;
        Check("v0.3.5: never touched, whatever is registered",
              !lo::Refresh(&now, 6, js::CastableMask(arts)) && lo::Fit(&now, 6) == 0 && now.equipped == want);
        bool all = true;
        for (Spell s : now.equipped) all = all && arts.Of(s) && lo::Check(now, s, true) == lo::Gate::Cast;
        Check("v0.3.5: every one of them still casts", all);
        Check("v0.3.5: the guide too", lo::Check(now, Spell::Guide, true) == lo::Gate::Cast);
    }
    lo::Loadout again;
    Check("v0.3.5: written back with the new ids, the same",
          lo::LoadText(lo::SaveText(l), &again, &bad, &old) && bad == 0 && old == 0 && again.equipped == want &&
              again.found == l.found && !again.firstRun);
    // The first run's six of that version: they may be the player's choice, so they are kept as they are.
    const std::string first = head + "equip ghost_host\nequip chi_homura\nequip kemuri\nequip hachiman\n"
                                     "equip spirit_dog\nequip genjutsu\n";
    Check("v0.3.5: the old first run's six are all kept",
          lo::LoadText(first, &l, &bad, &old) && l.equipped.size() == 6 && !l.firstRun &&
              !lo::Refresh(&l, 6, js::CastableMask(testarts::Full())) && lo::SlotOf(l, Spell::GhostHost) == 0 &&
              lo::SlotOf(l, Spell::Genjutsu) == 5);
    // An old and a new id for one art: one slot.
    Check("v0.3.5: an old id beside its art's is one slot",
          lo::LoadText(head + "equip urami\nequip chi_homura\n", &l, &bad, &old) && bad == 1 && l.equipped.size() == 1);
}

// The secret jutsu of the table (Count if none).
js::Spell SecretSpell() {
    for (int i = 0; i < js::kSpellTableCount; ++i) {
        if (js::kSpellTable[i].secret) return js::kSpellTable[i].spell;
    }
    return js::Spell::Count;
}

void TestGate() {
    lo::Loadout l = Today();
    Check("gate: equipped casts", lo::Check(l, js::Spell::Kemuri, true) == lo::Gate::Cast);
    Check("gate: the guide always", lo::Check(l, js::Spell::Guide, true) == lo::Gate::Cast);
    Check("take off: Kemuri", lo::TakeOff(&l, js::Spell::Kemuri) == lo::Change::TakenOff);
    Check("gate: not equipped is refused", lo::Check(l, js::Spell::Kemuri, true) == lo::Gate::Refused);
    Check("gate: the loadout off casts", lo::Check(l, js::Spell::Kemuri, false) == lo::Gate::Cast);
    Check("take off: twice changes nothing", lo::TakeOff(&l, js::Spell::Kemuri) == lo::Change::Already);
    Check("equip: back", lo::Equip(&l, js::Spell::Kemuri, 6) == lo::Change::Equipped &&
                             lo::SlotOf(l, js::Spell::Kemuri) == 5);
    Check("equip: full", lo::Equip(&l, js::Spell::Kemuri, 6) == lo::Change::Already);
    Check("equip: the guide is no jutsu", lo::Equip(&l, js::Spell::Guide, 6) == lo::Change::NotJutsu);

    const js::Spell secret = SecretSpell();
    if (secret == js::Spell::Count) {
        std::printf("(no secret jutsu in this build's table: its checks skipped)\n");
        return;
    }
    Check("secret: not known", !lo::Known(l, secret));
    Check("secret: cannot be equipped before it is found", lo::Equip(&l, secret, 7) == lo::Change::Unknown);
    Check("secret: its first cast goes", lo::Check(l, secret, true) == lo::Gate::Discover);
    bool equipped = true;
    Check("secret: found, the slots full", lo::Found(&l, secret, 6, &equipped) && !equipped && lo::Known(l, secret));
    Check("secret: found once only", !lo::Found(&l, secret, 6));
    Check("secret: then refused while not equipped", lo::Check(l, secret, true) == lo::Gate::Refused);
    Check("equip: full now", lo::Equip(&l, secret, 6) == lo::Change::Full);
    lo::TakeOff(&l, js::Spell::Hachiman);
    Check("equip: the secret into the freed slot", lo::Equip(&l, secret, 6) == lo::Change::Equipped &&
                                                       lo::Check(l, secret, true) == lo::Gate::Cast);
    lo::Loadout fresh = Today();
    lo::TakeOff(&fresh, js::Spell::Kemuri);
    Check("secret: found with a free slot is equipped", lo::Found(&fresh, secret, 6, &equipped) && equipped &&
                                                           lo::SlotOf(fresh, secret) == 5);
}

// The owner's own record of 2026-12-17, read by the build with every art: the old ids in their slots
// are the arts (the Spirit Dog is Tsukumo), every slot is full, and Ghost Host goes into one of them.
void TestOwnerRecord() {
    lo::Loadout l;
    int bad = 0, old = 0;
    Check("the owner's record: read", lo::LoadText("tsushimavr-jutsu 1\nfound kanashibari\nequip chi_homura\nequip kemuri\n"
                                                   "equip hachiman\nequip spirit_dog\nequip genjutsu\nequip kanashibari\n",
                                                   &l, &bad, &old) && bad == 0 && old == 4);
    Check("the owner's record: each art in its old spell's slot",
          l.equipped == std::vector<Spell>{Spell::Urami, Spell::Sumigakure, Spell::Ikazuchi, Spell::Tsukumo, Spell::Genjutsu,
                                           Spell::Kanashibari});
    Check("the owner's record: never worked out again", !lo::Refresh(&l, 6, lo::kEverySpell));
    Check("the dogs' slot casts Tsukumo", lo::Check(l, Spell::SpiritDog, true) == lo::Gate::Cast && Spell::SpiritDog == Spell::Tsukumo);
    Check("Ghost Host: no free slot", lo::Equip(&l, Spell::GhostHost, 6) == lo::Change::Full);
    Check("Ghost Host: not in place of one that is not equipped", lo::Replace(&l, Spell::Gofu, Spell::GhostHost) == lo::Change::Already);
    Check("Ghost Host: in Sumigakure's slot", lo::Replace(&l, Spell::Sumigakure, Spell::GhostHost) == lo::Change::Equipped &&
                                                  lo::SlotOf(l, Spell::GhostHost) == 1 && lo::SlotOf(l, Spell::Sumigakure) < 0 &&
                                                  l.equipped.size() == 6);
    Check("Ghost Host: written with the new ids",
          lo::SaveText(l) == "tsushimavr-jutsu 1\nfound kanashibari\nequip urami\nequip ghost_host\nequip ikazuchi\n"
                             "equip tsukumo\nequip genjutsu\nequip kanashibari\n");
    Check("replace: never the guide, never twice", lo::Replace(&l, Spell::GhostHost, Spell::Guide) == lo::Change::NotJutsu &&
                                                       lo::Replace(&l, Spell::GhostHost, Spell::Urami) == lo::Change::Already);
    lo::Loadout first = lo::Default();
    Check("replace: the player's choice ends the first run's", lo::Replace(&first, Spell::Gofu, Spell::GhostHost) == lo::Change::Equipped &&
                                                                  !first.firstRun);
}

void TestRecord() {
    lo::Loadout l = Today();
    lo::TakeOff(&l, js::Spell::ChiHomura);
    const js::Spell secret = SecretSpell();
    if (secret != js::Spell::Count) lo::Found(&l, secret, 6);
    const std::string text = lo::SaveText(l);
    lo::Loadout back;
    int bad = -1;
    Check("record: read back", lo::LoadText(text, &back, &bad) && bad == 0);
    Check("record: the same", back.equipped == l.equipped && back.found == l.found);
    Check("record: no header is no record", !lo::LoadText("equip kemuri\n", &back, &bad));
    Check("record: empty is no record", !lo::LoadText("", &back, &bad));
    Check("record: unknown and twice counted",
          lo::LoadText(std::string(lo::kHeader) + "\nequip kemuri\nequip kemuri\nequip nothing_known\nequip guide\n",
                       &back, &bad) &&
              bad == 3 && back.equipped.size() == 1);
    if (secret != js::Spell::Count) {
        const std::string id = js::SpellId(secret);
        Check("record: a secret equipped before its found line",
              lo::LoadText(std::string(lo::kHeader) + "\nequip " + id + "\nfound " + id + "\n", &back, &bad) &&
                  bad == 0 && lo::SlotOf(back, secret) == 0);
        Check("record: a secret never found is not equipped",
              lo::LoadText(std::string(lo::kHeader) + "\nequip " + id + "\n", &back, &bad) && bad == 1 &&
                  back.equipped.empty());
    }
    lo::Loadout big = Today();
    Check("fit: 4 slots take 2 off", lo::Fit(&big, 4) == 2 && big.equipped.size() == 4);
    Check("describe", lo::Describe(Today(2)) == "urami, ikazuchi (the first run's, not changed)");
}

void TestSigns() {
    const hs::Config c = hs::Parse(true, hs::kBetaTable);
    Check("signs: Ghost Host", lo::ClapWords(c, "ghost_host") == "right forward");
    Check("signs: Genjutsu", lo::ClapWords(c, "genjutsu") == "both forward");
    Check("signs: Gofu, two signs", lo::ClapWords(c, "gofu") == "right back; then left forward");
    Check("signs: Urami", lo::ClapWords(c, "urami") == "both back; then both forward");
    Check("signs: Sumigakure", lo::ClapWords(c, "sumigakure") == "left back, right forward; then right back");
    Check("signs: none for a spell not in the table", lo::ClapWords(c, "nothing").empty());
    const hs::Config now = js::ActiveTable(c, testarts::Today());
    Check("signs today: Urami's are Chi-Homura's", lo::ClapWords(now, "urami") == "left forward");
    Check("signs today: none for an art with no code whose school's sign is taken", lo::ClapWords(now, "gofu").empty());
    Check("signs: a player's own table with the old ids",
          lo::ClapWords(hs::Parse(true, "step 90\nspell chi_homura R-90\n"), "urami") == "right back");
    Check("tips: Ghost Host", lo::TipWords("ghost_host") == "tip forward");
    Check("tips: Gofu", lo::TipWords("gofu") == "tip back, then in");
    Check("tips: Urami, three", lo::TipWords("urami") == "tip out, then back, then forward");
    Check("tips today: Urami's are Chi-Homura's", lo::TipWords("urami", js::ActiveTips(testarts::Today())) == "tip in");
    hs::Sign odd;
    odd.l = 1;
    Check("signs: not a plain tip is the table's text", lo::SignWords(odd, 45.0f) == hs::SignText(odd, 45.0f));
}

// The page's input as the game side fills it (JutsuLoadoutGame.cpp PageInput) with `arts` registered
// and `tips` their one-hand table (it must outlive the input).
lo::PageIn Input(const lo::Loadout* l, const js::Registry& arts, const tsv::onehandseal::Table* tips, bool on = true) {
    lo::PageIn in;
    in.loadout = l;
    in.settings.on = on;
    in.tips = tips;
    const hs::Config c = js::ActiveTable(hs::Parse(true, hs::kBetaTable), arts);
    for (int i = 0; i < js::kSpells; ++i) {
        const Spell s = static_cast<Spell>(i);
        in.spells[i].cost = js::DefaultRule(s).cost;
        in.spells[i].smokeFirst = js::DefaultRule(s).smokeFirst;
        in.spells[i].selfPays = js::DefaultRule(s).selfPays;
        in.spells[i].clap = lo::ClapWords(c, js::SpellId(s));
        in.spells[i].built = arts.Of(s) != nullptr;
        if (js::StandsFor(arts, s)) {
            const js::Shown shown = js::ShownOf(arts, s);
            in.spells[i].name = shown.name;
            in.spells[i].kanji = shown.kanji;
            in.spells[i].button = shown.button;
            in.spells[i].says = shown.says;
        }
    }
    return in;
}

void Fits(const char* what, const im::PageContent& p) {
    Check((std::string(what) + ": a side page").c_str(), p.side && p.dots.empty());
    Check((std::string(what) + ": the lines fit").c_str(), p.lines.size() <= static_cast<size_t>(im::kMaxLines));
    Check((std::string(what) + ": the rows fit").c_str(), !p.rows.empty() && p.rows.size() <= static_cast<size_t>(im::kSideRows));
    for (const auto& line : p.lines) {
        Check((std::string(what) + ": no he, no Jin").c_str(),
              line.find(" he ") == std::string::npos && line.find("Jin") == std::string::npos);
    }
}

void TestPage() {
    lo::Loadout l = Today();
    const js::Registry today = testarts::Today();
    const tsv::onehandseal::Table todayTips = js::ActiveTips(today);
    lo::PageIn in = Input(&l, today, &todayTips);
    im::PageContent p = lo::Build(lo::PageState{}, in);
    Fits("list", p);
    Check("list: the title", p.title == "Jutsu");
    Check("list: the count", p.lines[0].find("6 of 6") != std::string::npos);
    Check("list today: a row a jutsu that can be cast (the secret too), no More", p.rows.size() == 7);
    Check("list: ticked", p.rows[0].toggle && p.rows[0].ticked && p.rows[0].id == "pick:urami");
    Check("list today: the old spell's name, until its art comes",
          Has(p.lines, "Chi-Homura") && !Has(p.lines, "Urami") && p.rows[0].label == "Chi-Homura");
    Check("list: the cost", Has(p.lines, "Ghost Host (Ki 1)"));
    Check("list: Kemuri's smoke bomb", Has(p.lines, "Kemuri (one smoke bomb, or Ki 1)"));
    Check("list: the kanji", Has(p.lines, "\xE7\x85\x99"));
    Check("list today: no art that cannot be cast", !Has(p.lines, "Gofu") && !Has(p.lines, "Onibi"));
    for (const im::PageRow& row : p.rows) {
        Check((std::string("list: one word: ") + row.label).c_str(), im::OneWord(row.label));
    }
    const Spell secret = SecretSpell();
    if (secret != Spell::Count) {
        Check("list: the secret's ???", Has(p.lines, lo::kSecretText));
        Check("list: the secret's row", p.rows.back().label == "???" && !p.rows.back().ticked);
        Check("list: the secret's name is not shown", !Has(p.lines, js::SpellName(secret)));
        lo::PageState st{lo::View::Detail, secret};
        im::PageContent d = lo::Build(st, in);
        Fits("the secret", d);
        Check("the secret: ???", d.lines[0] == lo::kSecretText && d.rows.size() == 1 && d.rows[0].id == "list");
        lo::Found(&l, secret, 6);
        d = lo::Build(st, in);
        Fits("the secret found", d);
        Check("the secret found: its name", Has(d.lines, js::SpellName(secret)) && Has(d.lines, "two hands only"));
        Check("the secret found: its sign still not shown", Has(d.lines, "the secret sign you found"));
        Check("the secret found: slots full: Equip asks which to replace (one word a button)",
              d.rows[0].label == "Equip" && d.rows[0].enabled && lo::ParseRow(d.rows[0].id).what == lo::RowAsk::What::Swap);
        Check("the secret found: slots full: said", Has(d.lines, "Every slot is full: Equip replaces one."));
        lo::PageState ask{lo::View::Replace, secret};
        const im::PageContent q = lo::Build(ask, in);
        Fits("replace", q);
        int offered = 0;
        for (const im::PageRow& row : q.rows) {
            Check((std::string("replace: one word: ") + row.label).c_str(), im::OneWord(row.label));
            offered += lo::ParseRow(row.id).what == lo::RowAsk::What::Replace ? 1 : 0;
        }
        Check("replace: every equipped one, then Back to the jutsu",
              offered == static_cast<int>(l.equipped.size()) && lo::ParseRow(q.rows.back().id).what == lo::RowAsk::What::Pick &&
                  q.rows.back().label == "Back");
        Check("the secret found: Back to the list", d.rows.back().id == "list" && d.rows.back().label == "Back");
    }
    lo::PageState st{lo::View::Detail, Spell::Tsukumo};
    im::PageContent d = lo::Build(st, in);
    Fits("Spirit Dog", d);
    Check("Spirit Dog today: its own name, no school", Has(d.lines, "Spirit Dog") && !Has(d.lines, "School:") &&
                                                           Has(d.lines, "A dog fights on your side"));
    Check("Spirit Dog: the cost", Has(d.lines, "Cost: Ki 2, x1.25 with two hands"));
    Check("Spirit Dog: two hands", Has(d.lines, "Two hands: left back, right forward"));
    Check("Spirit Dog: one hand", Has(d.lines, "One hand: tip out, then in"));
    Check("Spirit Dog: fists", Has(d.lines, "Fists: both, tip out, then in"));
    Check("Spirit Dog: equipped", Has(d.lines, "Equipped, slot 3 of 6."));
    Check("Spirit Dog: take off", d.rows[0].id == "takeoff:tsukumo" && d.rows[1].id == "list");
    Check("Spirit Dog: Unequip, Back (one word a button)", d.rows[0].label == "Unequip" && d.rows[1].label == "Back" &&
                                                            im::OneWord(d.rows[0].label));
    lo::TakeOff(&l, Spell::Tsukumo);
    d = lo::Build(st, in);
    Check("Spirit Dog: not equipped", Has(d.lines, "Not equipped: its sign does nothing.") &&
                                          d.rows[0].id == "equip:tsukumo" && d.rows[0].enabled);
    lo::PageIn off = Input(&l, today, &todayTips, false);
    Check("off: the list says so", lo::Build(lo::PageState{}, off).lines[0].find("off") != std::string::npos);
    Check("the guide has no page of its own",
          lo::Build(lo::PageState{lo::View::Detail, Spell::Guide}, in).rows.size() == 7);
    Check("an art with no code has none either",
          lo::Build(lo::PageState{lo::View::Detail, Spell::Gofu}, in).rows.size() == 7);
    {
        // One equipped with no code (a record from another build): shown as it is, and can be taken off.
        lo::Loadout odd = Today();
        lo::TakeOff(&odd, Spell::Genjutsu);
        lo::Equip(&odd, Spell::Gofu, 6);
        const lo::PageIn with = Input(&odd, today, &todayTips);
        const im::PageContent list = lo::Build(lo::PageState{}, with);
        Check("not built: equipped, it is listed and said so", Has(list.lines, "Gofu (not built yet)"));
        const im::PageContent page = lo::Build(lo::PageState{lo::View::Detail, Spell::Gofu}, with);
        Check("not built: it can be taken off", Has(page.lines, "Not built yet: its sign does nothing.") &&
                                                    page.rows[0].id == "takeoff:gofu");
    }
    {
        // Every art: 14 in pages of seven, each once, each page in the panel.
        const js::Registry full = testarts::Full();
        const tsv::onehandseal::Table fullTips = js::ActiveTips(full);
        const lo::Loadout six = lo::Default();
        const lo::PageIn all = Input(&six, full, &fullTips);
        const uint32_t mask = js::CastableMask(full);
        Check("pages: 14 jutsu", lo::ListCount(mask) == 14);
        lo::PageState at;
        std::vector<std::string> seen;
        int pages = 0;
        do {
            const im::PageContent page = lo::Build(at, all);
            Fits("a page of the list", page);
            Check("pages: More at the end, one word", page.rows.back().id == "more" && im::OneWord(page.rows.back().label));
            for (const im::PageRow& row : page.rows) {
                if (row.id != "more") seen.push_back(row.id);
            }
            at.first = lo::NextFirst(at.first, mask);
            ++pages;
        } while (at.first != 0 && pages < 9);
        bool once = seen.size() == 14;
        for (size_t i = 0; i < seen.size(); ++i) {
            for (size_t k = 0; k < i; ++k) once = once && seen[i] != seen[k];
        }
        Check("pages: each jutsu once, two pages", once && pages == 2);
        for (const js::SpellInfo& row : js::kSpellTable) {
            if (lo::Equippable(row.spell)) Fits(row.id, lo::Build(lo::PageState{lo::View::Detail, row.spell}, all));
        }
        const im::PageContent gofu = lo::Build(lo::PageState{lo::View::Detail, Spell::Gofu}, all);
        Check("Gofu: its school, signs and tips", Has(gofu.lines, "School: Spirit") &&
                                                      Has(gofu.lines, "Two hands: right back; then left forward") &&
                                                      Has(gofu.lines, "One hand: tip back, then in"));
    }

    Check("rows: pick", lo::ParseRow("pick:kemuri").what == lo::RowAsk::What::Pick &&
                            lo::ParseRow("pick:kemuri").spell == js::Spell::Sumigakure);
    Check("rows: equip", lo::ParseRow("equip:genjutsu").what == lo::RowAsk::What::Equip);
    Check("rows: take off", lo::ParseRow("takeoff:genjutsu").what == lo::RowAsk::What::TakeOff);
    Check("rows: list", lo::ParseRow("list").what == lo::RowAsk::What::List);
    Check("rows: unknown", lo::ParseRow("pick:nothing").what == lo::RowAsk::What::None &&
                               lo::ParseRow("jump:kemuri").what == lo::RowAsk::What::None);
}

const dp::WideGlyph* FakeGlyph(uint32_t cp, int lineH) {
    static dp::WideGlyph g = [] {
        dp::WideGlyph w;
        w.w = 4;
        w.h = 4;
        w.advance = 5;
        w.alpha.assign(16, 255);
        return w;
    }();
    return cp == 0x7159 && lineH == 16 ? &g : nullptr;  // 煙
}

void TestLetters() {
    const std::string s = "a\xE7\x85\x99\xC5\x8D\xFF";
    size_t i = 0;
    Check("utf-8: ascii", dp::NextLetter(s, &i) == 'a' && i == 1);
    Check("utf-8: kanji", dp::NextLetter(s, &i) == 0x7159 && i == 4);
    Check("utf-8: o with its line", dp::NextLetter(s, &i) == 0x14D && i == 6);
    Check("utf-8: broken", dp::NextLetter(s, &i) == 0xFFFD && i == 7);
    const std::string cut = "\xE7\x85";
    i = 0;
    Check("utf-8: cut short", dp::NextLetter(cut, &i) == 0xFFFD && i == 1);

    dp::Canvas c(64, 32, false);
    const uint32_t ink = c.Pack({255, 255, 255, 255});
    dp::WideGlyphSource().store(nullptr);
    const int plain = c.Text(0, 0, "\xE7\x85\x99", ink, 2, 64);
    Check("letters: no source, one '?' a letter", plain == dp::kCellW * 2);
    dp::WideGlyphSource().store(&FakeGlyph);
    dp::Canvas d(64, 32, false);
    const int wide = d.Text(0, 0, "\xE7\x85\x99", ink, 2, 64);
    Check("letters: the source's glyph", wide == 5 && d.At(0, 0) == ink && d.At(3, 3) == ink && d.At(4, 4) == 0u);
    dp::WideGlyphSource().store(nullptr);
}

}  // namespace

int main() {
    TestSettings();
    TestDefault();
    TestFirstRun();
    TestMigration();
    TestGate();
    TestRecord();
    TestOwnerRecord();
    TestSigns();
    TestPage();
    TestLetters();
    std::printf("jutsu_loadout_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
