// Offline checks for the jutsu loadout (src/game/JutsuLoadout.h): jutsu_loadout.txt, the first-run
// loadout (every jutsu the player has, no secret), the gate (equipped casts, not equipped is
// refused, the guide always goes, a secret's first cast finds it), equip and take off with the
// slots, the record's text both ways, the signs in words from the tables, and the VR menu's Jutsu
// page (the list, one jutsu, the secret's "???", everything fits the panel). Also the panel's
// UTF-8 letters (debug/DebugPanel.h NextLetter, the wide glyph source).

#include <cstdio>
#include <string>

#include "debug/DebugPanel.h"
#include "game/JutsuLoadout.h"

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

void TestDefault() {
    const lo::Loadout d = lo::Default();
    Check("default: six jutsu", d.equipped.size() == 6);
    Check("default: every jutsu of today", lo::SlotOf(d, js::Spell::GhostHost) == 0 &&
                                               lo::SlotOf(d, js::Spell::ChiHomura) >= 0 &&
                                               lo::SlotOf(d, js::Spell::Kemuri) >= 0 &&
                                               lo::SlotOf(d, js::Spell::Hachiman) >= 0 &&
                                               lo::SlotOf(d, js::Spell::SpiritDog) >= 0 &&
                                               lo::SlotOf(d, js::Spell::Genjutsu) >= 0);
    Check("default: not the guide", lo::SlotOf(d, js::Spell::Guide) < 0);
    for (int i = 0; i < js::kSpells; ++i) {
        const js::Spell s = static_cast<js::Spell>(i);
        if (lo::Secret(s)) Check("default: no secret equipped", lo::SlotOf(d, s) < 0 && !lo::Known(d, s));
    }
    Check("default: the slots fit every jutsu that is not secret", [] {
        int open = 0;
        for (int i = 0; i < js::kSpellTableCount; ++i) {
            open += lo::Equippable(js::kSpellTable[i].spell) && !js::kSpellTable[i].secret ? 1 : 0;
        }
        return open <= lo::kDefaultSlots;
    }());
    Check("default: 4 slots take the first 4", lo::Default(4).equipped.size() == 4);
}

// The secret jutsu of the table (Count if none).
js::Spell SecretSpell() {
    for (int i = 0; i < js::kSpellTableCount; ++i) {
        if (js::kSpellTable[i].secret) return js::kSpellTable[i].spell;
    }
    return js::Spell::Count;
}

void TestGate() {
    lo::Loadout l = lo::Default();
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
    lo::Loadout fresh = lo::Default();
    lo::TakeOff(&fresh, js::Spell::Kemuri);
    Check("secret: found with a free slot is equipped", lo::Found(&fresh, secret, 6, &equipped) && equipped &&
                                                           lo::SlotOf(fresh, secret) == 5);
}

void TestRecord() {
    lo::Loadout l = lo::Default();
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
    lo::Loadout big = lo::Default();
    Check("fit: 4 slots take 2 off", lo::Fit(&big, 4) == 2 && big.equipped.size() == 4);
    Check("describe", lo::Describe(lo::Default(2)) == "ghost_host, chi_homura");
}

void TestSigns() {
    const hs::Config c = hs::Parse(true, hs::kBetaTable);
    Check("signs: Ghost Host", lo::ClapWords(c, "ghost_host") == "right forward");
    Check("signs: Chi-Homura", lo::ClapWords(c, "chi_homura") == "left forward");
    Check("signs: Spirit Dog", lo::ClapWords(c, "spirit_dog") == "left back, right forward");
    Check("signs: Genjutsu", lo::ClapWords(c, "genjutsu") == "both forward");
    Check("signs: Hachiman, two signs", lo::ClapWords(c, "hachiman") == "both back; then both forward");
    Check("signs: none for a spell not in the table", lo::ClapWords(c, "nothing").empty());
    Check("tips: Ghost Host", lo::TipWords("ghost_host") == "tip forward");
    Check("tips: Spirit Dog", lo::TipWords("spirit_dog") == "tip out, then in");
    hs::Sign odd;
    odd.l = 1;
    Check("signs: not a plain tip is the table's text", lo::SignWords(odd, 45.0f) == hs::SignText(odd, 45.0f));
}

lo::PageIn Input(const lo::Loadout* l, bool on = true) {
    lo::PageIn in;
    in.loadout = l;
    in.settings.on = on;
    const hs::Config c = hs::Parse(true, hs::kBetaTable);
    for (int i = 0; i < js::kSpells; ++i) {
        const js::Spell s = static_cast<js::Spell>(i);
        in.spells[i].cost = js::DefaultRule(s).cost;
        in.spells[i].smokeFirst = js::DefaultRule(s).smokeFirst;
        in.spells[i].selfPays = js::DefaultRule(s).selfPays;
        in.spells[i].clap = lo::ClapWords(c, js::SpellId(s));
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
    lo::Loadout l = lo::Default();
    lo::PageIn in = Input(&l);
    im::PageContent p = lo::Build(lo::PageState{}, in);
    Fits("list", p);
    Check("list: the title", p.title == "Jutsu");
    Check("list: the count", p.lines[0].find("6 of 6") != std::string::npos);
    Check("list: a row a jutsu", p.rows.size() == static_cast<size_t>(js::kSpells - 1));
    Check("list: ticked", p.rows[0].toggle && p.rows[0].ticked && p.rows[0].id == "pick:ghost_host");
    Check("list: the cost", Has(p.lines, "Ghost Host (Ki 1)"));
    Check("list: Kemuri's smoke bomb", Has(p.lines, "one smoke bomb, or Ki 1"));
    Check("list: the kanji", Has(p.lines, "\xE7\x85\x99"));
    const js::Spell secret = SecretSpell();
    if (secret != js::Spell::Count) {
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
        Check("the secret found: slots full: Equip greyed (one word a button)", d.rows[0].label == "Equip" && !d.rows[0].enabled);
        Check("the secret found: slots full: said", Has(d.lines, "Not equipped: every slot is full."));
        Check("the secret found: Back to the list", d.rows.back().id == "list" && d.rows.back().label == "Back");
    }
    lo::PageState st{lo::View::Detail, js::Spell::SpiritDog};
    im::PageContent d = lo::Build(st, in);
    Fits("Spirit Dog", d);
    Check("Spirit Dog: the cost", Has(d.lines, "Cost: Ki 2, x1.25 with two hands"));
    Check("Spirit Dog: two hands", Has(d.lines, "Two hands: left back, right forward"));
    Check("Spirit Dog: one hand", Has(d.lines, "One hand: tip out, then in"));
    Check("Spirit Dog: fists", Has(d.lines, "Fists: both, tip out, then in"));
    Check("Spirit Dog: equipped", Has(d.lines, "Equipped, slot 5 of 6."));
    Check("Spirit Dog: take off", d.rows[0].id == "takeoff:spirit_dog" && d.rows[1].id == "list");
    Check("Spirit Dog: Unequip, Back (one word a button)", d.rows[0].label == "Unequip" && d.rows[1].label == "Back" &&
                                                            im::OneWord(d.rows[0].label));
    lo::TakeOff(&l, js::Spell::SpiritDog);
    d = lo::Build(st, in);
    Check("Spirit Dog: not equipped", Has(d.lines, "Not equipped: its sign does nothing.") &&
                                          d.rows[0].id == "equip:spirit_dog" && d.rows[0].enabled);
    lo::PageIn off = Input(&l, false);
    Check("off: the list says so", lo::Build(lo::PageState{}, off).lines[0].find("off") != std::string::npos);
    Check("the guide has no page of its own",
          lo::Build(lo::PageState{lo::View::Detail, js::Spell::Guide}, in).rows.size() == static_cast<size_t>(js::kSpells - 1));

    Check("rows: pick", lo::ParseRow("pick:kemuri").what == lo::RowAsk::What::Pick &&
                            lo::ParseRow("pick:kemuri").spell == js::Spell::Kemuri);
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
    TestGate();
    TestRecord();
    TestSigns();
    TestPage();
    TestLetters();
    std::printf("jutsu_loadout_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
