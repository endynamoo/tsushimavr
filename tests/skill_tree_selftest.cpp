// Offline checks for the skill tree (src/game/SkillTree.h): the nodes against the spell table, what
// every player has from the start, the tiers and the Tama, learn and respec, an art with no code in
// this build locked, the deeds (the logs' reward cards replayed), the quiet banner, the words the
// skills set, the save (text and real files: the backup, a damaged one set aside), the Skills page
// walked through every view, and the "learned" chime (src/game/SkillSynth.h).
//
//   build\bin\skill_tree_selftest.exe
//   build\bin\skill_tree_selftest.exe --preview <dir>    (the page's pictures, tools/menu_ink_image.py)
//   build\bin\skill_tree_selftest.exe --write-wav <file> (docs/jutsu-sounds/jutsu_learned.wav)

#include <windows.h>  // NOMINMAX, WIN32_LEAN_AND_MEAN: CMakeLists.txt

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "debug/WideGlyphs.h"
#include "game/Classes.h"
#include "game/HandSigns.h"
#include "game/InGameMenuPanel.h"
#include "game/Ki.h"
#include "game/MenuInk.h"
#include "game/SkillSynth.h"
#include "game/SkillTree.h"
#include "game/SkillTreeSave.h"
#include "game/Sneak.h"

namespace tsv {
void Log(const char*, ...) {}
}  // namespace tsv

using namespace tsv;
using namespace tsv::skills;
namespace ig = tsv::ingamemenu;
namespace mi = tsv::menuink;
namespace lo = tsv::jutsu::loadout;
namespace js = tsv::jutsu;
namespace fs = std::filesystem;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const std::string& name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name.c_str());
    }
}

bool Near(double a, double b) { return std::fabs(a - b) < 1e-6; }

// The arts' registry as a build has it: the mod's own and the stand-ins (JutsuGame.cpp), and with
// `all` every art.
bool CastNothing(const js::CastIn&) { return true; }
void Registry(bool all) {
    js::Arts().Clear();
    for (const char* id : {"ghost_host", "genjutsu", "kanashibari", "guide"}) js::Register({.id = id, .cast = CastNothing});
    js::Register({.id = "urami", .cast = CastNothing, .interim = true, .what = "Chi-Homura's fire blade"});
    js::Register({.id = "sumigakure", .cast = CastNothing, .interim = true, .what = "Kemuri's smoke"});
    js::Register({.id = "ikazuchi", .cast = CastNothing, .interim = true, .what = "Hachiman's dash-cut chain"});
    js::Register({.id = "tsukumo", .cast = CastNothing, .interim = true, .what = "the Spirit Dog"});
    if (!all) return;
    for (const js::SpellInfo& row : js::kSpellTable) {
        if (js::Arts().Of(row.spell) == nullptr) js::Register({.id = row.id, .cast = CastNothing});
    }
}

Settings On(const std::string& text = "on\n") { return ParseSettings(true, text); }

State With(double tama) {
    State st;
    st.tama = tama;
    st.earned = tama;
    return st;
}

void TestTable() {
    std::set<std::string> ids, buttons;
    double cost = 0.0;
    int nodes = 0;
    for (const Node& n : kNodes) {
        ++nodes;
        const std::string id = n.id;
        Check("table: the id once: " + id, ids.insert(n.id).second);
        Check("table: the button once: " + id, buttons.insert(n.button).second);
        Check("table: one word: " + id, ig::OneWord(n.button));
        Check("table: ranks: " + id, n.ranks >= 1 && n.ranks <= kMostRanks);
        for (int r = 1; r <= n.ranks && r <= kMostRanks; ++r) {
            cost += CostOf(n, r);
            Check("table: the tiers rise: " + id, r == 1 || n.rank[r - 1].tier >= n.rank[r - 2].tier);
            Check("table: a rank says what it does: " + id, n.kind == Kind::Secret || *n.rank[r - 1].says);
        }
        if (n.kind == Kind::Skill) {
            js::Spell none = js::Spell::Count;
            Check("table: a skill is no spell: " + id, !SpellFor(n, &none));
            continue;
        }
        // An art is the spell table's: its name, kanji, button, school and first tier.
        js::Spell s = js::Spell::Count;
        const bool found = SpellFor(n, &s);
        const js::SpellInfo* info = js::InfoOf(s);
        Check("table: an art is a spell: " + id, found && info != nullptr);
        if (!info) continue;
        Check("table: its button and name: " + id,
              std::string(info->button) == n.button && std::string(info->name) == n.name);
        Check("table: secret: " + id, info->secret == (n.kind == Kind::Secret));
        if (n.kind == Kind::Secret) continue;
        Check("table: its kanji: " + id, std::string(info->kanji) == n.kanji);
        Check("table: its school: " + id, std::string(js::SchoolOf(info->school).name) == SchoolName(n.school));
        Check("table: its tier: " + id, info->tier == n.rank[0].tier);
    }
    bool every = NodeOfSpell(js::Spell::Guide) == nullptr;
    for (const js::SpellInfo& row : js::kSpellTable) {
        if (row.spell != js::Spell::Guide) every = every && NodeOfSpell(row.spell) != nullptr;
    }
    Check("table: every spell but the guide is a node", every);
    Check("table: 26 nodes, 91 Tama (Bunshin II and III, 2026-12-18)", nodes == 26 && Near(cost, 91.0));
    // Every school can reach its tier 3: what its tiers 1 and 2 cost is enough.
    for (const SchoolInfo& school : kSchoolTable) {
        double sum = 0.0;
        for (const Node* n : SchoolNodes(school.school)) {
            for (int r = 1; r <= n->ranks; ++r) sum += n->rank[r - 1].tier < 3 ? CostOf(*n, r) : 0.0;
        }
        Check(std::string("table: tier 3 within reach: ") + school.name, sum >= kTier3School);
        Check(std::string("table: one word: ") + school.name, ig::OneWord(school.name));
    }
}

// The owner's rule: nothing a player has today is taken away.
void TestFromTheStart() {
    Registry(false);
    const State old;  // no record at all: an old save's
    const Settings s = On();
    for (const char* id :
         {"chi_homura", "kemuri", "hachiman", "spirit_dog", "ghost_host", "genjutsu", "kanashibari", "guide"}) {
        js::Spell spell = js::Spell::Count;
        Check(std::string("start: known: ") + id, js::SpellOfId(id, &spell) && SpellLearned(old, s, spell));
    }
    // An old save's loadout, each of its six: none is taken off.
    lo::Loadout l;
    int bad = 0, was = 0;
    const std::string six = std::string(lo::kHeader) +
                            "\nequip ghost_host\nequip chi_homura\nequip kemuri\nequip hachiman\nequip spirit_dog\n"
                            "equip genjutsu\n";
    Check("start: an old loadout reads", lo::LoadText(six, &l, &bad, &was) && l.equipped.size() == 6 && bad == 0);
    bool kept = true;
    for (const js::Spell spell : NotLearned(old, s)) kept = kept && lo::SlotOf(l, spell) < 0;
    Check("start: an old loadout keeps its six", kept);
    bool known = true;
    for (const js::Spell spell : lo::Default().equipped) known = known && SpellLearned(old, s, spell);
    Check("start: the first run's loadout is all learned", known);
    Check("start: only the four earned arts are not", NotLearned(old, s).size() == 4);
    Check("start: off: every art", NotLearned(old, ParseSettings(true, "off\n")).empty() &&
                                       NotLearned(old, ParseSettings(false, "")).empty());
    Check("start: all: every art", NotLearned(old, On("all\n")).empty());
    Check("start: six slots", ExtraSlots(old, s) == 0);
}

void TestLearn() {
    Registry(false);
    const Settings s = On();
    State st = With(1.5);
    Check("learn: a tier 1 skill",
          Learn(&st, s, "hara").why == Why::Ok && Near(st.tama, 0.5) && RankOf(st, s, "hara") == 1);
    Check("learn: not enough Tama", Learn(&st, s, "zanshin").why == Why::NoTama && Near(st.tama, 0.5));
    st.tama = 10.0;
    const Offer o = Learn(&st, s, "hara");
    Check("learn: tier 2 needs 3 spent in all",
          o.why == Why::NeedSpent && Near(o.have, 1.0) && RankOf(st, s, "hara") == 1);
    Learn(&st, s, "zanshin");
    Learn(&st, s, "nukiashi");  // another school counts
    Check("learn: tier 2 after 3 spent", Near(Spent(st), 3.0) && Learn(&st, s, "hara").why == Why::Ok &&
                                             RankOf(st, s, "hara") == 2 && Near(st.tama, 6.0));
    Check("learn: no rank past the last", Learn(&st, s, "hara").why == Why::Max && Near(st.tama, 6.0));
    Check("learn: not a node", Learn(&st, s, "mushin").why == Why::Unknown);
    Check("learn: the secret is found, not learned", Learn(&st, s, "kanashibari").why == Why::Secret);
    Check("learn: nothing with the tree off", Learn(&st, ParseSettings(true, "off"), "mimi").why == Why::TreeOff);
    Check("learn: nothing with all", Learn(&st, On("all"), "mimi").why == Why::All);
    Check("learn: Kuji needs 6 in Spirit", Learn(&st, s, "kuji").why == Why::NeedSchool);

    // Kuji's slot, with Spirit's 6 spent.
    State k = With(3.0);
    k.learned = {{"inori", 1}, {"musubi", 1}, {"gofu", 2}, {"hitodama", 2}};
    Check("kuji: 7 spent in Spirit", Near(SpentIn(k, School::Spirit), 7.0));
    Check("kuji: learned, one slot more",
          Learn(&k, s, "kuji").why == Why::Ok && ExtraSlots(k, s) == 1 && Near(k.tama, 0.0));
    Check("kuji: off: no slot", ExtraSlots(k, ParseSettings(true, "off")) == 0);

    // Respec: all of it back, what this build does not know kept.
    k.learned["a_newer_art"] = 2;
    Check("respec: refused in a fight",
          !CanRespec(k, s, false, nullptr) && CanRespec(k, On("respec anywhere"), false, nullptr));
    Check("respec: calm", CanRespec(k, s, true, nullptr));
    const double back = Respec(&k);
    Check("respec: all back", Near(back, 10.0) && Near(k.tama, 10.0) && Near(Spent(k), 0.0) && ExtraSlots(k, s) == 0);
    Check("respec: an unknown id kept", k.learned.size() == 1 && k.learned.count("a_newer_art") == 1);
    Check("respec: nothing spent, nothing to do", !CanRespec(k, s, true, nullptr));
    Check("respec: the start's arts stay", RankOf(k, s, "urami") == 1 && NotLearned(k, s).size() == 4);
}

// An art whose code is not in the build (JutsuArts.h): locked, "coming later", never bought.
void TestNotBuilt() {
    Registry(false);
    const Settings s = On();
    State st = With(50.0);
    for (const char* id : {"kagefumi", "reigan", "nukegara", "shijima"}) {
        Check(std::string("not built: cannot be bought: ") + id,
              Learn(&st, s, id).why == Why::NotBuilt && Near(st.tama, 50.0));
    }
    for (const char* id : {"gofu", "urami", "raiu", "musubi"}) {
        Check(std::string("not built: nor its next rank: ") + id,
              Learn(&st, s, id).why == Why::NotBuilt && Near(st.tama, 50.0));
    }
    Registry(true);
    Check("built: once its code registers", Learn(&st, s, "kagefumi").why == Why::Ok &&
                                                RankOf(st, s, "kagefumi") == 1 && NotLearned(st, s).size() == 3);
    // With every art's own code in: the II and III that are built are the tree's to sell, the others
    // come later (the arts play at them: JutsuArts.h RankNow).
    js::Arts().Clear();
    for (const Node& n : kNodes) {
        js::Spell spell = js::Spell::Count;
        if (SpellFor(n, &spell)) js::Register({.id = n.id, .cast = CastNothing});
    }
    std::string sold;
    for (const Node& n : kNodes) {
        for (int rank = 2; n.kind == Kind::Art && rank <= n.ranks; ++rank) {
            if (Built(n, rank)) sold += std::string(n.id) + " " + Roman(rank) + "; ";
        }
    }
    Check("built: the arts' upgrades in this build: " + sold,
          sold == "urami II; urami III; onibi II; ikazuchi II; gofu II; hitodama II; hitodama III; tsukumo II; ghost_host II; ghost_host III; sumigakure II; ");
    State rich = With(50.0);
    Check("built: Urami II waits for 3 spent, then is learned",
          Learn(&rich, s, "urami").why == Why::NeedSpent && Learn(&rich, s, "hara").why == Why::Ok &&
              Learn(&rich, s, "zanshin").why == Why::Ok && Learn(&rich, s, "mimi").why == Why::Ok &&
              Learn(&rich, s, "urami").why == Why::Ok && RankOf(rich, s, "urami") == 2);
    js::TreeRank(js::Spell::Urami).store(2);
    Check("rank: the art plays at the tree's, or its file's when higher",
          js::RankNow(js::Spell::Urami, 1) == 2 && js::RankNow(js::Spell::Urami, 3) == 3 &&
              js::RankNow(js::Spell::Gofu, 1) == 1 && js::RankNow(js::Spell::Gofu, 0) == 1 &&
              js::RankNow(js::Spell::Gofu, 9) == 3);
    js::TreeRank(js::Spell::Urami).store(0);
    Registry(false);
}

bool Move(territory::State from, territory::State to, const char* why, territory::Kind kind, Deed* d) {
    territory::Change c;
    c.from = from;
    c.to = to;
    c.why = why;
    return DeedOfMove(c, kind, d);
}

void TestDeeds() {
    const Settings s = On();
    State st;
    Gain(&st, s, Deed::Kill);
    Gain(&st, s, Deed::Camp);
    Check("deeds: added and counted", Near(st.tama, 1.02) && Near(st.earned, 1.02) && st.sources["kill"] == 1 &&
                                          st.sources["camp"] == 1);
    Gain(&st, On("rate 2\ngain kill 0.1\n"), Deed::Kill);
    Check("deeds: the switch's rates", Near(st.tama, 1.22));
    st.tama = kMostTama;
    const double over = Gain(&st, s, Deed::Camp);
    Check("deeds: never past the most", Near(over, 0.0) && Near(st.tama, kMostTama));
    for (int i = 0; i < kDeeds; ++i) {
        Deed d = Deed::Count;
        Check("deeds: the id both ways", DeedOfId(DeedId(static_cast<Deed>(i)), &d) && d == static_cast<Deed>(i));
        Check("deeds: each pays", DefaultGain(static_cast<Deed>(i)) > 0.0);
    }
    Check("deeds: assassinations", KillDeed("the tanto's assassination") == Deed::Assassination &&
                                       KillDeed("Kage-Kubi's cut") == Deed::Assassination &&
                                       KillDeed("an assassination from the air") == Deed::Assassination &&
                                       KillDeed("a killing hit") == Deed::Kill && KillDeed(nullptr) == Deed::Kill);

    using TS = territory::State;
    using TK = territory::Kind;
    Deed d = Deed::Count;
    Check("moves: a camp", Move(TS::Clearing, TS::Freed, "its garrison is dead", TK::Camp, &d) && d == Deed::Camp);
    Check("moves: a fortress",
          Move(TS::Lost, TS::Freed, "the game's liberation", TK::Fortress, &d) && d == Deed::Fortress);
    Check("moves: a village",
          Move(TS::Occupied, TS::Freed, "its region's 3 camp(s)", TK::Village, &d) && d == Deed::Village);
    Check("moves: a raid held", Move(TS::Raided, TS::Freed, "raid beaten", TK::Camp, &d) && d == Deed::Raid);
    Check("moves: a raid a load reset, or that fizzled, is none",
          !Move(TS::Raided, TS::Freed, "raid reset (a load)", TK::Camp, &d) &&
              !Move(TS::Raided, TS::Freed, "raid fizzled", TK::Camp, &d));
    Check("moves: nothing for clearing or a loss", !Move(TS::Occupied, TS::Clearing, "", TK::Camp, &d) &&
                                                       !Move(TS::Raided, TS::Lost, "raid lost", TK::Camp, &d));

    // Bouts 368 to 370 (2026-12-17): each card's time after the last kill the mod saw, or after the
    // last death in its fight (ms). All twelve were the fight's own.
    for (const uint64_t after : {36, 35, 16374, 327, 41, 758, 741, 52, 46, 39, 781, 8866}) {
        Check("cards: a fight's own reward is no find", !CardIsFind(1000000 + after, 1000000));
    }
    Check("cards: a find", CardIsFind(1000000 + kFightRewardMs, 1000000) && CardIsFind(5000, 0));
    Check("cards: a clock behind is no find", !CardIsFind(1000, 2000));
}

void TestBanner() {
    TamaBanner b;
    std::string text;
    Check("banner: nothing earned", !b.Due(1000, false, 0.0, &text));
    b.Note(0.02, "a kill", 0.02);
    Check("banner: one kill is too little", !b.Due(20000, false, 0.02, &text));
    b.Note(0.50, "an elite down", 0.52);
    Check("banner: never in a fight", !b.Due(21000, true, 0.52, &text));
    b.Note(1.00, "a camp freed", 1.52);
    Check("banner: not in a fight for a whole Tama either", !b.Due(22000, true, 1.52, &text));
    Check("banner: nor just after it", !b.Due(22000 + kBannerCalmMs - 1, false, 1.52, &text));
    Check("banner: then one for all of it", b.Due(22000 + kBannerCalmMs, false, 1.52, &text) &&
                                                text == "Tama +1.52: 1.52 (3 deeds). A new Tama to spend");
    Check("banner: once", !b.Due(90000, false, 1.52, &text) && !b.pending());
    b.Note(0.25, "a standoff won", 1.77);
    Check("banner: one deed is named",
          b.Due(91000, false, 1.77, &text) && text == "Tama +0.25: 1.77 (a standoff won)");
    b.Note(0.25, "a standoff won", 2.02);
    Check("banner: the gap between two", !b.Due(91000 + kBannerGapMs - 1, false, 2.02, &text) &&
                                             b.Due(91000 + kBannerGapMs, false, 2.02, &text));
    Check("banner: fits the strip (72 letters)", text.size() <= 72);
}

void TestSwitch() {
    Check("switch: no file is off", !ParseSettings(false, "").on);
    Check("switch: on", On().on && !On().all && On().unknown == 0 && On().banner);
    const Settings s = On("# a comment\nstart 5 rate 2 gain camp 3\nrespec anywhere no_banner\nwhat\n");
    Check("switch: its words", Near(s.start, 5.0) && Near(s.rate, 2.0) && Near(s.gain(Deed::Camp), 3.0) &&
                                   s.respecAnywhere && !s.banner && s.unknown == 1 && s.firstBad == "what");
    Check("switch: nonsense numbers are not taken", On("start -1\n").start == 0.0 && On("rate nan\n").rate == 1.0);
    State st;
    const bool first = FirstRun(&st, s);
    const bool again = FirstRun(&st, s);
    Check("switch: the first run's gift, once", first && !again && Near(st.tama, 5.0));
}

// Every word a skill sets is one the file's reader knows, and it changes something.
void TestWords() {
    Registry(false);
    const Settings s = On();
    for (const Node& n : kNodes) {
        for (int r = 1; r <= n.ranks; ++r) {
            const RankInfo& rank = n.rank[r - 1];
            const std::string label = std::string(n.id) + " " + Roman(r);
            if (*rank.ki) {
                const ki::Config was = ki::Parse(""), now = ki::Parse(rank.ki);
                Check("words: ki.txt knows them: " + label, now.badLines == 0);
                Check("words: ki.txt changes: " + label,
                      now.most != was.most || now.regenTo != was.regenTo ||
                          now.gain(ki::Source::PerfectParry) > was.gain(ki::Source::PerfectParry));
            }
            // Each sneak.txt word alone changes a number (grace_scale 0.5 is also the default).
            const std::string all = rank.sneak;
            for (size_t at = 0; at < all.size();) {
                const size_t end = all.find('\n', at);
                const std::string line = all.substr(at, end - at);
                at = end + 1;
                const sneak::Settings a = sneak::Parse(""), b = sneak::Parse(line);
                const bool same = a.notice == b.notice && a.noticeCreep == b.noticeCreep &&
                                  a.noticeStand == b.noticeStand && a.noticeCover == b.noticeCover &&
                                  a.noticeDuck == b.noticeDuck && a.duckShare == b.duckShare &&
                                  a.behindReach == b.behindReach && a.tellAt == b.tellAt && a.tellGapS == b.tellGapS &&
                                  a.creepSpeed == b.creepSpeed && a.crouchRun == b.crouchRun && a.graceS == b.graceS;
                Check("words: sneak.txt changes: " + label + " " + line,
                      !same || KeyOf(line, File::Sneak) == "grace_scale");
            }
            if (n.kind == Kind::Skill && rank.built) {
                Check("words: a built skill does something: " + label, *rank.ki || *rank.sneak || rank.slots > 0);
            }
        }
    }
    State st;
    st.learned = {{"nukiashi", 2}, {"hara", 1}};
    std::string kept;
    Check("words: the highest rank's",
          TreeWords(st, s, File::Sneak, "", &kept) == "notice_creep 0.25\nnotice 0.20\nnotice_stand 0.45\n" &&
              kept.empty());
    Check("words: a word the player's file names is the player's",
          TreeWords(st, s, File::Sneak, "# notice_stand 1\nNotice = 0.3\n", &kept) ==
                  "notice_creep 0.25\nnotice_stand 0.45\n" &&
              kept == "notice");
    Check("words: ki.txt's", TreeWords(st, s, File::Ki, "cost urami 2\n") == "most 6\n" &&
                                 TreeWords(st, s, File::Ki, "most 5\n").empty());
    Check("words: none with the tree off", TreeWords(st, ParseSettings(true, "off"), File::Ki, "").empty());
}

std::string Get(const fs::path& p) {
    std::string t;
    equipment::ReadText(p, &t);
    return t;
}

// The classes' starting jutsu (Classes.h ClassInfo::gift, GiveClassGift; docs/CLASSES.md): a rank of
// the class's own school's art, given free once a save.
void TestClassGift() {
    namespace cl = tsv::classes;
    // The registry as this build has it: Urami, Ikazuchi and Hitodama their own code (II built),
    // Reigan the Ki sense standing in (rank I).
    js::Arts().Clear();
    for (const char* id : {"urami", "ikazuchi", "hitodama", "onibi", "gofu", "ghost_host", "genjutsu", "guide"}) {
        js::Register({.id = id, .cast = CastNothing});
    }
    js::Register({.id = "reigan", .cast = CastNothing, .interim = true, .what = "the Ki sense"});
    const Settings s = On();
    std::set<std::string> gifts;
    for (int i = 1; i < cl::kClasses; ++i) {
        const cl::Class c = static_cast<cl::Class>(i);
        const cl::ClassInfo& info = cl::InfoOf(c);
        const std::string who = std::string("class gift ") + info.id + ": ";
        const Node* n = NodeOf(info.gift);
        Check(who + "a node of the tree", n != nullptr && n->kind == Kind::Art);
        if (!n) continue;
        gifts.insert(info.gift);
        Check(who + "its own school", std::string(SchoolName(n->school)) == js::SchoolOf(info.school).name);
        Check(who + "a rank past the start", info.giftRank > BaseRank(*n) && info.giftRank <= n->ranks);
        Check(who + "an entry rank (tier 1 or 2)", n->rank[info.giftRank - 1].tier >= 1 && n->rank[info.giftRank - 1].tier <= 2);
        const RankInfo& r = n->rank[info.giftRank - 1];
        const std::string name = std::string(n->name) + (info.giftRank > 1 ? std::string(" ") + Roman(info.giftRank) : "") +
                                 (*r.name ? std::string(" (") + r.name + ")" : "");
        Check(who + "the page's name is the tree's (" + name + ")", name == info.giftName);
        // Given: learned, free, no tier gate, once.
        State st = With(0.0);
        Check(who + "not learned before", RankOf(st, s, *n) < info.giftRank);
        Check(who + "can be given", ClassGiftCheck(st, s, info.gift, info.giftRank) == GiftHow::Given);
        Check(who + "given", GiveClassGift(&st, s, info.id, info.gift, info.giftRank) == GiftHow::Given);
        Check(who + "learned now", RankOf(st, s, *n) == info.giftRank);
        Check(who + "no Tama spent", Near(st.tama, 0.0) && Near(Spent(st), 0.0) && Near(SpentIn(st, n->school), 0.0));
        Check(who + "not in the bought ranks", st.learned.empty());
        RankGift g;
        Check(who + "kept in the gifts", ClassGiftOf(st, &g) && g.from == info.id && g.id == info.gift &&
                                             g.rank == info.giftRank);
        js::Spell spell = js::Spell::Count;
        Check(who + "may be equipped", SpellFor(*n, &spell) && SpellLearned(st, s, spell));
        // Every other class now gives nothing more (switching classes).
        for (int j = 1; j < cl::kClasses; ++j) {
            const cl::ClassInfo& o = cl::InfoOf(static_cast<cl::Class>(j));
            RankGift before;
            const State was = st;
            Check(who + "then " + o.id + ": already given",
                  GiveClassGift(&st, s, o.id, o.gift, o.giftRank, &before) == GiftHow::Already && before.from == info.id &&
                      st.gifts == was.gifts);
        }
        // A respec gives nothing back for it and keeps it.
        st.tama = 5.0;
        Check(who + "respec: nothing back", Near(Respec(&st), 0.0) && Near(st.tama, 5.0));
        Check(who + "respec: kept", RankOf(st, s, *n) == info.giftRank);
        // The save keeps it.
        State back;
        std::string error;
        Check(who + "the save round trip", FromJson(ToJson(st), &back, &error) && RankOf(back, s, *n) == info.giftRank &&
                                                ClassGiftOf(back, nullptr));
        // Already learned (bought): nothing changes, nothing kept, so it is not this save's gift.
        State bought = With(20.0);
        bought.learned[n->id] = info.giftRank;
        const State had = bought;
        Check(who + "already learned: nothing changes",
              GiveClassGift(&bought, s, info.id, info.gift, info.giftRank) == GiftHow::Owned && bought.gifts == had.gifts &&
                  bought.learned == had.learned && Near(bought.tama, had.tama));
        // No tree, or every rank: nothing to give.
        State off = With(0.0);
        Check(who + "tree off: nothing", GiveClassGift(&off, ParseSettings(false, ""), info.id, info.gift, info.giftRank) ==
                                             GiftHow::TreeOff && off.gifts.empty());
        Check(who + "all: nothing", GiveClassGift(&off, On("all\n"), info.id, info.gift, info.giftRank) == GiftHow::All &&
                                        off.gifts.empty());
    }
    Check("class gift: four, one a class", gifts.size() == static_cast<size_t>(cl::kClasses - 1));

    // A given II, then the III bought: only the III is spent, and a respec gives back only that.
    {
        const cl::ClassInfo& yaiba = cl::InfoOf(cl::Class::Yaiba);
        const Node* n = NodeOf(yaiba.gift);
        State st = With(20.0);
        GiveClassGift(&st, s, yaiba.id, yaiba.gift, yaiba.giftRank);
        // Tier 3 asks 6 Tama spent in Combat (the given II counts for nothing): Hara and Zanshin, after
        // two Stealth skills for tier 2's 3 spent in all.
        bool paid = true;
        for (const char* id : {"nukiashi", "mimi", "hara", "zanshin", "hara", "zanshin"}) paid = Learn(&st, s, id).why == Why::Ok && paid;
        Check("class gift: the way to tier 3 paid", paid && Near(SpentIn(st, n->school), 6.0));
        const double before = Spent(st);
        const Offer o = Learn(&st, s, n->id);
        Check("class gift: the next rank is bought", o.why == Why::Ok && o.rank == yaiba.giftRank + 1 &&
                                                         RankOf(st, s, *n) == yaiba.giftRank + 1);
        Check("class gift: only the bought rank spent", Near(SpentOn(st, *n), CostOf(*n, yaiba.giftRank + 1)) &&
                                                            Near(Spent(st), before + CostOf(*n, yaiba.giftRank + 1)));
        const double spent = Spent(st);
        Check("class gift: respec gives back what was bought", Near(Respec(&st), spent) && RankOf(st, s, *n) == yaiba.giftRank);
    }
    // A rank this build cannot cast (Urami's own code missing: the stand-in) is not given, nor kept.
    {
        js::Arts().Clear();
        js::Register({.id = "urami", .cast = CastNothing, .interim = true, .what = "Chi-Homura's fire blade"});
        const cl::ClassInfo& yaiba = cl::InfoOf(cl::Class::Yaiba);
        State st = With(0.0);
        Check("class gift: not built, not given", GiveClassGift(&st, s, yaiba.id, yaiba.gift, yaiba.giftRank) ==
                                                      GiftHow::NotBuilt && st.gifts.empty());
        Check("class gift: an unknown node", GiveClassGift(&st, s, "x", "nothing", 1) == GiftHow::Unknown && st.gifts.empty());
    }
    // The gift's word: read strictly, never confused with the first run's.
    RankGift g;
    Check("class gift: word", RankGiftWord("kagero", "reigan", 1) == "class:kagero:reigan:1");
    Check("class gift: parse", ParseRankGift("class:raika:ikazuchi:2", &g) && g.from == "raika" && g.id == "ikazuchi" &&
                                   g.rank == 2);
    for (const char* bad : {"first-run", "class:", "class:a:b", "class::b:1", "class:a::1", "class:a:b:0", "class:a:b:4",
                            "class:a:b:12", "class:a:b:x"}) {
        Check(std::string("class gift: not a gift: ") + bad, !ParseRankGift(bad, nullptr));
    }
    State first = With(0.0);
    FirstRun(&first, s);
    Check("class gift: not at the title (no slot read, no spirit start)", !GiftMoment(false, true, false) && !GiftMoment(false, true, true));
    Check("class gift: not behind a load's black (the slot read, no play yet)", !GiftMoment(true, true, false));
    Check("class gift: in the save, in play", GiftMoment(true, true, true));
    Check("class gift: the slots not seen (no hook): play alone", GiftMoment(false, false, true) && !GiftMoment(false, false, false));
    Check("class gift: the first run's gift is not a class's", !ClassGiftOf(first, nullptr));
    // A new game's spirit start on the last save's state: the carried gift (and its rank) taken off, the
    // first run's kept; the new save's own then given.
    {
        js::Arts().Clear();
        for (const char* id : {"urami", "ikazuchi", "hitodama"}) js::Register({.id = id, .cast = CastNothing});
        State carried = first;
        GiveClassGift(&carried, s, "yaiba", "urami", 2);
        const std::string gone = ClearClassGift(&carried);
        Check("class gift: a new save takes the carried one off", gone == "class:yaiba:urami:2" &&
                                                                     !ClassGiftOf(carried, nullptr) &&
                                                                     RankOf(carried, s, "urami") == 1 &&
                                                                     HasWord(carried.gifts, kGiftFirstRun));
        double none = -1.0;
        Check("class gift: nothing carried, nothing taken", ClearClassGift(&carried, &none).empty() && Near(none, 0.0));
        Check("class gift: the new save's own", GiveClassGift(&carried, s, "raika", "ikazuchi", 2) == GiftHow::Given &&
                                                     RankOf(carried, s, "ikazuchi") == 2);
    }
    // The III bought over a given II, then a new game: what was paid comes back, no more and no less.
    {
        const double three = CostOf(*NodeOf("urami"), 3);
        auto paid = [&](double tama) {  // the first run's, `tama` left, the II given and the III bought
            State st;
            st.gifts.push_back(kGiftFirstRun);
            st.gifts.push_back(RankGiftWord("yaiba", "urami", 2));
            st.learned["urami"] = 3;
            st.learned["hara"] = 1;
            st.tama = tama;
            st.earned = tama + three + CostOf(*NodeOf("hara"), 1);
            return st;
        };
        auto whole = [](const State& st) { return Near(st.tama + Spent(st), st.earned); };
        const std::vector<RankGift> all = {{"yaiba", "urami", 2}, {"raika", "ikazuchi", 2}, {"kannagi", "hitodama", 2},
                                           {"kagero", "reigan", 1}};
        State st = paid(1.25);
        Check("new game: all earned is held or spent", whole(st) && Near(Spent(st), three + 1.0));
        double back = 0.0;
        Check("new game: the III's own price comes back", !ClearClassGift(&st, &back).empty() && Near(back, three) &&
                                                              Near(st.tama, 1.25 + three) && whole(st));
        Check("new game: Urami as at the start, Hara kept", RankOf(st, s, "urami") == 1 && RankOf(st, s, "hara") == 1);
        Respec(&st);
        Check("new game: a respec then makes no Tama and takes none", Near(st.tama, st.earned) && whole(st));
        // The gift given again, the III bought again: the same price, no other.
        State again = paid(0.0);
        ClearClassGift(&again);
        GiveClassGift(&again, s, "yaiba", "urami", 2);
        Check("new game: the same class again: the III still paid for once", whole(again) && Near(again.tama, three));
        // A save already in that state (the gift taken off, the III kept): put right once when read.
        State old = paid(1.25);
        old.gifts.pop_back();
        Check("old save: the II counted as bought", !whole(old));
        State read;
        std::string error;
        Check("old save: read", FromJson(ToJson(old), &read, &error));
        Check("old save: put right", RepairClearedGifts(&read, all) == "urami III" && whole(read) && Near(read.tama, 1.25 + three) &&
                                         RankOf(read, s, "hara") == 1);
        Check("old save: once", RepairClearedGifts(&read, all).empty() && whole(read));
        Respec(&read);
        Check("old save: a respec makes no Tama and takes none", Near(read.tama, read.earned));
        // Two new games, two such nodes.
        State two = paid(0.0);
        two.gifts.pop_back();
        two.learned["hitodama"] = 3;
        two.earned += CostOf(*NodeOf("hitodama"), 3);
        Check("old save: two such nodes", !RepairClearedGifts(&two, all).empty() && whole(two));
        // Never a player who paid for every rank, a gift still held, or a file edited by hand.
        State full = paid(1.25);
        full.gifts.pop_back();
        full.earned += CostOf(*NodeOf("urami"), 2);
        const State fullWas = full;
        Check("old save: II and III both bought: untouched", whole(full) && RepairClearedGifts(&full, all).empty() &&
                                                                 full.learned == fullWas.learned && Near(full.tama, fullWas.tama));
        State held = paid(1.25);
        Check("old save: the gift still held: untouched", RepairClearedGifts(&held, all).empty() && RankOf(held, s, "urami") == 3);
        State edited = paid(1.25);
        edited.gifts.pop_back();
        edited.tama = 500.0;
        Check("old save: Tama written by hand: untouched", RepairClearedGifts(&edited, all).empty() && Near(edited.tama, 500.0) &&
                                                               RankOf(edited, s, "urami") == 3);
    }
    Registry(false);
}

void Put(const fs::path& p, const std::string& t) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << t;
}

void TestSave(const fs::path& dir) {
    State st = With(3.42);
    st.learned = {{"nukiashi", 2}, {"a_newer_art", 3}};
    st.gifts = {"first-run"};
    st.sources = {{"kill", 140}};
    const std::string text = ToJson(st);
    State back;
    std::string error;
    Check("save: both ways", FromJson(text, &back, &error) && ToJson(back) == text && back.learned == st.learned &&
                                 Near(back.tama, 3.42) && back.sources["kill"] == 140);
    Check("save: an unknown id kept and said", UnknownIds(back) == "a_newer_art");
    // Every cut of it is refused, and touches nothing.
    State keep = With(7.0);
    bool refused = true;
    for (size_t n = 0; n + 2 < text.size(); ++n) refused = refused && !FromJson(text.substr(0, n), &keep, &error);
    Check("save: cut short anywhere is refused", refused && Near(keep.tama, 7.0));
    const auto swapped = [&](const std::string& a, const std::string& b) {
        std::string t = text;
        const size_t at = t.find(a);
        if (at != std::string::npos) t.replace(at, a.size(), b);
        return t;
    };
    Check("save: nonsense is refused", !FromJson(swapped("3.42", "-3.42"), &keep, &error) &&
                                           !FromJson(swapped("3.42", "99999"), &keep, &error) &&
                                           !FromJson(swapped("\"nukiashi\": 2", "\"nukiashi\": 9"), &keep, &error) &&
                                           !FromJson(swapped("\"version\": 1", "\"version\": 2"), &keep, &error) &&
                                           !FromJson(swapped("tsushimavr-skills", "tsushimavr-gear"), &keep, &error) &&
                                           Near(keep.tama, 7.0));

    // On files.
    const fs::path p = dir / "sub" / "auto.skills.json", bak = Beside(p, ".bak"), bad = Beside(p, ".bad");
    Check("files: no record", ReadRecord(p, &keep, &error) == ReadHow::None && Near(keep.tama, 7.0));
    Check("files: written, its folder made, no backup of nothing",
          WriteRecord(p, text, &error) && Get(p) == text && !fs::exists(bak));
    State next = st;
    next.tama = 4.42;
    const std::string text2 = ToJson(next);
    Check("files: the one before is the backup",
          WriteRecord(p, text2, &error) && Get(p) == text2 && Get(bak) == text);
    Check("files: the same again changes nothing", WriteRecord(p, text2, &error) && Get(bak) == text);
    Check("files: an unsound text is never written",
          !WriteRecord(p, "{}", &error) && Get(p) == text2 && Get(bak) == text);
    Check("files: read", ReadRecord(p, &back, &error) == ReadHow::Whole && Near(back.tama, 4.42));
    Put(p, text2.substr(0, 60));  // half a file
    Check("files: damaged: its backup, and it is set aside",
          ReadRecord(p, &back, &error) == ReadHow::Backup && Near(back.tama, 3.42) && Get(bad) == text2.substr(0, 60));
    Check("files: written over a damaged one: the good backup stays",
          WriteRecord(p, text2, &error) && Get(p) == text2 && Get(bak) == text);
    fs::remove(p);
    Check("files: gone: its backup", ReadRecord(p, &back, &error) == ReadHow::Backup && Near(back.tama, 3.42));
    Put(p, "nothing of ours");
    Put(bak, "nor this");
    Check("files: both damaged: nothing read, the file set aside",
          ReadRecord(p, &keep, &error) == ReadHow::Damaged && Near(keep.tama, 7.0) && Get(bad) == "nothing of ours");
}

// --- The page ------------------------------------------------------------------------------------

PageIn Input(const State* st, const Settings& s, const lo::Loadout& l) {
    PageIn in;
    in.state = st;
    in.settings = s;
    in.equipped = l.equipped;
    in.found = l.found;
    in.slots = kBaseSlots + ExtraSlots(*st, s);
    const handsigns::Config c = handsigns::Parse(true, handsigns::kBetaTable);
    const ki::Config keys;
    for (int i = 0; i < js::kSpells; ++i) {
        const js::Spell spell = static_cast<js::Spell>(i);
        const js::Rule r = js::DefaultRule(spell);
        const ki::Ability a = js::AbilityOf(spell);
        in.spells[i].cost = a == ki::Ability::Count ? r.cost : keys.cost(a).ki;
        in.spells[i].smokeFirst = r.smokeFirst;
        in.spells[i].selfPays = r.selfPays;
        in.spells[i].clap = lo::ClapWords(c, js::SpellId(spell));
        in.tips[i] = lo::TipWords(js::SpellId(spell));
    }
    return in;
}

// The old spells as the player has them until their arts' own code is in (the hand signs' side gives
// them: names, buttons and signs).
void OldFaces(PageIn* in) {
    const auto set = [&](js::Spell s, const Face& f, const char* clap, const char* tips) {
        in->old[static_cast<int>(s)] = f;
        in->spells[static_cast<int>(s)].clap = clap;
        in->tips[static_cast<int>(s)] = tips;
    };
    set(js::Spell::Urami, {"Chi-Homura", "\xE8\xA1\x80\xE7\x84\x94", "Chi-Homura", "A toggle: the blade burns, and your hits heal you"},
        "left forward", "tip in");
    set(js::Spell::Sumigakure, {"Kemuri", "\xE7\x85\x99", "Kemuri", "A smoke bomb at your feet"}, "right back", "tip back");
    set(js::Spell::Ikazuchi, {"Hachiman's Fury", "", "Hachiman", "A chain of dash-cuts through up to 3 enemies"},
        "both back; then both forward", "tip out, then back");
    set(js::Spell::Tsukumo, {"Spirit Dog", "", "Dog", "A dog fights on your side"}, "left back, right forward", "tip out, then in");
}

bool Neutral(const std::string& text) {
    std::string low = " ";
    for (const char c : text) low += c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    low += " ";
    for (const char* no : {" he ", " him ", " his ", " she ", " her ", "jin ", "ghost of", "tsushima", "legends"}) {
        if (low.find(no) != std::string::npos) return false;
    }
    return true;
}

std::string KeyOfView(const PageState& s) {
    return std::to_string(static_cast<int>(s.view)) + "/" + std::to_string(static_cast<int>(s.school)) + "/" +
           std::to_string(s.page) + "/" + s.node + "/" + std::to_string(static_cast<int>(s.from)) + "/" +
           std::to_string(s.way) + "/" + std::to_string(s.level) + "/" + std::string(1, s.hand ? s.hand : '-');
}

// Every view reached by clicking every row: the limits, the one-word buttons, the text, a way back.
void Walk(const std::string& what, const PageIn& in, int leastViews) {
    const mi::Metrics mm = mi::MenuMetrics();
    const int lineWidth = ig::kMapX0 - 16 - 40;
    std::set<std::string> seen;
    std::vector<PageState> todo = {PageState{}};
    while (!todo.empty()) {
        const PageState at = todo.back();
        todo.pop_back();
        if (!seen.insert(KeyOfView(at)).second) continue;
        const ig::PageContent p = Build(at, in);
        const std::string where = what + ": " + KeyOfView(at);
        Check(where + ": the title, the side column", p.title == "Jutsu" && p.side);
        Check(where + ": the lines fit", !p.lines.empty() && p.lines.size() <= static_cast<size_t>(ig::kMaxLines));
        Check(where + ": the rows fit", !p.rows.empty() && p.rows.size() <= static_cast<size_t>(ig::kSideRows));
        for (const std::string& line : p.lines) {
            Check(where + ": gender-neutral, no other name: " + line, Neutral(line));
            Check(where + ": not cut: " + line, mi::Width(mi::Face::Body, line, mm.lineMinCap) <= lineWidth);
        }
        bool back = at.view == View::Home;
        for (const ig::PageRow& r : p.rows) {
            Check(where + ": one word: " + r.label, ig::OneWord(r.label));
            const RowAsk a = ParseRow(r.id);
            Check(where + ": the row is understood: " + r.id, a.what != RowAsk::What::None);
            back = back || a.what == RowAsk::What::Back;
            PageState next = at;
            if (Go(&next, a, in)) todo.push_back(next);
        }
        Check(where + ": a way back", back);
    }
    Check(what + ": every view (" + std::to_string(seen.size()) + ")", static_cast<int>(seen.size()) >= leastViews);
}

const ig::PageRow* RowOf(const ig::PageContent& p, const std::string& id) {
    for (const ig::PageRow& r : p.rows) {
        if (r.id == id) return &r;
    }
    return nullptr;
}

// A row there, and lit or greyed as said.
bool Has(const ig::PageContent& p, const std::string& id, bool enabled) {
    const ig::PageRow* r = RowOf(p, id);
    return r && r->enabled == enabled;
}

bool Says(const ig::PageContent& p, const std::string& words) {
    for (const std::string& l : p.lines) {
        if (l.find(words) != std::string::npos) return true;
    }
    return false;
}

PageState OnNode(const char* id) {
    PageState st;
    st.view = View::Node;
    st.node = id;
    st.from = View::School;
    return st;
}

lo::Loadout OldSix() {
    lo::Loadout l;
    for (const char* id : {"ghost_host", "urami", "sumigakure", "ikazuchi", "tsukumo", "genjutsu"}) {
        js::Spell s = js::Spell::Count;
        if (js::SpellOfId(id, &s)) lo::Equip(&l, s, 6);
    }
    return l;
}

void TestPage() {
    const Settings s = On();
    const State fresh = With(0.0);
    State rich = With(12.34);
    rich.learned = {{"nukiashi", 2}, {"hara", 2}, {"zanshin", 1}, {"inori", 1}, {"mimi", 1}};
    lo::Loadout found = OldSix();
    lo::TakeOff(&found, js::Spell::Genjutsu);
    lo::Found(&found, js::Spell::Kanashibari, 6);
    for (const bool all : {false, true}) {
        Registry(all);
        const std::string build = all ? "every art built" : "today's build";
        Walk(build + ", a new player", Input(&fresh, s, lo::Default()), 30);
        Walk(build + ", learned much", Input(&rich, s, found), 30);
        Walk(build + ", all", Input(&rich, On("all"), found), 30);
        PageIn olds = Input(&rich, s, found);
        OldFaces(&olds);
        Walk(build + ", the old spells' faces", olds, 30);
        PageIn off = Input(&rich, s, lo::Loadout{});
        off.loadoutOn = false;
        off.calm = false;
        Walk(build + ", no loadout, in a fight", off, 30);
    }

    Registry(false);
    const lo::Loadout six = OldSix();
    const PageIn in = Input(&rich, s, six);
    ig::PageContent p = Build(PageState{}, in);
    Check("home: the four schools, the loadout, the respec",
          p.rows.size() == 6 && RowOf(p, "school:combat") && RowOf(p, "school:elements") && RowOf(p, "school:spirit") &&
              RowOf(p, "school:stealth") && RowOf(p, "loadout") && RowOf(p, "respec"));
    Check("home: the Tama", Says(p, "Tama 12 (the next at 34%)"));
    // Locked arts.
    for (const std::string id : {"gofu", "kagefumi"}) {
        p = Build(OnNode(id.c_str()), in);
        Check("later: said: " + id, Says(p, "coming later"));
        Check("later: Learn greyed, no Equip: " + id, Has(p, "learn:" + id, false) && !RowOf(p, "equip:" + id));
    }
    // An unbuilt art already in a slot (the first run's loadout before its code lands): taken off.
    p = Build(OnNode("gofu"), Input(&rich, s, lo::Default()));
    Check("later: Unequip when it is in a slot", Has(p, "unequip:gofu", true));
    // What can be learned, and not.
    p = Build(OnNode("kakure"), in);
    Check("learn: offered with its price", Says(p, "(1 Tama)") && Has(p, "learn:kakure", true));
    p = Build(OnNode("kakure"), Input(&fresh, s, six));
    Check("learn: greyed, and why", Says(p, "It costs 1 Tama") && Has(p, "learn:kakure", false));
    p = Build(OnNode("kuji"), in);
    Check("learn: the gate said", Says(p, "Tier 3: 6 Tama in Spirit first") && Has(p, "learn:kuji", false));
    p = Build(OnNode("hara"), in);
    Check("learn: nothing more to learn, no Learn", Says(p, "Every rank learned") && !RowOf(p, "learn:hara"));
    // What the Jutsu page did: equip and unequip, from a school or the Loadout view.
    p = BuildAll(OnNode("urami"), in);  // all its parts (More)
    Check("equip: Unequip, its slot, its signs",
          Has(p, "unequip:urami", true) && Says(p, "slot 2 of 6") &&
              Says(p, "Clap (both hands): ") && Says(p, "Seal (one fist): "));
    Check("equip: the stand-in said", Says(p, "For now: Chi-Homura's fire blade."));
    // With the old spells' names and signs given: the player reads what is cast, and what it becomes.
    PageIn olds = in;
    OldFaces(&olds);
    p = Build(OnNode("urami"), olds);
    Check("old: named as the player knows it", Says(p, "Chi-Homura") && Says(p, "Clap (both hands): left forward") &&
                                                   Says(p, "It becomes Urami") && Has(p, "unequip:urami", true));
    PageState olds1;
    olds1.view = View::Loadout;
    p = Build(olds1, olds);
    Check("old: in the loadout", Says(p, "2. Chi-Homura") && RowOf(p, "node:urami") && RowOf(p, "node:urami")->label == "Chi-Homura");
    js::Arts().Clear();
    js::Register({.id = "urami", .cast = CastNothing});
    p = Build(OnNode("urami"), olds);
    Check("old: gone once the art's own code is in", !Says(p, "Chi-Homura") && Says(p, "Urami"));
    Registry(false);
    lo::Loadout five = six;
    lo::TakeOff(&five, js::Spell::Urami);
    p = Build(OnNode("urami"), Input(&rich, s, five));
    Check("equip: Equip when there is a slot", Has(p, "equip:urami", true));
    lo::Loadout full = five;
    lo::Found(&full, js::Spell::Kanashibari, 6);
    p = Build(OnNode("urami"), Input(&rich, s, full));
    // Every slot full (the owner, 2026-12-17: "for some reason I can't equip Ghost Host"): Equip is
    // never greyed, it asks which one gives its place.
    Check("equip: with every slot full Equip asks which to replace",
          Has(p, "swap:urami", true) && RowOf(p, "swap:urami")->label == "Equip" && !RowOf(p, "equip:urami") &&
              Says(p, "Slots full: Equip replaces."));
    {
        const PageIn fullIn = Input(&rich, s, full);
        PageState at = OnNode("urami");
        at.from = View::School;
        at.fromPage = 1;
        Check("replace: the question", Go(&at, ParseRow("swap:urami"), fullIn) && at.view == View::Replace);
        const ig::PageContent q = Build(at, fullIn);
        bool words = true, known = true;
        int offered = 0;
        for (const ig::PageRow& r : q.rows) {
            words = words && ig::OneWord(r.label) && r.enabled;
            if (ParseRow(r.id).what != RowAsk::What::Replace) continue;
            js::Spell out = js::Spell::Count;
            known = known && SpellFor(*NodeOf(ParseRow(r.id).id), &out) && lo::SlotOf(full, out) == offered;
            ++offered;
        }
        Check("replace: every equipped jutsu is one tap, in slot order", offered == 6 && known);
        Check("replace: one word a button, Back last", words && q.rows.back().id == "back" && q.rows.size() <= ig::kSideRows);
        Check("replace: it says what it asks", Says(q, "Every slot is full (6 of 6).") && Says(q, "takes the place of:"));
        Check("replace: the page fits", q.lines.size() <= static_cast<size_t>(ig::kMaxLines));
        Check("replace: the secret by its name once found", Says(q, "Kanashibari") && RowOf(q, "replace:kanashibari"));
        PageState back = at;
        Check("replace: Back to the art, and its Back still the school's page",
              Go(&back, ParseRow("back"), fullIn) && back.view == View::Node && back.node == "urami" &&
                  Go(&back, ParseRow("back"), fullIn) && back.view == View::School && back.page == 1);
        // What the tap does (JutsuLoadout.h Replace).
        lo::Loadout after = full;
        const int slot = lo::SlotOf(after, js::Spell::GhostHost);
        Check("replace: the new one in the old one's slot, the rest as they were",
              lo::Replace(&after, js::Spell::GhostHost, js::Spell::Urami) == lo::Change::Equipped &&
                  lo::SlotOf(after, js::Spell::Urami) == slot && lo::SlotOf(after, js::Spell::GhostHost) < 0 &&
                  after.equipped.size() == full.equipped.size());
        Check("replace: then the page shows it equipped", Has(Build(at, Input(&rich, s, after)), "unequip:urami", true));
        // Nine slots (jutsu_loadout.txt): paged.
        lo::Loadout nine = full;
        for (const char* id : {"gofu", "hitodama", "onibi"}) {
            js::Spell one = js::Spell::Count;
            js::SpellOfId(id, &one);
            lo::Equip(&nine, one, 9);
        }
        PageIn nineIn = Input(&rich, s, nine);
        nineIn.slots = 9;
        const ig::PageContent n1 = Build(at, nineIn);
        PageState next = at;
        const bool went = Go(&next, ParseRow("next"), nineIn);
        const ig::PageContent n2 = Build(next, nineIn);
        Check("replace: nine slots on two pages", nine.equipped.size() == 9 && RowOf(n1, "next") && went &&
                                                      RowOf(n2, "replace:onibi") && n1.rows.size() <= ig::kSideRows);
    }
    PageState loadout;
    loadout.view = View::Loadout;
    p = Build(loadout, in);
    Check("loadout: every slot listed", Says(p, "1. Bunshin") && Says(p, "6. Genjutsu"));
    Check("loadout: ticked when equipped", RowOf(p, "node:urami") && RowOf(p, "node:urami")->ticked);
    Check("loadout: arts that are coming later are not offered", !RowOf(p, "node:gofu") && !RowOf(p, "node:onibi"));
    bool secret = false;
    for (PageState at = loadout; !secret && at.page < 3; ++at.page) {
        const ig::PageContent q = Build(at, in);
        secret = RowOf(q, "node:kanashibari") && RowOf(q, "node:kanashibari")->label == "???";
    }
    Check("loadout: the secret there, not named", secret);
    // The secret's sign is never shown.
    p = Build(OnNode("kanashibari"), Input(&rich, s, found));
    Check("secret: found, its sign not shown", Says(p, "the secret sign you found") && !Says(p, "left forward"));

    // The art's own signs (JutsuSigns.h, docs/JUTSU-SIGNS.md): Signs on the art, its view, Back.
    {
        namespace sg = js::signs;
        Registry(true);  // every art built (Gofu's II among them)
        PageIn six = Input(&rich, s, lo::Default());
        PageState at = OnNode("gofu");
        p = Build(at, six);
        Check("signs: the art offers Signs", Has(p, "signs:gofu", true));
        Check("signs: the secret does not", !RowOf(Build(OnNode("kanashibari"), Input(&rich, s, found)), "signs:kanashibari"));
        Check("signs: Signs opens its view", Go(&at, ParseRow("signs:gofu"), six) && at.view == View::Signs && at.node == "gofu");
        p = Build(at, six);
        Check("signs: the chains with their levels", Says(p, "Clap: I right forward,") && Says(p, "Seal: I back,") && Says(p, "Clap: palms together") && Says(p, "Seal: one fist"));
        Check("signs: rank II needed said", Says(p, "(rank II)"));
        Check("signs: Clap, Seal, Back; Reset greyed with no own chain", Has(p, "clap:gofu", true) && Has(p, "seal:gofu", true) &&
                                                                          Has(p, "reset:gofu", false) && Has(p, "back", true));
        Check("signs: the rows are one word", [&] {
            for (const ig::PageRow& r : p.rows) {
                if (!ig::OneWord(r.label)) return false;
            }
            return true;
        }());
        // An own chain whose first sign is another equipped art's: said; Reset lit; recording said.
        // (Tsukumo, the last slot, given Gofu's first: Gofu keeps it, Tsukumo's page says so.)
        six.book.own[static_cast<int>(js::Spell::Tsukumo)][0] = "R+90 L+90";
        six.recording = js::Spell::Tsukumo;
        six.recordingWay = sg::Way::Seal;
        Check("signs: the art that keeps its first sign says nothing", !Says(Build(at, six), "its first is"));
        PageState tk = at;
        tk.node = "tsukumo";
        p = Build(tk, six);
        Check("signs: a first sign taken is said",
              Says(p, "its first sign is Gofu's") || Says(p, std::string("its first sign is ") + js::ShownOf(js::Arts(), js::Spell::Gofu).name));
        Check("signs: Reset lit with an own chain", Has(p, "reset:tsukumo", true));
        Check("signs: the picker said", Says(BuildAll(tk, six), "pick each sign from a list"));
        // The picker (the owner, 2026-12-18): Clap opens it at sign I; a hand, then a way; Back steps back.
        {
            PageState pk = tk;
            Check("pick: Clap opens the picker", Go(&pk, ParseRow("clap:tsukumo"), six) && pk.view == View::Pick &&
                                                   pk.way == 0 && pk.level == 1 && pk.hand == 0);
            ig::PageContent pp = Build(pk, six);
            Check("pick: the hands, one word each", Has(pp, "hand:L", true) && Has(pp, "hand:R", true) &&
                                                       Has(pp, "hand:B", true) && Has(pp, "hand:T", true) && Says(pp, "Which hands"));
            Check("pick: a hand", Go(&pk, ParseRow("hand:R"), six) && pk.hand == 'R');
            pp = Build(pk, six);
            Check("pick: then the way", Has(pp, "dir:forward", true) && Has(pp, "dir:back", true) && Says(pp, "Forward: the fingertips"));
            Check("pick: Back to the hands", Go(&pk, ParseRow("back"), six) && pk.view == View::Pick && pk.hand == 0);
            Go(&pk, ParseRow("hand:B"), six);
            Check("pick: a way goes on to sign II", Go(&pk, ParseRow("dir:forward"), six) && pk.level == 2 && pk.hand == 0);
            Check("pick: Done back to the signs", Go(&pk, ParseRow("done"), six) && pk.view == View::Signs);
            PageState ps = tk;
            Check("pick: Seal opens its tips", Go(&ps, ParseRow("seal:tsukumo"), six) && ps.way == 1 &&
                                                   Has(Build(ps, six), "tip:in", true) && Has(Build(ps, six), "tip:out", true));
            Check("pick: no Clear at sign I", Has(Build(ps, six), "clear", false));
        }
        // A long page: whole lines, More for the rest, the name again on the next part, round to the first.
        {
            const ig::PageContent all = BuildAll(tk, six);
            bool cut = false;
            for (const std::string& l : all.lines) cut = cut || l.find("...") != std::string::npos;
            Check("more: no line cut short", !cut);
            if (all.lines.size() > static_cast<size_t>(ig::kMaxLines)) {
                PageState two = tk;
                Check("more: More on a long page", Has(Build(two, six), "more", true));
                Check("more: More goes on", Go(&two, ParseRow("more"), six) && two.text == 1);
                const ig::PageContent second = Build(two, six);
                Check("more: the name again, then the rest", !second.lines.empty() && second.lines[0] == all.lines[0]);
                Check("more: any other press starts at the first", Go(&two, ParseRow("back"), six) && two.text == 0);
            }
        }
        Check("signs: the lines fit", p.lines.size() <= static_cast<size_t>(ig::kMaxLines));
        Check("signs: Back to the art", Go(&at, ParseRow("back"), six) && at.view == View::Node && at.node == "gofu");
        // Two hands only: Seal greyed.
        PageState sh = OnNode("shijima");
        sh.view = View::Signs;
        const State all = rich;
        p = Build(sh, Input(&all, On("all"), lo::Default()));
        Check("signs: two hands only: Seal greyed", Has(p, "seal:shijima", false) && Says(p, "Seal: none; this one needs both hands."));
    }
    // The ranks are bought in order (II needs I, III needs II): Learn offers only the next one.
    {
        State st = With(100.0);
        const Node* n = NodeOf("urami");
        const int was = RankOf(st, s, *n);
        const Offer o = NextOf(st, s, *n);
        Check("ranks in order: the next offered is the one after the rank held", o.rank == was + 1);
    }
}

double Loud(const std::vector<float>& b, float from, float to) {
    double sum = 0.0;
    for (int i = jutsusynth::Samples(from); i < jutsusynth::Samples(to) && i < static_cast<int>(b.size()); ++i) {
        sum += static_cast<double>(b[static_cast<size_t>(i)]) * b[static_cast<size_t>(i)];
    }
    return std::sqrt(sum / (static_cast<double>(to - from) * jutsusynth::kRate));
}

void TestChime() {
    const std::vector<float> b = skillsynth::Learned();
    const float peak = jutsusynth::Peak(b);
    Check("chime: its length", static_cast<int>(b.size()) == jutsusynth::Samples(skillsynth::kLearnedS));
    Check("chime: heard, not clipping", peak > 0.3f && peak <= jutsusynth::kMostPeak);
    Check("chime: from silence to silence", std::fabs(b.front()) < 0.01f && std::fabs(b.back()) < 1e-4f);
    bool finite = true;
    for (const float v : b) finite = finite && std::isfinite(v);
    Check("chime: sound samples", finite && skillsynth::Learned() == b);
    std::printf("chime: loudness %.3f %.3f %.3f %.3f\n", Loud(b, 0.16f, 0.29f), Loud(b, 0.3f, 0.45f), Loud(b, 0.46f, 0.6f), Loud(b, 1.3f, 1.5f));
    Check("chime: the third bell as full as the first, then it rings off",
          Loud(b, 0.46f, 0.6f) > 0.7 * Loud(b, 0.16f, 0.29f) && Loud(b, 0.46f, 0.6f) > 3.0 * Loud(b, 1.3f, 1.5f));
}

// --- The pictures --------------------------------------------------------------------------------

void Dump(const std::string& dir, const std::string& name, const PageState& st, const PageIn& in, size_t lit) {
    const std::vector<std::string> pages(std::begin(ig::kPageNames), std::end(ig::kPageNames));
    ig::Machine m;
    m.Open(pages);
    for (size_t i = 0; i < pages.size(); ++i) {
        if (pages[i] == ig::kPageSkills) m.ShowPage(static_cast<int>(i));
    }
    m.SetContent(Build(st, in));
    ig::Hand hands[2];
    const std::vector<ig::Button> buttons = m.Buttons();
    if (lit < buttons.size()) {
        const ig::Button& b = buttons[lit];
        hands[1].onPanel = true;
        hands[1].u = (static_cast<float>(b.x0) + 0.72f * static_cast<float>(b.x1 - b.x0)) / static_cast<float>(ig::kWidth);
        hands[1].v = 0.5f * static_cast<float>(b.y0 + b.y1) / static_cast<float>(ig::kHeight);
        ig::Input input;
        input.hand[1] = hands[1];
        m.Update(input);
    }
    debugpanel::Canvas c(ig::kWidth, ig::kHeight, false);
    ig::Draw(&c, m, hands, true);
    FILE* f = std::fopen((dir + "\\" + name + ".rgba").c_str(), "wb");
    if (!f) {
        std::printf("could not write %s\n", name.c_str());
        return;
    }
    std::fprintf(f, "%d %d\n", c.width, c.height);
    std::fwrite(c.pixels.data(), 4, c.pixels.size(), f);
    std::fclose(f);
}

int Preview(const std::string& dir) {
    // This build: every art's own code but the four stealth arts that come later.
    js::Arts().Clear();
    for (const char* id : {"gofu", "hitodama", "urami", "onibi", "ikazuchi", "tsukumo", "sumigakure", "ghost_host",
                           "genjutsu", "kanashibari", "guide"}) {
        js::Register({.id = id, .cast = CastNothing});
    }
    const Settings s = On();
    State st = With(3.42);
    st.learned = {{"nukiashi", 1}, {"hara", 1}, {"mimi", 1}};
    const PageIn in = Input(&st, s, OldSix());
    PageState view;
    Dump(dir, "skills", view, in, 0);
    view.view = View::School;
    view.school = School::Combat;
    Dump(dir, "skills-combat", view, in, 1);
    view.school = School::Spirit;
    Dump(dir, "skills-spirit", view, in, 0);
    view.school = School::Stealth;
    Dump(dir, "skills-stealth", view, in, 5);
    Dump(dir, "skills-art", OnNode("urami"), in, 1);
    Dump(dir, "skills-learn", OnNode("hara"), in, 0);
    Dump(dir, "skills-later", OnNode("kagefumi"), in, 1);
    PageState replace = OnNode("gofu");
    replace.view = View::Replace;
    Dump(dir, "skills-replace", replace, in, 1);
    view = PageState{};
    view.view = View::Loadout;
    Dump(dir, "skills-loadout", view, in, 1);
    view.view = View::Respec;
    Dump(dir, "skills-respec", view, in, 0);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    debugpanel::wideglyphs::Install();
    if (argc > 2 && std::string(argv[1]) == "--preview") return Preview(argv[2]);
    if (argc > 2 && std::string(argv[1]) == "--write-wav") {
        const std::string wav = jutsusynth::Wav(skillsynth::Learned());
        std::ofstream(argv[2], std::ios::binary).write(wav.data(), static_cast<std::streamsize>(wav.size()));
        return 0;
    }
    const fs::path dir = fs::temp_directory_path() / ("tsv_skill_tree_" + std::to_string(GetCurrentProcessId()));
    fs::create_directories(dir);
    TestTable();
    TestFromTheStart();
    TestLearn();
    TestNotBuilt();
    TestDeeds();
    TestBanner();
    TestSwitch();
    TestWords();
    TestSave(dir);
    TestClassGift();
    TestPage();
    TestChime();
    std::error_code ec;
    fs::remove_all(dir, ec);
    std::printf("skill tree: self-test %s checks=%d failures=%d\n", g_failures ? "FAILED" : "PASSED", g_checks,
                g_failures);
    return g_failures ? 1 : 0;
}
