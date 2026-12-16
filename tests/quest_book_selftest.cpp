// Offline checks for the quest book (src/game/QuestBook.h; docs/QUEST-ACTS-RESEARCH.md): quests.txt's
// words, the territory book's moves and levels to quests (raids: held Done, fizzled Expired, lost
// Failed; fortresses: Offered, Active on an attempt, Done when freed), a load's rebuild, the war
// phase, the ini, the journal's order and labels, the war table's tales view, the text-id set and
// the hud's rows, the game's banner (our text ids, the lines, the queue) and the pin (the target,
// the ini's record, the game thread's plan).
//   build\bin\quest_book_selftest.exe

#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "game/QuestBook.h"
#include "game/WarTable.h"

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

using namespace tsv::quests;
namespace tt = tsv::territory;

tt::Place MakePlace(uint64_t id, const char* name, tt::Kind kind, tt::State state, int fort = 0, float x = 0,
                    float y = 0) {
    tt::Place p;
    p.id = id;
    p.name = name;
    p.kind = kind;
    p.state = state;
    p.fort = fort;
    p.x = x;
    p.y = y;
    return p;
}

tt::Change MakeChange(uint64_t id, tt::State from, tt::State to, const char* why) {
    tt::Change c;
    c.id = id;
    c.from = from;
    c.to = to;
    c.why = why;
    return c;
}

void TestParse() {
    Settings s = Parse("", false);
    Check("parse: no file: off", !s.on && !s.alert && !s.journal && !s.probe && !s.hud && !s.map && !s.banner && !s.pin);
    s = Parse("on\n", true);
    Check("parse: on: alert, journal, banner and pin", s.on && s.alert && s.journal && s.banner && !s.bannerTale && s.pin &&
                                                       !s.probe && !s.hud && !s.map && !s.unknown);
    s = Parse("on no_banner no_pin", true);
    Check("parse: no_banner, no_pin", s.on && !s.banner && !s.pin && s.alert && !s.unknown);
    s = Parse("on banner_tale", true);
    Check("parse: banner_tale is banner with MissionStart", s.banner && s.bannerTale && !s.unknown);
    s = Parse("off banner pin probe", true);
    Check("parse: off drops banner and pin", !s.on && !s.banner && !s.pin && s.probe);
    s = Parse("", true);
    Check("parse: an empty file: on", s.on && s.alert && s.journal);
    s = Parse("on probe # dev\nno_alert\n", true);
    Check("parse: words", s.on && !s.alert && s.journal && s.probe);
    s = Parse("OFF probe", true);
    Check("parse: off keeps the probe", !s.on && !s.alert && !s.journal && s.probe);
    s = Parse("hud map no_journal bogus", true);
    Check("parse: hud, map, no_journal, one unknown", s.on && s.hud && s.map && !s.journal && s.unknown == 1);
    Check("parse: describe", Describe(Parse("on probe", true)) == "on: alert journal banner pin probe" &&
                                 Describe(Parse("on banner_tale no_pin", true)) == "on: alert journal banner_tale no_pin" &&
                                 Describe(Parse("off", true)) == "off" &&
                                 Describe(Parse("off probe", true)) == "off (the probe only)");
}

void TestRaids() {
    Book b;
    const tt::Place p = MakePlace(7, "camp Farmstead 0xABC", tt::Kind::Camp, tt::State::Raided, 0, 1000, 2000);
    auto ev = b.OnMove(MakeChange(7, tt::State::Freed, tt::State::Raided, "raid warned"), p, 100);
    Check("raid: warned opens one, active", ev.size() == 1 && ev[0].what == Event::What::Opened &&
                                                ev[0].quest.kind == Kind::Raid && ev[0].quest.state == State::Active &&
                                                ev[0].quest.place == "Farmstead");
    Check("raid: log line", Line(ev[0]).find("quests: raid Farmstead (0x0000000000000007) opened: active (raid warned)") == 0);
    Check("raid: no banner of its own at the warning (raids has one)", BannerOf(ev[0]).empty());
    ev = b.Sync({p}, 110);
    Check("raid: a sync adds nothing", ev.empty() && b.CountOpen() == 1);
    tt::Place freed = p;
    freed.state = tt::State::Freed;
    ev = b.OnMove(MakeChange(7, tt::State::Raided, tt::State::Freed, "raid beaten"), freed, 200);
    Check("raid: beaten -> done", ev.size() == 1 && ev[0].what == Event::What::Ended && ev[0].quest.state == State::Done &&
                                      ev[0].from == State::Active);
    Check("raid: done has no banner of ours (raids says held)", BannerOf(ev[0]).empty());
    b.OnMove(MakeChange(7, tt::State::Freed, tt::State::Raided, "raid warned"), p, 300);
    ev = b.OnMove(MakeChange(7, tt::State::Raided, tt::State::Freed, "raid fizzled"), freed, 400);
    Check("raid: fizzled -> expired", ev.size() == 1 && ev[0].quest.state == State::Expired);
    Check("raid: expired has a banner", BannerOf(ev[0]).find("came to nothing") != std::string::npos);
    b.OnMove(MakeChange(7, tt::State::Freed, tt::State::Raided, "raid warned"), p, 500);
    tt::Place lost = p;
    lost.state = tt::State::Lost;
    ev = b.OnMove(MakeChange(7, tt::State::Raided, tt::State::Lost, "raid lost"), lost, 600);
    Check("raid: lost -> failed", ev.size() == 1 && ev[0].quest.state == State::Failed);
    Check("raid: nothing open after", b.CountOpen() == 0 && b.All().size() == 3);
    // A raid reset by a load: quiet, expired.
    b.OnMove(MakeChange(7, tt::State::Lost, tt::State::Freed, "won back"), freed, 700);
    b.OnMove(MakeChange(7, tt::State::Freed, tt::State::Raided, "raid warned"), p, 800);
    ev = b.OnMove(MakeChange(7, tt::State::Raided, tt::State::Freed, "raid reset (a load)"), freed, 900, true);
    Check("raid: a load's reset: expired, quiet, no banner",
          ev.size() == 1 && ev[0].quest.state == State::Expired && ev[0].quiet && BannerOf(ev[0]).empty());
}

void TestFortress() {
    Book b;
    tt::Place p = MakePlace(9, "camp Roadblock 0xDADA", tt::Kind::Camp, tt::State::Occupied, 0);
    auto ev = b.Sync({p}, 10);
    Check("fortress: level 0: no quest", ev.empty() && b.All().empty());
    p.fort = 1;
    ev = b.Sync({p}, 20);
    Check("fortress: level 1: offered", ev.size() == 1 && ev[0].what == Event::What::Opened &&
                                            ev[0].quest.kind == Kind::Fortress && ev[0].quest.state == State::Offered &&
                                            ev[0].quest.level == 1);
    Check("fortress: opened has no banner of ours (fortress_react has one)", BannerOf(ev[0]).empty());
    p.fort = 2;
    ev = b.Sync({p}, 30);
    Check("fortress: level up: changed", ev.size() == 1 && ev[0].what == Event::What::Changed && ev[0].quest.level == 2 &&
                                             ev[0].fromLevel == 1 && ev[0].quest.state == State::Offered);
    Check("fortress: level line", Line(ev[0]).find("level 2 (was 1)") != std::string::npos);
    p.state = tt::State::Clearing;
    ev = b.OnMove(MakeChange(9, tt::State::Occupied, tt::State::Clearing, "its liberation mission is active"), p, 40);
    Check("fortress: clearing -> active", ev.size() == 1 && ev[0].quest.state == State::Active);
    Check("fortress: active has a banner", BannerOf(ev[0]).find("drive the Mongols out of Roadblock") != std::string::npos);
    p.state = tt::State::Occupied;
    ev = b.OnMove(MakeChange(9, tt::State::Clearing, tt::State::Occupied, "rode off"), p, 50);
    Check("fortress: given up -> offered", ev.size() == 1 && ev[0].quest.state == State::Offered);
    p.state = tt::State::Clearing;
    b.OnMove(MakeChange(9, tt::State::Occupied, tt::State::Clearing, "again"), p, 60);
    p.state = tt::State::Freed;
    p.fort = 0;
    ev = b.OnMove(MakeChange(9, tt::State::Clearing, tt::State::Freed, "the game's liberation"), p, 70);
    Check("fortress: freed -> done", ev.size() == 1 && ev[0].what == Event::What::Ended && ev[0].quest.state == State::Done);
    Check("fortress: done banner", BannerOf(ev[0]) == "Tale done: Roadblock is free");
    ev = b.Sync({p}, 80);
    Check("fortress: a sync after: nothing", ev.empty() && b.CountOpen() == 0);
    // A lost place fortified (a lost raid fortifies): offered again.
    p.state = tt::State::Lost;
    p.fort = 1;
    ev = b.Sync({p}, 90);
    Check("fortress: lost and fortified: offered", ev.size() == 1 && ev[0].quest.state == State::Offered);
    // Freed without a move seen (a sync only): done.
    p.state = tt::State::Freed;
    ev = b.Sync({p}, 100);
    Check("fortress: freed by sync: done", ev.size() == 1 && ev[0].quest.state == State::Done);
}

void TestRebuild() {
    Book b;
    std::vector<tt::Place> world = {MakePlace(1, "camp A", tt::Kind::Camp, tt::State::Raided),
                                    MakePlace(2, "camp B", tt::Kind::Camp, tt::State::Occupied, 2),
                                    MakePlace(3, "village C", tt::Kind::Village, tt::State::Freed)};
    auto ev = b.Sync(world, 10);
    Check("rebuild: two opened", ev.size() == 2 && b.CountOpen() == 2);
    // Another slot: place 1 freed, place 2 not fortified, place 3 gone, a new fortified place 4.
    std::vector<tt::Place> other = {MakePlace(1, "camp A", tt::Kind::Camp, tt::State::Freed),
                                    MakePlace(2, "camp B", tt::Kind::Camp, tt::State::Occupied, 0),
                                    MakePlace(4, "camp D", tt::Kind::Camp, tt::State::Clearing, 3)};
    ev = b.Rebuild(other, 20);
    bool allQuiet = true;
    for (const Event& e : ev) allQuiet = allQuiet && e.quiet && BannerOf(e).empty();
    Check("rebuild: found again, quietly", ev.size() == 1 && allQuiet && ev[0].quest.key == 4 &&
                                               ev[0].quest.state == State::Active && ev[0].quest.level == 3);
    Check("rebuild: only the new world's open", b.CountOpen() == 1);
    Check("rebuild: line marks the load", Line(ev[0]).find("[found on a load]") != std::string::npos);
    // A place no longer in the book: expired by a sync.
    ev = b.Sync({}, 30);
    Check("sync: a place gone: expired", ev.size() == 1 && ev[0].quest.state == State::Expired);
    // Ended quests kept at most kMostEnded.
    Book c;
    for (int i = 0; i < 20; ++i) {
        tt::Place p = MakePlace(100 + i, "camp X", tt::Kind::Camp, tt::State::Raided);
        c.OnMove(MakeChange(p.id, tt::State::Freed, tt::State::Raided, "raid warned"), p, i * 10);
        p.state = tt::State::Freed;
        c.OnMove(MakeChange(p.id, tt::State::Raided, tt::State::Freed, "raid beaten"), p, i * 10 + 5);
    }
    Check("trim: at most kMostEnded ended", c.All().size() == Book::kMostEnded);
    Check("trim: the newest kept", c.All().back().key == 119 && c.All().front().key == 112);
}

void TestTracked() {
    Book b;
    std::vector<tt::Place> world = {MakePlace(1, "camp Far", tt::Kind::Camp, tt::State::Occupied, 1, 100000, 0),
                                    MakePlace(2, "camp Near", tt::Kind::Camp, tt::State::Occupied, 1, 1000, 0),
                                    MakePlace(3, "camp Raid", tt::Kind::Camp, tt::State::Raided, 0, 50000, 0)};
    b.Sync(world, 0);
    const Quest* t = b.Tracked(0, true, 0, 0);
    Check("tracked: an active raid first", t && t->key == 3);
    uint64_t pick = 0;
    for (const Quest& q : b.All()) {
        if (q.key == 1) pick = Book::Id(q);
    }
    t = b.Tracked(pick, true, 0, 0);
    Check("tracked: the pick wins", t && t->key == 1);
    Check("tracked: ids differ by kind", Book::Id(Quest{5, Kind::Raid}) != Book::Id(Quest{5, Kind::Fortress}));
    world[2].state = tt::State::Freed;
    b.OnMove(MakeChange(3, tt::State::Raided, tt::State::Freed, "raid beaten"), world[2], 10);
    t = b.Tracked(0, true, 0, 0);
    Check("tracked: else the nearest open", t && t->key == 2);
    const std::vector<Quest> order = JournalOrder(b.All(), true, 0, 0);
    Check("journal: open nearest first, ended last", order.size() == 3 && order[0].key == 2 && order[1].key == 1 &&
                                                         order[2].key == 3 && order[2].state == State::Done);
    const std::string label = JournalLabel(order[0], true, 0, 0);
    Check("journal: label", label == "Fort L1: Near 10 m E, offered");
    Check("journal: label of an ended one", JournalLabel(order[2], true, 0, 0) == "Raid: Raid, done");
    Check("journal: at most 44", JournalLabel(order[0], true, 0, 0, 10).size() == 10);
    Check("compass", std::string(Compass(0, 0, 0, 10)) == "N" && std::string(Compass(0, 0, -10, -10)) == "SW");
    Check("distance", Distance(34000) == "340 m" && Distance(120000) == "1.2 km");
}

void TestPhase() {
    std::vector<tt::Place> w;
    Check("phase: empty is landfall", PhaseOf(w) == 0);
    for (int i = 0; i < 10; ++i) w.push_back(MakePlace(i + 1, "camp", tt::Kind::Camp, tt::State::Occupied));
    w.push_back(MakePlace(50, "village", tt::Kind::Village, tt::State::Occupied));
    for (int i = 0; i < 6; ++i) w[i].state = tt::State::Freed;
    Check("phase: camps without a village: landfall", PhaseOf(w) == 0);
    w[10].state = tt::State::Freed;
    Check("phase: a village: at least resistance", PhaseOf(w) >= 1);
    for (int i = 0; i < 10; ++i) w[i].state = tt::State::Occupied;
    Check("phase: a village, no camps: resistance", PhaseOf(w) == 1);
    for (int i = 0; i < kCounterPlaces; ++i) w[i].state = tt::State::Freed;
    // 6 held of 11: more than half -> turning tide; make it fewer than half with more places.
    for (int i = 0; i < 4; ++i) w.push_back(MakePlace(200 + i, "camp", tt::Kind::Camp, tt::State::Occupied));
    Check("phase: five camps and a village, under half: counter-offensive", PhaseOf(w) == 2);
    w[5].state = tt::State::Raided;
    w[6].state = tt::State::Freed;
    w[7].state = tt::State::Freed;
    Check("phase: half held: turning tide", PhaseOf(w) == 3);
    Check("phase: names", std::string(PhaseName(0)) == "Landfall" && std::string(PhaseName(3)) == "Turning tide");
    const PhaseCount c = CountHeld(w);
    Check("phase: counts", c.known == 15 && c.heldVillages == 1 && c.heldOthers == 8);
}

void TestIni() {
    Saved s;
    s.phase = 2;
    s.reached = 3;
    s.tracked = 0x8000000000000009ull;
    s.pinned = 0x84D3000000000001ull;
    int bad = -1;
    const Saved r = LoadText(SaveText(s), &bad);
    Check("ini: round trip", r.phase == 2 && r.reached == 3 && r.tracked == s.tracked && r.pinned == s.pinned && bad == 0);
    Check("ini: an old one has no pin", LoadText("[quests]\nversion=1\nphase=1\n", &bad).pinned == 0 && bad == 0);
    const Saved q = LoadText("[quests]\r\nphase=9\r\nreached=-2\r\nnonsense\r\nwho=1\r\ntracked=x\r\n", &bad);
    Check("ini: clamped and counted", q.phase == kPhases - 1 && q.reached == 0 && q.tracked == 0 && bad == 3);
}

void TestMessageKinds() {
    Check("message kinds: 83, the enqueue's limit 0x52 is the last",
          kMessageKindCount == 0x53 && std::string(MessageKindName(0x52)) == "LegendsSecretSkin");
    Check("message kinds: the ones the research names",
          std::string(MessageKindName(0x09)) == "Alert" && std::string(MessageKindName(0x24)) == "ObjectiveNew" &&
              std::string(MessageKindName(0x26)) == "TaggedWaypoint" &&
              std::string(MessageKindName(0x2B)) == "UnfollowedMissionUpdate" &&
              std::string(MessageKindName(0x36)) == "Tutorial" && std::string(MessageKindName(0x44)) == "MissionStart" &&
              std::string(MessageKindName(0x45)) == "DuelStart");
    Check("message kinds: out of range", std::string(MessageKindName(-1)) == "(not a kind)" &&
                                             std::string(MessageKindName(0x53)) == "(not a kind)");
}

void TestTextIdSet() {
    static TextIdSet set;
    Check("ids: first in", set.Insert(42, 0x1000));
    Check("ids: second not", !set.Insert(42, 0x2000));
    Check("ids: 0 and -1 never", !set.Insert(0, 1) && !set.Insert(~0ull, 1));
    auto first = set.TakeNew();
    Check("ids: taken once with its row", first.size() == 1 && first[0].first == 42 && first[0].second == 0x1000);
    Check("ids: nothing new", set.TakeNew().empty());
    // Four threads, overlapping ids: each id once.
    std::vector<std::thread> ts;
    for (int t = 0; t < 4; ++t) {
        ts.emplace_back([] {
            for (uint64_t i = 1; i <= 1500; ++i) set.Insert(i * 7919, i);
        });
    }
    for (auto& t : ts) t.join();
    const auto got = set.TakeNew();
    bool unique = true;
    for (size_t i = 0; i < got.size() && unique; ++i) {
        for (size_t j = i + 1; j < got.size(); ++j) {
            if (got[i].first == got[j].first) {
                unique = false;
                break;
            }
        }
    }
    Check("ids: threads: each once", unique && set.Count() == 1501 && got.size() == 1500);
    for (uint64_t i = 1; i <= 1000; ++i) set.Insert(1000000 + i, 1);
    Check("ids: full at kMost, the rest counted", set.Count() == TextIdSet::kMost && set.Dropped() == 501);
}

void TestHud() {
    Check("hud: no text ids until the probe's run", HudTexts().empty());
    Quest q;
    q.place = "Komatsu";
    Check("hud: no rows without ids", HudRows(&q).empty() && HudRows(nullptr).empty());
    // No text id twice in the table.
    bool unique = true;
    for (size_t i = 0; i < HudTexts().size(); ++i) {
        for (size_t j = i + 1; j < HudTexts().size(); ++j) unique = unique && HudTexts()[i].tbid != HudTexts()[j].tbid;
    }
    Check("hud: each text id once", unique);
}

void TestTalesPage() {
    namespace war = tsv::war;
    war::TableIn in;
    in.places = {MakePlace(1, "camp A", tt::Kind::Camp, tt::State::Occupied, 1, 1000, 0)};
    // The journal off: the map's rows as before.
    tsv::ingamemenu::PageContent map = war::MapPage(in);
    Check("tales: journal off: Loadouts, Mark a zone", map.rows.size() == 2 && map.rows[0].id == "view:loadouts" &&
                                                           map.rows[1].id == "zone:mark");
    Book b;
    b.Sync(in.places, 0);
    in.journal.on = true;
    in.journal.phase = 1;
    in.journal.quests = JournalOrder(b.All(), false, 0, 0);
    in.journal.tracked = Book::Id(b.All()[0]);
    map = war::MapPage(in);
    Check("tales: journal on: Tales, Loadouts", map.rows.size() == 2 && map.rows[0].id == "view:tales" &&
                                                    map.rows[0].label == "Tales (1 open)" && map.rows[1].id == "view:loadouts");
    Check("tales: the map's rows fit", tsv::ingamemenu::RowsShown(map.lines.size(), map.rows.size()) == map.rows.size());
    in.you.known = true;
    const tsv::ingamemenu::PageContent tales = war::TalesPage(in);
    Check("tales: a line, a quest row, mark, back", tales.lines.size() == 1 && tales.rows.size() == 3 &&
                                                        tales.rows[0].id == war::TaleRowId(b.All()[0]) &&
                                                        tales.rows[0].ticked && tales.rows[1].id == "zone:mark" &&
                                                        tales.rows[2].id == "view:map");
    Check("tales: the phase line", tales.lines[0].find("War phase 1: Resistance. 1 open.") == 0);
    Check("tales: the row's label", tales.rows[0].label == "Fort L1: A 10 m E, offered");
    // Many quests: three rows and "+N more"; every row fits.
    for (int i = 0; i < 6; ++i) in.journal.quests.push_back(b.All()[0]);
    const tsv::ingamemenu::PageContent many = war::TalesPage(in);
    Check("tales: three quest rows at most", many.rows.size() == war::kTaleRows + 2 &&
                                                 many.lines[0].find("+4 more") != std::string::npos);
    Check("tales: every row fits", tsv::ingamemenu::RowsShown(many.lines.size(), many.rows.size()) == many.rows.size());
    in.journal.quests.clear();
    const tsv::ingamemenu::PageContent none = war::TalesPage(in);
    Check("tales: none yet", none.lines.size() == 2 && none.rows.size() == 2 &&
                                 tsv::ingamemenu::RowsShown(none.lines.size(), none.rows.size()) == 2);
    war::RowAsk a = war::AskOf("view:tales");
    Check("tales: row asks", a.what == war::RowAsk::What::ShowTales);
    a = war::AskOf("tale:9223372036854775817");
    Check("tales: track asks", a.what == war::RowAsk::What::Track && a.tale == 9223372036854775817ull);
    Check("tales: a bad id asks nothing", war::AskOf("tale:x").what == war::RowAsk::What::Nothing);
}

}  // namespace

void TestNative() {
    Check("native: our ids", NativeTextId(0) == 0x47454E4B4F000000ull && NativeTextId(257) == 0x47454E4B4F000001ull &&
                                 IsNativeTextId(NativeTextId(255)) && !IsNativeTextId(0x47454E4B4E0000FFull) &&
                                 !IsNativeTextId(0) && !IsNativeTextId(~0ull) && NativeSlotOf(NativeTextId(300)) == 44);
    Check("native: the game's text ids are not ours", !IsNativeTextId(0x6A3F96AE2DB6ull));
    Check("native: a short line kept", NativeClip("Farmstead is held") == "Farmstead is held");
    const std::string longText(400, 'a');
    Check("native: clipped to the Alert's line", NativeClip(longText).size() == kNativeLineMost);
    Check("native: never past the slot", NativeClip(longText, 1000).size() == kNativeTextBytes - 1);
    std::string words;
    for (int i = 0; i < 60; ++i) words += "word ";
    const std::string w = NativeClip(words);
    Check("native: clipped at a word", w.size() <= kNativeLineMost && w.substr(w.size() - 3) == "..." &&
                                           w[w.size() - 4] == 'd');
    Check("native: control characters", NativeClip("a\nb") == "a b");
    Check("native: the body's first sentence", NativeLine("RAID BEATEN", "Komatsu is held.") == "Komatsu is held" &&
                                                   NativeLine("RAID", "The raiders are here. Beat every wave.") ==
                                                       "The raiders are here" &&
                                                   NativeLine("Only a title", "") == "Only a title");
    Check("native: the lines (gender-neutral, short)", NativeRaidWarned("Komatsu") == "Raid: Komatsu" &&
                                                           NativeLevel("Farmstead", 2) == "Fortified: Farmstead (2)" &&
                                                           NativeLevel("Town", 3) == "Stronghold: Town (3)" &&
                                                           NativeLevel("Roadblock", 1) == "Alerted: Roadblock (1)" &&
                                                           NativeRaidLost("Komatsu") == "Fallen: Komatsu" &&
                                                           NativeRaidHeld("Komatsu") == "Held: Komatsu" &&
                                                           NativeLevel("Farmstead", 0) == "Garrison only: Farmstead");
    // Headset 2026-12-15 14:44: "Town is stronghold (level 3)" (28) ran out of the Alert's box.
    Check("native: the 14:44 line now fits", NativeLevel("Town", 3).size() <= kNativeLineMost &&
                                                 std::string("Town is stronghold (level 3)").size() > kNativeLineMost);
    const std::string longPlace = NativeLevel("Kushi Bay Mongol Encampment", 2);
    Check("native: a long place shortened, the level kept",
          longPlace.size() <= kNativeLineMost && longPlace.rfind("Fortified: Kushi", 0) == 0 &&
              longPlace.substr(longPlace.size() - 5) == ". (2)");
    Check("native: every part's line fits", NativeRaidArrived("Kushi Bay Mongol Encampment").size() <= kNativeLineMost &&
                                               NativeRaidLost("Kushi Bay Mongol Encampment").size() <= kNativeLineMost);
    // The banner is taken down: our reference held kNativeHoldMs (the game's Alert has no time).
    Check("native: held 6 s, then let go", !NativeHoldOver(1000, 1000 + kNativeHoldMs - 1) &&
                                              NativeHoldOver(1000, 1000 + kNativeHoldMs) && kNativeHoldMs == 6000);
    Quest q;
    q.kind = Kind::Fortress;
    q.place = "Farmstead";
    q.state = State::Done;
    Event e;
    e.what = Event::What::Ended;
    e.quest = q;
    Check("native: the book's own line", BannerOf(e) == "Tale done: Farmstead is free");
    Check("native: the book's own line, short for the game's banner", NativeBannerOf(e) == "Freed: Farmstead");
    Check("native: kinds", std::string(MessageKindName(kAlertKind)) == "Alert" &&
                               std::string(MessageKindName(kMissionStartKind)) == "MissionStart");

    NativeQueue nq;
    NativeItem a;
    a.text = "A";
    a.atMs = 1000;
    NativeItem b = a;
    b.text = "B";
    Check("queue: in", nq.Push(a) && nq.Push(b) && nq.Size() == 2);
    Check("queue: the same text waiting is dropped", !nq.Push(a));
    NativeItem out;
    Check("queue: the first goes", nq.TakeDue(1000, &out) && out.text == "A");
    Check("queue: one every 2 s", !nq.TakeDue(2500, &out) && nq.TakeDue(3000, &out) && out.text == "B");
    NativeItem a2 = b;  // B went in last, at 1000
    a2.atMs = 2500;
    Check("queue: the same text within 2 s dropped", !nq.Push(a2));
    NativeItem b2 = b;
    b2.atMs = 3500;
    Check("queue: again after 2 s", nq.Push(b2));
    Check("queue: a stale one is not due", !nq.TakeDue(3500 + NativeQueue::kStaleMs, &out));
    const std::vector<NativeItem> stale = nq.TakeStale(3500 + NativeQueue::kStaleMs);
    Check("queue: a stale one goes to the headset", stale.size() == 1 && stale[0].text == "B" && nq.Size() == 0);
    NativeQueue full;
    bool all = true;
    for (int i = 0; i < 9; ++i) {
        NativeItem n;
        n.text = std::to_string(i);
        n.atMs = 1;
        all = full.Push(n) && all;
    }
    Check("queue: at most 8 waiting", !all && full.Size() == NativeQueue::kMost);
}

void TestPin() {
    Book b;
    std::vector<tt::Place> world = {MakePlace(1, "camp Farmstead", tt::Kind::Camp, tt::State::Occupied, 2),
                                    MakePlace(2, "village Komatsu", tt::Kind::Village, tt::State::Raided, 0)};
    b.Sync(world, 0);
    uint64_t fort = 0, raid = 0;
    for (const Quest& q : b.All()) (q.kind == Kind::Fortress ? fort : raid) = Book::Id(q);
    const Settings on = Parse("on", true);
    Check("pin: no pick, nothing (never an automatic one)", PinTarget(on, b, 0) == 0);
    Check("pin: the pick's place", PinTarget(on, b, fort) == 1 && PinTarget(on, b, raid) == 2);
    Check("pin: no_pin or off", PinTarget(Parse("on no_pin", true), b, fort) == 0 && PinTarget(Parse("off", true), b, fort) == 0);
    world[0].state = tt::State::Freed;
    b.Sync(world, 10);
    Check("pin: the quest ended, nothing", PinTarget(on, b, fort) == 0);

    PinControl c;
    uint64_t pinned = 0;
    PinOrder o = c.Step(7, &pinned);
    Check("pin control: recorded before asked", o.want == 7 && o.record == 7 && o.wrote && pinned == 7);
    o = c.Step(7, &pinned);
    Check("pin control: steady", o.want == 7 && !o.wrote);
    o = c.Step(9, &pinned);
    Check("pin control: another picked: the earlier let go first", o.want == 0 && o.record == 7 && pinned == 7);
    Check("pin control: released", c.Released(7, &pinned) && pinned == 0 && !c.Released(7, &pinned));
    o = c.Step(9, &pinned);
    Check("pin control: then the new one", o.want == 9 && o.record == 9 && pinned == 9);
    o = c.Step(0, &pinned);
    Check("pin control: the quest ended: let go", o.want == 0 && o.record == 9);
    c.Released(9, &pinned);
    pinned = 0;
    o = c.Step(5, &pinned);
    Check("pin control: the player's own: not ours", c.NotOurs(5, &pinned) && pinned == 0);
    o = c.Step(5, &pinned);
    Check("pin control: never recorded while not ours", o.want == 5 && o.record == 0 && !o.wrote && pinned == 0);
    o = c.Step(6, &pinned);
    Check("pin control: a new target records again", o.want == 6 && pinned == 6);
    uint64_t fromLoad = 4;  // the ini after a reload
    PinControl d;
    o = d.Step(0, &fromLoad);
    Check("pin control: a load's record with nothing picked is swept", o.want == 0 && o.record == 4);
    o = d.Step(4, &fromLoad);
    Check("pin control: a load's record that is still picked", o.want == 4 && o.record == 4 && !o.wrote);

    Check("pin plan: nothing", PlanPin(0, PinOrder{}) == PinStep::Nothing);
    Check("pin plan: follow", PlanPin(0, PinOrder{7, 7}) == PinStep::Follow);
    Check("pin plan: held", PlanPin(7, PinOrder{7, 7}) == PinStep::Nothing);
    Check("pin plan: release on end", PlanPin(7, PinOrder{0, 7}) == PinStep::Release);
    Check("pin plan: release on another", PlanPin(7, PinOrder{9, 9}) == PinStep::Release);
    Check("pin plan: sweep a load's record", PlanPin(0, PinOrder{0, 4}) == PinStep::Sweep);
    Check("pin plan: adopt a load's record", PlanPin(0, PinOrder{4, 4}) == PinStep::Follow);
    Check("pin plan: names", std::string(PinStepName(PinStep::Sweep)) == "sweep");
    Check("pin follow: not followed: follow", OnFollow(false, false) == PinFollow::Follow &&
                                                  OnFollow(false, true) == PinFollow::Follow);
    Check("pin follow: ours from before: adopt", OnFollow(true, true) == PinFollow::Adopt);
    Check("pin follow: the player's: not ours", OnFollow(true, false) == PinFollow::NotOurs);

    // Crash 2026-12-16 08:48: the waypoint's follow byte (+0x244) lies inside a destination's
    // banner pointer; the destination's own (+0x220) lies clear of every field the pin must keep.
    Check("pin layout: the waypoint's byte is inside a destination's banner pointer",
          !PinByteClearOfDestFields(kPinWaypointFollowByte) && !PinByteClearOfDestFields(0x245) &&
              !PinByteClearOfDestFields(0x248));
    Check("pin layout: the destination's own follow byte is clear", PinByteClearOfDestFields(kPinDestFollowByte));
    // The broken pointer as the crash's dump had it: a null pointer with +0x244 and +0x245 set to 1.
    uint64_t banner = 0;
    reinterpret_cast<uint8_t*>(&banner)[kPinWaypointFollowByte - kPinDestBannerRef] = 1;
    reinterpret_cast<uint8_t*>(&banner)[0x245 - kPinDestBannerRef] = 1;
    Check("pin layout: the old setter's bytes make the dump's pointer", banner == 0x0000010100000000ull);

    constexpr uintptr_t kDest = 0x14121CC10, kSlot = 0x140962D20, kWaypoint = 0x14121D190;
    Check("pin guard: a destination, unfollowed", GuardPinTarget(kDest, kDest, kSlot, kSlot, 0) == PinGuard::Ok);
    Check("pin guard: a destination, followed", GuardPinTarget(kDest, kDest, kSlot, kSlot, 1) == PinGuard::Ok);
    Check("pin guard: a waypoint is refused", GuardPinTarget(kWaypoint, kDest, kSlot, kSlot, 0) == PinGuard::NotDestination);
    Check("pin guard: an unread vtable is refused", GuardPinTarget(0, kDest, kSlot, kSlot, 0) == PinGuard::NotDestination);
    Check("pin guard: another setter in the slot is refused",
          GuardPinTarget(kDest, kDest, 0x14096BA70, kSlot, 0) == PinGuard::SetterMoved);
    Check("pin guard: an unread byte is refused", GuardPinTarget(kDest, kDest, kSlot, kSlot, -1) == PinGuard::ByteUnread);
    Check("pin guard: a byte of a pointer is refused", GuardPinTarget(kDest, kDest, kSlot, kSlot, 0xAF) == PinGuard::ByteNotBool);
    Check("pin guard: names", std::string(PinGuardName(PinGuard::NotDestination)).find("CHeroDestination") != std::string::npos);
}

int main() {
    TestParse();
    TestNative();
    TestPin();
    TestRaids();
    TestFortress();
    TestRebuild();
    TestTracked();
    TestPhase();
    TestIni();
    TestTextIdSet();
    TestMessageKinds();
    TestHud();
    TestTalesPage();
    std::printf("quest_book_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
