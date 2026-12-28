// Offline checks for talking to the people of a freed village (src/game/Dialogue.h, DialogueLines.h,
// InGameMenuTalk.h; docs/DIALOGUE.md): the words' limits and tone, the graph walked at random until
// every node and every line has been met, no dead end, nothing offered that cannot be paid for, a raid
// or a loss in the middle of a talk (with a payment out or not), the prices, the memory, the page.
// And in play (DialoguePlay.h), with a small game of its own: dialogue.txt, who stands where and is looked
// at, the facts from the book, a request handed over and paid once, a load, a raid or a loss in the middle.
//
//   build\bin\dialogue_selftest.exe
//   build\bin\dialogue_selftest.exe --talk [n]    prints n made-up talks, to read the words
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/ShippedDefaults.h"
#include "game/Dialogue.h"
#include "game/DialoguePlay.h"
#include "game/InGameMenuPanel.h"
#include "game/InGameMenuTalk.h"
#include "game/MenuArt.h"
#include "game/Morale.h"
#include "game/Mushin.h"

using namespace tsv::dialogue;
namespace ec = tsv::economy;
namespace ig = tsv::ingamemenu;

namespace {

int g_checks = 0, g_failures = 0;
std::map<std::string, int> g_said;  // a broken rule prints a few times, not twenty thousand

void Check(const std::string& name, bool ok) {
    ++g_checks;
    if (ok) return;
    ++g_failures;
    if (++g_said[name] <= 2) std::printf("  FAIL: %s\n", name.c_str());
}

// A small fixed-seed generator: the same walk every run.
struct Dice {
    uint64_t s = 0x1274;
    uint64_t Next() { return s = ec::Mix(s); }
    int Below(int n) { return static_cast<int>(Next() % static_cast<uint64_t>(n)); }
    bool Chance(int percent) { return Below(100) < percent; }
};

constexpr Role kRoles[] = {Role::Headman, Role::Recruiter, Role::Smith, Role::Trader};

Facts Village(Role role, Phase phase) {
    Facts f;
    f.nowMs = 10ull * ec::kHourMs;
    f.village = 0x1111;
    f.name = "Azamo";
    f.role = role;
    f.phase = phase;
    f.plan.trade = ec::Trade::Rice;
    FillEconomy(&f, ec::kHourMs, f.plan, 0, 0.0f);
    f.purse.have[static_cast<int>(Material::Supplies)] = 340;
    f.purse.have[static_cast<int>(Material::Bamboo)] = 6;
    f.purse.have[static_cast<int>(Material::Steel)] = 3;
    f.party = 0;
    f.food = 25;
    return f;
}

// How the village's people are, over what Village() says of it.
void People(Facts* f, int morale, int larder, int fighters = 0, uint64_t stockMs = ec::kHourMs) {
    tsv::morale::Folk folk;
    folk.moraleMs = static_cast<int64_t>(morale) * static_cast<int64_t>(ec::kHourMs);
    folk.larderMs = static_cast<int64_t>(larder) * static_cast<int64_t>(ec::kHourMs);
    folk.fighters = fighters;
    tsv::morale::Sight s;
    s.phase = f->phase;
    s.restore = f->phase == Phase::Thriving ? 3 : f->phase == Phase::Restored ? 2 : 0;
    s.stockMs = stockMs;
    s.ratePermille = ec::RatePermille(f->phase, 0);
    s.trade = f->plan.trade;
    s.on = f->plan.on;
    FillFolk(f, folk, s, f->food);
}

void Near(Facts* f, int held, int fort = 0) {
    f->heldNear = held;
    f->nearName = "Farmstead";
    f->nearId = 0x2222;
    f->nearDir = "north-east";
    f->nearM = 926;
    f->nearFort = fort;
}

const Answer* Find(const View& v, const std::string& id) {
    for (const Answer& a : v.answers) {
        if (a.id == id) return &a;
    }
    return nullptr;
}

Result Ok(const Cost& got = Cost{}) {
    Result r;
    r.ok = true;
    r.got = got;
    return r;
}
Result No(const char* why) {
    Result r;
    r.why = why;
    return r;
}

// --- The words ---------------------------------------------------------------------------------------

std::vector<std::string> WordsOf(const std::string& text) {
    std::vector<std::string> out;
    std::string w;
    for (const char c : text + " ") {
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '\'') {
            w += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        } else if (!w.empty()) {
            out.push_back(w);
            w.clear();
        }
    }
    return out;
}

void Words() {
    // The longest values the tokens can take, so a line that fits now fits with any village.
    Facts longest = Village(Role::Headman, Phase::Thriving);
    longest.name = longest.nearName = longest.trial = "Mmmmmmmm Mmmmmmmm Mmmmmm";
    longest.nearDir = "north-west";
    longest.nearM = 1200;
    longest.heldNear = longest.raids = longest.fallen = 12;
    longest.daysFree = 12;
    longest.plan.trade = ec::Trade::Weavers;
    longest.region = Region::Kamiagata;
    // Who the player is, nobody says; what 1274 did not have, nobody mentions.
    const std::set<std::string> never = {"lord",   "lady",    "sir",       "master", "mistress", "hero",  "heroine", "brother",
                                         "sister", "jin",     "sakai",     "ghost",  "samurai",  "warrior", "swordsman",
                                         "potato", "potatoes", "tobacco",  "cotton", "tea",      "gun",   "guns",    "minute",
                                         "minutes", "week",   "weeks",     "clock",  "okay",     "ok",    "temple",  "clan",
                                         "buddha", "shogun",  "ninja",     "drawer", "counter"};
    const std::set<std::string> person = {"he", "she", "his", "her", "hers", "him"};
    std::set<std::string> seen;
    for (const Line& l : kLines) {
        const std::string raw = l.text;
        const std::string text = Expand(l.text, longest, Person{});
        const std::vector<std::string> rows = Rows(text, ig::kSpeechCols);
        bool fits = rows.size() <= ig::kSpeechRows;
        for (const std::string& r : rows) fits = fits && r.size() <= ig::kSpeechCols;
        Check("words: three rows at most, with the longest names: " + raw, fits);
        Check("words: every token known: " + raw, text.find('?') == std::string::npos || raw.find('?') != std::string::npos);
        Check("words: no brace left: " + raw, text.find('{') == std::string::npos && text.find('}') == std::string::npos);
        bool ascii = true;
        for (const char c : raw) ascii = ascii && c >= 32 && c < 127;
        Check("words: plain letters: " + raw, ascii);
        Check("words: once in the table: " + raw, seen.insert(raw).second);
        Check("words: ends a sentence, and nobody shouts: " + raw,
              !raw.empty() && (raw.back() == '.' || raw.back() == '?') && raw.find('!') == std::string::npos);
        for (const std::string& w : WordsOf(raw)) {
            Check("words: \"" + w + "\" is not for them: " + raw, !never.count(w));
            // He and she only of someone else, in the one line that has such a person.
            Check("words: \"" + w + "\" may be read as the player: " + raw,
                  !person.count(w) || raw.find("An old man walked in") == 0);
        }
        Check("words: somebody says it: " + raw, (l.roles & kAny) != 0 && l.slot != Slot::Count);
        Check("words: need and bar do not fight: " + raw, (l.need & l.bar) == 0);
        const auto has = [&](const char* a, const char* b) { return raw.find(a) != std::string::npos || raw.find(b) != std::string::npos; };
        Check("words: a held place is named only when known: " + raw,
              !(has("{near}", "{Near}") || has("{dir}", "{far}")) || (l.need & kNear) || l.slot == Slot::Marked);
        Check("words: raids counted only when there were some: " + raw, !has("{raids}", "{Raids}") || (l.need & kRaidMany));
        Check("words: days only when known: " + raw, !has("{days}", "{Days}") || (l.need & kDays));
        Check("words: held places counted only when many: " + raw, !has("{held}", "{Held}") || (l.need & kHeldMany));
        Check("words: the fallen counted only when many: " + raw, !has("{fallen}", "{Fallen}") || (l.need & kFallenMany));
        Check("words: the trial named only when open: " + raw, !has("{trial}", "{Trial}") || (l.need & kTrial));
    }
    Facts f = Village(Role::Headman, Phase::Freed);
    f.raids = 2;
    f.daysFree = 3;
    Check("words: filled in", Expand("{Raids} raids in {days}. The {works} still stands.", f, Person{}) ==
                                  "Two raids in three days. The mill still stands.");
    f.daysFree = 1;
    Check("words: one day", Expand("{days}", f, Person{}) == "one day");
    Check("words: past twelve, digits", NumberWord(13) == "13" && NumberWord(12) == "twelve");
    Check("words: a long name is cut at a word", ShortName("The Old Fishing Village of the North") == "The Old Fishing Village");
    std::string wide;
    for (int i = 0; i < 13; ++i) wide += "\xC5\x8C";  // a letter of two bytes
    Check("words: a name is never cut inside a letter", ShortName(wide).size() == 24 && ShortName("x" + wide).size() == 23);
}

// --- The table of answers ------------------------------------------------------------------------------

void Table() {
    for (int i = 0; i < kNodes; ++i) Check("graph: the node rows are in order", static_cast<int>(kNodeRows[i].node) == i);
    for (const AnswerRow& r : kAnswers) {
        Check(std::string("graph: one word: ") + r.label, ig::OneWord(r.label) && !std::strchr(r.label, ' '));
        Check(std::string("graph: a picture: ") + r.icon, tsv::menuart::Has(r.icon));
        Check("graph: nothing leaves the end", r.from != Node::End);
    }
    for (const Good& g : kGoods) Check(std::string("goods: one word: ") + g.word, ig::OneWord(g.word) && !std::strchr(g.word, ' '));
    for (int m = 0; m < tsv::gear::kMaterials; ++m) {
        Check("goods: every material has a picture", tsv::menuart::Has(MaterialPicture(static_cast<Material>(m))));
    }
    for (const Role r : kRoles) Check("page: every role has a picture", tsv::menuart::Has(RolePicture(r)));
    // From every node of every role the end is reached without paying for anything.
    for (const Role role : kRoles) {
        const uint8_t bit = tsv::villages::RoleBit(role);
        for (int n = 0; n < static_cast<int>(Node::End); ++n) {
            std::set<int> at = {n};
            for (int step = 0; step < kNodes; ++step) {
                for (const AnswerRow& r : kAnswers) {
                    if ((r.roles & bit) && r.ask == Ask::None && at.count(static_cast<int>(r.from))) at.insert(static_cast<int>(r.next));
                }
            }
            Check("graph: the end is reached from everywhere without paying", at.count(static_cast<int>(Node::End)) != 0);
        }
    }
}

// --- The page, for any view --------------------------------------------------------------------------------

void PageHolds(const View& v, const Facts& f) {
    const std::string at = RowOf(v.node).name;
    const ig::PageContent p = Page(v, f);
    Check("page: at most four answers", v.answers.size() <= static_cast<size_t>(kMostAnswers) && p.rows.size() + 1 >= v.answers.size() &&
                                              p.rows.size() <= v.answers.size());
    Check("page: the speech is there", !p.speech.empty() && p.speech.size() <= ig::kSpeechRows);
    for (const ig::PageRow& r : p.rows) {
        Check("page: one word a button: " + r.label, ig::OneWord(r.label) && r.label.find(' ') == std::string::npos);
        Check("page: a picture a button: " + r.icon, tsv::menuart::Has(r.icon));
    }
    const ig::GridPlan plan = ig::PlanOf(p, tsv::menuart::Has(p.art));
    Check("page: the hero is drawn", plan.hero);
    Check("page: what changes hands is drawn: " + at, p.grid.empty() || plan.grid);
    Check("page: every line is shown: " + at, plan.shown.size() + 1 == p.lines.size());
    for (const ig::GridCell& g : p.grid) Check("page: a picture a cell: " + g.icon, tsv::menuart::Has(g.icon));
    for (size_t i = 1; i < p.lines.size(); ++i) {
        Check("page: a line has words, and not too many: " + p.lines[i], !p.lines[i].empty() && p.lines[i].size() <= 56);
        Check("page: a picture a line: " + p.lines[i], i < p.lineIcons.size() && tsv::menuart::Has(p.lineIcons[i]));
    }
    std::string all = p.title + " " + p.artCaption + " " + p.artSub;
    for (const std::string& l : p.lines) all += " " + l;
    for (const std::string& w : WordsOf(all)) Check("page: gender-neutral: " + w, w != "he" && w != "she" && w != "his" && w != "her" && w != "jin");
}

// --- A long random walk: villages change under the talks ----------------------------------------------------

Facts Random(Dice& d, int often = 0) {  // `often`: the village half the talks are in
    static const char* kNames[] = {"Azamo", "Komatsu Forge", "Farmstead", "Mmmmmmmm Mmmmmmmm Mmmmmm Mmmm", ""};
    static const char* kDirs[] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west", ""};
    static const Phase kOpen[] = {Phase::Freed, Phase::Restored, Phase::Thriving};
    Facts f;
    f.nowMs = static_cast<uint64_t>(d.Below(100)) * 1800000ull + 1;
    f.village = 0x1000 + static_cast<uint64_t>(d.Chance(50) ? d.Below(14) : often);
    f.name = kNames[d.Below(5)];
    f.role = kRoles[d.Below(4)];
    if (d.Chance(20)) f.tag = "east";
    f.phase = kOpen[d.Below(3)];
    f.region = static_cast<Region>(d.Below(3));
    f.chapter = 1 + d.Below(4);
    f.regionFree = d.Chance(30);
    f.plan.trade = static_cast<ec::Trade>(d.Below(ec::kTradeCount));
    f.plan.on = d.Chance(90);
    FillEconomy(&f, static_cast<uint64_t>(d.Below(6)) * ec::kHourMs * 3 / 4, f.plan, d.Below(3), d.Chance(30) ? 0.25f : 0.0f);
    for (int m = 0; m < tsv::gear::kMaterials; ++m) f.purse.have[m] = d.Chance(30) ? 0 : d.Below(m == 0 ? 400 : 12);
    f.food = d.Chance(30) ? 0 : d.Below(40);
    if (d.Chance(85)) {
        People(&f, d.Below(101), d.Chance(50) ? 0 : d.Below(21), d.Below(5), static_cast<uint64_t>(d.Below(4)) * ec::kHourMs / 3);
        if (d.Chance(30)) f.needs.of[static_cast<int>(tsv::morale::Need::Water)] = tsv::morale::State::Missing;
    }
    f.raids = d.Below(5) - 1;
    f.timesLost = d.Chance(20) ? 1 : 0;
    f.daysFree = d.Below(6) - 1;
    f.heldNear = d.Below(5) - 1;
    if (d.Chance(80)) {
        f.nearName = kNames[d.Below(4)];
        f.nearId = 0x2000;
        f.nearDir = kDirs[d.Below(9)];
        f.nearM = d.Below(3000);
        f.nearFort = d.Below(4);
        f.nearMarked = d.Chance(30);
    }
    f.party = d.Below(6) - 1;
    f.fallen = d.Below(4);
    f.warband = d.Chance(20);
    f.trialOpen = d.Chance(40);
    f.trialId = 0x3000;
    f.trial = d.Chance(90) ? "Kaneda" : "";
    f.night = d.Below(3) - 1;
    return f;
}

void Pay(Facts* f, const Request& r) {  // the game side's half, for a request it carries out
    for (int m = 0; m < tsv::gear::kMaterials; ++m) {
        f->purse.have[m] += r.get.n[m] - r.pay.n[m];
        Check("walk: no count below none", f->purse.have[m] >= 0);
    }
    if (r.ask == Ask::Collect) {
        f->waiting = Cost{};
        f->waitingFood = 0;
        f->food += r.foodGet;
    }
    f->food -= r.food;
    Check("walk: no Food below none", f->food >= 0);
    if (r.ask == Ask::Hire) {
        ++f->party;
        ++f->fighters;
        if (f->hiresLeft > 0) --f->hiresLeft;
    }
    if (r.ask == Ask::Feed) {
        Check("walk: something is given", r.food > 0);
        f->needs.of[static_cast<int>(tsv::morale::Need::Food)] = tsv::morale::State::Met;
        f->feedLot = 0;
        f->feedWhy = "their larder is full";
    }
    if (r.ask == Ask::MarkCamp && r.place == f->nearId) f->nearMarked = true;
    if (r.ask == Ask::MarkCamp && r.place == f->trialId) f->trialMarked = true;
}

void Walk() {
    Dice d;
    Memory memory;
    std::set<std::pair<int, int>> met;  // role, node
    std::set<int> asked;                // role * 16 + ask
    std::set<uint64_t> linesSaid;
    int talks = 0, refused = 0, cut = 0;
    for (int i = 0; i < 16000; ++i) {
        Facts f = Random(d, i / 397 % 14);
        if (i == 8000) memory = Memory{};
        Conversation c;
        if (!c.Open(f, &memory)) {
            Check("walk: only a role not open yet refuses", !RoleOpens(f.role, f.phase));
            ++refused;
            continue;
        }
        Check("walk: an open role answers", RoleOpens(f.role, f.phase));
        ++talks;
        const auto look = [&] {
            const View& v = c.view();
            met.insert({static_cast<int>(f.role), static_cast<int>(v.node)});
            Check(std::string("walk: something is said: ") + RowOf(v.node).name, !v.text.empty());
            if (v.ended) return;
            bool leave = false;
            for (const Answer& a : v.answers) {
                leave = leave || a.next == Node::End || (a.enabled && a.id == "back");
                Check("walk: a greyed answer says why", a.enabled == a.why.empty());
                if (a.enabled && a.request.ask != Ask::None) {
                    Check("walk: what is offered can be paid: " + a.id, c.facts().purse.Covers(a.request.pay) && a.request.food <= c.facts().food);
                    Check("walk: and the game side would accept it: " + a.id, Refusal(a.request, c.facts()).empty());
                }
            }
            Check(std::string("walk: a way out: ") + RowOf(v.node).name, leave);
            PageHolds(v, c.facts());
        };
        look();
        for (int step = 0; step < 14 && c.open(); ++step) {
            if (d.Chance(4)) {  // the war comes
                f.phase = d.Chance(50) ? Phase::UnderThreat : d.Chance(50) ? Phase::Retaken : Phase::Freed;
                c.Update(f);
                ++cut;
                look();
                if (f.phase == Phase::UnderThreat) Check("walk: a raid cuts in", c.view().node == Node::Raid);
                if (f.phase == Phase::Retaken) Check("walk: a loss cuts in", c.view().node == Node::Lost);
            } else if (f.phase == Phase::UnderThreat && d.Chance(30)) {
                f.phase = Phase::Thriving;
                c.Update(f);
                look();
                Check("walk: held: the talk starts over", c.view().node == Node::Root);
            }
            const View v = c.view();
            const Answer a = v.answers[static_cast<size_t>(d.Below(static_cast<int>(v.answers.size())))];
            if (a.id == "leave" && step < 6 && d.Chance(80)) continue;
            Request r;
            const bool ok = c.Choose(a.id, &r);
            Check("walk: a greyed answer does nothing", ok == a.enabled);
            if (!ok) continue;
            if (r.ask == Ask::None) {
                look();
                continue;
            }
            asked.insert(static_cast<int>(f.role) * 16 + static_cast<int>(r.ask));
            Request second;
            Check("walk: nothing else is taken while it is out", !c.Choose(a.id, &second) && second.ask == Ask::None);
            Result res = d.Chance(85) ? Ok(r.get) : No("the book is busy");
            res.food = r.ask == Ask::Feed ? r.food : r.foodGet;
            if (res.ok) Pay(&f, r);
            c.Update(f);
            Check("walk: the result is heard", c.Resolve(r.seq, res));
            Check("walk: and only once", !c.Resolve(r.seq, res));
            Check("walk: done or failed", res.ok == (c.view().node != Node::Failed));
            look();
        }
        for (const Said& s : memory.said) linesSaid.insert(s.line);
    }
    // The same person again and again in one phase, as a player who lives there meets them: what the
    // walk above meets too seldom to hear out.
    for (int at = 0; at < 14 * 4 * 3; ++at) {
        Memory own;
        for (int visit = 0; visit < 90; ++visit) {
            Facts f = Random(d);
            f.village = 0x1000 + static_cast<uint64_t>(at % 14);
            f.role = kRoles[at / 14 % 4];
            f.phase = static_cast<Phase>(static_cast<int>(Phase::Freed) + at / 56);
            Conversation c;
            if (!c.Open(f, &own)) break;
            Request r;
            if (c.Choose("folk", &r)) c.Choose("back", &r);
            c.Choose("leave", &r);
        }
        for (const Said& s : own.said) linesSaid.insert(s.line);
    }
    std::printf("walk: %d talks (%d not open yet, %d cut into)\n", talks, refused, cut);
    // Every node of every role that has it, and no other.
    const std::map<Role, std::vector<Node>> want = {
        {Role::Headman, {Node::Root, Node::Paid, Node::Fed, Node::News, Node::Marked, Node::Folk, Node::Failed, Node::Raid, Node::Lost, Node::End}},
        {Role::Recruiter,
         {Node::Root, Node::Hired, Node::Trial, Node::Marked, Node::Folk, Node::Failed, Node::Raid, Node::Lost, Node::Shut, Node::End}},
        {Role::Smith, {Node::Root, Node::Folk, Node::Failed, Node::Raid, Node::Lost, Node::Shut, Node::End}},
        {Role::Trader,
         {Node::Root, Node::Buy, Node::Bought, Node::Swap, Node::SwapFor, Node::Swapped, Node::Folk, Node::Failed, Node::Raid, Node::Lost,
          Node::Shut, Node::End}},
    };
    size_t count = 0;
    for (const auto& [role, nodes] : want) {
        for (const Node n : nodes) {
            ++count;
            Check(std::string("walk: reached: ") + tsv::villages::RoleWord(role) + " " + RowOf(n).name,
                  met.count({static_cast<int>(role), static_cast<int>(n)}) != 0);
        }
    }
    Check("walk: and no other", met.size() == count);
    Check("walk: every request asked for", asked.size() == 4 + 2 + 1 + 1);  // Collect Feed News Mark, Hire Mark, OpenSmith, Trade
    int unsaid = 0;
    for (const Line& l : kLines) {
        const bool said = linesSaid.count(HashText(l.text)) != 0;
        unsaid += said ? 0 : 1;
        Check(std::string("walk: this line is never said: ") + l.text, said);
    }
    std::printf("words: %d lines, %d never said in the walk\n", kLineCount, unsaid);
}

// --- No repeats while something else is true -------------------------------------------------------------------

void Repeats() {
    Dice d;
    int least = 99;
    for (int trial = 0; trial < 300; ++trial) {
        const Facts f = Random(d);
        const uint8_t bit = tsv::villages::RoleBit(f.role);
        Person before;
        before.visits = d.Below(2);
        const Bits now = BitsOf(f, before);
        for (int s = 0; s < kSlots; ++s) {
            std::vector<uint64_t> could;
            for (const Line& l : kLines) {
                if (l.slot == static_cast<Slot>(s) && (l.roles & bit) && !(l.need & ~now) && !(l.bar & now)) could.push_back(HashText(l.text));
            }
            if (could.empty()) continue;
            if (static_cast<Slot>(s) == Slot::Greet && RoleOpens(f.role, f.phase)) least = std::min(least, static_cast<int>(could.size()));
            Memory m;
            std::map<uint64_t, int> last;
            for (int visit = 1; visit <= 40; ++visit) {
                ++m.talks;
                const Line* l = PickLine(m, static_cast<Slot>(s), bit, now, 7, visit);
                Check("repeats: a true line is always found", l != nullptr);
                if (!l) break;
                const uint64_t id = HashText(l->text);
                if (last.count(id) && visit - last[id] < kSamePersonTalks) {
                    bool all = true;
                    for (const uint64_t other : could) all = all && last.count(other) && visit - last[other] < kSamePersonTalks;
                    Check("repeats: only when all that is true was said lately", all);
                }
                last[id] = visit;
                m.Say(id, 7, visit);
            }
            // News stays first while it is news; without it everything true gets its turn.
            if (could.size() <= 34 && !(now & (kRaidNew | kFallenNew))) Check("repeats: everything true gets its turn", last.size() == could.size());
        }
    }
    std::printf("greetings: at least %d true at any time\n", least);
    Check("greetings: enough that six talks never repeat one", least >= kSamePersonTalks);

    // Fourteen villages in the same state do not greet alike, and one ridden to after another does not
    // open with the words just heard there.
    std::set<std::string> openings;
    Memory shared;
    std::vector<std::string> run;
    for (uint64_t id = 1; id <= 14; ++id) {
        Facts f = Village(Role::Headman, Phase::Freed);
        f.village = id * 0x9E3779B9ull;
        const auto met = [&](Memory* m) {
            Person* p = m->Of(SpeakerKey(f));
            p->visits = 3;
            p->lastMs = f.nowMs - ec::kHourMs;
        };
        Memory own;
        met(&own);
        Conversation c;
        c.Open(f, &own);
        openings.insert(c.view().text);
        met(&shared);
        Conversation e;
        e.Open(f, &shared);
        for (size_t k = run.size() < 3 ? 0 : run.size() - 3; k < run.size(); ++k) {
            Check("villages: not the words of the last three", run[k] != e.view().text);
        }
        run.push_back(e.view().text);
    }
    std::printf("villages: %zu different openings among 14 in the same state\n", openings.size());
    Check("villages: they do not sound alike", openings.size() >= 5);
    // The same village in three phases never says the same.
    std::set<std::string> phases;
    for (const Phase p : {Phase::Freed, Phase::Restored, Phase::Thriving}) {
        const Facts f = Village(Role::Headman, p);
        Memory m;
        m.Of(SpeakerKey(f))->visits = 1;
        m.Of(SpeakerKey(f))->lastMs = f.nowMs - ec::kHourMs;
        Conversation c;
        c.Open(f, &m);
        phases.insert(c.view().text);
    }
    Check("villages: each phase has its own words", phases.size() == 3);
}

// --- News: what happened since --------------------------------------------------------------------------------------

void News() {
    Memory m;
    Facts f = Village(Role::Headman, Phase::Freed);
    f.raids = 0;
    Conversation c;
    c.Open(f, &m);
    const std::string first = c.view().text;
    bool intro = false;
    for (const Line& l : kLines) intro = intro || ((l.need & kFirst) && Expand(l.text, f, Person{}) == first);
    Check("news: the first talk is an introduction", intro);
    f.raids = 2;
    f.daysFree = 3;
    f.nowMs += ec::kHourMs;
    c.Open(f, &m);
    Check("news: raids beaten since are what they open with", c.view().text == "Two raids in three days. The mill still stands.");
    const auto ofRaids = [&] { return c.view().text.find("aid") != std::string::npos; };
    f.nowMs += ec::kHourMs;
    c.Open(f, &m);
    Check("news: told once", !ofRaids());
    f.raids = -1;
    f.nowMs += ec::kHourMs;
    c.Open(f, &m);
    f.raids = 2;
    f.nowMs += ec::kHourMs;
    c.Open(f, &m);
    Check("news: a count not read once does not make old raids new", !ofRaids());
    Facts r = Village(Role::Recruiter, Phase::Restored);
    r.fallen = 1;
    c.Open(r, &m);
    r.fallen = 3;
    r.nowMs += ec::kHourMs;
    c.Open(r, &m);
    Check("news: the fallen are spoken of first", c.view().text.find("Two did not come back") == 0 || c.view().text.find("I heard.") == 0);
}

// --- The talks, answer by answer ----------------------------------------------------------------------------------------

void Collect() {
    Memory m;
    Facts f = Village(Role::Headman, Phase::Freed);
    Near(&f, 2, 2);
    Conversation c;
    Check("collect: open", c.Open(f, &m) && c.view().node == Node::Root && c.view().voice == Voice::Greeting);
    Request r, none;
    Check("collect: chosen", c.Choose("collect", &r) && r.ask == Ask::Collect && r.village == f.village && r.seq == 1);
    Check("collect: it says what is waiting", r.get[Material::Supplies] == f.waiting[Material::Supplies] && r.pay.Empty());
    Check("collect: the answers wait", c.view().waiting && !c.Choose("news", &none) && !c.Choose("collect", &none));
    bool held = true;
    for (const ig::PageRow& row : Page(c.view(), f).rows) held = held && !row.enabled && row.id != "leave";
    Check("collect: no answer is lit meanwhile", held);
    Cost got;
    got[Material::Supplies] = 45;
    f.waiting = Cost{};
    c.Update(f);
    Check("collect: another number is not ours", !c.Resolve(9, Ok(got)));
    Check("collect: paid", c.Resolve(r.seq, Ok(got)) && c.view().node == Node::Paid && c.view().got[Material::Supplies] == 45);
    c.Choose("back", &r);
    const Answer* again = Find(c.view(), "collect");
    Check("collect: no second greeting", [&] {
        for (const Line& l : kLines) {
            if (l.slot == Slot::Else && c.view().text == l.text) return true;
        }
        return false;
    }());
    Check("collect: nothing left: greyed, and why", again && !again->enabled && again->why == "nothing waiting yet" && !c.Choose("collect", &r));
    // News asks for a fresh look at the map first; Mark goes with the place it named.
    Check("news: asked", c.Choose("news", &r) && r.ask == Ask::News);
    c.Resolve(r.seq, Ok());
    Check("news: Mark is offered", c.view().node == Node::News && Find(c.view(), "mark"));
    Check("mark: the nearest place", c.Choose("mark", &r) && r.ask == Ask::MarkCamp && r.place == f.nearId);
    f.nearMarked = true;
    c.Update(f);
    c.Resolve(r.seq, Ok());
    Check("mark: marked", c.view().node == Node::Marked);
    c.Choose("back", &r);
    c.Choose("news", &r);
    c.Resolve(r.seq, Ok());
    Check("mark: not offered twice", c.view().node == Node::News && !Find(c.view(), "mark"));
    Check("leave: ends", c.Choose("leave", &r) && c.view().ended && !c.view().text.empty() && c.view().voice == Voice::Goodbye);
    Check("leave: nothing more", !c.Choose("back", &r) && !c.Update(f) && !c.open());
    // What the build cannot do is not offered at all.
    f.can = AskBit(Ask::Collect);
    c.Open(f, &m);
    Check("can: no News in a build without it", !Find(c.view(), "news") && Find(c.view(), "collect"));
    f.role = Role::Trader;
    f.phase = Phase::Thriving;
    c.Open(f, &m);
    Check("can: a trader without trade still talks", c.view().answers.size() == 2 && Find(c.view(), "folk") && Find(c.view(), "leave"));
    f = Village(Role::Headman, Phase::Freed);
    f.plan.on = false;
    FillEconomy(&f, ec::kHourMs, f.plan, 0, 0.0f);
    c.Open(f, &m);
    Check("off: a village out of the economy says so",
          Find(c.view(), "collect") && Find(c.view(), "collect")->why == "this village trades nothing now");
}

void HireAndTrial() {
    Memory m;
    Facts f = Village(Role::Recruiter, Phase::Restored);
    f.party = 3;
    Conversation c;
    c.Open(f, &m);
    Request r;
    Check("hire: what it takes: Food and nothing else", c.Choose("hire", &r) && r.ask == Ask::Hire && r.food == 10 && r.pay.Empty());
    Pay(&f, r);
    c.Update(f);
    c.Resolve(r.seq, Ok());
    Check("hire: hired", c.view().node == Node::Hired && f.party == 4);
    const Answer* more = Find(c.view(), "hire");
    Check("hire: as many as may follow", more && !more->enabled && more->why == "no one more will follow");
    f.party = 1;
    f.food = 6;
    c.Update(f);
    more = Find(c.view(), "hire");
    Check("hire: short, by how much", more && !more->enabled && more->why == "4 Food short");
    f.warband = true;
    Check("hire: the Warband's discount", HirePrice(f) == 8);
    f.warband = false;
    // By how the village is: loyal people ask less and more of them come; a worn one has one to give.
    f.food = 40;
    People(&f, 90, 20);
    Check("hire: loyal", HirePrice(f) == 6 && f.hiresLeft == 4);
    People(&f, 28, 20, 1);
    c.Update(f);
    more = Find(c.view(), "hire");
    Check("hire: worn, and its one is with you", HirePrice(f) == 12 && more && more->why == "nobody else is willing yet");
    People(&f, 90, 20, 4);
    c.Update(f);
    more = Find(c.view(), "hire");
    Check("hire: loyal, and all of them are", more && more->why == "everyone who can has gone");
    f.party = -1;
    c.Update(f);
    more = Find(c.view(), "hire");
    Check("hire: greyed until there are followers", more && !more->enabled && more->why == "nobody to send yet");
    f.party = 1;
    f.folk = false;
    c.Open(f, &m);
    Check("trial: not offered while closed", !Find(c.view(), "trial"));
    f.trialOpen = true;
    f.trialId = 0x3333;
    f.trial = "Kaneda";
    c.Update(f);
    Check("trial: offered once open", c.Choose("trial", &r) && r.ask == Ask::None && c.view().node == Node::Trial &&
                                          c.view().text.find("Kaneda") != std::string::npos);
    Check("trial: its fortress is marked", c.Choose("mark", &r) && r.ask == Ask::MarkCamp && r.place == 0x3333);
}

void FeedTalk() {
    Memory m;
    Facts f = Village(Role::Headman, Phase::Freed);
    f.plan.trade = ec::Trade::Mine;
    m.Of(SpeakerKey(f))->visits = 1;
    m.Of(SpeakerKey(f))->lastMs = f.nowMs - ec::kHourMs;
    People(&f, 40, 0);
    Conversation c;
    c.Open(f, &m);
    const auto needs = [](const std::string& text, Bits bit) {
        for (const Line& l : kLines) {
            if ((l.need & bit) && text == l.text) return true;
        }
        return false;
    };
    Check("feed: the hungry say so first", needs(c.view().text, kHungry));
    Request r;
    Check("feed: ten at most", c.Choose("feed", &r) && r.ask == Ask::Feed && r.food == 10 && Refusal(r, f).empty());
    Result res = Ok();
    res.food = r.food;
    f.food -= 10;
    People(&f, 40, 10);
    c.Update(f);
    Check("feed: given", c.Resolve(r.seq, res) && c.view().node == Node::Fed && c.view().gotFood == -10);
    const ig::PageContent p = Page(c.view(), f);
    Check("feed: the page shows it leave", p.grid.size() == 1 && p.grid[0].icon == "food" && p.grid[0].badge == "-10");
    Check("feed: how they are, a word and four needs", p.sideTitle == "Wary" && p.sideNotes.size() == 4 && p.sideNotes[0].text == "Food: plenty" &&
                                                          p.sideNotes[0].tone == 0 && ig::SideNotesFit(p));
    // Nothing carried: greyed while they need it, gone when they do not.
    f.food = 0;
    People(&f, 40, 0);
    c.Open(f, &m);
    Check("feed: greyed with nothing to give", Find(c.view(), "feed") && Find(c.view(), "feed")->why == "you carry no Food");
    People(&f, 40, 20);
    c.Update(f);
    Check("feed: not asked for by the fed", !Find(c.view(), "feed"));
    f.folk = false;
    f.food = 9;
    c.Update(f);
    Check("feed: not offered when nothing is known", !Find(c.view(), "feed"));
    // The fed and the hungry do not talk alike: no greeting of one state is ever said in the other.
    for (const Line& l : kLines) {
        for (const bool hungry : {false, true}) {
            Facts g = Village(Role::Recruiter, Phase::Restored);
            g.plan.trade = ec::Trade::Mine;
            People(&g, 40, hungry ? 0 : 20, hungry ? 3 : 0);
            const Bits now = BitsOf(g, Person{});
            Check("feed: hungry and fed are never both", !((now & kHungry) && (now & kFed)) && ((now & kHungry) != 0) == hungry);
            if (l.need & (hungry ? kFed : kHungry)) Check("feed: not said in the other state", (l.need & ~now) != 0);
        }
    }
    int about = 0;
    for (const Line& l : kLines) about += (l.need & (kHungry | kFed | kFoul | kRoofless | kBare | kWorn | kSteady | kLoyal | kTheirs | kNoneLeft)) != 0;
    std::printf("words: %d lines about how they live\n", about);
}

void SmithTalk() {
    Memory m;
    Facts f = Village(Role::Smith, Phase::Thriving);
    Conversation c;
    c.Open(f, &m);
    Request r;
    Check("smith: Forge asks for the smith's page", c.Choose("forge", &r) && r.ask == Ask::OpenSmith);
    Check("smith: and the talk ends when it opens", c.Resolve(r.seq, Ok()) && c.view().ended);
    c.Open(f, &m);
    c.Choose("forge", &r);
    c.Resolve(r.seq, No("the page is busy"));
    Check("smith: or says it did not", c.view().node == Node::Failed && c.view().note == "the page is busy");
}

void Trades() {
    // The trader is never cheaper by the piece than the village that makes it, and no trade gives
    // back more than it took.
    for (const Good& g : kGoods) {
        Check("prices: a tier and a chapter", g.tier >= 1 && g.tier <= 3 && g.chapter >= 1);
        if (g.lot <= 0) continue;
        for (const ec::TradeRow& t : ec::kTrades) {
            int own = 0;
            for (const ec::Line& l : t.lines) own += l.material == g.material ? l.perHour : 0;
            if (own) Check(std::string("prices: not under the village's own rate: ") + g.word, g.supplies * own >= t.lines[0].perHour * g.lot);
        }
        Check("prices: something is paid", g.supplies > 0);
    }
    Check("prices: no Gold for sale or swap", !GoodOf(Material::Gold) && !GoodOf(Material::Supplies));
    Check("prices: a swap always costs", Prices{}.swapGive > 1);
    std::set<int> steelTurns;
    for (int trade = 0; trade < ec::kTradeCount; ++trade) {
        for (int chapter = 1; chapter <= 4; ++chapter) {
            for (int turn = 0; turn < 12; ++turn) {
                Facts f = Village(Role::Trader, Phase::Thriving);
                f.plan.trade = static_cast<ec::Trade>(trade);
                f.chapter = chapter;
                f.nowMs = static_cast<uint64_t>(turn) * Prices{}.shelfMs;
                const std::vector<Material> shelf = ShelfOf(f);
                Check("shelf: three goods", shelf.size() == 3);
                for (const Material x : shelf) {
                    Check("shelf: nothing the village makes", !MadeHere(f, x));
                    Check("shelf: nothing ahead of the chapter", chapter > 1 || (x != Material::Silk && x != Material::Silver));
                    if (trade == 0 && chapter == 1 && x == Material::Steel) steelTurns.insert(turn);
                }
                f.nowMs += Prices{}.shelfMs - 1;
                Check("shelf: it holds for its time", ShelfOf(f) == shelf);
            }
        }
    }
    Check("shelf: steel is always there", steelTurns.size() == 12);
    Memory m;
    Facts f = Village(Role::Trader, Phase::Thriving);
    Conversation c;
    c.Open(f, &m);
    Request r;
    c.Choose("buy", &r);
    Check("buy: the shelf and Back", c.view().node == Node::Buy && c.view().answers.size() == 4);
    const Answer a = c.view().answers[0];
    f.nowMs += Prices{}.shelfMs * 3;
    c.Update(f);
    Check("buy: the shelf does not turn under a hand", c.view().answers[0].id == a.id);
    Check("buy: a trade asked", c.Choose(a.id, &r) && r.ask == Ask::Trade && r.pay[Material::Supplies] == GoodOf(a.material)->supplies &&
                                    r.get[a.material] == GoodOf(a.material)->lot);
    Pay(&f, r);
    c.Update(f);
    c.Resolve(r.seq, Ok());
    Check("buy: bought, and shown", c.view().node == Node::Bought && c.view().got[a.material] == GoodOf(a.material)->lot);
    c.Choose("back", &r);
    // Swap: three of one for one of its tier.
    for (int& n : f.purse.have) n = 0;
    c.Update(f);
    Check("swap: nothing to give: greyed", Find(c.view(), "swap") && Find(c.view(), "swap")->why == "three of one material needed");
    f.purse.have[static_cast<int>(Material::Yew)] = 4;
    f.purse.have[static_cast<int>(Material::Steel)] = 9;
    c.Update(f);
    c.Choose("swap", &r);
    Check("swap: steel has nothing to become in chapter 1", !Find(c.view(), "give:Steel") && Find(c.view(), "give:Yew"));
    c.Choose("give:Yew", &r);
    Check("swap: its own tier, only what is of use", c.view().node == Node::SwapFor && Find(c.view(), "for:Ore") && Find(c.view(), "for:Leather") &&
                                                         !Find(c.view(), "for:Wax") && !Find(c.view(), "for:Bamboo"));
    Check("swap: the page says what is given for what", Page(c.view(), f).grid[0].detail == "1 Ore for 3 Yew wood. You have 0.");
    Check("swap: three for one", c.Choose("for:Ore", &r) && r.pay[Material::Yew] == 3 && r.get[Material::Ore] == 1);
    Pay(&f, r);
    c.Update(f);
    c.Resolve(r.seq, Ok());
    Check("swap: done", c.view().node == Node::Swapped && f.purse.have[static_cast<int>(Material::Yew)] == 1);
    f.purse.have[static_cast<int>(Material::Yew)] = 6;
    c.Update(f);
    c.Choose("swap", &r);
    c.Choose("give:Yew", &r);
    c.Choose("back", &r);
    Check("swap: Back from the second choice goes to the first", c.view().node == Node::Swap);
}

// --- The war in the middle of a talk ---------------------------------------------------------------------------------------

void War() {
    Memory m;
    Facts f = Village(Role::Trader, Phase::Thriving);
    Conversation c;
    Request r;
    c.Open(f, &m);
    c.Choose("buy", &r);
    f.phase = Phase::UnderThreat;
    Check("raid: it cuts in", c.Update(f) && c.view().node == Node::Raid && c.view().answers.size() == 1 && c.view().answers[0].id == "leave");
    Check("raid: the shop is not there to press", !c.Choose("back", &r));
    Check("raid: once", !c.Update(f));
    f.phase = Phase::Thriving;
    f.raids = 1;
    Check("raid: beaten off, the talk starts over", c.Update(f) && c.view().node == Node::Root);
    Check("raid: and that is what they speak of", c.view().text.find("They knocked over one shelf") == 0);
    // The payment is out when the riders come: the game side asks Refusal again and does not pay.
    c.Choose("buy", &r);
    const std::string good = c.view().answers[0].id;
    c.Choose(good, &r);
    const Request out = r;
    Check("raid: pressed before it", out.ask == Ask::Trade && Refusal(out, f).empty());
    f.phase = Phase::UnderThreat;
    Check("raid: a payment not made yet is refused", Refusal(out, f) == "defend the village first");
    c.Update(f);
    Check("raid: the refusal is heard, the raid keeps the page",
          c.Resolve(out.seq, No("defend the village first")) && c.view().node == Node::Raid && c.view().got.Empty());
    // Or it was paid the moment before: what was handed over is shown, the raid still has the page.
    f.phase = Phase::Thriving;
    c.Update(f);
    c.Choose("buy", &r);
    c.Choose(good, &r);
    f.phase = Phase::UnderThreat;
    c.Update(f);
    Check("raid: a payment made is not lost", c.Resolve(r.seq, Ok()) && c.view().node == Node::Raid && !c.view().got.Empty());
    PageHolds(c.view(), c.facts());
    f.phase = Phase::Retaken;
    Check("lost: it cuts in", c.Update(f) && c.view().node == Node::Lost);
    Check("lost: nothing is bought from the Mongols", Refusal(out, f) == "the Mongols hold it");
    Check("lost: Leave ends it", c.Choose("leave", &r) && c.view().ended);
    Check("lost: nobody to talk to", !c.Open(f, &m));
    // A smith whose shops closed without a raid.
    f = Village(Role::Smith, Phase::Thriving);
    c.Open(f, &m);
    f.phase = Phase::Restored;
    Check("shut: the forge closes under the talk", c.Update(f) && c.view().node == Node::Shut);
    // A raid already on when they are walked up to.
    f.phase = Phase::UnderThreat;
    Check("raid: walked up to in the middle of one", c.Open(f, &m) && c.view().node == Node::Raid);
    // Moved away, or another village's facts: the talk is over.
    f = Village(Role::Headman, Phase::Freed);
    c.Open(f, &m);
    Facts other = f;
    other.village = 5;
    Check("away: the talk ends", c.Update(other) && c.view().ended);
    // The game side never answers.
    c.Open(f, &m);
    c.Choose("collect", &r);
    f.nowMs += kAnswerMs - 1;
    Check("silence: it waits", !c.Update(f) && c.view().waiting);
    f.nowMs += 1;
    Check("silence: then gives up and says so", c.Update(f) && c.view().node == Node::Failed && !c.view().note.empty() && !c.view().waiting);
    Check("silence: too late", !c.Resolve(r.seq, Ok()));
    for (const Phase p : {Phase::Held, Phase::DugIn2, Phase::Contested, Phase::Retaken}) {
        f.phase = p;
        for (const Role role : kRoles) {
            f.role = role;
            Check("held: nobody opens a shop for the Mongols", !c.Open(f, &m) && !c.open());
        }
    }
    Check("roles: the plan's order", RoleOpens(Role::Headman, Phase::Freed) && !RoleOpens(Role::Recruiter, Phase::Freed) &&
                                         RoleOpens(Role::Recruiter, Phase::Restored) && !RoleOpens(Role::Smith, Phase::Restored) &&
                                         !RoleOpens(Role::Trader, Phase::Restored) && RoleOpens(Role::Smith, Phase::Thriving));
}

// --- The memory, the numbers, the log, the menu -------------------------------------------------------------------------------

void MemoryFile() {
    Memory m;
    Facts f = Village(Role::Headman, Phase::Freed);
    f.raids = 1;
    Conversation c;
    for (int i = 0; i < 5; ++i) {
        f.nowMs += ec::kHourMs;
        c.Open(f, &m);
    }
    Memory back;
    Check("memory: read back", Memory::Load(m.Save(), &back) && back.Save() == m.Save() && back.talks == 5 && back.people.size() == 1);
    Memory a = m, b = back;
    f.nowMs += ec::kHourMs;
    c.Open(f, &a);
    const std::string next = c.view().text;
    c.Open(f, &b);
    Check("memory: a load goes on where the save stopped", c.view().text == next);
    Memory none;
    Check("memory: not this file", !Memory::Load("territory 3\n", &none) && none.talks == 0 && !Memory::Load("", &none));
    Check("memory: broken and unknown lines are skipped", Memory::Load("talk 1 4 9\nwho x\nlater 5\nsaid 1 2\nwho 7 1 0 0 5\n", &none) &&
                                                              none.people.size() == 1 && none.said.empty() && none.talks == 4);
    for (uint64_t k = 1; k < 3000; ++k) {
        ++m.talks;
        m.Of(k)->lastMs = k;
        m.Say(k, k, 1);
    }
    Check("memory: it stays small", m.said.size() <= kMostSaid && m.people.size() <= kMostPeople && m.Save().size() < 60000);
    Facts east = f, west = f;
    east.tag = "smith_east";
    west.tag = "smith_west";
    Check("memory: two smiths of one village are two people", SpeakerKey(east) != SpeakerKey(west) && SpeakerKey(east) != SpeakerKey(f));
}

void Numbers() {
    Facts f = Village(Role::Headman, Phase::Freed);
    uint64_t stock = ec::kHourMs;
    FillEconomy(&f, stock, f.plan, 0, 0.25f);
    const ec::Payout paid = ec::Collect(&stock, f.phase, f.plan, 0.25f, 10.0f);
    Check("economy: the page shows what Collect pays", paid.Paid() && paid.items[Material::Supplies] == f.waiting[Material::Supplies]);
    Check("economy: an hour's work at Freed is half", f.perHour[Material::Supplies] == 18);
    Check("economy: time to full", !f.full && f.minutesToFull == 60);  // the cap is 1.5 h of base stock; 1 h is there; x0.5
    FillEconomy(&f, 100 * ec::kHourMs, f.plan, 0, 0.0f);
    Check("economy: full", f.full && f.minutesToFull == 0);
    f.phase = Phase::UnderThreat;
    FillEconomy(&f, ec::kHourMs, f.plan, 0, 0.0f);
    Check("economy: a raid stops the work", !f.full && f.perHour.Empty() && f.minutesToFull == -1);
    const Facts h = Village(Role::Headman, Phase::Freed);
    Request r;
    r.ask = Ask::Collect;
    r.seq = 1;
    r.get[Material::Supplies] = 34;
    Check("log: a request", AskLine(h, "Collect", r) == "dialogue: headman of Azamo: \"Collect\" asked (#1 Collect): gives 34 Supplies");
    Check("log: its result", ResultLine(h, "Collect", r, Ok(r.get)) == "dialogue: headman of Azamo: \"Collect\" -> 34 Supplies (#1)");
    Check("log: refused", ResultLine(h, "Collect", r, No("defend it first")) == "dialogue: headman of Azamo: \"Collect\" -> REFUSED: defend it first (#1)");
}

void Menu() {
    std::vector<std::string> pages(std::begin(ig::kPageNames), std::end(ig::kPageNames));
    pages.push_back(ig::kPageTalk);
    ig::Machine m;
    m.Open(pages);
    Check("menu: the Talk page besides the seven", m.pages().size() == pages.size());
    int buttons = 0;
    bool talk = false;
    for (const ig::Button& b : m.Buttons()) {
        if (b.item != ig::Item::OpenPage) continue;
        ++buttons;
        talk = talk || m.pages()[static_cast<size_t>(b.index)] == ig::kPageTalk;
    }
    Check("menu: and no button for it", buttons == ig::kMaxPages && !talk);
    const int at = static_cast<int>(pages.size()) - 1;
    Check("menu: opened by name", m.ShowPage(at));
    const Facts f = Village(Role::Headman, Phase::Freed);
    Memory memory;
    Conversation c;
    c.Open(f, &memory);
    m.SetContent(Page(c.view(), c.facts()));
    Check("menu: the foot says Leave there", ig::Label(m.Buttons().back(), m) == "Leave" && tsv::menuart::Has(ig::ButtonIcon(m.Buttons().back(), m)));
    ig::Input in;
    m.Update(in);  // the buttons let go
    in.b = true;
    Check("menu: B leaves the menu, not to its first page", m.Update(in).action == ig::Action::Close);
    // A row pressed with A: the page's handler gets the answer's id.
    m.Open(pages);
    m.ShowPage(at);
    m.SetContent(Page(c.view(), c.facts()));
    in = ig::Input{};
    m.Update(in);
    in.a = true;
    const ig::Output out = m.Update(in);
    Check("menu: the first answer pressed", out.action == ig::Action::Row && out.rowId == "collect");
    // An ordinary page's Back still goes to the first page.
    m.Open(pages);
    m.ShowPage(1);
    in = ig::Input{};
    m.Update(in);
    in.b = true;
    Check("menu: other pages as before", m.Update(in).action == ig::Action::None && m.page() == ig::Page::Main);
}

// --- In play (DialoguePlay.h) ----------------------------------------------------------------------------------------------

namespace tt = tsv::territory;
namespace vl = tsv::villages;

constexpr uint64_t kAzamo = 0xA1, kCamp = 0xC1, kFar = 0xC2, kKomatsu = 0xA2;

tt::Place PlaceAt(uint64_t id, const char* name, tt::Kind kind, float x, float y, tt::State state) {
    tt::Place p;
    p.id = id;
    p.name = name;
    p.kind = kind;
    p.x = x;
    p.y = y;
    p.z = 100.0f;
    p.state = state;
    p.placed = true;
    return p;
}

// A game small enough to run here: the book, a purse, the Food and the people, and the game's thread's half of a
// request (DialogueGame.cpp CarryOut), by the same rules and in the same order.
struct SmallGame {
    tt::Book book;
    World w;
    vl::Table table;
    tsv::morale::Ledger folk;
    Session session;
    Stand stand;
    uint32_t load = 1;
    uint64_t tick = 100000;
    bool page = true;
    int paid = 0;  // payments made

    explicit SmallGame(Role role = Role::Headman, int restore = 0, uint64_t stockMs = ec::kHourMs) {
        tt::Place p = PlaceAt(kAzamo, "village Azamo 0x00000000000000A1", tt::Kind::Village, 1000.0f, 2000.0f, tt::State::Freed);
        p.restore = restore;
        p.stockMs = stockMs;
        book.Know(p);
        book.Know(PlaceAt(kCamp, "camp Farmstead 0x00000000000000C1", tt::Kind::Camp, 1000.0f, 92600.0f, tt::State::Occupied));
        book.Know(PlaceAt(kFar, "camp Roadblock 0x00000000000000C2", tt::Kind::Camp, 1000.0f, 902600.0f, tt::State::Occupied));
        w.table = &table;
        w.economyOn = w.purseKnown = w.folkKnown = w.smith = w.marksKnown = true;
        w.threatM = 1500.0f;
        folk.food = 25;
        folk.Of(kAzamo).larderMs = 0;
        stand = DefaultStand(Azamo(), role, {});
    }
    tt::Place Azamo() const {
        tt::Place p;
        book.Get(kAzamo, &p);
        return p;
    }
    Facts Now() {
        w.places = book.Snapshot();
        w.folk = folk.Of(kAzamo);
        w.food = folk.food;
        w.clockMs = session.clockMs();
        return FactsOf(stand, w);
    }
    bool Begin() { return session.Begin(Now(), stand, load, tick); }
    // One image of the game's thread. The request it carried out, if any, is in `*did`.
    End Image(float distM = 2.0f, bool fight = false, bool play = true, Result* did = nullptr) {
        tick += 25;
        session.Clock(tick, play);
        Request r;
        if (play && session.Take(load, &r)) {
            const Result res = CarryOut(r, distM);
            if (did) *did = res;
            session.Update(Now(), tick);
            session.Settle(r, res);
        } else {
            session.Update(Now(), tick);
        }
        Session::Now n;
        n.tick = tick;
        n.page = page;
        n.load = load;
        n.play = play;
        n.fight = fight;
        n.distM = distM;
        n.leaveM = LeaveM(stand, Switch{});
        return session.Watch(n);
    }
    Result CarryOut(const Request& r, float distM) {
        Result res;
        res.why = RefusedNow(r, Now(), distM, LeaveM(stand, Switch{}));
        if (!res.why.empty()) return res;
        if (r.ask == Ask::Collect) {
            const ec::VillagePlan plan = Now().plan;
            ec::Payout out;
            book.TakeStock(r.village, [&](const tt::Place& p, uint64_t* stock) { out = ec::Collect(stock, tt::PhaseOf(p), plan, 0.0f, 0.0f); });
            res.ok = out.Paid();
            if (out.refused) res.why = out.refused;
            tsv::forge::GiveTo(w.purse.have, out.items);
            folk.Give(out.food);
            res.got = out.items;
            res.food = out.food;
        } else if (r.ask == Ask::Trade) {
            const char* no = tsv::forge::Exchange(w.purse.have, r.pay, r.get);
            res.ok = no == nullptr;
            if (no) res.why = no;
        } else if (r.ask == Ask::Feed) {
            ec::Lot lot;
            lot.phase = tt::PhaseOf(Azamo());
            lot.plan = Now().plan;
            res.food = tsv::morale::Feed(&folk, r.village, lot.Seen());
            res.ok = res.food > 0;
        } else {
            res.ok = true;
        }
        if (res.ok) ++paid;
        return res;
    }
    int Supplies() const { return w.purse.have[static_cast<int>(Material::Supplies)]; }
};

void PlaySwitch() {
    const Switch none = ParseSwitch("", false), empty = ParseSwitch("", true);
    Check("switch: nothing without the file", !none.on);
    Check("switch: on with it", empty.on && empty.news && empty.bad == 0 && empty.stop > 0.0f);
    const Switch s = ParseSwitch("# off\non reach 2.5 centre 12\nFACING 60 no_news # off\nstop 0.02\n", true);
    Check("switch: its words", s.on && s.reachM == 2.5f && s.centreM == 12.0f && s.facingDeg == 60.0f && !s.news && s.stop == 0.02f && s.bad == 0);
    Check("switch: held to their range", ParseSwitch("reach 900 stop 0", true).reachM == 10.0f && ParseSwitch("stop 0", true).stop == 0.001f);
    const Switch bad = ParseSwitch("reach off\nstop", true);
    Check("switch: a number missing: the default, and the word after it still counts", bad.reachM == 3.0f && !bad.on && bad.bad == 2);
    Check("switch: unknown words are counted", ParseSwitch("tea on", true).bad == 1);
    Check("switch: the near stop is one the pause keeps", tsv::mushin::MenuPauseScale(empty.stop) == empty.stop);
    const char* shipped = nullptr;
    for (const auto& d : tsv::shipped::All()) {
        if (std::wcscmp(d.file, L"dialogue.txt") == 0) shipped = d.text;
    }
    Check("switch: shipped on", shipped && ParseSwitch(shipped, true).on && ParseSwitch(shipped, true).bad == 0);
}

void Stands() {
    SmallGame g;
    const tt::Place v = g.Azamo();
    const std::vector<Stand> plain = StandsOf(v, g.table, {});
    Check("stands: everyone has a place with nothing in villages.txt", plain.size() == 4 && plain[0].role == Role::Headman &&
                                                                           plain[0].from == From::Centre && plain[0].at[0] == v.x && plain[0].at[1] == v.y);
    bool apart = true;
    for (size_t i = 0; i < plain.size(); ++i) {
        for (size_t j = 0; j < i; ++j) apart = apart && FlatM(plain[i].at, plain[j].at) >= 5.0f;
    }
    Check("stands: a few steps apart, so a look tells them apart", apart);
    // The game's own smith, tailor and merchant, this village's only.
    const std::vector<GameVendor> game = {{kTailor, {1500, 2000, 100}}, {kSwordsmith, {4000, 2000, 100}}, {kSwordsmith, {3000, 2000, 100}},
                                          {kGeneralStore, {1000, 90000, 100}}};
    const std::vector<Stand> own = StandsOf(v, g.table, game);
    Check("stands: the smith at the nearest swordsmith", own[2].role == Role::Smith && own[2].from == From::Game && own[2].at[0] == 3000);
    Check("stands: a merchant 880 m off is another village's", own[3].role == Role::Trader && own[3].from == From::Centre);
    Check("stands: a tailor will do", StandsOf(v, g.table, {game[0]})[2].at[0] == 1500);
    // villages.txt first.
    const std::string id = vl::IdText(kAzamo);
    vl::Table t = vl::Parse("vendor " + id + " smith x=9 y=8 z=7 on\nvendor " + id + " smith x=19 y=8 z=7\nvendor " + id +
                            " smith x=29 y=8 z=7 tag=east\nvendor " + id + " trader off\nvendor " + id + " recruiter\nvendor " + id + " recruiter look=b\n");
    const std::vector<Stand> filed = StandsOf(v, t, game);
    Check("stands: its lines, each one person", filed.size() == 5 && filed[0].role == Role::Headman && filed[1].role == Role::Recruiter &&
                                                    filed[1].from == From::Centre && filed[2].from == From::File && filed[2].at[0] == 9 && filed[2].tag.empty() &&
                                                    filed[3].tag == "2" && filed[4].tag == "east");
    Check("stands: three smiths are three people", filed[2].Key() != filed[3].Key() && filed[3].Key() != filed[4].Key());
    t = vl::Parse("vendor " + id + " smith x=9 y=8 z=7 off\nvendor " + id + " smith x=19 y=8 z=7\n");
    Check("stands: one turned off, the other is who they were", StandsOf(v, t, {})[2].Key() == filed[3].Key());
    t = vl::Parse(id + " Azamo rice headman,smith on\n");
    Check("stands: the roles its line names", StandsOf(v, t, {}).size() == 2);
    t = vl::Parse(id + " Azamo rice none on\n");
    Check("stands: none", StandsOf(v, t, {}).empty());
    // Which village it is.
    std::vector<tt::Place> places = g.book.Snapshot();
    const float near1[3] = {1000, 20000, 0}, off[3] = {1000, 40000, 0}, spot[3] = {60000, 2000, 0};
    Check("here: within 250 m", VillageHere(places, g.table, near1) && VillageHere(places, g.table, near1)->id == kAzamo && !VillageHere(places, g.table, off));
    t = vl::Parse("vendor " + id + " trader x=60000 y=2100 z=0 on\n");
    Check("here: at a spot set far out", VillageHere(places, t, spot) && !VillageHere(places, g.table, spot));
}

void Reach() {
    SmallGame g(Role::Headman, 2);
    const tt::Place v = g.Azamo();
    const std::vector<Stand> stands = StandsOf(v, g.table, {});
    const Switch w;
    Look l;
    l.known = true;
    const auto at = [&](float x, float y, float yawDeg) {
        l.at[0] = v.x + x * 100.0f;
        l.at[1] = v.y + y * 100.0f;
        l.at[2] = v.z;
        l.yaw = yawDeg / 57.29578f;
        return PickStand(stands, v, l, w);
    };
    Pick p = at(-5, 0, 0);
    Check("reach: before the headman, looking at them", p.index == 0 && std::fabs(p.m - 5.0f) < 0.01f && p.offDeg < 1.0f);
    p = at(-5, 0, 180);
    Check("reach: the back turned: nobody, and the log knows why", p.index < 0 && p.unseen >= 0);
    Check("reach: too far", at(-9, 0, 0).index < 0 && at(-9, 0, 0).unseen < 0);
    Check("reach: on the very spot the look says nothing", at(-1, 0, 180).index == 0);
    p = at(2, 0, 0);
    Check("reach: the recruiter by looking the other way", p.index >= 0 && stands[static_cast<size_t>(p.index)].role == Role::Recruiter);
    Check("reach: the smith is not there before the village thrives", at(-9, 0, 0).index < 0);
    at(-5, 0, 180);
    l.known = false;
    Check("reach: no heading read: whoever is in reach", PickStand(stands, v, l, w).index == 0);
    // At the edge the prompt stays with who had it.
    l.known = true;
    at(-8.4f, 0, 0);
    Check("reach: the edge does not flicker", PickStand(stands, v, l, w).index < 0 && PickStand(stands, v, l, w, stands[0].Key()).index == 0);
    // A placed spot is an exact one: 3 m, on the same floor.
    const std::vector<Stand> placed = StandsOf(v, vl::Parse("vendor " + vl::IdText(kAzamo) + " headman x=1000 y=2000 z=100\n"), {});
    at(-5, 0, 0);
    Check("reach: a placed spot is spoken to from 3 m", PickStand(placed, v, l, w).index < 0);
    at(-2.5f, 0, 0);
    Check("reach: ... and there", PickStand(placed, v, l, w).index == 0);
    l.at[2] += 400.0f;
    Check("reach: not from the floor above", PickStand(placed, v, l, w).index < 0);
    // Who is there goes by the phase, a raid's by the phase behind it.
    tt::Place r = v;
    r.state = tt::State::Raided;
    at(-5, 0, 0);
    Check("reach: in a raid they still answer", PickStand(stands, r, l, w).index == 0 && There(Role::Recruiter, r) && !There(Role::Smith, r));
    r.state = tt::State::Lost;
    Check("reach: nobody in a lost village", PickStand(stands, r, l, w).index < 0);
    // The banner that says where the headman is.
    Way way;
    Check("way: on coming near, once", way.Due(1, 60, 8, 0) && !way.Due(1, 50, 8, 1000) && way.Due(2, 60, 8, 1000));
    Check("way: not from far, not when already there", !way.Due(3, 200, 8, 0) && !way.Due(4, 5, 8, 0));
    Check("way: again after a while", !way.Due(1, 60, 8, kWayAgainMs - 1) && way.Due(1, 60, 8, kWayAgainMs));
    Check("way: its words", WayText("Azamo", 41.0f, "north") == "Azamo: the headman is 40 m north. Walk up to talk");
    Check("prompt: its words", PromptText(Role::Headman, false) == "Headman: right trigger to talk" &&
                                   PromptText(Role::Trader, true) == "Trader: put your blade away to talk");
}

void PlayFacts() {
    SmallGame g(Role::Headman, 2);
    Facts f = g.Now();
    Check("facts: the village", f.name == "Azamo" && f.phase == Phase::Restored && f.village == kAzamo && f.role == Role::Headman);
    Check("facts: its stock is what Collect would pay", f.waiting[Material::Supplies] == 36 || f.waiting[Material::Supplies] == 30);
    Check("facts: the one held place that raids from here", f.heldNear == 1 && f.nearId == kCamp && f.nearName == "Farmstead" && f.nearDir == "north" &&
                                                                f.nearM == 906);
    Check("facts: nobody guesses", f.raids == -1 && f.daysFree == -1 && f.night == -1 && !f.trialOpen);
    Check("facts: no Mark for a place on no tale", !f.nearMarkable);
    g.w.marks = {{kCamp, 77, false}};
    Check("facts: Mark once there is one", g.Now().nearMarkable && !g.Now().nearMarked);
    g.w.marks[0].picked = true;
    Check("facts: marked already", g.Now().nearMarked);
    g.w.threatM = -1.0f;
    Check("facts: raids off: no news of them", g.Now().heldNear == -1);
    g.w.threatM = 1500.0f;
    Check("facts: hiring waits for the followers", g.Now().party == -1);
    g.w.gameName = "Azamo Bay";
    Check("facts: the game's own name", g.Now().name == "Azamo Bay");
    g.table = vl::Parse(vl::IdText(kAzamo) + " Fishers kamiagata silk off\n");
    f = g.Now();
    Check("facts: villages.txt's word on it", f.name == "Fishers" && f.region == Region::Kamiagata && !f.plan.on && f.waiting.Empty());
    g.table = vl::Table{};
    // What a build or a setting cannot do is not offered.
    g.w.purseKnown = false;
    f = g.Now();
    Check("facts: no gear, nothing to pay from", !(f.can & AskBit(Ask::Collect)) && !(f.can & AskBit(Ask::Trade)) && (f.can & AskBit(Ask::Hire)));
    g.w.purseKnown = true;
    g.w.economyOn = false;
    f = g.Now();
    Check("facts: no economy, no stock", !(f.can & AskBit(Ask::Collect)) && !(f.can & AskBit(Ask::Feed)) && !f.plan.on);
    g.w.economyOn = true;
    g.stand.village = 0x99;
    Check("facts: a village the book does not have", GateOf(g.Now()) == Gate::Lost && !g.Begin());
    // How they work shows in the numbers, as in the stock itself.
    SmallGame glad(Role::Headman, 2);
    const int usual = glad.Now().perHour[Material::Supplies];
    glad.folk.Of(kAzamo).moraleMs = 90ll * static_cast<int64_t>(ec::kHourMs);
    Check("facts: glad people make more, and the page says so", glad.Now().perHour[Material::Supplies] > usual);
}

void Desk() {
    // The whole of it: walk up, collect, and the next thing is bought with it.
    SmallGame g(Role::Headman, 2);
    Check("desk: begins", g.Begin() && g.session.on() && !g.Begin());
    const int had = g.Supplies(), waiting = g.Now().waiting[Material::Supplies];
    std::string said;
    Check("desk: collect pressed", g.session.Press("collect", g.tick, &said) && said.find("dialogue: headman of Azamo: \"Collect\" asked (#1 Collect): gives ") == 0);
    // Two presses in one frame, the same answer or another: one request.
    Check("desk: a second press in the same frame does nothing", !g.session.Press("collect", g.tick) && !g.session.Press("news", g.tick) && !g.session.Press("feed", g.tick));
    Result did;
    Check("desk: the next image pays", g.Image(2.0f, false, true, &did) == End::None && did.ok && g.paid == 1 && g.Supplies() == had + waiting);
    Check("desk: and says so on the page", g.session.view().node == Node::Paid && g.session.view().got[Material::Supplies] == waiting);
    for (int i = 0; i < 5; ++i) g.Image();
    Request r;
    Check("desk: once, however many images follow", g.paid == 1 && g.Azamo().stockMs == 0 && !g.session.Take(g.load, &r));
    Check("desk: nothing is waiting now", g.session.Press("back", g.tick) && Find(g.session.view(), "collect") && !Find(g.session.view(), "collect")->enabled &&
                                              !g.session.Press("collect", g.tick));
    Check("desk: Food given", g.session.Press("feed", g.tick) && g.Image(2.0f, false, true, &did) == End::None && did.ok && did.food == 10 &&
                                  g.session.view().node == Node::Fed && g.session.facts().food == g.folk.food);
    // The page goes: a moment's grace, then it is over, with a farewell.
    g.page = false;
    Check("desk: a slow frame does not end it", g.Image() == End::None);
    End e = End::None;
    for (int i = 0; i < 60 && e == End::None; ++i) e = g.Image();
    Check("desk: left", e == End::Left && !g.session.Stop(e).empty() && !g.session.on());
    Check("desk: nothing is pressed after it", !g.session.Press("news", g.tick) && g.Image() == End::None);
    // Pressed, and the page closed at once: it was asked for, so it is paid (the game side tells it by a banner).
    SmallGame quick(Role::Headman, 2);
    quick.Begin();
    quick.Image();
    quick.session.Press("collect", quick.tick);
    quick.page = false;
    quick.Image();
    Check("desk: a press just before leaving is carried out", quick.paid == 1);
    // The page never came up.
    SmallGame shut;
    shut.page = false;
    shut.Begin();
    e = End::None;
    for (int i = 0; i < 400 && e == End::None; ++i) e = shut.Image();
    Check("desk: a page that never opens", e == End::NeverShown && shut.session.Stop(e).empty());
}

void Shortage() {
    // Not enough of a good: greyed; and when it went between the press and the payment, nothing changes hands.
    SmallGame g(Role::Trader, 3);
    g.table = vl::Parse(vl::IdText(kAzamo) + " Azamo rice\n");  // (a forge village would not sell its own Steel)
    g.w.purse.have[static_cast<int>(Material::Supplies)] = 20;
    g.Begin();
    g.Image();
    g.session.Press("buy", g.tick);
    const Answer* steel = Find(g.session.view(), "buy:Steel");
    Check("short: Steel for 20 can be had with 20", steel && steel->enabled);
    Check("short: pressed", g.session.Press("buy:Steel", g.tick));
    g.w.purse.have[static_cast<int>(Material::Supplies)] = 19;  // spent elsewhere meanwhile
    Result did;
    g.Image(2.0f, false, true, &did);
    Check("short: refused at the payment", !did.ok && did.why == "1 Supplies short" && g.paid == 0 && g.Supplies() == 19 &&
                                               g.w.purse.have[static_cast<int>(Material::Steel)] == 0);
    Check("short: and the page says so", g.session.view().node == Node::Failed && g.session.view().note == "1 Supplies short");
    g.session.Press("back", g.tick);
    g.session.Press("buy", g.tick);
    steel = Find(g.session.view(), "buy:Steel");
    Check("short: greyed now", steel && !steel->enabled && !g.session.Press("buy:Steel", g.tick));
    // The exchange itself, both or neither.
    int stock[tsv::gear::kMaterials] = {};
    Cost pay, get;
    pay[Material::Supplies] = 20;
    pay[Material::Bamboo] = 1;
    get[Material::Steel] = 2;
    stock[static_cast<int>(Material::Supplies)] = 50;
    Check("exchange: one of two missing: neither taken", tsv::forge::Exchange(stock, pay, get) && stock[static_cast<int>(Material::Supplies)] == 50 &&
                                                             stock[static_cast<int>(Material::Steel)] == 0);
    stock[static_cast<int>(Material::Bamboo)] = 1;
    stock[static_cast<int>(Material::Steel)] = tsv::gear::kMostStock - 1;
    Check("exchange: no room: nothing is paid for goods that would be lost", tsv::forge::Exchange(stock, pay, get) && stock[static_cast<int>(Material::Bamboo)] == 1);
    stock[static_cast<int>(Material::Steel)] = 0;
    Check("exchange: done", !tsv::forge::Exchange(stock, pay, get) && stock[static_cast<int>(Material::Supplies)] == 30 &&
                                stock[static_cast<int>(Material::Bamboo)] == 0 && stock[static_cast<int>(Material::Steel)] == 2);
}

// A purse like the game's own counts: it can be full, it may not know a kind, and it may move a part of what
// is asked before it says no.
struct Bank {
    tsv::forge::Purse has;
    int most = 999;
    int never = -1;        // a material it refuses
    bool refusePay = false;
    bool stuck = false;    // nothing can be taken out again
    int gifts = 0, takes = 0;
    bool Read(tsv::forge::Purse* out) const {
        *out = has;
        return true;
    }
    bool Give(const Cost& c) {
        ++gifts;
        bool all = true;
        for (int m = 0; m < tsv::gear::kMaterials; ++m) {
            if (c.n[m] <= 0) continue;
            if (m == never) {
                all = false;
                continue;
            }
            const int to = has.have[m] + c.n[m];
            all = all && to <= most;
            has.have[m] = to < most ? to : most;
        }
        return all;
    }
    bool Take(const Cost& c) {
        ++takes;
        if (stuck || (refusePay && takes == 1)) return false;
        return tsv::forge::PayFrom(has.have, c);
    }
};

void Refusals() {
    namespace fg = tsv::forge;
    constexpr int kSup = static_cast<int>(Material::Supplies), kSteel = static_cast<int>(Material::Steel), kOre = static_cast<int>(Material::Ore);
    Cost pay, get;
    pay[Material::Supplies] = 20;
    get[Material::Steel] = 2;
    const auto trade = [&](Bank* b) {
        return fg::TradeThrough(pay, get, [&](fg::Purse* p) { return b->Read(p); }, [&](const Cost& c) { return b->Give(c); },
                                [&](const Cost& c) { return b->Take(c); });
    };
    const auto gift = [&](Bank* b, const Cost& c) {
        return fg::GiveThrough(c, [&](fg::Purse* p) { return b->Read(p); }, [&](const Cost& x) { return b->Give(x); },
                               [&](const Cost& x) { return b->Take(x); });
    };
    Bank b;
    b.has.have[kSup] = 50;
    Check("bank: a trade", !trade(&b).why && b.has.have[kSup] == 30 && b.has.have[kSteel] == 2);
    Check("bank: too little: it is not even asked", trade(&(b = Bank{})).why && b.gifts == 0 && b.takes == 0);
    // A kind the player never had: nothing is taken for it.
    b = Bank{};
    b.has.have[kSup] = 50;
    b.never = kSteel;
    fg::Moved m = trade(&b);
    Check("bank: a kind never had: refused, and nothing was ever taken", m.why && m.back && b.takes == 0 && b.has.have[kSup] == 50 && b.has.have[kSteel] == 0);
    // Full but for one: the one that went in comes out again.
    b = Bank{};
    b.has.have[kSup] = 50;
    b.has.have[kSteel] = 998;
    m = trade(&b);
    Check("bank: half a gift is taken back, the payment never made", m.why && m.back && b.has.have[kSup] == 50 && b.has.have[kSteel] == 998);
    // The payment refused after the goods came.
    b = Bank{};
    b.has.have[kSup] = 50;
    b.refusePay = true;
    m = trade(&b);
    Check("bank: no payment, no goods", m.why && m.back && b.has.have[kSup] == 50 && b.has.have[kSteel] == 0);
    b = Bank{};
    b.has.have[kSup] = 50;
    b.stuck = true;
    m = trade(&b);
    Check("bank: what cannot be put back is said", m.why && !m.back);
    // A village's stock of two kinds, one refused: none of it stays, so the stock it goes back to is not paid twice.
    Cost stock;
    stock[Material::Supplies] = 30;
    stock[Material::Ore] = 3;
    b = Bank{};
    b.never = kOre;
    m = gift(&b, stock);
    Check("bank: a stock is paid whole or not at all", m.why && m.back && b.has.have[kSup] == 0 && b.has.have[kOre] == 0);
    b.never = -1;
    Check("bank: and whole the next time", !gift(&b, stock).why && b.has.have[kSup] == 30 && b.has.have[kOre] == 3);
}

void WarInPlay() {
    // A raid between the press and the payment.
    SmallGame g(Role::Headman, 2);
    g.Begin();
    g.Image();
    g.session.Press("collect", g.tick);
    g.book.Move(kAzamo, tt::State::Raided, "raid warned", 0);
    Result did;
    End e = g.Image(2.0f, false, true, &did);
    Check("raid in mid-talk: nothing is paid", !did.ok && did.why == "defend the village first" && g.paid == 0 && g.Azamo().stockMs == ec::kHourMs);
    Check("raid in mid-talk: it has the page", e == End::None && g.session.view().node == Node::Raid && !g.session.Press("back", g.tick));
    for (int i = 0; i < 1000 && e == End::None; ++i) e = g.Image();
    Check("raid in mid-talk: the page goes by itself, the raid does not wait", e == End::War && g.session.Stop(e).empty());
    Check("raid: walked up to in the middle of one", g.Begin() && g.session.view().node == Node::Raid);
    g.session.Stop(End::Left);
    // Beaten off while they talk: the talk goes on.
    SmallGame b(Role::Headman, 2);
    b.Begin();
    b.book.Move(kAzamo, tt::State::Raided, "raid warned", 0);
    b.Image();
    b.book.Move(kAzamo, tt::State::Freed, "raid beaten", 0);
    e = End::None;
    for (int i = 0; i < 1000 && e == End::None; ++i) e = b.Image();
    Check("raid beaten: the talk goes on", e == End::None && b.session.view().node == Node::Root);
    // The village lost with the page open and a payment out.
    b.session.Press("collect", b.tick);
    b.book.Move(kAzamo, tt::State::Raided, "raid warned", 0);
    b.book.Move(kAzamo, tt::State::Lost, "raid lost", 0);
    e = b.Image(2.0f, false, true, &did);
    Check("lost under the page: nothing is paid", !did.ok && did.why == "the Mongols hold it" && b.paid == 0 && b.session.view().node == Node::Lost);
    for (int i = 0; i < 1000 && e == End::None; ++i) e = b.Image();
    Check("lost under the page: over", e == End::War);
    b.session.Stop(e);
    Check("lost: nobody to talk to", !b.Begin());
    // A fight, a walk away, a cutscene.
    SmallGame f(Role::Headman, 2);
    f.Begin();
    f.Image();
    Check("ends: a fight", f.Image(2.0f, true) == End::Fight);
    Check("ends: away from them", f.Image(30.0f) == End::Walked && f.Image(11.0f) == End::None);
    Check("ends: a cutscene", f.Image(2.0f, false, false) == End::Cutscene);
    f.session.Press("collect", f.tick);
    f.Image(30.0f, false, true, &did);
    Check("ends: nothing is paid from afar", !did.ok && f.paid == 0);
}

void LoadInMidTalk() {
    SmallGame g(Role::Headman, 2);
    g.Begin();
    g.Image();
    const std::string saved = g.session.Save();  // the game writes the slot in mid-talk
    g.session.Press("collect", g.tick);
    // The game is loaded before the next image: its book, and no memory beside it.
    Check("load: a memory of its own", g.session.Load(nullptr) && !g.session.on());
    const std::string clean = g.session.Save();
    g.load = 2;
    Request r;
    Check("load: what was asked is not paid in the other game", !g.session.Take(2, &r) && !g.session.Take(1, &r) && g.Image() == End::None && g.paid == 0);
    g.session.Update(g.Now(), g.tick);
    g.session.Settle(r, Ok());
    Check("load: nothing of the old talk gets into the new memory", g.session.memory().people.empty() && g.session.memory().talks == 0);
    // (The image above ran the clock: that is this game's own time.)
    Check("load: a new memory is an empty one", clean.find("talk 1 0 0\n") == 0);
    // The book not ready yet, or another load's, with the talk still up: over, and the request stays unpaid.
    SmallGame h(Role::Headman, 2);
    h.Begin();
    h.session.Press("collect", h.tick);
    h.load = 0;
    Check("load: the book is not in", h.Image() == End::Load && h.paid == 0 && h.session.Stop(End::Load).empty());
    h.load = 1;
    h.Begin();
    h.session.Press("collect", h.tick);
    h.load = 2;
    Check("load: another load's book", h.Image() == End::Load && h.paid == 0);
    // Both ways: back to the save made in mid-talk, on to a newer one, and back again.
    Session s;
    Check("load: read back", s.Load(&saved) && s.Save() == saved && s.memory().talks == 1);
    SmallGame n(Role::Headman, 2);
    for (int i = 0; i < 3; ++i) {
        n.Begin();
        n.Image();
        n.session.Stop(End::Left);
    }
    const std::string newer = n.session.Save();
    Check("load: the newer save", s.Load(&newer) && s.memory().talks == 3 && s.clockMs() == n.session.clockMs());
    Check("load: and the older one again", s.Load(&saved) && s.memory().talks == 1 && s.memory().people[0].visits == 1);
    const std::string junk = "territory 3\n";
    Check("load: a file that is none", !s.Load(&junk) && s.memory().talks == 0);
    // The clock is play time only, and goes on from the save.
    Session c;
    c.Clock(1000, true);
    c.Clock(1100, true);
    c.Clock(1200, false);
    c.Clock(90000, true);
    c.Clock(90100, true);
    Check("clock: play only", c.clockMs() == 200);
    const std::string at = c.Save();
    Session d;
    d.Load(&at);
    d.Clock(5, true);
    d.Clock(55, true);
    Check("clock: goes on from the save", d.clockMs() == 250);
}

void Silence() {
    // The game's thread stands still: the request is taken back by the page, and cannot be paid afterwards.
    SmallGame g(Role::Headman, 2);
    g.Begin();
    g.Image();
    g.session.Press("collect", g.tick);
    Check("silence: not yet", !g.session.GiveUp(g.tick + kAnswerMs - 1));
    Check("silence: taken back", g.session.GiveUp(g.tick + kAnswerMs) && g.session.view().node == Node::Failed && !g.session.view().note.empty());
    Request r;
    Check("silence: and not paid when the game wakes", !g.session.Take(g.load, &r) && g.Image() == End::None && g.paid == 0 && g.Azamo().stockMs == ec::kHourMs);
    // An answer that comes back when its talk is over and the next one has asked its own first thing.
    SmallGame h(Role::Headman, 2);
    h.w.marks = {{kCamp, 77, false}};
    h.Begin();
    h.Image();
    h.session.Press("collect", h.tick);
    Request late;
    Check("late: taken", h.session.Take(h.load, &late) && late.seq == 1);
    h.session.Stop(End::Left);
    h.Begin();
    h.session.Press("collect", h.tick);
    Check("late: another talk's answer is not this one's", !h.session.Settle(late, Ok()) && h.session.view().waiting);
    Result did;
    h.Image(2.0f, false, true, &did);
    Check("late: which gets its own", did.ok && h.paid == 1 && h.session.view().node == Node::Paid);
    // The smith: the talk ends as the gear's page opens.
    SmallGame s(Role::Smith, 3);
    s.Begin();
    s.Image();
    s.session.Press("forge", s.tick);
    Check("smith: over once the forge is open", s.Image() == End::HandedOver);
    // The recruiter: greyed, and it says why.
    SmallGame w(Role::Recruiter, 2);
    w.Begin();
    const Answer* hire = Find(w.session.view(), "hire");
    Check("recruiter: Hire waits for the followers", hire && !hire->enabled && hire->why == "nobody to send yet");
    w.w.party = 0;
    w.Image();
    hire = Find(w.session.view(), "hire");
    Check("recruiter: and is lit once they are there", hire && hire->enabled && hire->request.food > 0);
}

// --- Something to read ---------------------------------------------------------------------------------------------------------------

void Talk(int n) {
    Dice d;
    d.s = 0x5EA;
    Memory memory;
    for (int i = 0; i < n;) {
        Facts f = Random(d);
        f.name = "Azamo";
        Conversation c;
        if (!c.Open(f, &memory)) continue;
        ++i;
        std::printf("\n[%s, %s, %s]\n  \"%s\"\n", Who(f).c_str(), tsv::territory::PhaseName(f.phase), GoodsWord(f.plan.trade),
                    c.view().text.c_str());
        for (int step = 0; step < 6 && c.open(); ++step) {
            const View v = c.view();
            const Answer a = v.answers[static_cast<size_t>(d.Below(static_cast<int>(v.answers.size())))];
            Request r;
            if (!c.Choose(a.id, &r)) {
                std::printf("  > %s (greyed: %s)\n", a.label.c_str(), a.why.c_str());
                continue;
            }
            std::printf("  > %s\n", a.label.c_str());
            if (r.ask != Ask::None) {
                Pay(&f, r);
                c.Update(f);
                c.Resolve(r.seq, Ok(r.get));
            }
            std::printf("  \"%s\"\n", c.view().text.c_str());
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && !std::strcmp(argv[1], "--talk")) {
        Talk(argc > 2 ? std::atoi(argv[2]) : 12);
        return 0;
    }
    Words();
    Table();
    Walk();
    Repeats();
    News();
    Collect();
    HireAndTrial();
    FeedTalk();
    SmithTalk();
    Trades();
    War();
    MemoryFile();
    Numbers();
    Menu();
    PlaySwitch();
    Stands();
    Reach();
    PlayFacts();
    Desk();
    Shortage();
    Refusals();
    WarInPlay();
    LoadInMidTalk();
    Silence();
    std::printf("dialogue_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
