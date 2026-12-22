// Offline checks for a village's morale and its Food (src/game/Morale.h, docs/MORALE.md): the four needs
// from the book, how fast it goes up and slips, the floor, no change while nobody plays or in a raid, a
// player who looks after nobody, what morale is worth, feeding and hiring (both or neither), the file, a
// death right after a payment, and the words.
//   build\bin\morale_selftest.exe
//   build\bin\morale_selftest.exe --play     prints a few villages hour by hour, to judge the numbers

#include <cctype>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "game/EconomyPlay.h"
#include "game/MenuArt.h"
#include "game/Morale.h"

namespace {

using namespace tsv::morale;
namespace ec = tsv::economy;
namespace tt = tsv::territory;

int g_checks = 0, g_failures = 0;
void Check(const std::string& name, bool ok) {
    ++g_checks;
    if (ok) return;
    ++g_failures;
    std::printf("FAIL %s\n", name.c_str());
}

constexpr uint64_t kH = kHourMs;
constexpr uint64_t kMin = 60000;
const Tuning kT;

// A village at a phase, its store with an hour in it.
Sight Seen(Phase p, Trade trade = Trade::Weavers, uint64_t stock = 2 * kH) {
    Sight s;
    s.phase = p;
    s.restore = p == Phase::Thriving ? 3 : p == Phase::Restored ? 2 : 0;
    s.stockMs = stock;
    s.ratePermille = ec::RatePermille(p, 0);
    s.trade = trade;
    return s;
}
Folk With(int morale, int larder = 0, int fighters = 0) {
    Folk f;
    f.moraleMs = static_cast<int64_t>(morale) * static_cast<int64_t>(kH);
    f.larderMs = static_cast<int64_t>(larder) * static_cast<int64_t>(kH);
    f.fighters = fighters;
    return f;
}
void Live(Folk* f, const Sight& s, uint64_t ms) {
    for (uint64_t at = 0; at < ms; at += 1000) Step(f, s, 1000);
}

void Needs4() {
    // Food: the larder against the mouths, fighters among them.
    const auto food = [](const Folk& f, const Sight& s) { return NeedsOf(f, s)[Need::Food]; };
    Check("food: just freed, nothing kept: none", food(With(40), Seen(Phase::Freed)) == State::Missing);
    Check("food: an hour's meals: enough", food(With(40, 3), Seen(Phase::Freed)) == State::Met);
    Check("food: less than that: short", food(With(40, 2), Seen(Phase::Freed)) == State::Short);
    Check("food: rebuilt, it feeds itself", food(With(40), Seen(Phase::Restored)) == State::Met);
    Check("food: rice country feeds itself at once", food(With(40), Seen(Phase::Freed, Trade::Rice)) == State::Met);
    Check("food: one fighter more than the fields feed: short", food(With(40, 0, 1), Seen(Phase::Restored)) == State::Short);
    Check("food: two: none", food(With(40, 0, 2), Seen(Phase::Restored)) == State::Missing);
    Check("food: rice country feeds three of them", food(With(40, 0, 3), Seen(Phase::Restored, Trade::Rice)) == State::Met);
    Check("food: thriving feeds one", food(With(40, 0, 1), Seen(Phase::Thriving)) == State::Met);
    // Water: fouled when they leave, clear by itself.
    Folk w = With(40, 20);
    const auto water = [&] { return NeedsOf(w, Seen(Phase::Restored))[Need::Water]; };
    Check("water: clean", water() == State::Met);
    Fouled(&w);
    Check("water: foul", water() == State::Missing);
    Live(&w, Seen(Phase::Restored), 10 * kMin);
    Check("water: cloudy after half of it", water() == State::Short);
    Live(&w, Seen(Phase::Restored), 10 * kMin);
    Check("water: clean again, and nobody did anything", water() == State::Met && w.foulMs == 0);
    // Shelter: the book's restore stage.
    Sight s = Seen(Phase::Freed);
    const auto shelter = [&](int restore) {
        s.restore = restore;
        return NeedsOf(With(40), s)[Need::Shelter];
    };
    Check("shelter: by the restore stage", shelter(0) == State::Missing && shelter(1) == State::Short && shelter(2) == State::Met &&
                                               shelter(3) == State::Met);
    // Supplies: what Collect left.
    const auto stores = [](Phase p, uint64_t stock) { return NeedsOf(With(40), Seen(p, Trade::Mine, stock))[Need::Supplies]; };
    Check("supplies: all collected: none", stores(Phase::Restored, 0) == State::Missing);
    Check("supplies: a quarter of an hour's work: low", stores(Phase::Restored, 15 * kMin) == State::Short);
    Check("supplies: three quarters: enough", stores(Phase::Restored, 45 * kMin) == State::Met);
    Check("supplies: by their own pace", stores(Phase::Freed, 45 * kMin / 2) == State::Met && stores(Phase::Thriving, 45 * kMin) == State::Short);
    Check("supplies: a full store is enough at any cap", stores(Phase::Restored, ec::CapMs(1000)) == State::Met);
}

void UpAndDown() {
    // All four met: up 24 an hour.
    Folk f = With(40, 20);
    Live(&f, Seen(Phase::Restored), kH);
    Check("up: four needs met", f.Level() == 64);
    Live(&f, Seen(Phase::Restored), 5 * kH);
    Check("up: to 100 and no further", f.Level() == 100);
    // Getting by makes them Steady; Loyal takes plenty. What was won with plenty is not lost with it.
    f = With(70);
    Live(&f, Seen(Phase::Restored), 5 * kH);
    Check("up: getting by: Steady and no further", f.Level() == kT.gettingBy && BandOf(f.Level()).mood == Mood::Steady);
    f = With(90, 5);
    Live(&f, Seen(Phase::Restored), 5 * kH);
    Check("up: without plenty it does not fall back", f.Level() == 90);
    // Hungry: nothing goes up, whatever else is well.
    f = With(60, 0, 4);
    Live(&f, Seen(Phase::Restored), kH);
    Check("hungry: it does not go up", f.Level() < 60 && f.Level() >= 57);
    // All four missing: down 8 an hour, a third as fast; and to the floor, not under it.
    f = With(60);
    Fouled(&f);
    Sight bad = Seen(Phase::Freed, Trade::Mine, 0);
    Step(&f, bad, 6 * kMin);
    Check("down: slowly", f.moraleMs == static_cast<int64_t>(60 * kH - 8 * 6 * kMin));
    Live(&f, bad, 60 * kH);
    Check("down: to the floor", f.Level() == kT.floor);
    Check("down: never a third of the way up in the same time", kT.downPerHour * 3 <= kT.upPerHour);
    f = With(10);  // an odd file: under the floor it is not pushed further, and it climbs
    Live(&f, bad, kH);
    Check("down: what is under the floor stays", f.Level() == 10);
    f.larderMs = static_cast<int64_t>(20 * kH);
    Live(&f, Seen(Phase::Restored), kH);
    Check("up: from anywhere", f.Level() > 30);
    // From the floor, well looked after: loyal in under three hours of play.
    f = With(kT.floor, 20);
    uint64_t ms = 0;
    while (BandOf(f.Level()).mood != Mood::Loyal && ms < 20 * kH) {
        Step(&f, Seen(Phase::Restored), 1000);
        ms += 1000;
    }
    Check("up: no death spiral: loyal from the floor in under 3 h", ms < 3 * kH);
    // Small steps and one large one end alike (no rounding lost).
    Folk a = With(40, 6), b = a;
    for (int i = 0; i < 3600; ++i) Step(&a, Seen(Phase::Thriving), 16);
    Step(&b, Seen(Phase::Thriving), 3600 * 16);
    Check("step: no rounding lost", a.moraleMs == b.moraleMs && a.larderMs == b.larderMs);
    Folk h = With(40, 12);
    Step(&h, Seen(Phase::Thriving), ~0ull);
    Check("step: a huge time is held", h.Level() == 100 && h.Larder() == kT.larder);
}

void NotNow() {
    const Folk was = [] {
        Folk f = With(50, 5, 2);
        Fouled(&f);
        return f;
    }();
    const auto same = [&](const Sight& s, uint64_t ms) {
        Folk f = was;
        Step(&f, s, ms);
        return f.moraleMs == was.moraleMs && f.larderMs == was.larderMs && f.foulMs == was.foulMs && f.fighters == was.fighters;
    };
    Check("still: no time played", same(Seen(Phase::Freed), 0));
    for (const Phase p : {Phase::UnderThreat, Phase::Retaken, Phase::Held, Phase::DugIn3, Phase::Contested}) {
        Check(std::string("still: ") + tt::PhaseName(p), same(Seen(p), kH));
    }
    Sight off = Seen(Phase::Freed);
    off.on = false;
    Check("still: a village turned off", same(off, kH));
}

// A player who never feeds, never leaves anything and never looks: the game is as it was.
void Ignored() {
    Folk f = With(kT.start);
    Fouled(&f);
    // Freed for an hour, then rebuilt; everything collected every ten minutes.
    int least = 100;
    for (int minute = 0; minute < 600; ++minute) {
        const Phase p = minute < 60 ? Phase::Freed : Phase::Restored;
        const uint64_t stock = static_cast<uint64_t>(minute % 10) * kMin;
        Live(&f, Seen(p, Trade::Mine, stock), kMin);
        least = f.Level() < least ? f.Level() : least;
    }
    Check("ignored: never under the floor", least >= kT.floor);
    Check("ignored: somebody still hires on", HiresLeft(f) >= 1);
    Check("ignored: they get by, and no better than that", BandOf(f.Level()).mood == Mood::Steady);
    // The same ten hours with ten Food brought once, when it was rebuilt.
    Folk fed = With(kT.start);
    Live(&fed, Seen(Phase::Freed), kH);
    fed.larderMs = static_cast<int64_t>(10 * kH);
    Live(&fed, Seen(Phase::Restored), 3 * kH);
    Check("looked after: Loyal, and it is felt", BandOf(fed.Level()).mood == Mood::Loyal);
    for (const Band& b : kT.bands) {
        Check("ignored: morale never takes work away", b.workPermille >= 1000);
        Check("ignored: somebody always comes", b.hires >= 1);
    }
    std::printf("ignored for 10 h: lowest %d, then %d\n", least, f.Level());
}

void Bands() {
    for (int i = 1; i < kBands; ++i) {
        const Band &a = kT.bands[i - 1], &b = kT.bands[i];
        Check("bands: each is worth more than the one under it", b.from > a.from && b.hires >= a.hires && b.foodEach < a.foodEach &&
                                                                     b.holdPercent > a.holdPercent && b.workPermille >= a.workPermille);
    }
    Check("bands: from nothing", kT.bands[0].from == 0);
    Check("bands: by level", BandOf(0).mood == Mood::Worn && BandOf(34).mood == Mood::Worn && BandOf(35).mood == Mood::Wary &&
                                 BandOf(79).mood == Mood::Steady && BandOf(80).mood == Mood::Loyal && BandOf(100).mood == Mood::Loyal);
    const Sight s = Seen(Phase::Restored);
    Check("mood: Hungry before the others", MoodOf(With(90, 0, 4), NeedsOf(With(90, 0, 4), s)) == Mood::Hungry);
    Check("mood: else by level", MoodOf(With(90), NeedsOf(With(90), s)) == Mood::Loyal);
    Check("start: Wary", BandOf(kT.start).mood == Mood::Wary);
    Check("hires: what is left", HiresLeft(With(90, 0, 1)) == 3 && HiresLeft(With(40, 0, 2)) == 0 && HiresLeft(With(25, 0, 4)) == 0);
    // An hour of a freed rice village hires somebody at most prices; two camps do without one.
    ec::Verdicts plain;
    Check("prices: an hour of rebuilt rice country hires one at any mood",
          ec::WaitingFood(kH, Trade::Rice, 0.0f) >= kT.bands[0].foodEach);
    Check("prices: two small camps hire one without a rice village",
          2 * ec::FallFood(tt::Kind::Camp, 0, plain, 0.0f) >= kT.bands[0].foodEach);
}

void FeedAndHire() {
    Ledger l;
    const Sight s = Seen(Phase::Freed);
    Check("feed: nothing carried", Feed(&l, 1, s) == 0 && std::string(FeedRefusal(0, l.Of(1), s)) == "you carry no Food");
    l.food = 34;
    Check("feed: ten at a time", Feed(&l, 1, s) == 10 && l.food == 24 && l.Of(1).Larder() == 10);
    Check("feed: the pot is on", NeedsOf(l.Of(1), s)[Need::Food] == State::Met);
    Check("feed: to what the larder takes", Feed(&l, 1, s) == 10 && Feed(&l, 1, s) == 0 && l.food == 14 &&
                                                std::string(FeedRefusal(14, l.Of(1), s)) == "their larder is full");
    Check("feed: not in a raid", std::string(FeedRefusal(5, With(40), Seen(Phase::UnderThreat))) == "defend it first");
    Check("feed: not the Mongols", std::string(FeedRefusal(5, With(40), Seen(Phase::Retaken))) == "the Mongols hold it");
    Folk part = With(40);
    part.larderMs = static_cast<int64_t>(19 * kH + kH / 2);
    Check("feed: half a place is no place", FeedLot(5, part) == 0);
    // Conservation: what leaves the pack is in the larder.
    Ledger k;
    k.food = 7;
    const int given = Feed(&k, 2, s);
    Check("feed: nothing lost on the way", given == 7 && k.food == 0 && k.Of(2).larderMs == static_cast<int64_t>(7 * kH));

    l = Ledger{};
    l.food = 25;
    Check("hire: both or neither", Hire(&l, 3, 10) && l.food == 15 && l.Of(3).fighters == 1);
    Check("hire: as many as are willing", Hire(&l, 3, 10) && !Hire(&l, 3, 0) && l.food == 5 && l.Of(3).fighters == 2);
    Check("hire: too little Food takes nothing", !Hire(&l, 4, 6) && l.food == 5 && l.Of(4).fighters == 0);
    Check("hire: a price is never paid to the player", !Hire(&l, 4, -5) && l.food == 5);
    Gone(&l, 3);
    Gone(&l, 3);
    Gone(&l, 3);
    Check("gone: a mouth less, never less than none", l.Of(3).fighters == 0);
}

void Village() {
    Folk f = With(90, 12, 2);
    Taken(&f);
    Check("taken: the larder is theirs, the trust begins again", f.larderMs == 0 && f.Level() == kT.start && f.fighters == 2);
    f = With(28, 3);
    Taken(&f);
    Check("taken: it does not raise them", f.Level() == 28);
}

void File() {
    Ledger l;
    l.food = 14;
    l.Of(0x9988E08C5C2AC3FCull) = With(43, 7, 2);
    Fouled(&l.Of(5));
    Ledger back;
    Check("file: read back", Ledger::Load(l.Save(), &back) && back.Save() == l.Save() && back.food == 14 && back.folk.size() == 2 &&
                                 back.Of(5).foulMs == l.Of(5).foulMs);
    Check("file: not this one", !Ledger::Load("campaign 1 0 0\n", &back) && back.food == 0 && back.folk.empty() && !Ledger::Load("", &back));
    Check("file: held to what can be", Ledger::Load("folk 1\nfood -4\nvillage 7 99999999999999 -5 99999999999 900\n", &back) && back.food == 0 &&
                                           back.Of(7).Level() == 100 && back.Of(7).larderMs == 0 && back.Of(7).fighters == 64 &&
                                           back.Of(7).foulMs == static_cast<uint64_t>(kT.foulMin) * kMin);
    Check("file: a newer one, a broken line", Ledger::Load("folk 2 x\nfood 3\nsongs 4\nvillage 7\nvillage 8 0 0 0 0 later\n", &back) &&
                                                  back.food == 3 && back.folk.size() == 1);
}

// The economy's step and this one together, over a real book (EconomyPlay.h AccrueBook, LiveBook).
void Together() {
    tt::Book b;
    tt::Place p;
    p.id = 1;
    p.kind = tt::Kind::Village;
    p.name = "Azamo";
    p.x = 100;
    p.y = -500000;
    b.Know(p);
    const tsv::kilevel::Config ki;
    const tsv::villages::Table table = tsv::villages::Parse("1 Azamo izuhara weavers 3h on\n");
    Ledger folk;
    b.Move(1, tt::State::Freed, "x", 1);
    Fouled(&folk.Of(1));
    std::vector<std::string> said;
    const auto play = [&](uint64_t ms) {
        for (uint64_t at = 0; at < ms; at += 1000) {
            const ec::Work work = ec::WorkOf(folk);
            const std::vector<ec::Lot> lots = ec::AccrueBook(b, table, ki, 1000, ec::Tuning{}, &work);
            for (const std::string& l : ec::LiveBook(&folk, lots, 1000)) said.push_back(l);
        }
    };
    const auto mood = [&] {
        const auto lots = ec::AccrueBook(b, table, ki, 0);
        const Sight s = lots.at(0).Seen();
        return MoodOf(folk.Of(1), NeedsOf(folk.Of(1), s));
    };
    play(5 * kMin);
    Check("together: freed: hungry", mood() == Mood::Hungry);
    folk.food = 10;
    Feed(&folk, 1, ec::AccrueBook(b, table, ki, 0).at(0).Seen());
    Check("together: fed: at once not", mood() != Mood::Hungry);
    b.SetRestore(1, 2);
    play(3 * kH);
    Check("together: looked after: loyal", mood() == Mood::Loyal);
    // Loyal people work more: 15% over the same hour.
    b.SetStock(1, 0);
    play(kH / 2);
    tt::Place now;
    b.Get(1, &now);
    Check("together: and it shows in the store", now.stockMs == kH / 2 * 1150 / 1000);
    // A log line a change, not a line a second.
    std::printf("together: %zu lines in 3.6 h of play, the last: %s\n", said.size(), said.empty() ? "" : said.back().c_str());
    Check("together: the log says changes only", said.size() >= 4 && said.size() <= 20);
    // A raid: everything stands still.
    const Folk before = folk.Of(1);
    b.Move(1, tt::State::Raided, "raid", 2);
    play(kH);
    Check("together: a raid stops it", folk.Of(1).moraleMs == before.moraleMs && folk.Of(1).larderMs == before.larderMs);
}

// A death after a payment, before the next save: the items stay (the gear's ledger), the Food's file goes
// back; the load makes it good, once each time, and never twice (EconomyPlay.h PaidMemory).
void Deaths() {
    ec::PaidMemory m;
    m.Loaded("auto");
    Ledger folk;
    folk.food = 4;
    m.Writing("auto");
    const std::string saved = folk.Save();
    folk.Give(12);
    m.Paid(7, 0, 12);
    Feed(&folk, 7, Seen(Phase::Freed));  // and ten of it given away
    for (int death = 0; death < 3; ++death) {
        Ledger::Load(saved, &folk);
        folk.Give(m.FoodPaid("auto", 0));
        m.Loaded("auto");
        Check("death: what was collected is there once, what was given is back too", folk.food == 16 && folk.Of(7).larderMs == 0);
    }
    // Two payments since the save; another playthrough's save has nothing to do with it.
    m.Paid(8, 0, 5);
    Check("death: every payment since", m.FoodPaid("auto", 0) == 17 && m.FoodPaid("manual_0002", 0) == 0);
    Check("death: not when the items went back too", m.FoodPaid("auto", 1) == 0);
    m.Writing("auto");
    Check("death: a save written since has it", m.FoodPaid("auto", 0) == 0);
    // Collect, die, load, again and again: the stock is empty and the Food never grows.
    m.Paid(9, 0, 6);
    int most = 0;
    for (int i = 0; i < 20; ++i) {
        folk = Ledger{};
        folk.Give(m.FoodPaid("auto", 0));
        most = folk.food > most ? folk.food : most;
        m.Loaded("auto");
        Check("death: the village starts empty", m.AlreadyPaid("auto", 0) == std::vector<uint64_t>{9});
    }
    Check("death: no farming by dying", most == 6);
}

void Words() {
    std::set<std::string> pictures;
    for (int i = 0; i < kNeeds; ++i) {
        const Need n = static_cast<Need>(i);
        Check(std::string("words: a picture: ") + NeedName(n), tsv::menuart::Has(NeedPicture(n)) && pictures.insert(NeedPicture(n)).second);
        std::set<std::string> states;
        for (const State s : {State::Missing, State::Short, State::Met}) {
            const std::string w = StateWord(n, s);
            Check("words: one word a state, each its own: " + w, w.find(' ') == std::string::npos && states.insert(w).second);
        }
    }
    for (const Mood m : {Mood::Hungry, Mood::Worn, Mood::Wary, Mood::Steady, Mood::Loyal}) {
        Check("words: one word a mood", std::string(MoodName(m)).find(' ') == std::string::npos);
    }
    Folk f = With(40);
    Fouled(&f);
    const Needs n = NeedsOf(f, Seen(Phase::Freed));
    Check("line: the two worst", FolkLine("Azamo", MoodOf(f, n), n) == "Azamo: Hungry. Food none, water foul");
    const Needs good = NeedsOf(With(90, 20), Seen(Phase::Restored));
    Check("words: plenty", std::string(NeedWord(good, Need::Food)) == "plenty");
    Check("line: nothing lacking", FolkLine("Azamo", Mood::Loyal, good) == "Azamo: Loyal. They have what they need");
    const std::string line = FolkLine("Azamo", MoodOf(f, n), n);
    bool digit = false;
    for (const char c : line) digit = digit || std::isdigit(static_cast<unsigned char>(c));
    Check("line: no bare number", !digit);
    std::printf("log: %s\n", LogText("Azamo", f, Seen(Phase::Freed)).c_str());
}

// --play: a few villages, an hour a line.
void Play() {
    struct Case {
        const char* what;
        Trade trade;
        int feedAt, fighters;
        bool collects;
    };
    for (const Case& c : {Case{"left alone, all collected each hour", Trade::Mine, -1, 0, true}, Case{"fed once at the start", Trade::Mine, 0, 0, false},
                          Case{"rice country", Trade::Rice, -1, 0, false}, Case{"four fighters, never fed", Trade::Mine, -1, 4, false},
                          Case{"four fighters, fed every three hours", Trade::Mine, 3, 4, false}}) {
        std::printf("\n%s\n", c.what);
        Folk f = With(kT.start);
        Fouled(&f);
        uint64_t stock = 0;
        for (int h = 0; h < 8; ++h) {
            const Phase p = h < 1 ? Phase::Freed : h < 4 ? Phase::Restored : Phase::Thriving;
            if (c.feedAt >= 0 && (c.feedAt == 0 ? h == 0 : h % c.feedAt == 0)) f.larderMs += static_cast<int64_t>(FeedLot(20, f)) * static_cast<int64_t>(kH);
            f.fighters = h >= 1 ? c.fighters : 0;
            if (c.collects) stock = 0;
            for (int s = 0; s < 3600; ++s) {
                const ec::Accrual a = ec::Accrue(stock, 1000, p, 0);
                stock = a.stockMs;
                Step(&f, Seen(p, c.trade, stock), 1000);
            }
            std::printf("  %d h: %s\n", h + 1, LogText("it", f, Seen(p, c.trade, stock)).c_str());
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && !std::strcmp(argv[1], "--play")) {
        Play();
        return 0;
    }
    Needs4();
    UpAndDown();
    NotNow();
    Ignored();
    Bands();
    FeedAndHire();
    Village();
    File();
    Together();
    Deaths();
    Words();
    std::printf("morale_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
