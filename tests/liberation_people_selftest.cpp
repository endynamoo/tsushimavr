// Offline checks for who may stand where (src/game/LiberationPeople.h): the places as known and
// their file, the ground made of the book, whose villagers come (by their mission, else by where they
// stand), how many in each phase, the friendly travellers' roads, and the log's lines.
//   build\bin\liberation_people_selftest.exe

#include <cstdio>
#include <string>
#include <vector>

#include "game/LiberationPeople.h"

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

using namespace tsv::liberation;
using namespace tsv::liberation::people;
using tsv::territory::Book;

// Made-up ids. A farmstead (a camp to the book), a roadblock 560 m east of it, a village 3 km north
// with a life and shops of its own, one with none known, and a camp by that one.
constexpr uint64_t kFarm = 0xF1, kFarmLife = 0xF1A, kBlock = 0xB1, kBlockLife = 0xB1A, kTownA = 0xA1, kTownLife = 0xA1A,
                   kTownShops = 0xA1B, kTownB = 0xA2, kCampB = 0xC2, kStranger = 0x999;

Place At(uint64_t id, Kind k, float xm, float ym, State s, int restore = 0) {
    Place p;
    p.id = id;
    p.kind = k;
    p.name = std::string(KindText(k)) + " " + std::to_string(id);
    p.x = xm * 100.0f;
    p.y = ym * 100.0f;
    p.placed = true;
    p.state = s;
    p.restore = restore;
    return p;
}

Known KnownAt(uint64_t id, Kind k, float xm, float ym, uint64_t life = 0, uint64_t shops = 0) {
    Known n;
    n.id = id;
    n.kind = k;
    n.x = xm * 100.0f;
    n.y = ym * 100.0f;
    n.life = life;
    n.shops = shops;
    n.slot = 7;
    return n;
}

KnownPlaces AllKnown() {
    KnownPlaces k;
    k.Note(KnownAt(kFarm, Kind::Camp, 1000, 1000, kFarmLife), true);
    k.Note(KnownAt(kBlock, Kind::Camp, 1560, 1000, kBlockLife), true);
    k.Note(KnownAt(kTownA, Kind::Village, 1000, 4000, kTownLife, kTownShops), true);
    k.Note(KnownAt(kTownB, Kind::Village, 9000, 9000), true);
    k.Note(KnownAt(kCampB, Kind::Camp, 9000, 9400), true);
    return k;
}

std::vector<Place> TheBook(State farm, int farmRestore, State townA = State::Occupied, int townRestore = 0,
                           State townB = State::Occupied, State campB = State::Occupied) {
    return {At(kFarm, Kind::Camp, 1000, 1000, farm, farmRestore), At(kBlock, Kind::Camp, 1560, 1000, State::Occupied),
            At(kTownA, Kind::Village, 1000, 4000, townA, townRestore), At(kTownB, Kind::Village, 9000, 9000, townB),
            At(kCampB, Kind::Camp, 9000, 9400, campB)};
}

Settings On() { return Parse("", true); }

Ground Of(const std::vector<Place>& book, bool fromSlot = false) {
    return Build(book, AllKnown(), On(), fromSlot, "test");
}

PedAsk Ped(uint64_t roster, uint64_t mission) {
    PedAsk a;
    a.roster = roster;
    a.mission = mission;
    return a;
}

PedAsk Stands(uint64_t roster, float xm, float ym, uint64_t mission = kStranger) {
    PedAsk a = Ped(roster, mission);
    a.placed = true;
    a.x = xm * 100.0f;
    a.y = ym * 100.0f;
    return a;
}

void TestKnown() {
    KnownPlaces k;
    // Bout 409: a freed farmstead read 99 m from its place, 45 m from the player, twice (the title's
    // load and the save's); then, from far off, where it is.
    k.Note(KnownAt(kFarm, Kind::Camp, 1099, 1000, kFarmLife), false);
    k.Note(KnownAt(kFarm, Kind::Camp, 1099, 1001, kFarmLife), false);
    Check("known: a reading beside the player is not sure", k.Find(kFarm) && !k.Find(kFarm)->sure);
    k.Note(KnownAt(kFarm, Kind::Camp, 1000, 1000, kFarmLife), true);
    Check("known: one from far off replaces it", k.Find(kFarm)->sure && k.Find(kFarm)->x == 100000.0f);
    k.Note(KnownAt(kFarm, Kind::Camp, 1300, 1000), false);
    Check("known: a sure place is not moved by one beside the player",
          k.Find(kFarm)->x == 100000.0f && k.Find(kFarm)->life == kFarmLife && k.Find(kFarm)->against == 0);
    k.Note(KnownAt(kFarm, Kind::Camp, 2000, 1000), true);
    Check("known: one far reading elsewhere does not move it", k.Find(kFarm)->x == 100000.0f);
    k.Note(KnownAt(kFarm, Kind::Camp, 1001, 1000), true);
    Check("known: the old place read again clears the doubt", k.Find(kFarm)->against == 0);
    k.Note(KnownAt(kFarm, Kind::Camp, 2000, 1000), true);
    k.Note(KnownAt(kFarm, Kind::Camp, 2000, 1000), true);
    Check("known: two do", k.Find(kFarm)->x == 200000.0f && k.Find(kFarm)->sure);
    Known nowhere = KnownAt(kBlock, Kind::Camp, 0, 0, kBlockLife);
    k.Note(nowhere, true);
    Check("known: the origin is no place", !k.Find(kBlock)->sure && k.Find(kBlock)->life == kBlockLife);

    const KnownPlaces all = AllKnown();
    KnownPlaces back;
    Check("known: the file reads back", back.Load(all.Text()) == 0 && back.Count() == all.Count());
    Check("known: whole", back.Text() == all.Text() && back.Find(kTownA)->shops == kTownShops && back.Sure() == 5);
    Check("known: a file read is news to the ground", back.Revision() != 0);
    const uint64_t rev = back.Revision();
    back.Note(KnownAt(kFarm, Kind::Camp, 1000, 1000, kFarmLife), true);
    Check("known: the same again changes nothing", back.Revision() == rev);
    KnownPlaces odd;
    Check("known: a broken line is skipped", odd.Load("places 1\r\n# x\r\nnot a place\r\n00F1 0 1 2 3 1 0 0F1A 0 7\r\n") == 1 &&
                                                 odd.Count() == 1 && odd.Find(0xF1)->life == 0xF1A);
    Check("known: nan is not a place", odd.Load("00F2 0 nan 2 3 1 0 0 0 7\n") == 1 && odd.Count() == 1);
}

void TestGround() {
    Settings off = Parse("off", true), empty = Parse("no_repopulate", true);
    Check("ground: liberation off", !Build(TheBook(State::Freed, 2), AllKnown(), off, false, "t").ready);
    Check("ground: no_repopulate", !Build(TheBook(State::Freed, 2), AllKnown(), empty, false, "t").ready);
    const Ground g = Of(TheBook(State::Freed, 2));
    Check("ground: ready", g.ready && g.spots.size() == 5 && g.life.size() == 4);
    Check("ground: the farm is restored", g.spots[0].phase == Phase::Restored && g.spots[0].sure);
    Check("ground: its region is not free while its roadblock stands", g.freeRegions.empty());
    // A book from a slot's file, before the game's places are read: ids and states only.
    Book file;
    file.Load("territory 3\n241 freed 1 0 0 0 2 0 0 0 0\n177 raided 1 0 0 0 2 0 0 0 0\n");
    const Ground early = Build(file.Snapshot(), AllKnown(), On(), true, "slot");
    Check("ground: the slot's book gets its places from the known ones",
          early.ready && early.spots.size() == 2 && early.spots[0].placed && early.spots[0].kind == Kind::Camp &&
              early.life.count(kFarmLife) == 1 && !early.spots[0].name.empty());
    Check("ground: a raid in a save is over once it is loaded (bout 410, load 3)", early.spots[1].phase == Phase::Restored);
    Check("ground: a raid in play is not", Build(file.Snapshot(), AllKnown(), On(), false, "b").spots[1].phase == Phase::UnderThreat);
    const Ground bare = Build(file.Snapshot(), KnownPlaces(), On(), true, "slot");
    People p;
    Check("ground: nothing known yet: nobody comes", bare.ready && !Lets(p.Ask(bare, Ped(1, kFarmLife), On()).why));
    // One mission in two places: the enemy's decides.
    KnownPlaces shared;
    shared.Note(KnownAt(kFarm, Kind::Camp, 1000, 1000, kFarmLife), true);
    shared.Note(KnownAt(kBlock, Kind::Camp, 1560, 1000, kFarmLife), true);
    const Ground two = Build(TheBook(State::Freed, 2), shared, On(), false, "t");
    Check("ground: a shared life goes by the held place", Judge(two, Ped(1, kFarmLife), On()).why == Why::Held);
}

void TestWhose() {
    const Settings s = On();
    // Bout 409: 13 groups of a freed, restored farmstead's own life, all 13 refused. Now all come.
    const Ground g = Of(TheBook(State::Freed, 2));
    People p;
    int let = 0;
    for (uint64_t r = 0; r < 13; ++r) {
        for (int i = 0; i < 3; ++i) {
            PedAsk a = Ped(100 + r, kFarmLife);
            a.index = i;
            let += Lets(p.Ask(g, a, s).why);
        }
    }
    Check("whose: a restored farmstead has everyone back", let == 39 && p.Of(kFarm).let == 39 && p.Of(kFarm).rosters == 13);
    Check("whose: a held roadblock's do not come", p.Ask(g, Ped(1, kBlockLife), s).why == Why::Held);
    Check("whose: a held town's do not come", p.Ask(g, Ped(2, kTownLife), s).why == Why::Held);
    Check("whose: nor its merchants", p.Ask(g, Ped(3, kTownShops), s).why == Why::Held);
    PedAsk near = Ped(4, kBlockLife);
    near.inFreedVillage = true;
    Check("whose: not even with the player in a freed village", p.Ask(g, near, s).why == Why::Held);
    Check("whose: a stranger nobody can place", p.Ask(g, Ped(5, kStranger), s).why == Why::NoPlace);
    PedAsk there = Ped(6, 0);
    there.inFreedVillage = true;
    Check("whose: the same in a freed village comes, as before", p.Ask(g, there, s).why == Why::InVillage);

    // The story: as if nothing had been freed.
    PedAsk story = Ped(7, kFarmLife);
    story.story = true;
    Check("whose: nobody in the spirit start", p.Ask(g, story, s).why == Why::Story);
    Check("whose: nobody before the book is in", p.Ask(Ground(), Ped(8, kFarmLife), s).why == Why::NotReady);
    const Ground fresh = Of(TheBook(State::Occupied, 0));
    bool any = false;
    for (uint64_t m : {kFarmLife, kBlockLife, kTownLife, kTownShops, kStranger, uint64_t{0}}) {
        any = any || Lets(Judge(fresh, Stands(9, 1000, 1000, m), s).why) || Lets(Judge(fresh, Ped(9, m), s).why);
    }
    Check("whose: a new game's book lets nobody in", !any);

    // The roadside dead are villagers' kinds, and no friends of anybody: on an island all held too.
    PedAsk body = Ped(7, 0xDEAD);
    body.encounter = 2;
    Check("whose: a body of the dead lies there", p.Ask(fresh, body, s).why == Why::Dead && Lets(Why::Dead));
    Check("whose: before the book is in too", Judge(Ground(), body, s).why == Why::Dead);
    body.story = true;
    Check("whose: not in the spirit start", Judge(fresh, body, s).why == Why::Story);
    PedAsk traveller = Stands(8, 1050, 4000);
    traveller.encounter = 0;
    Check("whose: living travellers go by the ground", Judge(g, traveller, s).why == Why::HeldGround);
    traveller.probe = true;
    Check("whose: the follower probe lets them", Judge(g, traveller, s).why == Why::Probe && Lets(Why::Probe));
    Check("whose: no reason after those lets anybody", !Lets(Why::HeldBack) && !Lets(Why::NotReady));
    bool kinds = true;
    for (int k = -1; k < 20; ++k) {
        kinds = kinds && DeadEncounter(k) == (k == 2 || k == 6 || k == 10 || k == 14) && !(DeadEncounter(k) && FollowedEncounter(k));
    }
    Check("whose: the dead's kinds", kinds && FollowedEncounter(0) && FollowedEncounter(1) && FollowedEncounter(11) &&
                                         FollowedEncounter(19) && !FollowedEncounter(3) && !FollowedEncounter(-1));

    // Raided, lost, being fought over.
    Check("whose: under raid", Judge(Of(TheBook(State::Raided, 2)), Ped(1, kFarmLife), s).why == Why::Raid);
    Check("whose: lost", Judge(Of(TheBook(State::Lost, 0)), Ped(1, kFarmLife), s).why == Why::Held);
    PedAsk fight = Ped(1, kFarmLife);
    const Ground clearing = Of(TheBook(State::Clearing, 0));
    Check("whose: in the fight", Judge(clearing, fight, s).why == Why::Held);
    fight.liberated = true;  // the game completed its liberation: the book hears of it up to 1.5 s later
    Check("whose: the instant the game frees it", Judge(clearing, fight, s).why == Why::Life);
    PedAsk town = Ped(1, kTownLife);
    town.liberated = true;  // Komatsu's story freed it long ago; the overrun island holds it again
    Check("whose: a town fought over, its story long done",
          Judge(Of(TheBook(State::Occupied, 0, State::Clearing, 0)), town, s).why == Why::Held);
    People q;
    int first = 0;
    for (uint64_t r = 0; r < 10; ++r) {
        fight.roster = 50 + r;
        first += Lets(q.Ask(clearing, fight, s).why);
    }
    Check("whose: half of them then", first == 5);
}

void TestStands() {
    const Settings s = On();
    const Ground g = Of(TheBook(State::Freed, 2, State::Occupied, 0, State::Freed, State::Freed));
    Check("stands: by the freed farm", Judge(g, Stands(1, 1100, 1000), s).why == Why::Ground);
    Check("stands: by the held roadblock", Judge(g, Stands(1, 1500, 1000), s).why == Why::HeldGround);
    Check("stands: between, nearer the enemy", Judge(g, Stands(1, 1290, 1000), s).why == Why::HeldGround);
    Check("stands: by a held town", Judge(g, Stands(1, 1050, 4000), s).why == Why::HeldGround);
    Check("stands: a freed village with no life known", Judge(g, Stands(1, 9100, 9000), s).why == Why::Ground);
    Check("stands: on the road by the farm", Judge(g, Stands(1, 700, 1000), s).why == Why::Road);
    Check("stands: far from it", Judge(g, Stands(1, 300, 1000), s).why == Why::Nowhere);
    Check("stands: anywhere in a region all taken back", Judge(g, Stands(1, 9000, 8000), s).why == Why::Road);
    // A freed place whose marker was only read beside the player may be the player's own spot.
    KnownPlaces k;
    k.Note(KnownAt(kFarm, Kind::Camp, 5000, 5000, kFarmLife), false);
    std::vector<Place> book = {At(kFarm, Kind::Camp, 5000, 5000, State::Freed, 2)};
    const Ground followed = Build(book, k, s, false, "t");
    Check("stands: a marker that may follow the player decides nothing",
          Judge(followed, Stands(1, 5010, 5000), s).why == Why::Unsure);
    Check("stands: its own people still come", Judge(followed, Ped(1, kFarmLife), s).why == Why::Life);
    Check("stands: no place at all", Judge(Build({}, k, s, false, "t"), Stands(1, 0, 10), s).why == Why::Nowhere);
}

void TestShares() {
    const Settings s = On();
    Check("shares: a village grows", SharePct(Phase::Freed, Kind::Village, s) == 50 &&
                                         SharePct(Phase::Restored, Kind::Village, s) == 75 &&
                                         SharePct(Phase::Thriving, Kind::Village, s) == 100);
    Check("shares: a camp has no shops to wait for", SharePct(Phase::Freed, Kind::Camp, s) == 50 &&
                                                         SharePct(Phase::Restored, Kind::Camp, s) == 100);
    for (Phase p : {Phase::Held, Phase::DugIn1, Phase::DugIn3, Phase::Contested, Phase::UnderThreat, Phase::Retaken}) {
        Check("shares: none where the onryō does not hold it", SharePct(p, Kind::Village, s) == 0);
    }
    bool grows = true;
    int half = 0, more = 0;
    for (int n = 0; n < 40; ++n) {
        half += InShare(n, 50);
        more += InShare(n, 75);
        grows = grows && (!InShare(n, 50) || InShare(n, 75)) && InShare(n, 100) && !InShare(n, 0);
    }
    Check("shares: the counts", half == 20 && more == 30);
    Check("shares: nobody who was back is missing later", grows);
    Check("shares: a single group comes even at 1%", InShare(0, 1) && !InShare(1, 1));

    // One village through its phases, 8 groups of 2.
    const auto visit = [&](People& p, State st, int restore) {
        const Ground g = Of(TheBook(State::Occupied, 0, st, restore));
        for (uint64_t r = 0; r < 8; ++r) {
            for (int i = 0; i < 2; ++i) {
                PedAsk a = Ped(200 + r, kTownLife);
                a.index = i;
                p.Ask(g, a, s);
            }
        }
        for (int i = 0; i < 2; ++i) p.Ask(g, Ped(300 + static_cast<uint64_t>(i), kTownShops), s);
        return p.Of(kTownA);
    };
    People p;
    people::Count c = visit(p, State::Freed, 0);
    Check("village: freed: half, and its merchants when the game brings them", c.let == 8 + 2 && c.heldBack == 8);
    Check("village: a group comes whole or not at all", c.rosters == 4 + 2);
    c = visit(p, State::Freed, 0);
    Check("village: the same groups started again count once", c.All() == 18 && c.let == 10);
    c = visit(p, State::Freed, 2);
    Check("village: restored: three quarters", c.let == 12 + 2 && c.heldBack == 4);
    c = visit(p, State::Freed, 3);
    Check("village: thriving: all", c.let == 18 && !c.heldBack);
    c = visit(p, State::Raided, 3);
    Check("village: raided: nobody new", c.let == 0 && c.refused == 18);
    c = visit(p, State::Lost, 0);
    Check("village: lost: nobody", c.let == 0 && c.refused == 18 && p.For(Why::Held, kTownA) == 18);
    p.Clear();
    Check("village: a load counts from nothing", p.All().All() == 0);

    // Never more is kept than the game can ask for.
    const Ground g = Of(TheBook(State::Freed, 2));
    for (uint64_t r = 1; r <= People::kMostGroups + 50; ++r) p.Ask(g, Ped(r << 8, kBlockLife), s);
    Check("many: the count is bounded", p.All().refused == static_cast<int>(People::kMostGroups));
    Check("many: still judged", p.Ask(g, Ped(3, kFarmLife), s).why == Why::Life);
}

void TestRoads() {
    const Settings s = On();
    const auto why = [&](const Ground& g, float xm, float ym, bool was = false, bool story = false) {
        return RoadAt(g, LookAt(g, xm * 100.0f, ym * 100.0f), s, story, was);
    };
    const Ground g = Of(TheBook(State::Freed, 2, State::Occupied, 0, State::Freed, State::Freed));
    Check("roads: by the freed farm", why(g, 1000, 1050) == RoadWhy::Open);
    Check("roads: toward the roadblock, too near it", why(g, 1270, 1000) == RoadWhy::HeldNear);
    Check("roads: they close later than they open", why(g, 1290 - 20, 1000, true) == RoadWhy::Open);
    Check("roads: at the roadblock", why(g, 1500, 1000) == RoadWhy::HeldNearest);
    Check("roads: far from the farm", why(g, 550, 1000) == RoadWhy::TooFar);
    Check("roads: far, just closing", why(g, 1000, 1000 - 430, true) == RoadWhy::Open && why(g, 1000, 1000 - 430) == RoadWhy::TooFar);
    Check("roads: a region all taken back is open everywhere", why(g, 9000, 7800) == RoadWhy::Open);
    Check("roads: not in the story", why(g, 1000, 1050, false, true) == RoadWhy::Story);
    Check("roads: not before the book", why(Ground(), 1000, 1050) == RoadWhy::NotReady);
    Check("roads: an island all held has none", why(Of(TheBook(State::Occupied, 0)), 1000, 1050) == RoadWhy::HeldNearest);
    Check("roads: nor one under raid", why(Of(TheBook(State::Raided, 2)), 1000, 1050) == RoadWhy::HeldNearest);
    const Settings none = Parse("no_roads", true), zero = Parse("road_groups 0", true);
    const Look l = LookAt(g, 100000.0f, 105000.0f);
    Check("roads: no_roads", RoadAt(g, l, none, false, false) == RoadWhy::Off && RoadAt(g, l, zero, false, false) == RoadWhy::Off);
    KnownPlaces k;
    k.Note(KnownAt(kFarm, Kind::Camp, 5000, 5000), false);
    const Ground followed = Build({At(kFarm, Kind::Camp, 5000, 5000, State::Freed, 2)}, k, s, false, "t");
    Check("roads: never by a marker that may follow the player", why(followed, 5000, 5000) == RoadWhy::Unsure);
    Check("roads: closed is 0", RoadCap(4, false, s) == 0);
    Check("roads: open is one group a pool", RoadCap(4, true, s) == 1);
    Check("roads: never more than the pool's own", RoadCap(1, true, Parse("road_groups 4", true)) == 1 && RoadCap(0, true, s) == 0);
}

void TestGroups() {
    Groups gs;
    bool done = false;
    const auto step = [&](size_t i, const GroupSeen& s, uint64_t now) { return gs.Step(gs.All()[i], s, "Japanese", 0, 0, now, &done); };
    gs.Started(0x11, 0, 1, true, 3000, 4000, 1000);
    gs.Started(0x11, 0, 2, true, 3000, 4000, 1500);
    gs.Started(0x22, 1, 3, false, 0, 0, 1600);
    Check("groups: one mission's rosters are one group", gs.All().size() == 2 && gs.All()[0].rosters.size() == 2);
    GroupSeen s;
    s.rosters = 2, s.members = 5;
    Check("groups: quiet at first", step(0, s, 3000).empty() && !done);
    const std::string so = step(0, s, 9200);
    Check("groups: nobody made yet is said once", so.find("so far after 8 s: 2 of 2 roster(s) up, 5 member(s), 0 person(s) made, 0 alive") != std::string::npos &&
                                                      so.find("(3000, 4000), 50 m from you") != std::string::npos && step(0, s, 11000).empty());
    s.persons = 3, s.alive = 2, s.nearestM = 40.0f;
    Check("groups: then that they stand", step(0, s, 12000).find("its people are in the world after 11 s") != std::string::npos && !done);
    Check("groups: once", step(0, s, 13000).empty());
    const GroupSeen gone;
    Check("groups: the end is said", step(0, gone, 20000).find("GONE") != std::string::npos && done);
    Check("groups: a minute is enough", step(1, s, 1600 + 1000).find("in the world") != std::string::npos && step(1, s, 1600 + 60000).find("the last look") != std::string::npos && done);
    Check("groups: a place that did not read", so.find("did not read") == std::string::npos && step(1, gone, 70000).find("did not read") != std::string::npos);
    gs.Started(0x11, 0, 9, true, 0, 0, 90000);
    Check("groups: the same encounter later is another group", gs.All().size() == 3);
    for (uint64_t m = 0x100; m < 0x120; ++m) gs.Started(m, 0, m, true, 0, 0, 100000);
    Check("groups: only so many followed", gs.All().size() == Groups::kMost);
    gs.Clear();
    Check("groups: a load forgets them", gs.All().empty());
}

void TestLines() {
    const Settings s = On();
    const Ground g = Of(TheBook(State::Freed, 0, State::Occupied, 0));
    People p;
    for (uint64_t r = 0; r < 4; ++r) p.Ask(g, Ped(10 + r, kFarmLife), s);
    p.Ask(g, Ped(20, kTownLife), s);
    p.Ask(g, Stands(30, 1050, 4000), s);
    const std::string farm = VisitLine(g.spots[0], 120.0f, p, s, 2);
    Check("line: the phase, who came and who waits", farm.find("Freed (held by you): 2 of 4 people let in, in 2 group(s) (50% come") != std::string::npos &&
                                                         farm.find("2 held back") != std::string::npos &&
                                                         farm.find("standing there now: 2") != std::string::npos);
    const std::string town = VisitLine(g.spots[2], 80.0f, p, s, -1);
    Check("line: a held town: refused and why", town.find("Held (held by the Mongols): 0 of 2 people let in") != std::string::npos &&
                                                    town.find("2 refused: 1 the enemy holds their place, 1 on the enemy's ground") != std::string::npos &&
                                                    town.find("standing") == std::string::npos);
    const std::string bare = VisitLine(Of(TheBook(State::Freed, 2)).spots[0], 80.0f, People(), s, 0);
    Check("line: a freed place the game started nobody in says so", bare.find("its life mission is not on") != std::string::npos);
    const std::vector<People::Stray> strays = p.Strays(g, s.townM, 6);
    Check("line: a stranger's mission by a village is named", strays.size() == 1 && strays[0].mission == kStranger && strays[0].spot == 2);
    bool texts = true;
    for (int i = 0; i < kWhys; ++i) texts = texts && std::string(WhyText(static_cast<Why>(i))) != "?";
    for (int i = 0; i <= static_cast<int>(RoadWhy::TooFar); ++i) texts = texts && std::string(RoadWhyText(static_cast<RoadWhy>(i))) != "?";
    Check("line: every reason has a text", texts);

    Visits v;
    people::Count none, some;
    some.let = 4, some.rosters = 2;
    Check("visits: far off", v.Step(1, 400, 250, none, Phase::Freed, 1000) == Visits::Say::No);
    Check("visits: said on coming", v.Step(1, 240, 250, some, Phase::Freed, 2000) == Visits::Say::Came);
    Check("visits: quiet", v.Step(1, 200, 250, some, Phase::Freed, 8000) == Visits::Say::No);
    Check("visits: once more, with who stands there", v.Step(1, 100, 250, some, Phase::Freed, 22000) == Visits::Say::Again);
    Check("visits: then quiet", v.Step(1, 100, 250, some, Phase::Freed, 90000) == Visits::Say::No);
    people::Count more = some;
    more.let = 9;
    Check("visits: a change is said", v.Step(1, 100, 250, more, Phase::Restored, 100000) == Visits::Say::Again);
    int lines = 0;
    for (int i = 1; i < 40; ++i) {
        more.let++;
        lines += v.Step(1, 100, 250, more, Phase::Restored, 100000 + static_cast<uint64_t>(i) * 15000) != Visits::Say::No;
    }
    Check("visits: only so many a visit", lines == Visits::kMostLines - 3);
    Check("visits: leaving", v.Step(1, 320, 250, more, Phase::Restored, 800000) == Visits::Say::No);
    Check("visits: over the edge and back is no new visit", v.Step(1, 240, 250, more, Phase::Restored, 810000) == Visits::Say::No);
    v.Step(1, 320, 250, more, Phase::Restored, 820000);
    Check("visits: later is", v.Step(1, 240, 250, more, Phase::Restored, 900000) == Visits::Say::Came);
}

}  // namespace

int main() {
    TestKnown();
    TestGround();
    TestWhose();
    TestStands();
    TestShares();
    TestRoads();
    TestGroups();
    TestLines();
    std::printf("liberation_people_selftest: %d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
