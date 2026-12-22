// Morale: how the people of a freed village are, and the Food they live on (docs/MORALE.md). The owner,
// 2026-12-22: "Hiring fighters should take food, its what the strawmen fought for, but this means we
// should develop a morale system too, just something that goes up if theyre needs are being met and they
// have food,water,shelter,and supplies."
//
//   One morale a village, shared by its people and the fighters hired from it.
//   Four needs, each met, short or missing:
//     Food      a larder: their own fields and boats fill it, mouths (fighters too) empty it, and the
//               onryō can bring some. Enough for the next hour or so is met
//     Water     the Mongols foul the well when they leave or are beaten off; it clears by itself
//     Shelter   how far the village is rebuilt: the book's restore stage
//     Supplies  what is left in the store: Collect takes it all, and it fills again
//   It goes up for each need that is met, but not while they go hungry: food first. It slips, much more
//   slowly, for each that is missing, and never under its floor. Short does neither. Nothing else moves
//   it, but losing the village.
//   Left alone they get by, and that makes them Steady. Loyal takes plenty in the larder: rice country
//   gets there in its own time, anywhere else someone has to bring it.
//   What it does: how many will hire on, for how much Food each, how well they hold in a fight (WP6's to
//   read), and a little more work in a village that is glad to. Never less work, never a refusal to all:
//   a player who looks after nobody still plays the same game as before.
//
// It runs on the economy's play clock (EconomyPlay.h PlayClock), so nothing happens while the player is
// away, and not at all during a raid or in a village the Mongols hold. The Food the player carries is
// here too: the mod's own count, saved with this beside each slot's territory book, so a load takes both
// back together. The game's save never hears of any of it.
//
// Pure: no game memory, no Windows, no I/O, no clock of its own. Tested by tests/morale_selftest.cpp.
#pragma once

#include <cstdint>
#include <map>
#include <sstream>
#include <string>

#include "game/Economy.h"
#include "game/Gear.h"
#include "game/Territory.h"

namespace tsv::morale {

using economy::kHourMs;
using economy::Trade;
using territory::Phase;

enum class Need : uint8_t { Food, Water, Shelter, Supplies, Count };
inline constexpr int kNeeds = static_cast<int>(Need::Count);
enum class State : uint8_t { Missing, Short, Met };

// How they are, in the one word the player sees. Hungry stands before the others whenever there is no
// food: it is what anyone would say first.
enum class Mood : uint8_t { Hungry, Worn, Wary, Steady, Loyal };
inline const char* MoodName(Mood m) {
    switch (m) {
        case Mood::Hungry: return "Hungry";
        case Mood::Worn: return "Worn";
        case Mood::Wary: return "Wary";
        case Mood::Steady: return "Steady";
        case Mood::Loyal: return "Loyal";
    }
    return "?";
}

// --- The tuning table: every number is a [guess], to be judged in the headset ----------------------------

// What a level of morale is worth. `from`: the level it starts at (0..100).
struct Band {
    Mood mood;
    int from;
    int hires;         // fighters from this village at one time
    int foodEach;      // Food to hire one
    int holdPercent;   // WP6: how well a fighter from here holds (100: as the prefab)
    int workPermille;  // production
};
inline constexpr int kBands = 4;

struct Tuning {
    Band bands[kBands] = {
        {Mood::Worn, 0, 1, 12, 70, 1000},
        {Mood::Wary, 35, 2, 10, 85, 1000},
        {Mood::Steady, 55, 3, 8, 100, 1050},
        {Mood::Loyal, 80, 4, 6, 120, 1150},
    };
    int start = 40;       // a village just freed
    int floor = 25;       // it never slips under this
    int upPerHour = 6;    // for each need met, an hour of play (all four: 24)
    int downPerHour = 2;  // for each missing (all four: 8, a third as fast)

    // Food an hour, by phase (Freed, Restored, Thriving): what its people eat, and what they grow and
    // catch for themselves. Rice country keeps a little more at home than it sends out. A village just
    // freed goes hungry until someone brings food or it is rebuilt; one that is rebuilt feeds itself.
    int eats[3] = {3, 5, 7};
    int grows[3] = {1, 5, 8};
    int riceGrows = 3;
    int fighterEats = 1;   // each fighter hired from it, wherever they are
    int larder = 20;       // the most Food it keeps (what cannot be kept is eaten or given away)
    int larderStart = 0;   // the Mongols ate the rest
    int plenty = 10;       // this much kept is plenty: they give away a bowl and do not count
    int gettingBy = 75;    // without plenty it climbs to here and no further (it does not fall back to it)
    int feedMost = 10;     // one Feed gives this much at most
    // An empty larder: this many mouths going without are a shortage; more is hunger.
    int shortMouths = 1;

    int foulMin = 20;      // minutes of play a fouled well takes to clear (cloudy for the last half)

    // The store, in minutes of the village's own production lying there.
    int suppliesMetMin = 45;
    int suppliesShortMin = 15;
};

// --- A village's people --------------------------------------------------------------------------------------

// Morale and Food are kept in units an hour's rate adds without rounding: points x ms, and Food x ms.
struct Folk {
    int64_t moraleMs = static_cast<int64_t>(Tuning{}.start) * static_cast<int64_t>(kHourMs);
    int64_t larderMs = 0;
    uint64_t foulMs = 0;  // until the water is clean again
    int fighters = 0;     // hired from here and alive (WP6)

    int Level() const { return static_cast<int>(moraleMs / static_cast<int64_t>(kHourMs)); }
    int Larder() const { return static_cast<int>(larderMs / static_cast<int64_t>(kHourMs)); }
};

// What the book says of the village now.
struct Sight {
    Phase phase = Phase::Freed;
    int restore = 0;
    uint64_t stockMs = 0;
    uint64_t ratePermille = 0;  // Economy.h RatePermille: what it makes now
    Trade trade = Trade::Rice;
    bool on = true;             // villages.txt `off`: its people are left as they are
};

inline int PhaseIndex(Phase p) { return p == Phase::Thriving ? 2 : p == Phase::Restored ? 1 : 0; }
inline bool Lives(const Sight& s) { return s.on && territory::HolderOf(s.phase) == territory::Holder::You; }

// Food an hour: mouths, and what comes in.
inline int Eats(const Folk& f, const Sight& s, const Tuning& t = Tuning{}) {
    return t.eats[PhaseIndex(s.phase)] + t.fighterEats * (f.fighters < 0 ? 0 : f.fighters);
}
inline int Grows(const Sight& s, const Tuning& t = Tuning{}) {
    return t.grows[PhaseIndex(s.phase)] + (s.trade == Trade::Rice ? t.riceGrows : 0);
}

struct Needs {
    State of[kNeeds] = {State::Missing, State::Missing, State::Missing, State::Missing};
    bool plenty = false;  // Food met, and plenty kept besides
    State operator[](Need n) const { return of[static_cast<int>(n)]; }
    int Count(State s) const {
        int n = 0;
        for (const State x : of) n += x == s;
        return n;
    }
};
inline bool operator==(const Needs& a, const Needs& b) {
    for (int i = 0; i < kNeeds; ++i) {
        if (a.of[i] != b.of[i]) return false;
    }
    return a.plenty == b.plenty;
}
inline bool operator!=(const Needs& a, const Needs& b) { return !(a == b); }

inline Needs NeedsOf(const Folk& f, const Sight& s, const Tuning& t = Tuning{}) {
    Needs n;
    // Food: an hour's meals in the larder; or none kept, but as much coming in as is eaten.
    const int eats = Eats(f, s, t), without = eats - Grows(s, t);
    const auto food = [&]() -> State {
        if (without <= 0 || f.larderMs >= static_cast<int64_t>(eats) * static_cast<int64_t>(kHourMs)) return State::Met;
        if (f.larderMs > 0 || without <= t.shortMouths) return State::Short;
        return State::Missing;
    };
    n.of[static_cast<int>(Need::Food)] = food();
    n.plenty = n[Need::Food] == State::Met && f.larderMs >= static_cast<int64_t>(t.plenty) * static_cast<int64_t>(kHourMs);
    const uint64_t foul = static_cast<uint64_t>(t.foulMin) * 60000ull;
    n.of[static_cast<int>(Need::Water)] = f.foulMs == 0 ? State::Met : f.foulMs * 2 <= foul ? State::Short : State::Missing;
    n.of[static_cast<int>(Need::Shelter)] = s.restore >= 2 ? State::Met : s.restore == 1 ? State::Short : State::Missing;
    // The store: how many minutes of their own work lie in it. A village that makes nothing now has
    // what it has.
    const uint64_t rate = s.ratePermille ? s.ratePermille : 1000;
    const uint64_t stock = s.stockMs > economy::kMostSpanMs ? economy::kMostSpanMs : s.stockMs;
    const uint64_t minutes = stock * 1000ull / rate / 60000ull;
    n.of[static_cast<int>(Need::Supplies)] = minutes >= static_cast<uint64_t>(t.suppliesMetMin)     ? State::Met
                                             : minutes >= static_cast<uint64_t>(t.suppliesShortMin) ? State::Short
                                                                                                    : State::Missing;
    return n;
}

// What morale is worth at this level (by value: the table may be a temporary).
inline Band BandOf(int level, const Tuning& t = Tuning{}) {
    Band at = t.bands[0];
    for (const Band& b : t.bands) {
        if (level >= b.from) at = b;
    }
    return at;
}

inline Mood MoodOf(const Folk& f, const Needs& n, const Tuning& t = Tuning{}) {
    if (n[Need::Food] == State::Missing) return Mood::Hungry;
    return BandOf(f.Level(), t).mood;
}

// `elapsedMs` of play. Nothing in a raid, under the Mongols, or in a village turned off.
inline void Step(Folk* f, const Sight& s, uint64_t elapsedMs, const Tuning& t = Tuning{}) {
    if (!Lives(s) || elapsedMs == 0) return;
    const int64_t hour = static_cast<int64_t>(kHourMs);
    const int64_t ms = static_cast<int64_t>(elapsedMs > economy::kMostSpanMs ? economy::kMostSpanMs : elapsedMs);
    // What they need is read first: this step is lived with what was there when it began.
    const Needs n = NeedsOf(*f, s, t);
    f->larderMs += static_cast<int64_t>(Grows(s, t) - Eats(*f, s, t)) * ms;
    const int64_t most = static_cast<int64_t>(t.larder) * hour;
    f->larderMs = f->larderMs < 0 ? 0 : f->larderMs > most ? most : f->larderMs;
    f->foulMs = f->foulMs > static_cast<uint64_t>(ms) ? f->foulMs - static_cast<uint64_t>(ms) : 0;
    const int up = n[Need::Food] == State::Missing ? 0 : n.Count(State::Met) * t.upPerHour;  // nobody cheers up on an empty bowl
    const int64_t change = static_cast<int64_t>(up - n.Count(State::Missing) * t.downPerHour) * ms;
    const int64_t low = static_cast<int64_t>(t.floor) * hour;
    const int64_t reach = static_cast<int64_t>(n.plenty ? 100 : t.gettingBy) * hour;
    const int64_t high = reach > f->moraleMs ? reach : f->moraleMs;
    const int64_t to = f->moraleMs + change;
    if (change > 0) f->moraleMs = to > high ? high : to;
    if (change < 0 && f->moraleMs > low) f->moraleMs = to < low ? low : to;
}

// --- What happens to a village --------------------------------------------------------------------------------

// The Mongols were driven out of it, or off it: the well is fouled.
inline void Fouled(Folk* f, const Tuning& t = Tuning{}) { f->foulMs = static_cast<uint64_t>(t.foulMin) * 60000ull; }
// They took it: the larder is theirs, and what trust there was beyond a beginning is gone. The fighters
// hired from it are with the player, and stay.
inline void Taken(Folk* f, const Tuning& t = Tuning{}) {
    f->larderMs = 0;
    const int64_t start = static_cast<int64_t>(t.start) * static_cast<int64_t>(kHourMs);
    if (f->moraleMs > start) f->moraleMs = start;
}

// --- Hiring (WP6 spawns them; these are the rules it asks) ----------------------------------------------------

// How many more will come from here now. Hungry or not: a bowl is what they come for.
inline int HiresLeft(const Folk& f, const Tuning& t = Tuning{}) {
    const int left = BandOf(f.Level(), t).hires - (f.fighters < 0 ? 0 : f.fighters);
    return left < 0 ? 0 : left;
}

// --- All of it, and the Food carried: one save slot's ----------------------------------------------------------

struct Ledger {
    int food = 0;  // what the player carries
    std::map<uint64_t, Folk> folk;

    Folk& Of(uint64_t id, const Tuning& t = Tuning{}) {
        const auto it = folk.find(id);
        if (it != folk.end()) return it->second;
        Folk f;
        f.moraleMs = static_cast<int64_t>(t.start) * static_cast<int64_t>(kHourMs);
        f.larderMs = static_cast<int64_t>(t.larderStart) * static_cast<int64_t>(kHourMs);
        return folk[id] = f;
    }
    const Folk* Find(uint64_t id) const {
        const auto it = folk.find(id);
        return it == folk.end() ? nullptr : &it->second;
    }
    void Give(int n) {
        if (n <= 0) return;
        food = n > gear::kMostStock - food ? gear::kMostStock : food + n;
    }

    // Beside the book's file. A newer version's words are ignored; a broken line is skipped.
    std::string Save() const {
        std::ostringstream o;
        o << "folk 1\nfood " << food << '\n';
        for (const auto& [id, f] : folk) {
            o << "village " << id << ' ' << f.moraleMs << ' ' << f.larderMs << ' ' << f.foulMs << ' ' << f.fighters << '\n';
        }
        return o.str();
    }
    // False: not this file (an empty ledger then).
    static bool Load(const std::string& text, Ledger* out, const Tuning& t = Tuning{}) {
        *out = Ledger{};
        std::istringstream in(text);
        std::string row, word;
        int version = 0;
        if (!std::getline(in, row)) return false;
        std::istringstream head(row);
        if (!(head >> word >> version) || word != "folk" || version < 1) return false;
        const int64_t hour = static_cast<int64_t>(kHourMs);
        const auto within = [](int64_t v, int64_t low, int64_t high) { return v < low ? low : v > high ? high : v; };
        while (std::getline(in, row)) {
            std::istringstream r(row);
            if (!(r >> word)) continue;
            if (word == "food") {
                long long n = 0;
                if (r >> n) out->food = static_cast<int>(within(n, 0, gear::kMostStock));
            } else if (word == "village") {
                uint64_t id = 0;
                Folk f;
                long long morale = 0, larder = 0, foul = 0, fighters = 0;
                if (!(r >> id >> morale >> larder >> foul >> fighters) || !id) continue;
                f.moraleMs = within(morale, 0, 100 * hour);
                f.larderMs = within(larder, 0, static_cast<int64_t>(t.larder) * hour);
                f.foulMs = static_cast<uint64_t>(within(foul, 0, static_cast<int64_t>(t.foulMin) * 60000));
                f.fighters = static_cast<int>(within(fighters, 0, 64));
                out->folk[id] = f;
            }
        }
        return true;
    }
};

// How much one Feed gives: what is carried, what the larder still takes, feedMost.
inline int FeedLot(int carried, const Folk& f, const Tuning& t = Tuning{}) {
    const int room = static_cast<int>((static_cast<int64_t>(t.larder) * static_cast<int64_t>(kHourMs) - f.larderMs) /
                                      static_cast<int64_t>(kHourMs));
    int n = carried < room ? carried : room;
    n = n < t.feedMost ? n : t.feedMost;
    return n < 0 ? 0 : n;
}
// Why not now (nullptr: go on). Player-facing.
inline const char* FeedRefusal(int carried, const Folk& f, const Sight& s, const Tuning& t = Tuning{}) {
    if (s.phase == Phase::UnderThreat) return "defend it first";
    if (territory::HolderOf(s.phase) != territory::Holder::You) return "the Mongols hold it";
    if (!s.on) return "this village trades nothing now";
    if (carried <= 0) return "you carry no Food";
    if (FeedLot(carried, f, t) <= 0) return "their larder is full";
    return nullptr;
}
// The Food given (0: refused, nothing changed).
inline int Feed(Ledger* l, uint64_t id, const Sight& s, const Tuning& t = Tuning{}) {
    Folk& f = l->Of(id, t);
    if (FeedRefusal(l->food, f, s, t)) return 0;
    const int n = FeedLot(l->food, f, t);
    l->food -= n;
    f.larderMs += static_cast<int64_t>(n) * static_cast<int64_t>(kHourMs);
    return n;
}

// One fighter from `id` for `price` Food, both or neither. False: none will come, or too little Food.
inline bool Hire(Ledger* l, uint64_t id, int price, const Tuning& t = Tuning{}) {
    Folk& f = l->Of(id, t);
    if (price < 0 || l->food < price || HiresLeft(f, t) <= 0) return false;
    l->food -= price;
    ++f.fighters;
    return true;
}
// One of them is gone: dead, or sent home. One mouth less.
inline void Gone(Ledger* l, uint64_t id) {
    Folk& f = l->Of(id);
    if (f.fighters > 0) --f.fighters;
}

// --- Words ------------------------------------------------------------------------------------------------------

inline const char* NeedName(Need n) {
    switch (n) {
        case Need::Food: return "Food";
        case Need::Water: return "Water";
        case Need::Shelter: return "Shelter";
        case Need::Supplies: return "Supplies";
        default: return "?";
    }
}
// One word for each state of each need, so it is read and not only coloured.
inline const char* StateWord(Need n, State s) {
    static constexpr const char* kWords[kNeeds][3] = {
        {"none", "short", "enough"}, {"foul", "cloudy", "clean"}, {"none", "patched", "sound"}, {"none", "low", "enough"}};
    return kWords[static_cast<int>(n)][static_cast<int>(s)];
}
inline const char* NeedWord(const Needs& n, Need x) { return x == Need::Food && n.plenty ? "plenty" : StateWord(x, n[x]); }
inline const char* NeedPicture(Need n) {
    switch (n) {
        case Need::Food: return "food";
        case Need::Water: return "water";
        case Need::Shelter: return "shelter";
        default: return "stores";
    }
}

// The War page's line: how they are, and the two worst of what they lack.
//   "Azamo: Hungry. Food none, water cloudy"   "Azamo: Loyal. They have what they need"
inline std::string FolkLine(const std::string& village, Mood mood, const Needs& n) {
    std::string lack;
    int said = 0;
    for (const State s : {State::Missing, State::Short}) {
        for (int i = 0; i < kNeeds && said < 2; ++i) {
            if (n.of[i] != s) continue;
            std::string name = NeedName(static_cast<Need>(i));
            if (said) name[0] = static_cast<char>(name[0] - 'A' + 'a');
            lack += (said ? ", " : "") + name + " " + StateWord(static_cast<Need>(i), s);
            ++said;
        }
    }
    return village + ": " + MoodName(mood) + ". " + (said ? lack : "They have what they need");
}

// The log's: every number. "Azamo Wary 43 (food short: 2.4 of 20, +5 -6 an hour, 1 fighter(s); water foul,
// 12 min; shelter sound; supplies none)"
inline std::string LogText(const std::string& village, const Folk& f, const Sight& s, const Tuning& t = Tuning{}) {
    const Needs n = NeedsOf(f, s, t);
    const auto word = [&](Need x) { return NeedWord(n, x); };
    std::ostringstream o;
    o << village << ' ' << MoodName(MoodOf(f, n, t)) << ' ' << f.Level() << " (food " << word(Need::Food) << ": "
      << f.larderMs / static_cast<int64_t>(kHourMs / 10) / 10 << '.' << f.larderMs / static_cast<int64_t>(kHourMs / 10) % 10
      << " of " << t.larder << ", +" << Grows(s, t) << " -" << Eats(f, s, t) << " an hour, " << f.fighters
      << " fighter(s); water " << word(Need::Water);
    if (f.foulMs) o << ", " << (f.foulMs + 59999) / 60000 << " min";
    o << "; shelter " << word(Need::Shelter) << "; supplies " << word(Need::Supplies) << ')';
    return o.str();
}

}  // namespace tsv::morale
