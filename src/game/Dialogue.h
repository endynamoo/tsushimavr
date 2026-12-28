// Dialogue: talking to the people of a freed village (docs/DIALOGUE.md; docs/MACRO-LOOP.md 6 and
// WP5). The owner, 2026-12-18: "dialogue systems (traders, smiths, recruiters) to spend resources".
//
//   Facts         what is true now: the village, its phase and stock, the purse, the held places
//                 near it, the followers. The game side fills it (macro wiring's economy and book)
//   Conversation  the graph: Open, Update (the facts moved: a raid, a payment), Choose (an answer),
//                 Resolve (the game side did it, or could not). View() is what the page shows
//   Request       what an answer asks the game side to do: Collect, Feed, OpenSmith, Trade, Hire,
//                 MarkCamp, News. This file never pays, spawns or marks anything itself
//   Memory        who was spoken to and which lines were said, so a line comes back only when
//                 everything else that is true has been said as recently. Saved per slot as text
//
// The words are in DialogueLines.h; the trader's prices and the recruiter's in Prices and kGoods
// below. The page is InGameMenuTalk.h. How the running game uses all this is DialoguePlay.h (pure too)
// and DialogueGame.cpp.
//
// Pure: no game memory, no Windows, no I/O, no clock of its own. Tested by tests/dialogue_selftest.cpp.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

#include "game/DialogueLines.h"
#include "game/Economy.h"
#include "game/Gear.h"
#include "game/GearForge.h"
#include "game/KiLevel.h"
#include "game/Morale.h"
#include "game/Territory.h"
#include "game/Villages.h"

namespace tsv::dialogue {

using forge::Cost;
using forge::Purse;
using gear::Material;
using kilevel::Region;
using territory::Phase;
using villages::Role;

// --- The tuning table: what the plan leaves open (all of it [guess], for the headset) ----------------

struct Prices {
    // A fighter costs Food, by how the village is (Morale.h Band::foodEach: the owner, 2026-12-22); this
    // is the discount a Warband clear earns (1.2).
    int warbandPermille = 750;
    // Swapping: this many of one material for one of another in its tier (6.1).
    int swapGive = 3;
    // The trader's shelf: how many goods it holds, and how long (ms of play) before it changes.
    int shelfGoods = 3;
    uint64_t shelfMs = 2ull * economy::kHourMs;
    // "Back already" and "you were gone long": ms of play since the last talk with this person.
    uint64_t soonMs = 3ull * 60000ull;
    uint64_t longMs = 3ull * economy::kHourMs;
};

// The trader's goods. `tier`: what it swaps with. `lot` for `supplies`: one purchase. `chapter`:
// sold and swapped for from this chapter on, so Silk and Silver (Epic work, charms) wait for the
// region that makes them. Never cheaper by the piece than the village that makes it (the ride there
// is the cheap way), and never bought back for Supplies: no loop makes anything from nothing.
// Gold is not here: only the mint makes it. Yew and wax tree wood can be swapped away, not bought,
// until something uses them (lot 0).
struct Good {
    Material material;
    const char* word;  // its button: one word
    int tier;
    int lot;
    int supplies;
    int chapter;
};
inline constexpr Good kGoods[] = {
    {Material::Bamboo, "Bamboo", 1, 3, 15, 1},   {Material::Cloth, "Cloth", 1, 2, 20, 1},
    {Material::Linen, "Linen", 1, 2, 20, 1},     {Material::Ore, "Ore", 2, 2, 20, 1},
    {Material::Leather, "Leather", 2, 2, 20, 1}, {Material::Yew, "Yew", 2, 0, 0, 1},
    {Material::WaxTree, "Wax", 2, 0, 0, 1},      {Material::Steel, "Steel", 3, 1, 20, 1},
    {Material::Silk, "Silk", 3, 1, 30, 2},       {Material::Silver, "Silver", 3, 1, 30, 2},
};

inline const Good* GoodOf(Material m) {
    for (const Good& g : kGoods) {
        if (g.material == m) return &g;
    }
    return nullptr;
}
inline bool Sold(const Good& g, int chapter) { return g.lot > 0 && chapter >= g.chapter; }

// --- What the game side is asked to do -----------------------------------------------------------------

enum class Ask : uint8_t { None, Collect, OpenSmith, Trade, Hire, MarkCamp, News, Feed, Count };
inline constexpr uint8_t AskBit(Ask a) { return static_cast<uint8_t>(1u << static_cast<int>(a)); }
inline constexpr uint8_t kAllAsks = 0xFE;
static_assert(static_cast<int>(Ask::Count) <= 8, "an ask is a bit of a byte");

inline const char* AskName(Ask a) {
    switch (a) {
        case Ask::Collect: return "Collect";
        case Ask::OpenSmith: return "OpenSmith";
        case Ask::Trade: return "Trade";
        case Ask::Hire: return "Hire";
        case Ask::MarkCamp: return "MarkCamp";
        case Ask::News: return "News";
        case Ask::Feed: return "Feed";
        default: return "none";
    }
}

struct Request {
    Ask ask = Ask::None;
    uint32_t seq = 0;       // Resolve answers this number
    uint32_t talk = 0;      // which talk it is of (DialoguePlay.h Session; every talk's numbers begin at 1)
    uint64_t village = 0;
    Role role = Role::Headman;
    std::string tag;        // which vendor of the role (villages.txt tag=), "" the only one
    Cost pay;               // taken from the player: Trade
    int food = 0;           // Food taken from the player: Hire (the price), Feed (what is given)
    int foodGet = 0;        // Food in what is waiting: Collect
    Cost get;               // given: Trade; Collect's is what was waiting (the economy decides)
    uint64_t place = 0;     // MarkCamp: the held place, or the trial's fortress
};

struct Result {
    bool ok = false;        // false: NOTHING changed hands
    Cost got;               // Collect: what was paid out in the end (Plunder and all)
    int food = 0;           // Collect: the Food in it; Feed: how much was given
    std::string why;        // not ok: a few plain words for the page
};

// --- What is true now ---------------------------------------------------------------------------------

// -1, 0 or "" where a field says so: not known. Nobody claims what is not known.
struct Facts {
    uint64_t nowMs = 0;       // the mod's play clock (the book's)
    uint64_t village = 0;
    std::string name;         // the game's own name for it
    Role role = Role::Headman;
    std::string tag;
    Phase phase = Phase::Freed;
    Region region = Region::Izuhara;
    int chapter = 1;          // campaign::Chapter
    bool regionFree = false;  // campaign::Liberated, this village's region
    uint8_t can = kAllAsks;   // AskBit()s this build carries out; an answer it cannot is not offered

    // The economy (FillEconomy below).
    economy::VillagePlan plan;
    Cost waiting;
    Cost perHour;
    int waitingFood = 0;
    int foodPerHour = 0;
    bool full = false;
    int minutesToFull = -1;
    Purse purse;

    // The village's people (FillFolk below; Morale.h) and the Food the player carries.
    int food = 0;
    bool folk = false;        // the rest here is known
    morale::Needs needs;
    morale::Mood mood = morale::Mood::Wary;
    int level = 0;            // for the log and the lines, never for the page
    int feedLot = 0;          // what one Feed would give now
    std::string feedWhy;      // why not ("" it can)
    int foodEach = morale::BandOf(morale::Tuning{}.start).foodEach;  // to hire one
    int hiresLeft = -1;       // how many more will come from here
    int fighters = 0;         // how many of theirs follow the player

    // The village's war.
    int raids = -1;           // raids beaten here since it was last freed
    int timesLost = 0;        // the book's
    int daysFree = -1;        // days of the game's clock since it was freed
    int heldNear = -1;        // Mongol-held places that feed raids here (the raids' threat reach)
    uint64_t nearId = 0;      // the nearest of them
    std::string nearName;     // (never `near`: windows.h makes that word a macro)
    std::string nearDir;      // "north", "north-east", ...
    int nearM = -1;
    int nearFort = 0;
    bool nearMarked = false;
    bool nearMarkable = true;  // this build can mark it now (false: the News has no Mark)

    // The followers.
    int party = -1;
    int partyMost = 4;
    int fallen = 0;           // followers lost, all told in this save
    bool warband = false;     // the last clear lost none: the recruiter's discount
    bool trialOpen = false;   // campaign::TrialOpen
    uint64_t trialId = 0;
    std::string trial;
    bool trialMarked = false;
    bool trialMarkable = true;

    int night = -1;           // 1 night, 0 day
};

// The facts' economy fields from the book's stock and the village table (Economy.h's own rules, so
// the page never shows a number Collect does not pay).
inline void FillEconomy(Facts* f, uint64_t stockMs, const economy::VillagePlan& plan, int fortressesFreed, float plunder,
                        const economy::Tuning& t = economy::Tuning{}) {
    f->plan = plan;
    f->waiting = plan.on ? economy::Waiting(stockMs, plan, plunder, t) : Cost{};
    // (With the plan's own cap and how its people work, as the stock really grows: Economy.h Accrue.)
    const uint64_t rate = plan.on ? economy::RatePermille(f->phase, fortressesFreed, economy::TuningFor(plan, t)) : 0;
    f->perHour = economy::ItemsOf(economy::kHourMs * rate / 1000ull, plan.trade, 1000);
    f->waitingFood = plan.on ? economy::WaitingFood(stockMs, plan.trade, plunder, t) : 0;
    f->foodPerHour = economy::FoodOf(economy::kHourMs * rate / 1000ull, plan.trade, 1000);
    const uint64_t left = economy::MsToFull(stockMs, f->phase, fortressesFreed, plan, t);
    f->full = rate > 0 && left == 0;
    f->minutesToFull = rate > 0 ? static_cast<int>((left + 59999ull) / 60000ull) : -1;
}

// And its people's (EconomyGame.h PeopleOf gives both): `carried` the player's Food.
inline void FillFolk(Facts* f, const morale::Folk& folk, const morale::Sight& sight, int carried,
                     const morale::Tuning& t = morale::Tuning{}) {
    f->food = carried < 0 ? 0 : carried;
    f->folk = true;
    f->needs = morale::NeedsOf(folk, sight, t);
    f->mood = morale::MoodOf(folk, f->needs, t);
    f->level = folk.Level();
    const char* why = morale::FeedRefusal(f->food, folk, sight, t);
    f->feedWhy = why ? why : "";
    f->feedLot = why ? 0 : morale::FeedLot(f->food, folk, t);
    f->foodEach = morale::BandOf(folk.Level(), t).foodEach;
    f->hiresLeft = morale::HiresLeft(folk, t);
    f->fighters = folk.fighters;
}

// From which phase each of them is there (MACRO-LOOP.md 6.1).
inline bool RoleOpens(Role r, Phase p) {
    switch (r) {
        case Role::Headman: return p == Phase::Freed || p == Phase::Restored || p == Phase::Thriving;
        case Role::Recruiter: return p == Phase::Restored || p == Phase::Thriving;
        case Role::Smith:
        case Role::Trader: return p == Phase::Thriving;
        default: return false;
    }
}

// How the village stands for a talk: open, under attack, lost, or not theirs to open.
enum class Gate : uint8_t { Open, Raid, Lost, Shut };
inline Gate GateOf(const Facts& f) {
    if (f.phase == Phase::UnderThreat) return Gate::Raid;
    if (territory::HolderOf(f.phase) != territory::Holder::You) return Gate::Lost;
    return RoleOpens(f.role, f.phase) ? Gate::Open : Gate::Shut;
}

// --- Prices from the facts ------------------------------------------------------------------------------

// One fighter, in Food (rounded up).
inline int HirePrice(const Facts& f, const Prices& p = Prices{}) {
    const int v = f.warband ? (f.foodEach * p.warbandPermille + 999) / 1000 : f.foodEach;
    return v < 1 ? 1 : v;
}

inline bool MadeHere(const Facts& f, Material m) {
    if (!f.plan.on) return false;
    for (const economy::Line& l : economy::RowOf(f.plan.trade).lines) {
        if (l.material == m && l.perHour > 0) return true;
    }
    return false;
}

inline uint64_t HashText(const std::string& s) {
    uint64_t h = 1469598103934665603ull;
    for (const char c : s) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    return h;
}

// Who this is, across saves and sessions: the village, the role, and which vendor of it.
inline uint64_t SpeakerKey(uint64_t village, Role role, const std::string& tag) {
    return economy::Mix(village ^ (static_cast<uint64_t>(role) + 1ull) * 0x9E3779B97F4A7C15ull ^
                        (tag.empty() ? 0ull : HashText(tag)));
}
inline uint64_t SpeakerKey(const Facts& f) { return SpeakerKey(f.village, f.role, f.tag); }

// The goods on the trader's shelf now: what this chapter sells and the village does not make itself,
// `shelfGoods` of them, picked by who the trader is and by the turn of the shelf. Steel is always one
// (unless it is made here): a katana's upgrade never waits for the shelf to turn.
inline std::vector<Material> ShelfOf(const Facts& f, const Prices& p = Prices{}) {
    std::vector<std::pair<uint64_t, int>> pick;
    const uint64_t turn = p.shelfMs ? f.nowMs / p.shelfMs : 0;
    int at = 0;
    for (const Good& g : kGoods) {
        if (Sold(g, f.chapter) && !MadeHere(f, g.material)) {
            const uint64_t draw = economy::Mix(SpeakerKey(f) ^ (turn * 1000003ull + static_cast<uint64_t>(at)));
            pick.push_back({g.material == Material::Steel ? 0ull : draw, at});
        }
        ++at;
    }
    std::sort(pick.begin(), pick.end());
    const size_t most = static_cast<size_t>(p.shelfGoods < 0 ? 0 : p.shelfGoods > 3 ? 3 : p.shelfGoods);
    if (pick.size() > most) pick.resize(most);
    std::sort(pick.begin(), pick.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    std::vector<Material> out;
    for (const auto& x : pick) out.push_back(kGoods[x.second].material);
    return out;
}

// What one of `give` can become (its tier, sold in this chapter), at most three.
inline std::vector<Material> SwapGets(const Facts& f, Material give) {
    std::vector<Material> out;
    const Good* from = GoodOf(give);
    if (!from) return out;
    for (const Good& g : kGoods) {
        if (g.material != give && g.tier == from->tier && Sold(g, f.chapter) && out.size() < 3) out.push_back(g.material);
    }
    return out;
}
// What the player has enough of to swap away, the most first, at most three.
inline std::vector<Material> SwapGives(const Facts& f, const Prices& p = Prices{}) {
    std::vector<Material> out;
    for (const Good& g : kGoods) {
        if (f.purse.have[static_cast<int>(g.material)] >= p.swapGive && !SwapGets(f, g.material).empty()) out.push_back(g.material);
    }
    std::stable_sort(out.begin(), out.end(), [&](Material a, Material b) {
        return f.purse.have[static_cast<int>(a)] > f.purse.have[static_cast<int>(b)];
    });
    if (out.size() > 3) out.resize(3);
    return out;
}

// Why the game side must not carry `r` out now ("": it may). The answers use it to grey themselves;
// the game side calls it again with fresh facts right before it pays, so a raid that lands between
// the press and the payment stops the payment.
inline std::string Refusal(const Request& r, const Facts& f) {
    if (r.ask == Ask::None || !(f.can & AskBit(r.ask))) return "not in this build";
    if (r.village != f.village) return "you left the village";
    switch (GateOf(f)) {
        case Gate::Raid: return "defend the village first";
        case Gate::Lost: return "the Mongols hold it";
        case Gate::Shut: return "nobody is there for it";
        case Gate::Open: break;
    }
    switch (r.ask) {
        case Ask::Collect:
            if (!f.plan.on) return "this village trades nothing now";
            if (f.waiting.Empty()) return "nothing waiting yet";
            return "";
        case Ask::Feed: return !f.folk ? std::string("not now") : f.feedWhy;
        case Ask::Hire:
            if (f.party < 0) return "nobody to send yet";
            if (f.party >= f.partyMost) return "no one more will follow";
            if (f.folk && f.hiresLeft == 0) return f.mood == morale::Mood::Loyal ? "everyone who can has gone" : "nobody else is willing yet";
            return f.food < r.food ? std::to_string(r.food - f.food) + " Food short" : std::string();
        case Ask::MarkCamp:
            if (!r.place) return "no place to mark";
            return "";
        default: break;
    }
    const std::string lack = forge::ShortText(f.purse, r.pay);
    return lack.empty() ? std::string() : lack + " short";
}

// --- The memory -----------------------------------------------------------------------------------------

// A line comes back from the same person only after this many talks with them, and from anyone at all
// only after this many talks, as long as another true line is left.
inline constexpr int kSamePersonTalks = 6;
inline constexpr int kAnyoneTalks = 4;
inline constexpr size_t kMostSaid = 400;
inline constexpr size_t kMostPeople = 200;

struct Person {
    uint64_t key = 0;
    int visits = 0;        // talks had with them
    int raids = 0;         // the village's raids and the followers lost, as of the last talk
    int fallen = 0;
    uint64_t lastMs = 0;
};
struct Said {
    uint64_t line = 0;     // HashText of its text: an edited line is a new line
    uint64_t key = 0;
    int visit = 0;         // that person's visit; the talk of the whole island
    int talk = 0;
    int order = 0;         // which was said later, in one talk
};

struct Memory {
    int talks = 0;
    int spoken = 0;
    // The play time this memory has seen (ms; Facts::nowMs is it): the clock "you were gone long" and the
    // trader's shelf run on. Kept here and not taken from the PC's, so it goes on where the save stopped,
    // over a restart and over a load of an older save.
    uint64_t clockMs = 0;
    std::vector<Person> people;
    std::vector<Said> said;

    const Person* Find(uint64_t key) const {
        for (const Person& p : people) {
            if (p.key == key) return &p;
        }
        return nullptr;
    }
    Person* Of(uint64_t key) {
        for (Person& p : people) {
            if (p.key == key) return &p;
        }
        if (people.size() >= kMostPeople) {
            people.erase(std::min_element(people.begin(), people.end(),
                                          [](const Person& a, const Person& b) { return a.lastMs < b.lastMs; }));
        }
        people.push_back(Person{key});
        return &people.back();
    }
    void Say(uint64_t line, uint64_t key, int visit) {
        ++spoken;
        for (Said& s : said) {
            if (s.line == line && s.key == key) {
                s = Said{line, key, visit, talks, spoken};
                return;
            }
        }
        if (said.size() >= kMostSaid) {
            said.erase(std::min_element(said.begin(), said.end(), [](const Said& a, const Said& b) { return a.order < b.order; }));
        }
        said.push_back(Said{line, key, visit, talks, spoken});
    }

    // One text file per save slot, next to the territory book. Unknown lines are ignored.
    std::string Save() const {
        std::ostringstream o;
        o << "talk 1 " << talks << ' ' << spoken << '\n';
        o << "clock " << clockMs << '\n';
        for (const Person& p : people) {
            o << "who " << p.key << ' ' << p.visits << ' ' << p.raids << ' ' << p.fallen << ' ' << p.lastMs << '\n';
        }
        for (const Said& s : said) {
            o << "said " << s.line << ' ' << s.key << ' ' << s.visit << ' ' << s.talk << ' ' << s.order << '\n';
        }
        return o.str();
    }
    // False (and an empty memory): not this file. Broken lines are skipped.
    static bool Load(const std::string& text, Memory* out) {
        *out = Memory{};
        std::istringstream in(text);
        std::string row, word;
        if (!std::getline(in, row)) return false;
        std::istringstream head(row);
        int version = 0;
        if (!(head >> word >> version >> out->talks >> out->spoken) || word != "talk" || version < 1 || out->talks < 0 ||
            out->spoken < 0) {
            *out = Memory{};
            return false;
        }
        while (std::getline(in, row)) {
            std::istringstream r(row);
            if (!(r >> word)) continue;
            if (word == "who") {
                Person p;
                if ((r >> p.key >> p.visits >> p.raids >> p.fallen >> p.lastMs) && out->people.size() < kMostPeople) {
                    out->people.push_back(p);
                }
            } else if (word == "clock") {
                uint64_t ms = 0;
                if (r >> ms) out->clockMs = ms;
            } else if (word == "said") {
                Said s;
                if ((r >> s.line >> s.key >> s.visit >> s.talk >> s.order) && out->said.size() < kMostSaid) out->said.push_back(s);
            }
        }
        return true;
    }
};

// --- Picking a line ---------------------------------------------------------------------------------------

inline const char* GoodsWord(economy::Trade t) {
    static constexpr const char* kWords[] = {"rice", "bamboo", "cloth", "ore", "steel", "leather", "silk", "silver", "timber"};
    const int i = static_cast<int>(t);
    return kWords[i >= 0 && i < economy::kTradeCount ? i : 0];
}
inline const char* WorksWord(economy::Trade t) {
    static constexpr const char* kWords[] = {"mill",    "bamboo yard", "weaving house", "mine",       "forge",
                                             "tannery", "silk house",  "silver house",  "timber yard"};
    const int i = static_cast<int>(t);
    return kWords[i >= 0 && i < economy::kTradeCount ? i : 0];
}

inline std::string NumberWord(int n) {
    static constexpr const char* kWords[] = {"no",  "one",   "two",   "three", "four", "five",   "six",
                                             "seven", "eight", "nine",  "ten",   "eleven", "twelve"};
    return n >= 0 && n <= 12 ? std::string(kWords[n]) : std::to_string(n);
}
// How people say a distance; the page gives the metres.
inline const char* FarWord(int m) { return m < 400 ? "a short walk" : m < 1000 ? "a long walk" : m < 2500 ? "a short ride" : "a long ride"; }

// A name the game gives may be long: cut at a word, so a spoken line keeps to its three rows.
inline constexpr size_t kMostNameChars = 24;
inline std::string ShortName(const std::string& s) {
    if (s.size() <= kMostNameChars) return s;
    const size_t space = s.rfind(' ', kMostNameChars);
    size_t cut = space != std::string::npos && space > 6 ? space : kMostNameChars;
    while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) --cut;  // never inside a letter
    return s.substr(0, cut);
}

// `visits`, `raids`, `fallen`: as of the last talk (before this one).
inline Bits BitsOf(const Facts& f, const Person& before, const Prices& p = Prices{}) {
    Bits b = 0;
    const auto set = [&](bool on, Bits bit) {
        if (on) b |= bit;
    };
    set(before.visits == 0, kFirst);
    set(before.visits > 0, kAgain);
    set(f.phase == Phase::Freed, kFreed);
    set(f.phase == Phase::Restored, kRestored);
    set(f.phase == Phase::Thriving, kThriving);
    static constexpr Bits kTempers[] = {kDry, kTired, kBlunt};
    b |= kTempers[economy::Mix(SpeakerKey(f) ^ 0x7E3Dull) % 3];
    const int trade = static_cast<int>(f.plan.trade);
    if (f.plan.on && trade >= 0 && trade < economy::kTradeCount) b |= static_cast<Bits>(kRice) << trade;
    set(f.plan.on && f.plan.trade != economy::Trade::Rice, kNotRice);
    const int region = static_cast<int>(f.region);
    if (region >= 0 && region < kilevel::kRegions) b |= static_cast<Bits>(kIzuhara) << region;
    set(f.raids > 0 && f.raids > before.raids, kRaidNew);
    set(f.raids == 1, kRaidOne);
    set(f.raids > 1, kRaidMany);
    set(f.daysFree > 0, kDays);
    set(f.timesLost > 0, kLostBefore);
    set(!f.waiting.Empty(), kStock);
    set(f.plan.on && f.waiting.Empty(), kNoStock);
    set(f.full && !f.waiting.Empty(), kFull);
    set(f.heldNear == 0, kHeldNone);
    set(f.heldNear == 1, kHeldOne);
    set(f.heldNear > 1, kHeldMany);
    const bool known = f.heldNear > 0 && f.nearId && !f.nearName.empty() && !f.nearDir.empty() && f.nearM >= 0;
    set(known, kNear);
    set(known && f.nearFort >= 2, kDug);
    set(known && f.nearMarked, kNearMarked);
    set(f.party == 0, kAlone);
    set(f.party > 0, kParty);
    set(f.party > 0 && f.party >= f.partyMost, kPartyFull);
    const int fell = f.fallen - before.fallen;
    set(before.visits > 0 && fell > 0, kFallenNew);
    set(fell == 1, kFallenOne);
    set(fell > 1, kFallenMany);
    set(f.regionFree, kRegionFree);
    set(f.trialOpen && f.trialId && !f.trial.empty(), kTrial);
    set(f.night == 1, kNight);
    const uint64_t since = before.visits > 0 && f.nowMs >= before.lastMs ? f.nowMs - before.lastMs : 0;
    set(before.visits > 0 && f.nowMs >= before.lastMs && since < p.soonMs, kSoon);
    set(before.visits > 0 && since >= p.longMs, kLong);
    set(f.food > 0, kCarry);
    set(f.food <= 0, kNoFood);
    if (f.folk) {
        using morale::Need;
        using morale::State;
        set(f.needs[Need::Food] == State::Missing, kHungry);
        set(f.needs[Need::Food] == State::Met, kFed);
        set(f.needs.plenty, kPlenty);
        set(f.needs[Need::Food] == State::Met && !f.needs.plenty, kGettingBy);
        set(f.needs[Need::Water] != State::Met, kFoul);
        set(f.needs[Need::Shelter] == State::Missing, kRoofless);
        set(f.needs[Need::Supplies] == State::Missing && f.plan.on, kBare);
        const morale::Mood level = morale::BandOf(f.level).mood;  // (Hungry hides it, the lines may not)
        set(level == morale::Mood::Worn, kWorn);
        set(level == morale::Mood::Steady, kSteady);
        set(level == morale::Mood::Loyal, kLoyal);
        set(f.fighters > 0, kTheirs);
        set(f.hiresLeft == 0, kNoneLeft);
    }
    set(f.role == Role::Recruiter && f.food < HirePrice(f, p), kShort);
    Cost wants;  // the least this person's business takes
    if (f.role == Role::Smith) wants[Material::Supplies] = 10;  // GearForge.h: the least an upgrade costs
    if (f.role == Role::Trader) {
        const std::vector<Material> shelf = ShelfOf(f, p);
        set(shelf.size() >= 3, kShelf);
        int least = 0;
        for (const Material m : shelf) {
            const int n = GoodOf(m)->supplies;
            least = least == 0 || n < least ? n : least;
        }
        wants[Material::Supplies] = least;
    }
    set(!wants.Empty() && !f.purse.Covers(wants), kShort);
    set(f.purse.have[static_cast<int>(Material::Steel)] <= 0, kNoSteel);
    return b;
}

// What holds for months on end. Two of them on a line weigh no more than one, or every village of a
// region with the same phase would open with the same few lines.
inline constexpr Bits kUsual = kDry | kTired | kBlunt | kFreed | kRestored | kThriving | kAgain | kIzuhara | kToyotama | kKamiagata;

// From this weight on it is news (a raid beaten, someone lost): true only while it is new.
inline constexpr int kNewsWeight = 20;

// How much a true line is about now rather than any day: news first, then what is particular.
inline int Weight(Bits need) {
    int w = 0;
    for (int i = 0; i < 64; ++i) {
        const Bits bit = 1ull << i;
        if (!(need & bit)) continue;
        if (bit == kFirst) w += 40;
        else if (bit & (kRaidNew | kFallenNew)) w += kNewsWeight;
        else if (bit == kHungry) w += 9;  // an empty pot is said before how long you were gone
        else if (bit & (kSoon | kLong | kPartyFull | kTrial)) w += 8;
        else if (!(bit & kUsual)) w += 3;
    }
    return w + (need & kUsual ? 1 : 0);
}

// The line for `slot`: true now, not said lately, the most about now; a tie falls by who speaks, so
// two villages do not open with the same words. What this person told once has had its moment: unless
// it is news again it goes behind everything not told yet, the longest ago first, so the particular
// never crowds out the rest. Everything true said lately: the one said longest ago.
// nullptr only when no line is true at all (dialogue_selftest: never for a slot the graph shows).
inline const Line* PickLine(const Memory& m, Slot slot, uint8_t roleBit, Bits now, uint64_t key, int visit) {
    const Line* best = nullptr;
    int bestRank = -1, bestWeight = 0, bestOrder = 0;
    uint64_t bestTie = 0;
    for (const Line& l : kLines) {
        if (l.slot != slot || !(l.roles & roleBit) || (l.need & ~now) || (l.bar & now)) continue;
        const uint64_t id = HashText(l.text);
        int order = 0, rank = 2;  // 2 fresh, 1 someone else said it lately, 0 this person did
        for (const Said& s : m.said) {
            if (s.line != id) continue;
            if (s.key == key) {
                order = s.order;
                if (visit - s.visit < kSamePersonTalks) rank = 0;
            } else if (m.talks - s.talk < kAnyoneTalks && rank == 2) {
                rank = 1;
            }
        }
        int weight = Weight(l.need);
        if (order > 0 && weight < kNewsWeight) weight = -1;
        const uint64_t tie = economy::Mix(id ^ key);
        bool better = !best || rank > bestRank;
        if (best && rank == bestRank) {
            better = rank == 0 ? order < bestOrder : weight != bestWeight ? weight > bestWeight : order != bestOrder ? order < bestOrder : tie < bestTie;
        }
        if (better) best = &l, bestRank = rank, bestWeight = weight, bestOrder = order, bestTie = tie;
    }
    return best;
}

inline std::string Expand(const char* text, const Facts& f, const Person& before) {
    std::string out;
    for (const char* c = text; *c; ++c) {
        if (*c != '{') {
            out += *c;
            continue;
        }
        std::string word;
        for (++c; *c && *c != '}'; ++c) word += *c;
        const bool capital = !word.empty() && word[0] >= 'A' && word[0] <= 'Z';
        if (capital) word[0] = static_cast<char>(word[0] - 'A' + 'a');
        std::string v;
        if (word == "village") v = f.name.empty() ? std::string("this village") : ShortName(f.name);
        else if (word == "region") v = kilevel::RegionName(f.region);
        else if (word == "near") v = ShortName(f.nearName);
        else if (word == "far") v = FarWord(f.nearM);
        else if (word == "dir") v = f.nearDir;
        else if (word == "held") v = NumberWord(f.heldNear);
        else if (word == "raids") v = NumberWord(f.raids);
        else if (word == "days") v = NumberWord(f.daysFree) + (f.daysFree == 1 ? " day" : " days");
        else if (word == "fallen") v = NumberWord(f.fallen - before.fallen);
        else if (word == "goods") v = GoodsWord(f.plan.trade);
        else if (word == "works") v = WorksWord(f.plan.trade);
        else if (word == "trial") v = ShortName(f.trial);
        else v = "?";
        if (capital && !v.empty() && v[0] >= 'a' && v[0] <= 'z') v[0] = static_cast<char>(v[0] - 'a' + 'A');
        out += v;
        if (!*c) break;
    }
    return out;
}

// --- The graph ----------------------------------------------------------------------------------------------

enum class Node : uint8_t {
    Root, Paid, Fed, News, Marked, Folk, Hired, Trial, Buy, Bought, Swap, SwapFor, Swapped, Failed, Raid, Lost, Shut, End, Count
};
inline constexpr int kNodes = static_cast<int>(Node::Count);

// Which of the speaker's own voice lines goes with a node (docs/DIALOGUE-VOICE-RESEARCH.md 3: v2).
enum class Voice : uint8_t { None, Greeting, Thanks, Purchase, NotEnough, Goodbye };

struct NodeRow {
    Node node;
    const char* name;  // for the log
    Slot slot;         // what is said on arriving
    Voice voice;
};
inline constexpr NodeRow kNodeRows[] = {
    {Node::Root, "root", Slot::Greet, Voice::Greeting},      {Node::Paid, "paid", Slot::Paid, Voice::Thanks},
    {Node::Fed, "fed", Slot::Fed, Voice::Thanks},
    {Node::News, "news", Slot::News, Voice::None},           {Node::Marked, "marked", Slot::Marked, Voice::None},
    {Node::Folk, "folk", Slot::Folk, Voice::None},           {Node::Hired, "hired", Slot::Hired, Voice::Thanks},
    {Node::Trial, "trial", Slot::Trial, Voice::None},        {Node::Buy, "buy", Slot::Buy, Voice::None},
    {Node::Bought, "bought", Slot::Bought, Voice::Purchase}, {Node::Swap, "swap", Slot::Swap, Voice::None},
    {Node::SwapFor, "swap for", Slot::SwapFor, Voice::None}, {Node::Swapped, "swapped", Slot::Swapped, Voice::Purchase},
    {Node::Failed, "failed", Slot::Failed, Voice::NotEnough}, {Node::Raid, "raid", Slot::Raid, Voice::None},
    {Node::Lost, "lost", Slot::Lost, Voice::None},           {Node::Shut, "shut", Slot::Shut, Voice::None},
    {Node::End, "end", Slot::Bye, Voice::Goodbye},
};
static_assert(sizeof(kNodeRows) / sizeof(kNodeRows[0]) == static_cast<size_t>(Node::Count), "one row per node, in order");
inline const NodeRow& RowOf(Node n) { return kNodeRows[static_cast<int>(n)]; }

// The fixed answers. An answer that asks for something goes to `next` once Resolve says it was done,
// and to Failed when it was not. (Buy, Swap and SwapFor also list goods: Conversation::Goods.)
struct AnswerRow {
    Node from;
    uint8_t roles;
    const char* id;
    const char* label;  // one word
    const char* icon;   // MenuArt.h
    Ask ask;
    Node next;
};
inline constexpr AnswerRow kAnswers[] = {
    {Node::Root, kH, "collect", "Collect", "supplies", Ask::Collect, Node::Paid},
    {Node::Root, kH, "feed", "Feed", "food", Ask::Feed, Node::Fed},
    {Node::Root, kH, "news", "News", "map", Ask::News, Node::News},
    {Node::Root, kH, "folk", "People", "talk", Ask::None, Node::Folk},
    {Node::Root, kR, "hire", "Hire", "taken", Ask::Hire, Node::Hired},
    {Node::Root, kR, "trial", "Trial", "spar", Ask::None, Node::Trial},
    {Node::Root, kS, "forge", "Forge", "smith", Ask::OpenSmith, Node::End},
    {Node::Root, kT, "buy", "Buy", "supplies", Ask::None, Node::Buy},
    {Node::Root, kT, "swap", "Swap", "respec", Ask::None, Node::Swap},
    {Node::Root, kR | kS | kT, "folk", "Ask", "talk", Ask::None, Node::Folk},
    {Node::Root, kAny, "leave", "Leave", "leave", Ask::None, Node::End},

    {Node::Paid, kH, "news", "News", "map", Ask::News, Node::News},
    {Node::Fed, kH, "feed", "Feed", "food", Ask::Feed, Node::Fed},
    {Node::News, kH, "mark", "Mark", "mark", Ask::MarkCamp, Node::Marked},
    {Node::Trial, kR, "mark", "Mark", "mark", Ask::MarkCamp, Node::Marked},
    {Node::Hired, kR, "hire", "Hire", "taken", Ask::Hire, Node::Hired},
    {Node::Bought, kT, "buy", "Buy", "supplies", Ask::None, Node::Buy},
    {Node::Swapped, kT, "swap", "Swap", "respec", Ask::None, Node::Swap},

    {Node::Fed, kAny, "back", "Back", "previous", Ask::None, Node::Root},
    {Node::Paid, kAny, "back", "Back", "previous", Ask::None, Node::Root},
    {Node::News, kAny, "back", "Back", "previous", Ask::None, Node::Root},
    {Node::Marked, kAny, "back", "Back", "previous", Ask::None, Node::Root},
    {Node::Folk, kAny, "back", "Back", "previous", Ask::None, Node::Root},
    {Node::Hired, kAny, "back", "Back", "previous", Ask::None, Node::Root},
    {Node::Trial, kAny, "back", "Back", "previous", Ask::None, Node::Root},
    {Node::Buy, kAny, "back", "Back", "previous", Ask::None, Node::Root},
    {Node::Bought, kAny, "back", "Back", "previous", Ask::None, Node::Root},
    {Node::Swap, kAny, "back", "Back", "previous", Ask::None, Node::Root},
    {Node::SwapFor, kAny, "back", "Back", "previous", Ask::None, Node::Swap},
    {Node::Swapped, kAny, "back", "Back", "previous", Ask::None, Node::Root},
    {Node::Failed, kAny, "back", "Back", "previous", Ask::None, Node::Root},

    {Node::Fed, kAny, "leave", "Leave", "leave", Ask::None, Node::End},
    {Node::Paid, kAny, "leave", "Leave", "leave", Ask::None, Node::End},
    {Node::News, kAny, "leave", "Leave", "leave", Ask::None, Node::End},
    {Node::Marked, kAny, "leave", "Leave", "leave", Ask::None, Node::End},
    {Node::Folk, kAny, "leave", "Leave", "leave", Ask::None, Node::End},
    {Node::Hired, kAny, "leave", "Leave", "leave", Ask::None, Node::End},
    {Node::Trial, kAny, "leave", "Leave", "leave", Ask::None, Node::End},
    {Node::Bought, kAny, "leave", "Leave", "leave", Ask::None, Node::End},
    {Node::Swapped, kAny, "leave", "Leave", "leave", Ask::None, Node::End},
    {Node::Failed, kAny, "leave", "Leave", "leave", Ask::None, Node::End},
    {Node::Raid, kAny, "leave", "Leave", "leave", Ask::None, Node::End},
    {Node::Lost, kAny, "leave", "Leave", "leave", Ask::None, Node::End},
    {Node::Shut, kAny, "leave", "Leave", "leave", Ask::None, Node::End},
};
inline constexpr int kMostAnswers = 5;  // Leave among them (the page's foot button), so four in its rows

struct Answer {
    std::string id;
    std::string label;
    std::string icon;
    bool enabled = true;
    std::string why;   // greyed: the reason, a few words
    Request request;   // ask None: it only moves the talk
    Node next = Node::End;
    Material material = Material::Count;  // Buy, Swap, SwapFor: the good it stands for
};

struct View {
    Node node = Node::End;
    Voice voice = Voice::None;
    std::string text;
    std::vector<Answer> answers;
    Cost got;              // Paid, Bought, Swapped: what was just given
    int gotFood = 0;       // Paid: and the Food in it; Fed: less than none, what the player gave
    std::string note;      // Failed: the game side's words
    bool waiting = false;  // a request is out: the answers wait for Resolve
    bool ended = false;
};

// A request unanswered this long is given up (the page never hangs on a game side that forgot it).
inline constexpr uint64_t kAnswerMs = 5000;

class Conversation {
public:
    // Walk up to someone. False: they are not there to talk to (the village is held, or their part
    // of it is not open yet), and nothing is remembered. During a raid they answer, in few words.
    bool Open(const Facts& f, Memory* memory, const Prices& prices = Prices{}) {
        *this = Conversation{};
        const Gate g = GateOf(f);
        if (!memory || g == Gate::Lost || g == Gate::Shut) return false;
        facts_ = f;
        prices_ = prices;
        memory_ = memory;
        key_ = SpeakerKey(f);
        shelf_ = f.role == Role::Trader ? ShelfOf(f, prices_) : std::vector<Material>{};
        Person* p = memory_->Of(key_);
        before_ = *p;
        ++memory_->talks;
        ++p->visits;
        visit_ = p->visits;
        Remember();
        open_ = true;
        Go(g == Gate::Raid ? Node::Raid : Node::Root);
        return true;
    }

    // The facts now, a few times a second while the page is up. A raid or a loss cuts in whatever is
    // on the page; a raid beaten off brings the talk back to its start. True: the view changed.
    bool Update(const Facts& f) {
        if (!open_ || view_.ended) return false;
        if (f.village != facts_.village) return Go(Node::End);  // walked (or was moved) away
        const Role role = facts_.role;
        const std::string tag = facts_.tag;
        facts_ = f;
        facts_.role = role;
        facts_.tag = tag;
        Remember();
        const Node n = view_.node;
        switch (GateOf(facts_)) {
            case Gate::Raid: return n != Node::Raid && Go(Node::Raid);
            case Gate::Lost: return n != Node::Lost && Go(Node::Lost);
            case Gate::Shut: return n != Node::Shut && Go(Node::Shut);
            case Gate::Open: break;
        }
        if (n == Node::Raid || n == Node::Lost || n == Node::Shut) return Go(Node::Root);
        if (view_.waiting && facts_.nowMs >= askedMs_ && facts_.nowMs - askedMs_ >= kAnswerMs) {
            view_.waiting = false;
            const bool changed = Go(Node::Failed);
            view_.note = "no answer: check what you carry";
            return changed;
        }
        const std::vector<Answer> now = Answers(n);
        if (Same(now, view_.answers)) return false;
        view_.answers = now;
        return true;
    }

    // Answer `id` pressed. False: it is not there, it is greyed, or a request is out (only Leave
    // works then). A request to carry out is in `*out` (ask None: there is none).
    bool Choose(const std::string& id, Request* out) {
        if (out) *out = Request{};
        if (!open_ || view_.ended) return false;
        const Answer* a = nullptr;
        for (const Answer& x : view_.answers) {
            if (x.id == id) a = &x;
        }
        if (!a || !a->enabled || (view_.waiting && a->next != Node::End)) return false;
        if (a->request.ask == Ask::None) {
            if (a->next == Node::SwapFor) give_ = a->material;
            Go(a->next);
            return true;
        }
        if (view_.waiting || !out) return false;
        pending_ = a->request;
        pending_.seq = ++seq_;
        next_ = a->next;
        askedMs_ = facts_.nowMs;
        was_ = BitsOf(facts_, before_, prices_) & (kFull | kHungry);
        view_.waiting = true;
        *out = pending_;
        return true;
    }

    // What came of request `seq`. False: nobody waits for it any more (the page was left, or it was
    // given up); what was paid is still paid.
    bool Resolve(uint32_t seq, const Result& r) {
        if (!open_ || view_.ended || !view_.waiting || seq != pending_.seq) return false;
        view_.waiting = false;
        const Cost got = !r.ok ? Cost{} : pending_.ask == Ask::Collect ? r.got : pending_.ask == Ask::Trade ? pending_.get : Cost{};
        const int food = !r.ok ? 0 : pending_.ask == Ask::Collect ? r.food : pending_.ask == Ask::Feed ? -r.food : 0;
        // A raid cut in while it was carried out: the raid keeps the page, with what was handed over.
        if (view_.node == Node::Raid || view_.node == Node::Lost || view_.node == Node::Shut) {
            view_.got = got;
            view_.gotFood = food;
            return true;
        }
        Go(r.ok ? next_ : Node::Failed);
        view_.got = got;
        view_.gotFood = food;
        if (!r.ok) view_.note = r.why;
        return true;
    }

    const View& view() const { return view_; }
    const Facts& facts() const { return facts_; }
    bool open() const { return open_ && !view_.ended; }

private:
    void Remember() {
        Person* p = memory_->Of(key_);
        p->lastMs = facts_.nowMs;
        if (facts_.raids >= 0) p->raids = facts_.raids;
        p->fallen = facts_.fallen;
    }

    bool Go(Node n) {
        // Back at the start of the same talk: no second greeting, unless a raid was beaten off since.
        const Node from = view_.node;
        const bool war = from == Node::Raid || from == Node::Lost || from == Node::Shut;
        const Slot slot = n == Node::Root && greeted_ && !war ? Slot::Else : RowOf(n).slot;
        const bool waiting = view_.waiting && n != Node::End;
        view_.node = n;
        view_.voice = RowOf(n).voice;
        view_.got = Cost{};
        view_.gotFood = 0;
        view_.note.clear();
        view_.waiting = waiting;
        view_.ended = n == Node::End;
        Bits now = BitsOf(facts_, before_, prices_);
        if (n == Node::Paid || n == Node::Fed) now |= was_;  // the store and the pot as they were just before
        if (greeted_) now &= ~(kFirst | kSoon | kLong);
        if (n == Node::Root) greeted_ = true;
        const Line* l = PickLine(*memory_, slot, villages::RoleBit(facts_.role), now, key_, visit_);
        view_.text = l ? Expand(l->text, facts_, before_) : std::string();
        if (l) memory_->Say(HashText(l->text), key_, visit_);
        view_.answers = Answers(n);
        return true;
    }

    Answer Make(const AnswerRow& r) const {
        Answer a;
        a.id = r.id;
        a.label = r.label;
        a.icon = r.icon;
        a.next = r.next;
        a.request.ask = r.ask;
        a.request.village = facts_.village;
        a.request.role = facts_.role;
        a.request.tag = facts_.tag;
        if (r.ask == Ask::Collect) {
            a.request.get = facts_.waiting;
            a.request.foodGet = facts_.waitingFood;
        }
        if (r.ask == Ask::Hire) a.request.food = HirePrice(facts_, prices_);
        if (r.ask == Ask::Feed) a.request.food = facts_.feedLot;
        if (r.ask == Ask::MarkCamp) a.request.place = r.from == Node::Trial ? facts_.trialId : facts_.nearId;
        if (r.ask != Ask::None) a.why = Refusal(a.request, facts_);
        // The trader's own two rooms: greyed when there is nothing in them.
        if (r.next == Node::Buy && shelf_.empty()) a.why = "the shelf is empty";
        if (r.next == Node::Swap && SwapGives(facts_, prices_).empty()) {
            a.why = NumberWord(prices_.swapGive) + " of one material needed";
        }
        a.enabled = a.why.empty();
        return a;
    }

    // Whether the answer has a place at all here (a greyed answer teaches; one that can never be
    // carried out, or says what is already so, only clutters).
    bool Offered(const AnswerRow& r) const {
        if (r.ask != Ask::None && !(facts_.can & AskBit(r.ask))) return false;
        if (r.ask == Ask::News) return facts_.heldNear >= 0;
        // Feed when it can be done, and greyed when they need it and there is nothing to give.
        if (r.ask == Ask::Feed) {
            return facts_.folk && facts_.plan.on &&
                   (facts_.feedWhy.empty() || (facts_.food <= 0 && facts_.needs[morale::Need::Food] != morale::State::Met));
        }
        if (r.ask == Ask::MarkCamp && r.from == Node::News) {
            return facts_.heldNear > 0 && facts_.nearId && !facts_.nearName.empty() && !facts_.nearDir.empty() && facts_.nearM >= 0 &&
                   !facts_.nearMarked && facts_.nearMarkable;
        }
        if (r.ask == Ask::MarkCamp) return facts_.trialId && !facts_.trialMarked && facts_.trialMarkable;
        if (r.next == Node::Trial) return facts_.trialOpen && facts_.trialId && !facts_.trial.empty();
        if (r.next == Node::Buy || r.next == Node::Swap) return (facts_.can & AskBit(Ask::Trade)) != 0;
        return true;
    }

    Answer Goods(Material m, const char* prefix) const {
        const Good& g = *GoodOf(m);
        Answer a;
        a.id = std::string(prefix) + g.word;
        a.label = g.word;
        a.material = m;
        a.request.village = facts_.village;
        a.request.role = facts_.role;
        a.request.tag = facts_.tag;
        return a;
    }

    std::vector<Answer> Answers(Node n) const {
        std::vector<Answer> out;
        if (n == Node::Buy) {
            for (const Material m : shelf_) {
                Answer a = Goods(m, "buy:");
                a.next = Node::Bought;
                a.request.ask = Ask::Trade;
                a.request.pay[Material::Supplies] = GoodOf(m)->supplies;
                a.request.get[m] = GoodOf(m)->lot;
                a.why = Refusal(a.request, facts_);
                a.enabled = a.why.empty();
                out.push_back(a);
            }
        } else if (n == Node::Swap) {
            for (const Material m : SwapGives(facts_, prices_)) {
                Answer a = Goods(m, "give:");
                a.next = Node::SwapFor;
                out.push_back(a);
            }
        } else if (n == Node::SwapFor) {
            for (const Material m : SwapGets(facts_, give_)) {
                Answer a = Goods(m, "for:");
                a.next = Node::Swapped;
                a.request.ask = Ask::Trade;
                a.request.pay[give_] = prices_.swapGive;
                a.request.get[m] = 1;
                a.why = Refusal(a.request, facts_);
                a.enabled = a.why.empty();
                out.push_back(a);
            }
        }
        const uint8_t bit = villages::RoleBit(facts_.role);
        for (const AnswerRow& r : kAnswers) {
            if (r.from == n && (r.roles & bit) && Offered(r)) out.push_back(Make(r));
        }
        return out;
    }

    static bool Same(const std::vector<Answer>& a, const std::vector<Answer>& b) {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i) {
            if (a[i].id != b[i].id || a[i].enabled != b[i].enabled || a[i].why != b[i].why ||
                a[i].request.place != b[i].request.place || a[i].request.food != b[i].request.food ||
                a[i].request.foodGet != b[i].request.foodGet) {
                return false;
            }
            for (int m = 0; m < gear::kMaterials; ++m) {
                if (a[i].request.pay.n[m] != b[i].request.pay.n[m] || a[i].request.get.n[m] != b[i].request.get.n[m]) return false;
            }
        }
        return true;
    }

    bool open_ = false;
    Facts facts_;
    Prices prices_;
    Memory* memory_ = nullptr;
    uint64_t key_ = 0;
    int visit_ = 0;
    Person before_;
    std::vector<Material> shelf_;          // as it was when the talk began: it never turns under a hand
    Material give_ = Material::Bamboo;     // Swap's pick
    View view_;
    Request pending_;
    Node next_ = Node::End;
    uint32_t seq_ = 0;
    uint64_t askedMs_ = 0;
    Bits was_ = 0;  // a full store, an empty pot: as they were when it was asked
    bool greeted_ = false;
};

// --- The log (docs/MACRO-LOOP.md WP5's headset lines) --------------------------------------------------------

inline std::string Who(const Facts& f) {
    std::string s = std::string(villages::RoleWord(f.role)) + " of " + (f.name.empty() ? villages::IdText(f.village) : f.name);
    return f.tag.empty() ? s : s + " (" + f.tag + ")";
}
// dialogue: headman of Azamo: "Collect" asked (#1): gives 34 Supplies
inline std::string AskLine(const Facts& f, const std::string& label, const Request& r) {
    std::string s = "dialogue: " + Who(f) + ": \"" + label + "\"";
    if (r.ask == Ask::None) return s;
    s += " asked (#" + std::to_string(r.seq) + " " + AskName(r.ask) + ")";
    if (!r.pay.Empty()) s += ": takes " + forge::CostText(r.pay);
    if (!r.get.Empty()) s += (r.pay.Empty() ? ": gives " : ", gives ") + economy::GoodsText(r.get, r.foodGet);
    if (r.food) s += ": takes " + std::to_string(r.food) + " Food";
    if (r.place) s += ": place " + villages::IdText(r.place);
    return s;
}
// dialogue: headman of Azamo: "Collect" -> 34 Supplies (#1)
inline std::string ResultLine(const Facts& f, const std::string& label, const Request& r, const Result& res) {
    std::string s = "dialogue: " + Who(f) + ": \"" + label + "\" -> ";
    const std::string end = " (#" + std::to_string(r.seq) + ")";
    if (!res.ok) return s + "REFUSED: " + (res.why.empty() ? "no reason given" : res.why) + end;
    if (r.ask == Ask::Feed) return s + std::to_string(res.food) + " Food given" + end;
    if (r.ask == Ask::Hire) return s + "one hired for " + std::to_string(r.food) + " Food" + end;
    const Cost& got = r.ask == Ask::Collect ? res.got : r.get;
    return s + (got.Empty() ? std::string("done") : economy::GoodsText(got, r.ask == Ask::Collect ? res.food : 0)) + end;
}

}  // namespace tsv::dialogue
